#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <unistd.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <termios.h>
#include <pthread.h>
#include <semaphore.h>
#include <ncurses.h>
#include <errno.h>

#include "../executable/game_config.h"
#include "../executable/shared_state.h"
#include "../executable/inventory.h"
#include "scheduler.h"
#include "game_logic.h"
#include "renderer.h"
#include "deadlock.h"

static sig_atomic_t g_quit_requested  = 0;
static sig_atomic_t g_child_died      = 0;
static sig_atomic_t g_ultimate_expired = 0;
static pthread_mutex_t g_net_mutex = PTHREAD_MUTEX_INITIALIZER;
static int g_remote_player_connected[MAX_PLAYERS] = {0};

static void on_sigterm(int) { g_quit_requested  = 1; }
static void on_sigchld(int) { g_child_died      = 1; }
static void on_sigalrm(int) { g_ultimate_expired = 1; }

static GameState* create_shared_memory() {
    shm_unlink(SHM_NAME);
    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (fd < 0) { perror("shm_open"); exit(1); }
    if (ftruncate(fd, sizeof(GameState)) < 0) { perror("ftruncate"); exit(1); }
    void* ptr = mmap(nullptr, sizeof(GameState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) { perror("mmap"); exit(1); }
    close(fd);
    return static_cast<GameState*>(ptr);
}

static int show_main_menu() {
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    keypad(stdscr, TRUE);
    nodelay(stdscr, FALSE);
    timeout(-1);
    start_color();
    init_pair(1, COLOR_CYAN, COLOR_BLACK);
    init_pair(2, COLOR_YELLOW, COLOR_BLACK);
    init_pair(3, COLOR_GREEN, COLOR_BLACK);
    init_pair(4, COLOR_RED, COLOR_BLACK);
    init_pair(5, COLOR_MAGENTA, COLOR_BLACK);

    auto clampi = [](int v, int lo, int hi) {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    };

    int selected = 2;
    WINDOW* shell = nullptr;
    int prev_rows = -1, prev_cols = -1;
    while (1) {
        int rows = 0, cols = 0;
        getmaxyx(stdscr, rows, cols);
        erase();
        if (rows < 20 || cols < 70) {
            attron(A_BOLD | COLOR_PAIR(4));
            mvprintw(rows / 2, clampi((cols - 30) / 2, 0, cols - 1), "Terminal too small (%dx%d)", cols, rows);
            attroff(A_BOLD | COLOR_PAIR(4));
            mvprintw(rows / 2 + 1, clampi((cols - 42) / 2, 0, cols - 1), "Resize to at least 70x20 and press any key.");
            refresh();
            getch();
            continue;
        }

        if (rows != prev_rows || cols != prev_cols || shell == nullptr) {
            if (shell != nullptr) delwin(shell);
            shell = newwin(rows - 2, cols - 4, 1, 2);
            prev_rows = rows;
            prev_cols = cols;
        }
        werase(shell);
        box(shell, 0, 0);
        int sh = 0, sw = 0;
        getmaxyx(shell, sh, sw);

        wattron(shell, A_BOLD | COLOR_PAIR(1));
        mvwprintw(shell, 1, 3, "CHRONO RIFT");
        wattroff(shell, A_BOLD | COLOR_PAIR(1));
        wattron(shell, COLOR_PAIR(5));
        mvwprintw(shell, 2, 3, "Operating Systems Arena");
        wattroff(shell, COLOR_PAIR(5));

        mvwprintw(shell, 4, 3, "Roll: 0544");
        mvwprintw(shell, 5, 3, "Player DMG: %d", PLAYER_DAMAGE);
        mvwprintw(shell, 6, 3, "Enemy DMG: %d", ENEMY_DAMAGE);
        mvwprintw(shell, 8, 3, "Select number of players:");

        int y = 10;
        for (int p = 1; p <= 4; p++) {
            if (p == selected) wattron(shell, A_BOLD | COLOR_PAIR(3));
            mvwprintw(shell, y++, 6, "%s %d Player%s", p == selected ? ">" : " ", p, p > 1 ? "s" : "");
            if (p == selected) wattroff(shell, A_BOLD | COLOR_PAIR(3));
        }

        wattron(shell, COLOR_PAIR(2));
        mvwprintw(shell, sh - 3, 3, "Controls: Up/Down to select, Enter to start, Q to quit");
        wattroff(shell, COLOR_PAIR(2));

        refresh(); // Flush the erase() on stdscr before drawing the shell
        wrefresh(shell);

        int ch = getch();
        if (ch == 'q' || ch == 'Q') {
            if (shell != nullptr) delwin(shell);
            endwin();
            return 0;
        }
        if (ch == KEY_UP || ch == 'k') {
            selected = (selected == 1) ? 4 : selected - 1;
            continue;
        }
        if (ch == KEY_DOWN || ch == 'j') {
            selected = (selected == 4) ? 1 : selected + 1;
            continue;
        }
        if (ch >= '1' && ch <= '4') {
            selected = ch - '0';
            continue;
        }
        if (ch == '\n' || ch == KEY_ENTER || ch == '\r') {
            if (shell != nullptr) delwin(shell);
            endwin();
            return selected;
        }
    }
}

static const char* PLAYER_NAMES[] = { "Crono", "Marle", "Lucca", "Frog" };
static const char* ENEMY_NAMES[]  = {
    "Goblin","Orc","Wraith","Ogre","Lizard",
    "Serpent","Shade","Gargoyle","Demon"
};

static void populate_entities(GameState* gs) {
    srand((unsigned)ROLL_NUMBER);
    for (int i = 0; i < gs->num_players; i++) {
        PlayerData* p = &gs->players[i];
        snprintf(p->name, sizeof(p->name), "%s", PLAYER_NAMES[i]);
        p->max_hp          = PLAYER_BASE_HP + (rand() % 901 + 100);
        p->hp              = p->max_hp;
        p->damage          = PLAYER_DAMAGE;
        p->speed           = 100 / gs->num_players;
        p->max_stamina     = PLAYER_MAX_STAMINA;
        p->current_stamina = 0.0;
        p->is_alive        = 1;
        p->is_stunned      = 0;
        p->action_ready    = 0;
    }
    gs->num_enemies = MIN_ENEMIES + rand() % (MAX_ENEMIES - MIN_ENEMIES + 1);
    for (int i = 0; i < gs->num_enemies; i++) {
        EnemyData* e = &gs->enemies[i];
        snprintf(e->name, sizeof(e->name), "%s", ENEMY_NAMES[i % 9]);
        e->max_hp          = ENEMY_BASE_HP + (rand() % 151 + 50);
        e->hp              = e->max_hp;
        e->damage          = ENEMY_DAMAGE;
        e->speed           = 10 + rand() % 21;
        e->max_stamina     = ENEMY_MAX_STAMINA;
        e->current_stamina = 0.0;
        e->is_alive        = 1;
        e->is_stunned      = 0;
        e->action_ready    = 0;
        e->held_weapon     = WPN_NONE;
    }
}

static pid_t launch_process(const char* path) {
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); exit(1); }
    if (pid == 0) {
        char buf[1024];
        ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf)-1);
        if (len != -1) {
            buf[len] = '\0';
            char* last_slash = strrchr(buf, '/');
            if (last_slash) {
                last_slash[1] = '\0';
                if (strncmp(path, "./", 2) == 0) {
                    strcat(buf, path + 2);
                } else {
                    strcat(buf, path);
                }
                execl(buf, buf, (char*)nullptr);
            }
        }
        execl(path, path, (char*)nullptr);
        perror("execl");
        _exit(1);
    }
    return pid;
}

