#include "executable/game_config.h"
#include "executable/shared_state.h"

#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <ncurses.h>
#include <fcntl.h>
#include <errno.h>

static int controlled_player = -1;

static int clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int alive_players(const Snap* s) {
    int n = 0;
    for (int i = 0; i < s->num_players; i++) if (s->players[i].is_alive) n++;
    return n;
}

static int alive_enemies(const Snap* s) {
    int n = 0;
    for (int i = 0; i < s->num_enemies; i++) if (s->enemies[i].is_alive) n++;
    return n;
}

static void draw_bar(WINDOW* w, int y, int x, double cur, double mx, int width, int cp) {
    int filled = (mx > 0) ? (int)((cur / mx) * width) : 0;
    filled = clampi(filled, 0, width);
    mvwaddch(w, y, x, '[');
    mvwaddch(w, y, x + width + 1, ']');
    wattron(w, COLOR_PAIR(cp));
    for (int i = 0; i < width; i++) {
        mvwaddch(w, y, x + 1 + i, i < filled ? ACS_CKBOARD : ' ');
    }
    wattroff(w, COLOR_PAIR(cp));
}

static int hp_color(double frac) {
    if (frac > 0.50) return 3;
    if (frac > 0.25) return 2;
    return 4;
}

static void draw_header(WINDOW* w, const Snap* s) {
    int h = 0, ww = 0;
    getmaxyx(w, h, ww);
    (void)h;
    box(w, 0, 0);
    wattron(w, A_BOLD | COLOR_PAIR(1));
    mvwprintw(w, 1, 2, "CHRONO RIFT");
    wattroff(w, A_BOLD | COLOR_PAIR(1));
    wattron(w, COLOR_PAIR(2));
    mvwprintw(w, 1, ww - 25, "Kills %d/%d", s->total_kills, WIN_KILL_COUNT);
    wattroff(w, COLOR_PAIR(2));
    mvwprintw(w, 1, ww / 2 - 11, "Players %d  Enemies %d", alive_players(s), alive_enemies(s));
}

static void draw_players(WINDOW* w, const Snap* s) {
    int wh = 0, ww = 0;
    getmaxyx(w, wh, ww);
    box(w, 0, 0);
    wattron(w, A_BOLD | COLOR_PAIR(3));
    mvwprintw(w, 0, 2, " PLAYERS ");
    wattroff(w, A_BOLD | COLOR_PAIR(3));

    int row = 1;
    int bar_w = clampi((ww - 24) / 2, 10, 20);
    for (int i = 0; i < s->num_players; i++) {
        if (row + 2 >= wh - 1) break;
        const PlayerData* p = &s->players[i];
        int turn_now = (s->is_player_turn && s->current_turn == i);
        if (!p->is_alive) {
            wattron(w, COLOR_PAIR(4));
            mvwprintw(w, row, 2, "%d. %-10s DEAD", i + 1, p->name);
            wattroff(w, COLOR_PAIR(4));
            row += 2;
            continue;
        }
        wattron(w, A_BOLD | (turn_now ? COLOR_PAIR(2) : COLOR_PAIR(3)));
        mvwprintw(w, row, 2, "%d. %-10s %s", i + 1, p->name, turn_now ? "<ACTIVE>" : "");
        wattroff(w, A_BOLD | (turn_now ? COLOR_PAIR(2) : COLOR_PAIR(3)));
        if (p->is_stunned) {
            wattron(w, COLOR_PAIR(4));
            mvwprintw(w, row, ww - 12, "[STUN]");
            wattroff(w, COLOR_PAIR(4));
        }
        double hp_frac = p->max_hp > 0 ? (double)p->hp / (double)p->max_hp : 0.0;
        mvwprintw(w, row + 1, 2, "HP");
        draw_bar(w, row + 1, 5, p->hp, p->max_hp, bar_w, hp_color(hp_frac));
        mvwprintw(w, row + 1, 7 + bar_w, "%4d/%-4d", p->hp, p->max_hp);
        mvwprintw(w, row + 2, 2, "ST");
        draw_bar(w, row + 2, 5, p->current_stamina, p->max_stamina, bar_w, 6);
        mvwprintw(w, row + 2, 7 + bar_w, "%3.0f/%-3d", p->current_stamina, p->max_stamina);
        row += 4;
    }
}

