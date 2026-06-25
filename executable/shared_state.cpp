
#include "shared_state.h"
#include "game_config.h"
#include <cstring>
#include <ctime>
#include <cstdio>

const WeaponInfo WEAPON_TABLE[WPN_COUNT] = {
    { "Solar Core",     10, 95, 1 },
    { "Lunar Blade",    10, 90, 1 },
    { "Iron Halberd",    7, 55, 0 },
    { "Venom Dagger",    4, 30, 0 },
    { "Thunderstaff",    6, 50, 0 },
    { "Obsidian Axe",    5, 45, 0 },
    { "Frostbow",        6, 48, 0 },
    { "Splinter Stick",  2, 12, 0 },
};

void init_shared_mutex(pthread_mutex_t* mtx) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(mtx, &attr);
    pthread_mutexattr_destroy(&attr);
}

void init_shared_sem(sem_t* s, int initial) {
    sem_init(s, 1, (unsigned int)initial);
}

void log_action(GameState* gs, const char* msg) {
    pthread_mutex_lock(&gs->log_mutex);
    int pos = gs->log_head % LOG_SIZE;
    snprintf(gs->log_buf[pos].msg, sizeof(gs->log_buf[pos].msg), "%s", msg);
    gs->log_head = (gs->log_head + 1) % LOG_SIZE;
    if (gs->log_count < LOG_SIZE) gs->log_count++;
    pthread_mutex_unlock(&gs->log_mutex);
}

void init_game_state(GameState* gs, int roll, int num_players, int num_enemies) {
    memset(gs, 0, sizeof(GameState));

    init_shared_mutex(&gs->state_mutex);
    init_shared_mutex(&gs->action_mutex);
    init_shared_mutex(&gs->artifact_mutex);
    init_shared_mutex(&gs->log_mutex);

    for (int i = 0; i < MAX_PLAYERS; i++) {
        init_shared_sem(&gs->player_sem[i], 0);
        init_shared_sem(&gs->input_sem[i], 0);
    }
    init_shared_sem(&gs->npc_sem, 0);

    gs->roll_number = roll;
    gs->num_players = num_players;
    gs->num_enemies = num_enemies;
    gs->game_over   = GAME_RUNNING;
    gs->total_kills = 0;

    for (int i = 0; i < 3; i++) gs->artifacts.holder[i] = -1;
    gs->artifacts.eclipse_exists = 0;
    for (int i = 0; i < MAX_PLAYERS + MAX_ENEMIES; i++) {
        gs->artifacts.waiting_for[i] = -1;
        gs->artifacts.holding[i]     = -1;
    }

    for (int p = 0; p < MAX_PLAYERS; p++) {
        for (int s = 0; s < INV_SLOTS; s++) gs->players[p].inventory[s] = WPN_NONE;
        for (int s = 0; s < LTS_SLOTS; s++) gs->players[p].lts[s] = WPN_NONE;
        gs->players[p].lts_count = 0;
    }

    for (int e = 0; e < MAX_ENEMIES; e++) gs->enemies[e].held_weapon = WPN_NONE;
}

void destroy_game_state(GameState* gs) {
    pthread_mutex_destroy(&gs->state_mutex);
    pthread_mutex_destroy(&gs->action_mutex);
    pthread_mutex_destroy(&gs->artifact_mutex);
    pthread_mutex_destroy(&gs->log_mutex);
    for (int i = 0; i < MAX_PLAYERS; i++) {
        sem_destroy(&gs->player_sem[i]);
        sem_destroy(&gs->input_sem[i]);
    }
    sem_destroy(&gs->npc_sem);
}

void check_stun_expiry(PlayerData* p) {
    if (p->is_stunned && time(NULL) >= p->stun_end_sec) p->is_stunned = 0;
}

void check_stun_expiry_enemy(EnemyData* e) {
    if (e->is_stunned && time(NULL) >= e->stun_end_sec) e->is_stunned = 0;
}

void take_snapshot(GameState* gs, Snap* s) {
    pthread_mutex_lock(&gs->state_mutex);
    for (int i = 0; i < gs->num_players; i++) s->players[i] = gs->players[i];
    for (int i = 0; i < gs->num_enemies; i++) s->enemies[i] = gs->enemies[i];
    s->num_players   = gs->num_players;
    s->num_enemies   = gs->num_enemies;
    s->total_kills   = gs->total_kills;
    s->game_over     = gs->game_over;
    s->current_turn  = gs->current_turn;
    s->is_player_turn = gs->is_player_turn;
    pthread_mutex_unlock(&gs->state_mutex);

    pthread_mutex_lock(&gs->artifact_mutex);
    s->artifacts = gs->artifacts;
    pthread_mutex_unlock(&gs->artifact_mutex);

    pthread_mutex_lock(&gs->log_mutex);
    memcpy(s->log_buf, gs->log_buf, sizeof(gs->log_buf));
    s->log_head  = gs->log_head;
    s->log_count = gs->log_count;
    pthread_mutex_unlock(&gs->log_mutex);
}
