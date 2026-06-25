#include "game_logic.h"
#include "../executable/game_config.h"
#include "../executable/inventory.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <climits>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>

static void apply_stun(GameState* gs, int entity_idx);
static void handle_weapon_drop(GameState* gs, int dead_slot, int killer_p);
static int  count_alive_players(GameState* gs);

static const char* ENEMY_NAMES[] = {
    "Goblin","Orc","Wraith","Ogre","Lizard",
    "Serpent","Shade","Gargoyle","Demon"
};

void spawn_enemy(GameState* gs, int idx) {
    EnemyData* e = &gs->enemies[idx];
    snprintf(e->name, sizeof(e->name), "%s", ENEMY_NAMES[idx % 9]);
    e->max_hp          = ENEMY_BASE_HP + (rand() % 151 + 50);
    e->hp              = e->max_hp;
    e->damage          = ENEMY_DAMAGE;
    e->speed           = 10 + rand() % 21;
    e->max_stamina     = ENEMY_MAX_STAMINA;
    e->current_stamina = 0.0;
    e->is_alive        = 1;
    e->is_stunned      = 0;
    e->stun_end_sec    = 0;
    e->held_weapon     = WPN_NONE;
    e->action_type     = ACTION_SKIP;
    e->action_target   = -1;
    e->action_ready    = 0;
}

static void apply_stun(GameState* gs, int entity_idx) {
    long end = (long)time(NULL) + STUN_DURATION_SEC;
    char msg[128];
    if (ENTITY_IS_PLAYER(entity_idx)) {
        PlayerData* p   = &gs->players[entity_idx];
        p->is_stunned   = 1;
        p->stun_end_sec = end;
        snprintf(msg, sizeof(msg), "STUN! %s stunned %ds!", p->name, STUN_DURATION_SEC);
        kill(gs->hip_pid, SIGUSR1);
    } else {
        EnemyData* e    = &gs->enemies[ENEMY_SLOT(entity_idx)];
        e->is_stunned   = 1;
        e->stun_end_sec = end;
        snprintf(msg, sizeof(msg), "STUN! %s stunned %ds!", e->name, STUN_DURATION_SEC);
        kill(gs->asp_pid, SIGUSR1);
    }
    log_action(gs, msg);
}

static void maybe_spawn_new_enemy(GameState* gs) {
    int alive = 0;
    for (int i = 0; i < gs->num_enemies; i++) if (gs->enemies[i].is_alive) alive++;
    if (alive < 2 && gs->total_kills < WIN_KILL_COUNT) {
        for (int i = 0; i < gs->num_enemies; i++) {
            if (!gs->enemies[i].is_alive) {
                spawn_enemy(gs, i);
                break;
            }
        }
    }
}

static void maybe_spawn_eclipse_relic(GameState* gs) {
    pthread_mutex_lock(&gs->artifact_mutex);
    if (!gs->artifacts.eclipse_exists && gs->total_kills >= 3 && (rand() % 100 < 30)) {
        gs->artifacts.eclipse_exists = 1;
        gs->artifacts.holder[2] = -1;
        log_action(gs, "The Eclipse Relic has manifested!");
    }
    pthread_mutex_unlock(&gs->artifact_mutex);
}

static void handle_weapon_drop(GameState* gs, int dead_slot, int killer_p) {
    char msg[200];
    if (gs->enemies[dead_slot].held_weapon == WPN_NONE && (rand() % 100 < 40)) {
        int wpn = rand() % WPN_COUNT;
        snprintf(msg, sizeof(msg), "[Drop] %s dropped! Pick up? (y/n)", WEAPON_TABLE[wpn].name);
        log_action(gs, msg);
        
        char c = 0;
        while (c != 'y' && c != 'Y' && c != 'n' && c != 'N') {
            sem_wait(&gs->input_sem[killer_p]);
            c = (char)gs->input_char[killer_p];
        }
        
        pthread_mutex_lock(&gs->state_mutex);
        if (c == 'y' || c == 'Y') {
            snprintf(msg, sizeof(msg), "%s picked up %s.", gs->players[killer_p].name, WEAPON_TABLE[wpn].name);
            inv_add_weapon(&gs->players[killer_p], wpn);
        } else {
            int picked_up = 0;
            for (int i = 0; i < gs->num_enemies; i++) {
                if (gs->enemies[i].is_alive && gs->enemies[i].held_weapon == WPN_NONE) {
                    gs->enemies[i].held_weapon = wpn;
                    snprintf(msg, sizeof(msg), "Enemy %s picked up %s!", gs->enemies[i].name, WEAPON_TABLE[wpn].name);
                    picked_up = 1;
                    break;
                }
            }
            if (!picked_up) {
                snprintf(msg, sizeof(msg), "%s was left on the ground.", WEAPON_TABLE[wpn].name);
            }
        }
        log_action(gs, msg);
    } else {
        pthread_mutex_lock(&gs->state_mutex);
    }
    
    maybe_spawn_new_enemy(gs);
    maybe_spawn_eclipse_relic(gs);
    pthread_mutex_unlock(&gs->state_mutex);
}