static void draw_enemies(WINDOW* w, const Snap* s) {
    int wh = 0, ww = 0;
    getmaxyx(w, wh, ww);
    box(w, 0, 0);
    wattron(w, A_BOLD | COLOR_PAIR(4));
    mvwprintw(w, 0, 2, " ENEMIES ");
    wattroff(w, A_BOLD | COLOR_PAIR(4));

    int row = 1;
    int bar_w = clampi((ww - 24) / 2, 8, 18);
    int visible = 0;
    for (int i = 0; i < s->num_enemies; i++) {
        const EnemyData* e = &s->enemies[i];
        if (!e->is_alive) continue;
        if (row + 2 >= wh - 1) break;
        int turn_now = (!s->is_player_turn && s->current_turn == ENEMY_IDX_BASE + i);
        wattron(w, A_BOLD | (turn_now ? COLOR_PAIR(2) : COLOR_PAIR(4)));
        mvwprintw(w, row, 2, "%d. %-10s %s", visible + 1, e->name, turn_now ? "<ACTIVE>" : "");
        wattroff(w, A_BOLD | (turn_now ? COLOR_PAIR(2) : COLOR_PAIR(4)));
        if (e->is_stunned) {
            wattron(w, COLOR_PAIR(4));
            mvwprintw(w, row, ww - 12, "[STUN]");
            wattroff(w, COLOR_PAIR(4));
        }
        double hp_frac = e->max_hp > 0 ? (double)e->hp / (double)e->max_hp : 0.0;
        mvwprintw(w, row + 1, 2, "HP");
        draw_bar(w, row + 1, 5, e->hp, e->max_hp, bar_w, hp_color(hp_frac));
        mvwprintw(w, row + 1, 7 + bar_w, "%3d/%-3d", e->hp, e->max_hp);
        mvwprintw(w, row + 2, 2, "ST");
        draw_bar(w, row + 2, 5, e->current_stamina, e->max_stamina, bar_w, 6);
        mvwprintw(w, row + 2, 7 + bar_w, "%3.0f/%-3d", e->current_stamina, e->max_stamina);
        row += 4;
        visible++;
    }
}

static void holder_name(const Snap* s, int holder, char* out, int out_n) {
    if (holder < 0) {
        snprintf(out, out_n, "FREE");
    } else if (holder < MAX_PLAYERS) {
        snprintf(out, out_n, "%s", s->players[holder].name);
    } else {
        int slot = holder - ENEMY_IDX_BASE;
        if (slot >= 0 && slot < s->num_enemies) snprintf(out, out_n, "%s", s->enemies[slot].name);
        else snprintf(out, out_n, "UNKNOWN");
    }
}

static void draw_artifacts(WINDOW* w, const Snap* s) {
    box(w, 0, 0);
    wattron(w, A_BOLD | COLOR_PAIR(5));
    mvwprintw(w, 0, 2, " ARTIFACTS ");
    wattroff(w, A_BOLD | COLOR_PAIR(5));

    const char* names[3] = {"Solar Core", "Lunar Blade", "Eclipse Relic"};
    int line = 1;
    for (int i = 0; i < 3; i++) {
        if (i == 2 && !s->artifacts.eclipse_exists) continue;
        char who[32];
        holder_name(s, s->artifacts.holder[i], who, (int)sizeof(who));
        mvwprintw(w, line++, 2, "%-13s : %-14s", names[i], who);
    }
}

static void draw_log(WINDOW* w, const Snap* s) {
    int wh = 0, ww = 0;
    getmaxyx(w, wh, ww);
    box(w, 0, 0);
    wattron(w, A_BOLD | COLOR_PAIR(5));
    mvwprintw(w, 0, 2, " ACTION LOG ");
    wattroff(w, A_BOLD | COLOR_PAIR(5));

    int lines = wh - 2;
    int count = s->log_count < lines ? s->log_count : lines;
    for (int i = 0; i < count; i++) {
        int idx = ((s->log_head - count + i) + LOG_SIZE) % LOG_SIZE;
        mvwprintw(w, 1 + i, 2, "%-*.*s", ww - 4, ww - 4, s->log_buf[idx].msg);
    }
}

