#include "deadlock.h"
#include "../executable/game_config.h"
#include "../executable/inventory.h"
#include <unistd.h>
#include <cstdio>
#include <pthread.h>

static int get_holder_flat(GameState* gs, int artifact_id) {
    int h = gs->artifacts.holder[artifact_id];
    if (h == -1) return -1;
    return entity_to_flat(h);
}

static void resolve_deadlock(GameState* gs, int flatA, int flatB) {
    int victim = (flatA >= MAX_PLAYERS) ? flatA : flatB;
    int held = gs->artifacts.holding[victim];
    if (held == -1) return;

    gs->artifacts.holder[held]     = -1;
    gs->artifacts.holding[victim]  = -1;
    gs->artifacts.waiting_for[victim] = -1;

    if (held < 2 && ENTITY_IS_PLAYER(victim)) {
        inv_remove(gs->players[victim].inventory, held);
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "[Deadlock] Resolved: entity %d released artifact %d", victim, held);
    log_action(gs, msg);
}

static void detect_and_resolve(GameState* gs) {
    pthread_mutex_lock(&gs->artifact_mutex);

    int n = MAX_PLAYERS + MAX_ENEMIES;
    for (int x = 0; x < n; x++) {
        int res_x = gs->artifacts.waiting_for[x];
        if (res_x == -1) continue;

        int holder_y = get_holder_flat(gs, res_x);
        if (holder_y == -1 || holder_y == x) continue;

        int res_y = gs->artifacts.waiting_for[holder_y];
        if (res_y == -1) continue;

        int holder_z = get_holder_flat(gs, res_y);
        if (holder_z == x) {
            resolve_deadlock(gs, x, holder_y);
            break;
        }
    }

    pthread_mutex_unlock(&gs->artifact_mutex);
}

void* deadlock_thread_func(void* arg) {
    GameState* gs = (GameState*)arg;
    while (gs->game_over == GAME_RUNNING) {
        detect_and_resolve(gs);
        sleep(1);
    }
    return nullptr;
}
