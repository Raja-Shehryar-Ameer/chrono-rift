#pragma once
#include <pthread.h>
#include <semaphore.h>
#include <sys/types.h>
#include "game_config.h"

struct WeaponInfo {
    const char* name;
    int slot_size;
    int damage;
    int is_artifact;
};

extern const WeaponInfo WEAPON_TABLE[WPN_COUNT];

#define LOG_SIZE 64
struct LogEntry { char msg[200]; };

struct PlayerData {
    char   name[32];
    int    hp, max_hp, damage, speed;
    double current_stamina;
    int    max_stamina;
    int    is_alive, is_stunned;
    long   stun_end_sec;
    int    inventory[INV_SLOTS];
    int    lts[LTS_SLOTS];
    int    lts_count;
    int    action_type, action_target, weapon_choice, swap_weapon, action_ready;
};

struct EnemyData {
    char      name[32];
    int       hp, max_hp, damage, speed;
    double    current_stamina;
    int       max_stamina;
    int       is_alive, is_stunned;
    long      stun_end_sec;
    int       held_weapon;
    int       action_type, action_target, action_ready;
    pthread_t thread_id;
};

struct ArtifactTable {
    int holder[3];
    int eclipse_exists;
    int waiting_for[MAX_PLAYERS + MAX_ENEMIES];
    int holding[MAX_PLAYERS + MAX_ENEMIES];
};

static inline int entity_to_flat(int e) {
    return ENTITY_IS_PLAYER(e) ? e : MAX_PLAYERS + ENEMY_SLOT(e);
}

struct GameState {
    pthread_mutex_t state_mutex;
    pthread_mutex_t action_mutex;
    pthread_mutex_t artifact_mutex;
    pthread_mutex_t log_mutex;
    sem_t player_sem[MAX_PLAYERS];
    sem_t npc_sem;

    pid_t arbiter_pid, hip_pid, asp_pid;

    int roll_number, num_players, num_enemies;

    PlayerData    players[MAX_PLAYERS];
    EnemyData     enemies[MAX_ENEMIES];
    ArtifactTable artifacts;

    int current_turn, is_player_turn;
    int game_over, total_kills;
    int input_char[MAX_PLAYERS];
    sem_t input_sem[MAX_PLAYERS];

    LogEntry log_buf[LOG_SIZE];
    int      log_head, log_count;
};

struct Snap {
    PlayerData    players[MAX_PLAYERS];
    EnemyData     enemies[MAX_ENEMIES];
    ArtifactTable artifacts;
    LogEntry      log_buf[LOG_SIZE];
    int           log_head, log_count;
    int           num_players, num_enemies;
    int           total_kills, game_over;
    int           current_turn, is_player_turn;
};

void take_snapshot(GameState* gs, Snap* s);
void init_shared_mutex(pthread_mutex_t* mtx);
void init_shared_sem(sem_t* s, int initial);
void log_action(GameState* gs, const char* msg);
void init_game_state(GameState* gs, int roll, int num_players, int num_enemies);
void destroy_game_state(GameState* gs);
void check_stun_expiry(PlayerData* p);
void check_stun_expiry_enemy(EnemyData* e);
