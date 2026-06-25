#pragma once
#include "shared_state.h"
#include "game_config.h"

int inv_find_slot(const int inv[INV_SLOTS], int size);
void inv_place(int inv[INV_SLOTS], int start, int wpn_id, int size);
int inv_remove(int inv[INV_SLOTS], int wpn_id);
int inv_add_weapon(PlayerData* p, int wpn_id);
int inv_swap_in(PlayerData* p, int wpn_id);
int inv_has_ultimate(const PlayerData* p);
int inv_free_count(const int inv[INV_SLOTS]);