#include <sys/socket.h>
#include <netinet/in.h>

struct ClientConn {
    int fd;
    int player_slot;
};

static int send_all(int fd, const void* buf, size_t len) {
    const char* p = static_cast<const char*>(buf);
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static int is_remote_connected(int slot) {
    pthread_mutex_lock(&g_net_mutex);
    int connected = g_remote_player_connected[slot];
    pthread_mutex_unlock(&g_net_mutex);
    return connected;
}

static void* network_server_thread(void* arg) {
    GameState* gs = (GameState*)arg;
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) return nullptr;
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(5440);
    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) return nullptr;
    if (listen(server_fd, MAX_PLAYERS) < 0) return nullptr;

    ClientConn clients[MAX_PLAYERS];
    for (int i = 0; i < MAX_PLAYERS; i++) {
        clients[i].fd = -1;
        clients[i].player_slot = -1;
    }

    fcntl(server_fd, F_SETFL, O_NONBLOCK);

    while (1) {
        pthread_mutex_lock(&gs->state_mutex);
        int running = (gs->game_over == GAME_RUNNING);
        int num_players = gs->num_players;
        pthread_mutex_unlock(&gs->state_mutex);
        if (!running) break;

        int new_socket = accept(server_fd, nullptr, nullptr);
        if (new_socket >= 0) {
            fcntl(new_socket, F_SETFL, O_NONBLOCK);

            int assigned_slot = -1;
            for (int slot = 1; slot < num_players; slot++) {
                if (!is_remote_connected(slot)) {
                    assigned_slot = slot;
                    break;
                }
            }
            if (assigned_slot < 0) {
                close(new_socket);
            } else {
                int idx = -1;
                for (int i = 0; i < MAX_PLAYERS; i++) {
                    if (clients[i].fd == -1) {
                        idx = i;
                        break;
                    }
                }
                if (idx < 0) {
                    close(new_socket);
                } else {
                    clients[idx].fd = new_socket;
                    clients[idx].player_slot = assigned_slot;
                    pthread_mutex_lock(&g_net_mutex);
                    g_remote_player_connected[assigned_slot] = 1;
                    pthread_mutex_unlock(&g_net_mutex);

                    int ack = assigned_slot + 1;
                    if (send_all(new_socket, &ack, sizeof(ack)) < 0) {
                        close(new_socket);
                        clients[idx].fd = -1;
                        clients[idx].player_slot = -1;
                        pthread_mutex_lock(&g_net_mutex);
                        g_remote_player_connected[assigned_slot] = 0;
                        pthread_mutex_unlock(&g_net_mutex);
                    } else {
                        char msg[96];
                        snprintf(msg, sizeof(msg), "Player %d connected via Network.", ack);
                        log_action(gs, msg);
                    }
                }
            }
        }

        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (clients[i].fd != -1) {
                char c = 0;
                ssize_t rn = read(clients[i].fd, &c, 1);
                if (rn == 1) {
                    pthread_mutex_lock(&gs->state_mutex);
                    int current_turn = gs->current_turn;
                    int is_player_turn = gs->is_player_turn;
                    int slot = clients[i].player_slot;
                    if (slot >= 0 && slot < num_players && current_turn == slot && is_player_turn) {
                        gs->input_char[slot] = (int)(unsigned char)c;
                        sem_post(&gs->input_sem[slot]);
                    }
                    pthread_mutex_unlock(&gs->state_mutex);
                } else if (rn == 0 || (rn < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
                    int slot = clients[i].player_slot;
                    close(clients[i].fd);
                    clients[i].fd = -1;
                    clients[i].player_slot = -1;
                    if (slot >= 0 && slot < MAX_PLAYERS) {
                        pthread_mutex_lock(&g_net_mutex);
                        g_remote_player_connected[slot] = 0;
                        pthread_mutex_unlock(&g_net_mutex);
                        char msg[96];
                        snprintf(msg, sizeof(msg), "Player %d disconnected, local fallback enabled.", slot + 1);
                        log_action(gs, msg);
                    }
                }
            }
        }

        Snap snap{};
        take_snapshot(gs, &snap);
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (clients[i].fd == -1) continue;
            if (send_all(clients[i].fd, &snap, sizeof(snap)) < 0) {
                int slot = clients[i].player_slot;
                close(clients[i].fd);
                clients[i].fd = -1;
                clients[i].player_slot = -1;
                if (slot >= 0 && slot < MAX_PLAYERS) {
                    pthread_mutex_lock(&g_net_mutex);
                    g_remote_player_connected[slot] = 0;
                    pthread_mutex_unlock(&g_net_mutex);
                }
            }
        }
        usleep(5000);
    }

    Snap final_snap{};
    take_snapshot(gs, &final_snap);
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (clients[i].fd != -1) {
            send_all(clients[i].fd, &final_snap, sizeof(final_snap));
            close(clients[i].fd);
            if (clients[i].player_slot >= 0 && clients[i].player_slot < MAX_PLAYERS) {
                pthread_mutex_lock(&g_net_mutex);
                g_remote_player_connected[clients[i].player_slot] = 0;
                pthread_mutex_unlock(&g_net_mutex);
            }
        }
    }
    close(server_fd);
    return nullptr;
}

