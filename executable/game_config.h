#pragma once

#define ROLL_NUMBER       544
#define PLAYER_BASE_HP    544
#define PLAYER_DAMAGE     14
#define ENEMY_BASE_HP     44
#define ENEMY_DAMAGE      14

#define PLAYER_MAX_STAMINA  100
#define ENEMY_MAX_STAMINA   150
#define SKIP_STAMINA_FRAC   0.5

#define MAX_PLAYERS      4
#define MAX_ENEMIES      9
#define MIN_ENEMIES      2
#define WIN_KILL_COUNT   10

#define INV_SLOTS        20
#define LTS_SLOTS        50

#define STUN_DURATION_SEC       3
#define ULTIMATE_DURATION_SEC   10
#define NPC_TIMEOUT_SEC         3
#define RENDER_INTERVAL_US      100000

#define SHM_NAME   "/chrono_rift_shm"

#define WPN_NONE          -1
#define WPN_SOLAR_CORE     0
#define WPN_LUNAR_BLADE    1
#define WPN_IRON_HALBERD   2
#define WPN_VENOM_DAGGER   3
#define WPN_THUNDERSTAFF   4
#define WPN_OBSIDIAN_AXE   5
#define WPN_FROSTBOW       6
#define WPN_SPLINTER_STICK 7
#define WPN_COUNT          8

#define ACTION_STRIKE      0
#define ACTION_EXHAUST     1
#define ACTION_USE_WEAPON  2
#define ACTION_SWAP_IN     3
#define ACTION_HEAL        4
#define ACTION_SKIP        5
#define ACTION_QUIT        6
#define ACTION_LOCK_ARTIFACT 7
#define ACTION_UNLOCK_ARTIFACT 8

#define GAME_RUNNING  0
#define GAME_WIN      1
#define GAME_LOSE     2
#define GAME_QUIT     3

#define ENEMY_IDX_BASE  100
#define ENTITY_IS_PLAYER(e)  ((e) >= 0 && (e) < MAX_PLAYERS)
#define ENTITY_IS_ENEMY(e)   ((e) >= ENEMY_IDX_BASE)
#define ENEMY_SLOT(e)        ((e) - ENEMY_IDX_BASE)