static void draw_controls(WINDOW* w, const Snap* s) {
    int wh = 0, ww = 0;
    getmaxyx(w, wh, ww);
    (void)wh;
    box(w, 0, 0);
    wattron(w, A_BOLD | COLOR_PAIR(2));
    mvwprintw(w, 0, 2, " COMMANDS ");
    wattroff(w, A_BOLD | COLOR_PAIR(2));
    mvwprintw(w, 1, 2, "1 Strike  2 Exhaust  3 UseWeapon  4 SwapIn  5 Heal  6 Skip  7 Lock  8 Unlock  Q Quit");
    mvwprintw(w, 2, 2, "Input flow: action key first, then index key for target/weapon/artifact if asked");
    if (controlled_player >= 0) mvwprintw(w, 3, 2, "Remote controller: Player %d", controlled_player + 1);

    if (!s->is_player_turn || s->current_turn < 0 || s->current_turn >= s->num_players) {
        wattron(w, COLOR_PAIR(4));
        mvwprintw(w, 5, 2, "Enemy turn in progress...");
        wattroff(w, COLOR_PAIR(4));
        return;
    }

    const PlayerData* p = &s->players[s->current_turn];
    wattron(w, A_BOLD | COLOR_PAIR(3));
    mvwprintw(w, 4, 2, "Turn: %s", p->name);
    wattroff(w, A_BOLD | COLOR_PAIR(3));

    int col = 2;
    mvwprintw(w, 5, col, "Targets:");
    col += 9;
    int idx = 1;
    for (int i = 0; i < s->num_enemies && col < ww - 16; i++) {
        if (!s->enemies[i].is_alive) continue;
        mvwprintw(w, 5, col, "%d:%s  ", idx++, s->enemies[i].name);
        col += (int)strlen(s->enemies[i].name) + 4;
    }

    col = 2;
    mvwprintw(w, 6, col, "Inventory:");
    col += 11;
    bool seen[WPN_COUNT] = {};
    idx = 1;
    for (int i = 0; i < INV_SLOTS && col < ww - 18; i++) {
        int wpn = p->inventory[i];
        if (wpn == WPN_NONE || seen[wpn]) continue;
        seen[wpn] = true;
        mvwprintw(w, 6, col, "%d:%s  ", idx++, WEAPON_TABLE[wpn].name);
        col += (int)strlen(WEAPON_TABLE[wpn].name) + 4;
    }

    col = 2;
    mvwprintw(w, 7, col, "LTS:");
    col += 5;
    for (int i = 0; i < p->lts_count && col < ww - 18; i++) {
        int wpn = p->lts[i];
        mvwprintw(w, 7, col, "%d:%s  ", i + 1, WEAPON_TABLE[wpn].name);
        col += (int)strlen(WEAPON_TABLE[wpn].name) + 4;
    }
}

static void draw_small_terminal(const Snap* s) {
    int rows = 0, cols = 0;
    getmaxyx(stdscr, rows, cols);
    erase();
    attron(A_BOLD | COLOR_PAIR(4));
    mvprintw(clampi(rows / 2 - 1, 0, rows - 1), clampi((cols - 24) / 2, 0, cols - 1), "Terminal size too small");
    attroff(A_BOLD | COLOR_PAIR(4));
    mvprintw(clampi(rows / 2, 0, rows - 1), clampi((cols - 33) / 2, 0, cols - 1), "Resize to at least 80x24 for full UI");
    mvprintw(clampi(rows / 2 + 2, 0, rows - 1), clampi((cols - 30) / 2, 0, cols - 1), "Kills %d/%d", s->total_kills, WIN_KILL_COUNT);
    refresh();
}

static void draw_game_over(const Snap* s) {
    clear();
    int rows = 0, cols = 0;
    getmaxyx(stdscr, rows, cols);
    int win_h = clampi(rows - 2, 5, 7);
    int win_w = clampi(cols - 2, 28, 56);
    int y = (rows - win_h) / 2;
    int x = (cols - win_w) / 2;
    const char* msg = (s->game_over == GAME_WIN) ? "VICTORY! 10 enemies defeated." :
                      (s->game_over == GAME_LOSE) ? "DEFEAT! All players have fallen." :
                                                    "Session ended.";
    int cp = (s->game_over == GAME_WIN) ? 3 : 4;
    WINDOW* modal = newwin(win_h, win_w, y, x);
    if (modal != nullptr) {
        box(modal, 0, 0);
        wattron(modal, A_BOLD | COLOR_PAIR(cp));
        mvwprintw(modal, win_h / 2 - 1, clampi((win_w - (int)strlen(msg)) / 2, 1, win_w - 2), "%s", msg);
        wattroff(modal, A_BOLD | COLOR_PAIR(cp));
        mvwprintw(modal, win_h - 2, clampi((win_w - 18) / 2, 1, win_w - 2), "Press any key...");
        refresh(); // Update stdscr (executes the clear())
        wrefresh(modal);
    } else {
        attron(A_BOLD | COLOR_PAIR(cp));
        mvprintw(rows / 2, clampi((cols - (int)strlen(msg)) / 2, 0, cols - 1), "%s", msg);
        attroff(A_BOLD | COLOR_PAIR(cp));
        mvprintw(rows / 2 + 1, clampi((cols - 18) / 2, 0, cols - 1), "Press any key...");
        refresh();
    }
    nodelay(stdscr, FALSE);
    timeout(-1);
    flushinp();
    getch();
    if (modal != nullptr) delwin(modal);
}

