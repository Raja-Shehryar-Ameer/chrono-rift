#include <cstdio>
#include <unistd.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <signal.h>
#include "../executable/game_config.h"
#include "../executable/shared_state.h"
#include "input_handler.h"

static sig_atomic_t g_running = 1;
static void on_sigterm(int) { g_running = 0; }

int main() {
    struct sigaction sa{};
    sa.sa_handler = on_sigterm;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);

    int fd = shm_open(SHM_NAME, O_RDWR, 0666);
    if (fd < 0) { perror("hip: shm_open"); return 1; }

    GameState* gs = static_cast<GameState*>(
        mmap(nullptr, sizeof(GameState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
    if (gs == MAP_FAILED) { perror("hip: mmap"); return 1; }
    close(fd);

    gs->hip_pid = getpid();

    input_handler_run(gs, &g_running);

    munmap(gs, sizeof(GameState));
    return 0;
}
