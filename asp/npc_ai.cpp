#include "npc_ai.h"
#include "../executable/game_config.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <climits>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <semaphore.h>

static void on_sigusr1(int) {}

struct NpcArg {
    GameState* gs;
    int slot;
};

static int pick_weakest_player(GameState* gs) {
    pthread_mutex_lock(&gs->state_mutex);
    int best = -1, min_hp = INT_MAX;
    for (int i = 0; i < gs->num_players; i++) {
        if (gs->players[i].is_alive && gs->players[i].hp < min_hp) {
            min_hp = gs->players[i].hp;
            best   = i;
        }
    }
    pthread_mutex_unlock(&gs->state_mutex);
    return best;
}

static void* npc_thread(void* arg) {
    NpcArg*    info = (NpcArg*)arg;
    GameState* gs   = info->gs;
    int        slot = info->slot;
    int        eidx = ENEMY_IDX_BASE + slot;

    while (1) {
        pthread_mutex_lock(&gs->state_mutex);
        int running = (gs->game_over == GAME_RUNNING);
        int alive = gs->enemies[slot].is_alive;
        pthread_mutex_unlock(&gs->state_mutex);
        if (!running || !alive) break;

        sem_wait(&gs->npc_sem);

        pthread_mutex_lock(&gs->state_mutex);
        running = (gs->game_over == GAME_RUNNING);
        int current_turn = gs->current_turn;
        alive = gs->enemies[slot].is_alive;
        int stunned = gs->enemies[slot].is_stunned;
        pthread_mutex_unlock(&gs->state_mutex);
        if (!running) break;

        if (current_turn != eidx) {
            sem_post(&gs->npc_sem);
            usleep(1000);
            continue;
        }

        if (!alive || stunned) {
            pthread_mutex_lock(&gs->action_mutex);
            gs->enemies[slot].action_type   = ACTION_SKIP;
            gs->enemies[slot].action_target = -1;
            gs->enemies[slot].action_ready  = 1;
            pthread_mutex_unlock(&gs->action_mutex);
            continue;
        }

        int action = ACTION_SKIP;
        int target = -1;

        if (rand() % 100 < 70) {
            target = pick_weakest_player(gs);
            if (target >= 0) action = ACTION_STRIKE;
        }

        pthread_mutex_lock(&gs->action_mutex);
        gs->enemies[slot].action_type   = action;
        gs->enemies[slot].action_target = target;
        gs->enemies[slot].action_ready  = 1;
        pthread_mutex_unlock(&gs->action_mutex);
    }

    return nullptr;
}

void npc_ai_run(GameState* gs, sig_atomic_t* running) {
    struct sigaction sa{};
    sa.sa_handler = on_sigusr1;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, nullptr);

    pthread_t threads[MAX_ENEMIES];
    NpcArg    args[MAX_ENEMIES];

    for (int i = 0; i < gs->num_enemies; i++) {
        args[i] = { gs, i };
        pthread_create(&threads[i], nullptr, npc_thread, &args[i]);
        gs->enemies[i].thread_id = threads[i];
    }

    while (*running) {
        pthread_mutex_lock(&gs->state_mutex);
        int active = (gs->game_over == GAME_RUNNING);
        pthread_mutex_unlock(&gs->state_mutex);
        if (!active) break;
        usleep(100000);
    }

    for (int i = 0; i < gs->num_enemies; i++)
        sem_post(&gs->npc_sem);

    for (int i = 0; i < gs->num_enemies; i++)
        pthread_join(threads[i], nullptr);
}
