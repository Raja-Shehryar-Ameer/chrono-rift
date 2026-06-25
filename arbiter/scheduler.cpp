#include "scheduler.h"
#include "game_logic.h"
#include "../executable/game_config.h"

#include <ctime>
#include <unistd.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>

static const int SIM_SCALE_US = 300000;

static double now_sec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int find_next(GameState* gs, double* out_dt) {
    double min_dt = 1e18;
    int    best   = -1;

    pthread_mutex_lock(&gs->state_mutex);
    for (int i = 0; i < gs->num_players; i++) {
        PlayerData* p = &gs->players[i];
        check_stun_expiry(p);
        if (!p->is_alive || p->is_stunned) continue;
        double dt = ((double)p->max_stamina - p->current_stamina) / (double)p->speed;
        if (dt < min_dt) { min_dt = dt; best = i; }
    }
    for (int i = 0; i < gs->num_enemies; i++) {
        EnemyData* e = &gs->enemies[i];
        check_stun_expiry_enemy(e);
        if (!e->is_alive || e->is_stunned) continue;
        double dt = ((double)e->max_stamina - e->current_stamina) / (double)e->speed;
        if (dt < min_dt) { min_dt = dt; best = ENEMY_IDX_BASE + i; }
    }
    pthread_mutex_unlock(&gs->state_mutex);

    *out_dt = (min_dt < 0.0) ? 0.0 : min_dt;
    return best;
}

static void advance_stamina(GameState* gs, double elapsed) {
    for (int i = 0; i < gs->num_players; i++) {
        PlayerData* p = &gs->players[i];
        if (!p->is_alive || p->is_stunned) continue;
        p->current_stamina += (double)p->speed * elapsed;
        if (p->current_stamina > p->max_stamina) p->current_stamina = p->max_stamina;
    }
    for (int i = 0; i < gs->num_enemies; i++) {
        EnemyData* e = &gs->enemies[i];
        if (!e->is_alive || e->is_stunned) continue;
        e->current_stamina += (double)e->speed * elapsed;
        if (e->current_stamina > e->max_stamina) e->current_stamina = e->max_stamina;
    }
}

static int wait_for_action(GameState* gs, int entity_idx, int timeout_sec) {
    double deadline = now_sec() + (double)timeout_sec;
    while (now_sec() < deadline) {
        pthread_mutex_lock(&gs->state_mutex);
        int game_over = gs->game_over;
        pthread_mutex_unlock(&gs->state_mutex);
        if (game_over != GAME_RUNNING) return 0;
        int ready = 0;
        pthread_mutex_lock(&gs->action_mutex);
        if (ENTITY_IS_PLAYER(entity_idx))
            ready = gs->players[entity_idx].action_ready;
        else
            ready = gs->enemies[ENEMY_SLOT(entity_idx)].action_ready;
        pthread_mutex_unlock(&gs->action_mutex);
        if (ready) return 1;
        usleep(1000);
    }
    return 0;
}

static void force_skip_enemy(GameState* gs, int slot) {
    pthread_mutex_lock(&gs->action_mutex);
    gs->enemies[slot].action_type   = ACTION_SKIP;
    gs->enemies[slot].action_target = -1;
    gs->enemies[slot].action_ready  = 1;
    pthread_mutex_unlock(&gs->action_mutex);
    log_action(gs, "NPC timeout - forced Skip");
}

static void drain_stamina(GameState* gs, int entity_idx, int action_type) {
    pthread_mutex_lock(&gs->state_mutex);
    if (ENTITY_IS_PLAYER(entity_idx)) {
        PlayerData* p = &gs->players[entity_idx];
        p->current_stamina = (action_type == ACTION_SKIP)
                             ? (double)p->max_stamina * SKIP_STAMINA_FRAC : 0.0;
    } else {
        EnemyData* e = &gs->enemies[ENEMY_SLOT(entity_idx)];
        e->current_stamina = (action_type == ACTION_SKIP)
                             ? (double)e->max_stamina * SKIP_STAMINA_FRAC : 0.0;
    }
    pthread_mutex_unlock(&gs->state_mutex);
}

void scheduler_run(GameState* gs, sig_atomic_t* quit_flag) {
    log_action(gs, "Game started!");

    while (!*quit_flag) {
        pthread_mutex_lock(&gs->state_mutex);
        int game_over = gs->game_over;
        pthread_mutex_unlock(&gs->state_mutex);
        if (game_over != GAME_RUNNING) break;

        double dt   = 0.0;
        int    next = find_next(gs, &dt);

        if (next < 0) {
            usleep(50000);
            check_game_over(gs);
            continue;
        }

        pthread_mutex_lock(&gs->state_mutex);
        advance_stamina(gs, dt);
        pthread_mutex_unlock(&gs->state_mutex);

        int sleep_us = (int)(dt * SIM_SCALE_US);
        if (sleep_us > 0) usleep(sleep_us);

        pthread_mutex_lock(&gs->state_mutex);
        game_over = gs->game_over;
        pthread_mutex_unlock(&gs->state_mutex);
        if (*quit_flag || game_over != GAME_RUNNING) break;

        pthread_mutex_lock(&gs->state_mutex);
        gs->current_turn   = next;
        gs->is_player_turn = ENTITY_IS_PLAYER(next) ? 1 : 0;
        pthread_mutex_unlock(&gs->state_mutex);

        if (ENTITY_IS_PLAYER(next)) {
            sem_post(&gs->player_sem[next]);
            wait_for_action(gs, next, 300);
        } else {
            int slot = ENEMY_SLOT(next);
            sem_post(&gs->npc_sem);
            if (!wait_for_action(gs, next, NPC_TIMEOUT_SEC))
                force_skip_enemy(gs, slot);
        }

        pthread_mutex_lock(&gs->state_mutex);
        game_over = gs->game_over;
        pthread_mutex_unlock(&gs->state_mutex);
        if (game_over != GAME_RUNNING || *quit_flag) break;

        int action_type = ACTION_SKIP;
        pthread_mutex_lock(&gs->action_mutex);
        if (ENTITY_IS_PLAYER(next))
            action_type = gs->players[next].action_type;
        else
            action_type = gs->enemies[ENEMY_SLOT(next)].action_type;
        pthread_mutex_unlock(&gs->action_mutex);

        process_action(gs, next);
        drain_stamina(gs, next, action_type);

        pthread_mutex_lock(&gs->action_mutex);
        if (ENTITY_IS_PLAYER(next))
            gs->players[next].action_ready = 0;
        else
            gs->enemies[ENEMY_SLOT(next)].action_ready = 0;
        pthread_mutex_unlock(&gs->action_mutex);

        check_game_over(gs);
    }

    log_action(gs, "Scheduler exited.");
}
