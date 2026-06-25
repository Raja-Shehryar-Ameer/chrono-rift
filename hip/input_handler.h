#pragma once
#include "../executable/shared_state.h"
#include <signal.h>
void input_handler_run(GameState* gs, sig_atomic_t* running);
