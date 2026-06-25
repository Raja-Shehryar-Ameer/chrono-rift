#include "input_handler.h"
#include "../executable/game_config.h"

#include <cstdio>
#include <cstring>
#include <climits>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <pthread.h>
#include <semaphore.h>
#include <termios.h>

static void raw_on() {}

static void raw_off() {}

static int is_game_running(GameState* gs) {
    pthread_mutex_lock(&gs->state_mutex);
    int running = (gs->game_over == GAME_RUNNING);
    pthread_mutex_unlock(&gs->state_mutex);
    return running;
}

static char read_key(GameState* gs, int pidx) {
    sem_wait(&gs->input_sem[pidx]);
    pthread_mutex_lock(&gs->state_mutex);
    char c = (char)gs->input_char[pidx];
    pthread_mutex_unlock(&gs->state_mutex);
    return c;
}

static int pick_enemy(GameState* gs, int pidx) {
    int alive[MAX_ENEMIES], n = 0;
    char names[160];
    names[0] = '\0';
    pthread_mutex_lock(&gs->state_mutex);
    int num_enemies = gs->num_enemies;
    for (int i = 0; i < num_enemies; i++) {
        if (gs->enemies[i].is_alive) {
            alive[n] = i;
            int idx = n + 1;
            char part[48];
            snprintf(part, sizeof(part), "%d:%s ", idx, gs->enemies[i].name);
            strncat(names, part, sizeof(names) - strlen(names) - 1);
            n++;
        }
    }
    pthread_mutex_unlock(&gs->state_mutex);
    if (n == 0) return -1;
    char prompt[220];
    snprintf(prompt, sizeof(prompt), "Select target key [%s]", names);
    log_action(gs, prompt);
    char c = read_key(gs, pidx);
    int sel = c - '1';
    if (sel < 0 || sel >= n) sel = 0;
    return ENEMY_IDX_BASE + alive[sel];
}

static int pick_weapon_from_inv(GameState* gs, int pidx) {
    bool seen[WPN_COUNT] = {};
    int wpns[WPN_COUNT]; int nw = 0;
    char names[200];
    names[0] = '\0';
    pthread_mutex_lock(&gs->state_mutex);
    PlayerData* p = &gs->players[pidx];
    for (int s = 0; s < INV_SLOTS; s++) {
        int w = p->inventory[s];
        if (w != WPN_NONE && !seen[w]) {
            seen[w] = true;
            wpns[nw] = w;
            char part[30];
            snprintf(part, sizeof(part), "%d:%s ", nw + 1, WEAPON_TABLE[w].name);
            strncat(names, part, sizeof(names) - strlen(names) - 1);
            nw++;
        }
    }
    pthread_mutex_unlock(&gs->state_mutex);
    if (nw == 0) return WPN_NONE;
    char prompt[240];
    snprintf(prompt, sizeof(prompt), "Select inventory weapon key [%s]", names);
    log_action(gs, prompt);
    char c = read_key(gs, pidx);
    int sel = c - '1';
    if (sel < 0 || sel >= nw) sel = 0;
    return wpns[sel];
}

static int pick_weapon_from_lts(GameState* gs, int pidx) {
    pthread_mutex_lock(&gs->state_mutex);
    PlayerData* p = &gs->players[pidx];
    int lts_count = p->lts_count;
    int lts[LTS_SLOTS];
    for (int i = 0; i < lts_count; i++) lts[i] = p->lts[i];
    pthread_mutex_unlock(&gs->state_mutex);
    if (lts_count == 0) return WPN_NONE;
    char names[200];
    names[0] = '\0';
    for (int i = 0; i < lts_count; i++) {
        char part[30];
        snprintf(part, sizeof(part), "%d:%s ", i + 1, WEAPON_TABLE[lts[i]].name);
        strncat(names, part, sizeof(names) - strlen(names) - 1);
    }
    char prompt[240];
    snprintf(prompt, sizeof(prompt), "Select LTS weapon key [%s]", names);
    log_action(gs, prompt);
    char c = read_key(gs, pidx);
    int sel = c - '1';
    if (sel < 0 || sel >= lts_count) sel = 0;
    return lts[sel];
}

