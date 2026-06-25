#pragma once
#include "../executable/shared_state.h"
void process_action(GameState* gs, int entity_idx);
void check_game_over(GameState* gs);
void spawn_enemy(GameState* gs, int idx);
