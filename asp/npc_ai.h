#pragma once
#include "../executable/shared_state.h"
#include <signal.h>
void npc_ai_run(GameState* gs, sig_atomic_t* running);