struct UltArg { GameState* gs; sig_atomic_t* expired; };

static void* input_capture_thread(void* arg) {
    GameState* gs = (GameState*)arg;
    int fd = open("/dev/tty", O_RDONLY);
    if (fd < 0) fd = STDIN_FILENO;
    int old_flags = fcntl(fd, F_GETFL, 0);
    if (old_flags >= 0) fcntl(fd, F_SETFL, old_flags | O_NONBLOCK);
    struct termios old_termios{};
    struct termios raw{};
    int have_termios = (tcgetattr(fd, &old_termios) == 0);
    if (have_termios) {
        raw = old_termios;
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        tcsetattr(fd, TCSANOW, &raw);
    }

    while (1) {
        pthread_mutex_lock(&gs->state_mutex);
        int running = (gs->game_over == GAME_RUNNING);
        pthread_mutex_unlock(&gs->state_mutex);
        if (!running) break;

        char c = 0;
        ssize_t n = read(fd, &c, 1);
        if (n == 1) {
            pthread_mutex_lock(&gs->state_mutex);
            int pidx = gs->current_turn;
            int is_player_turn = gs->is_player_turn;
            int remote_slot = (pidx >= 0 && pidx < MAX_PLAYERS) ? is_remote_connected(pidx) : 0;
            if (pidx >= 0 && pidx < MAX_PLAYERS && is_player_turn && !remote_slot) {
                gs->input_char[pidx] = (int)(unsigned char)c;
                sem_post(&gs->input_sem[pidx]);
            }
            pthread_mutex_unlock(&gs->state_mutex);
        }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) usleep(1000);
        usleep(1000);
    }
    if (have_termios) tcsetattr(fd, TCSANOW, &old_termios);
    if (old_flags >= 0) fcntl(fd, F_SETFL, old_flags);
    if (fd != STDIN_FILENO) close(fd);
    return nullptr;
}