static void destroy_windows(WINDOW** a, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != nullptr) {
            delwin(a[i]);
            a[i] = nullptr;
        }
    }
}

#include <sys/socket.h>
#include <arpa/inet.h>

int sock = -1;
int running = 1;

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("Usage: %s <server_ip>\n", argv[0]);
        return 1;
    }

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return 1;

    struct sockaddr_in serv_addr{};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(5440);
    inet_pton(AF_INET, argv[1], &serv_addr.sin_addr);

    if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("Connection failed\n");
        return 1;
    }

    int assigned_player = 0;
    if (recv(sock, &assigned_player, sizeof(assigned_player), MSG_WAITALL) != sizeof(assigned_player)) {
        printf("Connection handshake failed\n");
        close(sock);
        return 1;
    }
    controlled_player = assigned_player - 1;
    int flags = fcntl(sock, F_GETFL, 0);
    if (flags >= 0) fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    initscr();
    cbreak();
    noecho();
    curs_set(0);
    keypad(stdscr, TRUE);
    start_color();
    init_pair(1, COLOR_CYAN, COLOR_BLACK);
    init_pair(2, COLOR_YELLOW, COLOR_BLACK);
    init_pair(3, COLOR_GREEN, COLOR_BLACK);
    init_pair(4, COLOR_RED, COLOR_BLACK);
    init_pair(5, COLOR_MAGENTA, COLOR_BLACK);
    init_pair(6, COLOR_BLUE, COLOR_BLACK);
    nodelay(stdscr, TRUE);

    WINDOW* wins[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    int prev_rows = -1;
    int prev_cols = -1;
    Snap s{};
    char snap_bytes[sizeof(Snap)];
    size_t snap_have = 0;
    int have_snapshot = 0;

    while (running) {
        int ch = getch();
        if (ch != ERR) {
            char c = (char)ch;
            if (send(sock, &c, 1, MSG_NOSIGNAL) < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                running = 0;
                break;
            }
            if (c == 'q' || c == 'Q') {
                running = 0;
                break;
            }
        }

        ssize_t r = recv(sock, snap_bytes + snap_have, sizeof(Snap) - snap_have, 0);
        if (r > 0) {
            snap_have += (size_t)r;
            if (snap_have == sizeof(Snap)) {
                memcpy(&s, snap_bytes, sizeof(Snap));
                snap_have = 0;
                have_snapshot = 1;
            }
        } else if (r == 0) {
            running = 0;
            break;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            running = 0;
            break;
        }

        if (!have_snapshot) {
            usleep(1000);
            continue;
        }
        if (s.game_over != GAME_RUNNING) {
            running = 0;
            break;
        }

        int rows = 0, cols = 0;
        getmaxyx(stdscr, rows, cols);

        if (rows < 24 || cols < 80) {
            draw_small_terminal(&s);
            usleep(10000);
            continue;
        }

        if (rows != prev_rows || cols != prev_cols) {
            destroy_windows(wins, 6);
            int header_h = 3;
            int footer_h = 8;
            int body_h = rows - header_h - footer_h;
            int left_w = cols * 53 / 100;
            int right_w = cols - left_w;
            int left_top_h = body_h * 3 / 4;
            int right_top_h = body_h * 2 / 3;
            wins[0] = newwin(header_h, cols, 0, 0);
            wins[1] = newwin(left_top_h, left_w, header_h, 0);
            wins[2] = newwin(body_h - left_top_h, left_w, header_h + left_top_h, 0);
            wins[3] = newwin(right_top_h, right_w, header_h, left_w);
            wins[4] = newwin(body_h - right_top_h, right_w, header_h + right_top_h, left_w);
            wins[5] = newwin(footer_h, cols, rows - footer_h, 0);
            prev_rows = rows;
            prev_cols = cols;
        }

        for (int i = 0; i < 6; i++) werase(wins[i]);
        draw_header(wins[0], &s);
        draw_players(wins[1], &s);
        draw_artifacts(wins[2], &s);
        draw_enemies(wins[3], &s);
        draw_log(wins[4], &s);
        draw_controls(wins[5], &s);
        for (int i = 0; i < 6; i++) wrefresh(wins[i]);
        usleep(2000);
    }

    destroy_windows(wins, 6);
    draw_game_over(&s);
    endwin();
    close(sock);
    return 0;
}
