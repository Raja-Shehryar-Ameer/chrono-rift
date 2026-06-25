#include "inventory.h"
#include <cstring>
#include <algorithm>
#include <vector>

int inv_find_slot(const int inv[INV_SLOTS], int size) {
    int run = 0, start = -1;
    for (int i = 0; i < INV_SLOTS; i++) {
        if (inv[i] == WPN_NONE) {
            if (run == 0) start = i;
            run++;
            if (run >= size) return start;
        } else { run = 0; start = -1; }
    }
    return -1;
}

int inv_free_count(const int inv[INV_SLOTS]) {
    int cnt = 0;
    for (int i = 0; i < INV_SLOTS; i++) if (inv[i] == WPN_NONE) cnt++;
    return cnt;
}

void inv_place(int inv[INV_SLOTS], int start, int wpn_id, int size) {
    for (int i = start; i < start + size; i++) inv[i] = wpn_id;
}

int inv_remove(int inv[INV_SLOTS], int wpn_id) {
    int first = -1;
    for (int i = 0; i < INV_SLOTS; i++) {
        if (inv[i] == wpn_id) { if (first < 0) first = i; inv[i] = WPN_NONE; }
    }
    return first;
}

static void swap_out_for_space(PlayerData* p, int needed) {
    struct WEntry { int wpn_id; int size; };
    std::vector<WEntry> present;
    bool seen[WPN_COUNT] = {};
    for (int i = 0; i < INV_SLOTS; i++) {
        int w = p->inventory[i];
        if (w != WPN_NONE && !seen[w]) {
            seen[w] = true;
            present.push_back({ w, WEAPON_TABLE[w].slot_size });
        }
    }
    std::sort(present.begin(), present.end(),
              [](const WEntry& a, const WEntry& b){ return a.size < b.size; });

    for (auto& e : present) {
        inv_remove(p->inventory, e.wpn_id);
        if (p->lts_count < LTS_SLOTS) p->lts[p->lts_count++] = e.wpn_id;
        if (inv_find_slot(p->inventory, needed) >= 0) return;
    }
}

int inv_add_weapon(PlayerData* p, int wpn_id) {
    int size = WEAPON_TABLE[wpn_id].slot_size;
    int slot = inv_find_slot(p->inventory, size);
    if (slot < 0) {
        swap_out_for_space(p, size);
        slot = inv_find_slot(p->inventory, size);
        if (slot < 0) return 0;
    }
    inv_place(p->inventory, slot, wpn_id, size);
    return 1;
}

int inv_swap_in(PlayerData* p, int wpn_id) {
    int lts_pos = -1;
    for (int i = 0; i < p->lts_count; i++) {
        if (p->lts[i] == wpn_id) { lts_pos = i; break; }
    }
    if (lts_pos < 0) return 0;
    for (int i = lts_pos; i < p->lts_count - 1; i++) p->lts[i] = p->lts[i + 1];
    p->lts[--p->lts_count] = WPN_NONE;
    return inv_add_weapon(p, wpn_id);
}

int inv_has_ultimate(const PlayerData* p) {
    bool has_solar = false, has_lunar = false;
    for (int i = 0; i < INV_SLOTS; i++) {
        if (p->inventory[i] == WPN_SOLAR_CORE)  has_solar = true;
        if (p->inventory[i] == WPN_LUNAR_BLADE)  has_lunar = true;
    }
    return (has_solar && has_lunar) ? 1 : 0;
}