static void* ult_monitor(void* a) {
    UltArg* arg = (UltArg*)a;
    while (1) {
        pthread_mutex_lock(&arg->gs->state_mutex);
        int running = (arg->gs->game_over == GAME_RUNNING);
        pthread_mutex_unlock(&arg->gs->state_mutex);
        if (!running) break;

        if (*arg->expired) {
            *arg->expired = 0;
            pthread_mutex_lock(&arg->gs->state_mutex);
            for (int i = 0; i < arg->gs->num_enemies; i++) {
                EnemyData* e = &arg->gs->enemies[i];
                if (!e->is_alive) continue;
                e->current_stamina += (double)e->speed * ULTIMATE_DURATION_SEC;
                if (e->current_stamina > e->max_stamina)
                    e->current_stamina = e->max_stamina;
            }
            pthread_mutex_unlock(&arg->gs->state_mutex);
            kill(arg->gs->asp_pid, SIGCONT);
            log_action(arg->gs, "Ultimate ended - enemies resumed.");
        }
        usleep(50000);
    }
    return nullptr;
}


int main() {
    struct sigaction sa{};

    sa.sa_handler = on_sigterm; sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);

    sa.sa_handler = on_sigchld; sa.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &sa, nullptr);

    sa.sa_handler = on_sigalrm; sa.sa_flags = 0;
    sigaction(SIGALRM, &sa, nullptr);

    int num_players = show_main_menu();
    if (num_players < 1 || num_players > 4) return 0;

    GameState* gs = create_shared_memory();
    init_game_state(gs, ROLL_NUMBER, num_players, 0);
    gs->arbiter_pid = getpid();

    populate_entities(gs);
    log_action(gs, "Chrono Rift started!");

    gs->hip_pid = launch_process("./hip");
    usleep(150000);
    gs->asp_pid = launch_process("./asp");
    usleep(150000);

    pthread_t render_tid, deadlock_tid, ult_tid, input_tid, net_tid;
    pthread_create(&render_tid,   nullptr, render_thread_func,    gs);
    pthread_create(&deadlock_tid, nullptr, deadlock_thread_func,  gs);
    pthread_create(&input_tid,    nullptr, input_capture_thread,  gs);
    pthread_create(&net_tid,      nullptr, network_server_thread, gs);

    UltArg ult_arg = { gs, &g_ultimate_expired };
    pthread_create(&ult_tid, nullptr, ult_monitor, &ult_arg);

    scheduler_run(gs, &g_quit_requested);

    if (g_quit_requested && gs->game_over == GAME_RUNNING)
        gs->game_over = GAME_QUIT;

    kill(gs->hip_pid, SIGTERM);
    kill(gs->asp_pid, SIGTERM);

    pthread_join(input_tid,    nullptr);
    pthread_join(net_tid,      nullptr);
    pthread_join(render_tid,   nullptr);
    pthread_join(deadlock_tid, nullptr);
    pthread_join(ult_tid,      nullptr);

    waitpid(gs->hip_pid, nullptr, 0);
    waitpid(gs->asp_pid, nullptr, 0);

    destroy_game_state(gs);
    munmap(gs, sizeof(GameState));
    shm_unlink(SHM_NAME);
    return 0;
}
