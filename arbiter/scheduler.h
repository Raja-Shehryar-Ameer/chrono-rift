#pragma once
#include "../executable/shared_state.h"
#include <signal.h>
void scheduler_run(GameState* gs, sig_atomic_t* quit_flag);