static void trigger_ultimate(GameState* gs) {
    log_action(gs, "ULTIMATE! Enemies frozen 10s!");
    kill(gs->asp_pid, SIGSTOP);
    alarm(ULTIMATE_DURATION_SEC);
}

void process_action(GameState* gs, int entity_idx) {
    char msg[256];
    pthread_mutex_lock(&gs->state_mutex);

    if (ENTITY_IS_PLAYER(entity_idx)) {
        PlayerData* p  = &gs->players[entity_idx];
        int action     = p->action_type;
        int target     = p->action_target;
        int wpn_id     = p->weapon_choice;
        int swap_w     = p->swap_weapon;
        int eslot      = (target >= ENEMY_IDX_BASE) ? ENEMY_SLOT(target) : -1;

        switch (action) {
            case ACTION_STRIKE:
                if (eslot >= 0 && gs->enemies[eslot].is_alive) {
                    gs->enemies[eslot].hp -= p->damage;
                    snprintf(msg, sizeof(msg), "%s strikes %s (%d dmg)", p->name, gs->enemies[eslot].name, p->damage);
                    log_action(gs, msg);
                    if (gs->enemies[eslot].hp <= 0) {
                        gs->enemies[eslot].is_alive = 0; gs->total_kills++;
                        snprintf(msg, sizeof(msg), "%s defeated! Kills:%d/%d", gs->enemies[eslot].name, gs->total_kills, WIN_KILL_COUNT);
                        log_action(gs, msg);
                        pthread_mutex_unlock(&gs->state_mutex);
                        handle_weapon_drop(gs, eslot, entity_idx);
                        return;
                    }
                }
                break;

            case ACTION_EXHAUST:
                if (eslot >= 0 && gs->enemies[eslot].is_alive) {
                    gs->enemies[eslot].current_stamina -= p->damage;
                    if (gs->enemies[eslot].current_stamina < 0) gs->enemies[eslot].current_stamina = 0;
                    snprintf(msg, sizeof(msg), "%s exhausts %s (-%d sta)", p->name, gs->enemies[eslot].name, p->damage);
                    log_action(gs, msg);
                }
                break;

            case ACTION_USE_WEAPON:
                if (wpn_id >= 0 && wpn_id < WPN_COUNT && eslot >= 0 && gs->enemies[eslot].is_alive) {
                    int dmg = WEAPON_TABLE[wpn_id].damage;
                    gs->enemies[eslot].hp -= dmg;
                    snprintf(msg, sizeof(msg), "%s uses %s on %s (%d dmg)", p->name, WEAPON_TABLE[wpn_id].name, gs->enemies[eslot].name, dmg);
                    log_action(gs, msg);
                    if (wpn_id == WPN_SOLAR_CORE || wpn_id == WPN_LUNAR_BLADE) {
                        pthread_mutex_unlock(&gs->state_mutex);
                        apply_stun(gs, target);
                        pthread_mutex_lock(&gs->state_mutex);
                    }
                    if (gs->enemies[eslot].hp <= 0) {
                        gs->enemies[eslot].is_alive = 0; gs->total_kills++;
                        snprintf(msg, sizeof(msg), "%s defeated! Kills:%d/%d", gs->enemies[eslot].name, gs->total_kills, WIN_KILL_COUNT);
                        log_action(gs, msg);
                        pthread_mutex_unlock(&gs->state_mutex);
                        handle_weapon_drop(gs, eslot, entity_idx);
                        return;
                    }
                    if (inv_has_ultimate(p)) {
                        pthread_mutex_unlock(&gs->state_mutex);
                        trigger_ultimate(gs);
                        return;
                    }
                }
                break;

            case ACTION_SWAP_IN:
                if (swap_w != WPN_NONE) {
                    int ok = inv_swap_in(p, swap_w);
                    snprintf(msg, sizeof(msg), "%s swaps in %s%s", p->name, WEAPON_TABLE[swap_w].name, ok ? "" : " (FAILED)");
                    log_action(gs, msg);
                }
                break;

            case ACTION_HEAL: {
                int heal = p->max_hp / 10;
                p->hp = (p->hp + heal > p->max_hp) ? p->max_hp : p->hp + heal;
                snprintf(msg, sizeof(msg), "%s heals %d HP (%d/%d)", p->name, heal, p->hp, p->max_hp);
                log_action(gs, msg);
                break;
            }

            case ACTION_SKIP:
                snprintf(msg, sizeof(msg), "%s skips.", p->name);
                log_action(gs, msg);
                break;

            case ACTION_LOCK_ARTIFACT:
                if (target >= 0 && target < 3) {
                    if (target == 2 && !gs->artifacts.eclipse_exists) break;
                    pthread_mutex_lock(&gs->artifact_mutex);
                    if (gs->artifacts.holder[target] == -1) {
                        gs->artifacts.holder[target] = entity_idx;
                        gs->artifacts.holding[entity_idx] = target;
                        gs->artifacts.waiting_for[entity_idx] = -1;
                        if (target < 2) inv_add_weapon(p, target);
                        snprintf(msg, sizeof(msg), "%s locked artifact %d.", p->name, target);
                    } else {
                        gs->artifacts.waiting_for[entity_idx] = target;
                        snprintf(msg, sizeof(msg), "%s is waiting for artifact %d.", p->name, target);
                    }
                    pthread_mutex_unlock(&gs->artifact_mutex);
                    log_action(gs, msg);
                }
                break;

            case ACTION_UNLOCK_ARTIFACT:
                if (target >= 0 && target < 3) {
                    pthread_mutex_lock(&gs->artifact_mutex);
                    if (gs->artifacts.holder[target] == entity_idx) {
                        gs->artifacts.holder[target] = -1;
                        if (gs->artifacts.holding[entity_idx] == target) {
                            gs->artifacts.holding[entity_idx] = -1;
                        }
                        gs->artifacts.waiting_for[entity_idx] = -1;
                        if (target < 2) inv_remove(p->inventory, target);
                        snprintf(msg, sizeof(msg), "%s unlocked artifact %d.", p->name, target);
                    } else {
                        snprintf(msg, sizeof(msg), "%s does not hold artifact %d.", p->name, target);
                    }
                    pthread_mutex_unlock(&gs->artifact_mutex);
                    log_action(gs, msg);
                }
                break;

            default: break;
        }

    } else {
        int slot     = ENEMY_SLOT(entity_idx);
        EnemyData* e = &gs->enemies[slot];
        int action   = e->action_type;
        int target   = e->action_target;

        switch (action) {
            case ACTION_STRIKE:
                if (target >= 0 && target < gs->num_players && gs->players[target].is_alive) {
                    int dmg = (e->held_weapon != WPN_NONE) ? WEAPON_TABLE[e->held_weapon].damage : e->damage;
                    gs->players[target].hp -= dmg;
                    snprintf(msg, sizeof(msg), "%s attacks %s (%d dmg)", e->name, gs->players[target].name, dmg);
                    log_action(gs, msg);
                    if (gs->players[target].hp <= 0) {
                        gs->players[target].is_alive = 0;
                        snprintf(msg, sizeof(msg), "%s has fallen!", gs->players[target].name);
                        log_action(gs, msg);
                    }
                }
                break;

            case ACTION_SKIP:
                snprintf(msg, sizeof(msg), "%s skips.", e->name);
                log_action(gs, msg);
                break;

            default: break;
        }
    }

    pthread_mutex_unlock(&gs->state_mutex);
}

void check_game_over(GameState* gs) {
    if (gs->game_over != GAME_RUNNING) return;
    if (gs->total_kills >= WIN_KILL_COUNT) {
        gs->game_over = GAME_WIN;
        log_action(gs, "VICTORY! 10 enemies defeated!");
        return;
    }
    pthread_mutex_lock(&gs->state_mutex);
    int alive = count_alive_players(gs);
    pthread_mutex_unlock(&gs->state_mutex);
    if (alive == 0) {
        gs->game_over = GAME_LOSE;
        log_action(gs, "DEFEAT! All players fallen.");
    }
}

static int count_alive_players(GameState* gs) {
    int n = 0;
    for (int i = 0; i < gs->num_players; i++)
        if (gs->players[i].is_alive) n++;
    return n;
}
