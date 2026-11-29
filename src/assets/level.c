/* Level_NN parser; copies the original loader's quirks (spec/re/fmt-level.md). */
#include "obh/assets.h"
#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct { const char *name; int first, cap, group, threat; } KIND[OBH_KIND_COUNT] = {
    {"TANK", 0x25, 12, 0, 10}, {"APC1", 0x49, 4, 1, 6}, {"APC2", 0x4d, 4, 1, 11}, {"APC3", 0x51, 4, 1, 11},
    {"JET", 0x75, 16, 2, 10}, {"BOMBER", 0x85, 9, 3, 0}, {"COBRA", 0x8e, 12, 4, 10},
    {"CH53", 0xb2, 8, 5, 6}, {"C130", 0xd2, 8, 6, 0} };
#define C130_FIRST 0xd2

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int clampu(int v, unsigned lo, unsigned hi) { unsigned u = (unsigned)v; return (int)(u < lo ? lo : u > hi ? hi : u); }
static int kind_of_slot(int s) {
    for (int k = 0; k < OBH_KIND_COUNT; k++) if (s >= KIND[k].first && s < KIND[k].first + KIND[k].cap) return k;
    return -1;
}
/* Side group by slot; the three APC kinds share one group and neighbouring ranges (overrun) follow it. */
static int group_of_slot(int s) {
    if (s >= 0x49 && s < 0x55) return 1;
    int k = kind_of_slot(s); return k < 0 ? -1 : KIND[k].group;
}

int obh_unit_exists(const ObhLevel *l, int s) {
    return s >= 0 && s < OBH_LEVEL_SLOTS && (l->units[s].active == 1 || l->units[s].delay > 0);
}

int obh_level_parse(const char *buf, size_t len, ObhLevel *l) {
    memset(l, 0, sizeof *l);
    l->aggression[0] = 1; l->aggression[1] = l->aggression[2] = l->aggression[3] = 3;
    for (int i = 0; i < 8; i++) l->c130[i].passes = 127;
    for (int s = 0x75; s <= 0x8d; s++) l->units[s].class_code = 4;
    for (int s = 0x8e; s <= 0xd9; s++) l->units[s].class_code = 8;
    Tok t = { buf, buf + len }; char w[64];
    int cur = -1, last_c130_v = 0;   /* BH2.exe @ 0x429B82..0x429DA8 shares [ebp-0x50] across C130 int fields */
    static const int amax[4] = { 500, 20, 20, 20 };
    while (tok_word(&t, w, sizeof w)) {
        if (!strcmp(w, "End")) break;
        else if (!strcmp(w, "Ammo")) { for (int i = 0; i < 4; i++) { int v = l->ammo[i]; if (tok_int(&t, &v)) l->ammo[i] = clampi(v, 0, amax[i]); } }
        else if (!strcmp(w, "Aggression")) {   /* only a parsed line adds the window offsets (0x429E97); without it the raw defaults keep the dice windows shut */
            static const int off[4] = { 320, 500, 40, 50 };
            for (int i = 0; i < 4; i++) tok_int(&t, &l->aggression[i]);
            for (int i = 0; i < 4; i++) l->aggression[i] += off[i];
            l->has_aggression = 1;
        }
        else if (!strcmp(w, "Daytime")) l->daytime = 1;
        else if (!strcmp(w, "Spotlight")) { if (!l->daytime) l->spotlight = 1; }
        else if (!strcmp(w, "Crosshair")) l->crosshair = 1;
        else if (!strcmp(w, "Bombers")) l->bombers = 1;
        else if (!strcmp(w, "AltGun")) l->altgun = 1;
        else if (!strcmp(w, "AltGun2")) l->altgun = 2;
        else if (!strcmp(w, "Object")) {
            char k[64]; int i;
            if (!tok_word(&t, k, sizeof k)) break;
            for (i = 0; i < OBH_KIND_COUNT && strcmp(k, KIND[i].name); i++);
            cur = i < OBH_KIND_COUNT ? KIND[i].first : -1;
            if (cur >= 0) l->units[cur].active = 1;
        }
        else if (!strcmp(w, "ObjectInc")) {
            if (cur >= 0 && ++cur < OBH_LEVEL_SLOTS) l->units[cur].active = 1;   /* not bounds-checked per kind, like the original */
            else if (cur >= OBH_LEVEL_SLOTS) cur = -1;
        }
        else if (!strcmp(w, "Delay")) {
            int d; if (cur >= 0 && tok_int(&t, &d)) { l->units[cur].delay = d; l->units[cur].active = 0; }
        }
        else if (cur >= 0 && (!strcmp(w, "North") || !strcmp(w, "South") || !strcmp(w, "East") || !strcmp(w, "West"))) {
            int g = group_of_slot(cur);
            if (g >= 0) l->side[g] = w[0] == 'N' ? 1 : w[0] == 'S' ? 2 : w[0] == 'E' ? 3 : 4;
        }
        else if (cur >= C130_FIRST && cur < C130_FIRST + 8) {
            ObhC130 *c = &l->c130[cur - C130_FIRST];
            if (!strcmp(w, "passes")) { tok_int(&t, &last_c130_v); c->passes = clampu(last_c130_v, 1, 127); }
            else if (!strcmp(w, "troops1")) { tok_int(&t, &last_c130_v); c->troops1 = clampu(last_c130_v, 0, 16); }
            else if (!strcmp(w, "troops2")) { tok_int(&t, &last_c130_v); c->troops2 = clampu(last_c130_v, 0, 16); }
            else if (!strcmp(w, "hdrop")) { tok_int(&t, &last_c130_v); c->hdrop = clampu(last_c130_v, 0, 4); }
            else if (!strcmp(w, "adrop")) { tok_int(&t, &last_c130_v); c->adrop = clampu(last_c130_v, 0, 4); }
            else if (!strcmp(w, "pdrop")) { tok_int(&t, &last_c130_v); c->pdrop = clampu(last_c130_v, 0, 4); }
            else if (!strcmp(w, "mdrop")) { tok_int(&t, &last_c130_v); c->mdrop = clampu(last_c130_v, 0, 4); }
            else if (!strcmp(w, "alternate")) c->alternate = 1;
            else if (!strcmp(w, "far")) c->far_flag = 1;
        }
    }
    for (int k = 0; k < OBH_KIND_COUNT; k++)
        for (int i = 0; i < KIND[k].cap; i++) {
            int s = KIND[k].first + i;
            if (!obh_unit_exists(l, s)) continue;
            l->threat += KIND[k].threat;
            if (k == OBH_KIND_C130) l->threat += l->c130[i].troops1 + l->c130[i].troops2;
        }
    return 0;
}

int obh_level_load(int n, ObhLevel *l) {
    char name[16]; snprintf(name, sizeof name, "Level_%02d", n);
    size_t len; unsigned char *b = obh_asset_read(name, &len);
    if (!b) return -1;
    int r = obh_level_parse((char *)b, len, l); free(b); return r;
}