static int pick_artifact(GameState* gs, int pidx) {
    log_action(gs, "Select artifact key [1:Solar 2:Lunar 3:Eclipse]");
    char c = read_key(gs, pidx);
    int sel = c - '1';
    if (sel < 0 || sel > 2) sel = 0;
    return sel;
}

struct PlayerArg {
    GameState* gs;
    int        idx;
    sig_atomic_t* running;
};

static void* player_thread(void* arg) {
    PlayerArg* a = (PlayerArg*)arg;
    GameState* gs = a->gs;
    int pidx = a->idx;

    while (*a->running) {
        pthread_mutex_lock(&gs->state_mutex);
        int running = (gs->game_over == GAME_RUNNING);
        int alive = gs->players[pidx].is_alive;
        pthread_mutex_unlock(&gs->state_mutex);
        if (!running || !alive) break;

        sem_wait(&gs->player_sem[pidx]);

        pthread_mutex_lock(&gs->state_mutex);
        running = (gs->game_over == GAME_RUNNING);
        alive = gs->players[pidx].is_alive;
        pthread_mutex_unlock(&gs->state_mutex);
        if (!*a->running || !running || !alive) break;

        char c = read_key(gs, pidx);

        int action = ACTION_SKIP;
        int target = -1;
        int weapon = WPN_NONE;

        switch (c) {
            case '1': action = ACTION_STRIKE;     target = pick_enemy(gs, pidx); break;
            case '2': action = ACTION_EXHAUST;    target = pick_enemy(gs, pidx); break;
            case '3': action = ACTION_USE_WEAPON;
                      target = pick_enemy(gs, pidx);
                      weapon = pick_weapon_from_inv(gs, pidx);
                      break;
            case '4': action = ACTION_SWAP_IN;    weapon = pick_weapon_from_lts(gs, pidx); break;
            case '5': action = ACTION_HEAL;        break;
            case '6': action = ACTION_SKIP;        break;
            case '7': action = ACTION_LOCK_ARTIFACT; target = pick_artifact(gs, pidx); break;
            case '8': action = ACTION_UNLOCK_ARTIFACT; target = pick_artifact(gs, pidx); break;
            case 'q': case 'Q':
                pthread_mutex_lock(&gs->state_mutex);
                gs->game_over = GAME_QUIT;
                pthread_mutex_unlock(&gs->state_mutex);
                kill(gs->arbiter_pid, SIGTERM);
                return nullptr;
            default:  action = ACTION_SKIP;        break;
        }

        pthread_mutex_lock(&gs->action_mutex);
        gs->players[pidx].action_type   = action;
        gs->players[pidx].action_target = target;
        gs->players[pidx].weapon_choice = weapon;
        gs->players[pidx].swap_weapon   = weapon;
        gs->players[pidx].action_ready  = 1;
        pthread_mutex_unlock(&gs->action_mutex);
    }

    return nullptr;
}

void input_handler_run(GameState* gs, sig_atomic_t* running) {
    struct sigaction sa{};
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR1, &sa, nullptr);

    raw_on();

    pthread_t    threads[MAX_PLAYERS];
    PlayerArg    args[MAX_PLAYERS];

    for (int i = 0; i < gs->num_players; i++) {
        args[i] = { gs, i, running };
        pthread_create(&threads[i], nullptr, player_thread, &args[i]);
    }

    while (*running && is_game_running(gs))
        usleep(10000);

    for (int i = 0; i < gs->num_players; i++)
        sem_post(&gs->player_sem[i]);

    for (int i = 0; i < gs->num_players; i++)
        pthread_join(threads[i], nullptr);

    raw_off();
}
