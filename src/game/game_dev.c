#include "game_dev.h"
#include "game_int.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#ifdef _MSC_VER
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

/* name, menu label, kind, view. Bodies are filled by DBG-02..12. */
#define ITEMS(X) \
    X(invulnerable, "Invulnerable", DK_TOGGLE, 0) X(infinite_ammo, "Infinite ammo", DK_TOGGLE, 0) \
    X(set_shield, "Shield: set", DK_VALUE, 0) X(set_ammo, "Ammo: set all", DK_VALUE, 0) X(refill, "Ammo: refill", DK_RUN, 0) \
    X(kill_next, "Kill next", DK_RUN, 0) X(kill_all, "Kill all", DK_RUN, 0) X(kill_level, "Kill level (incl. waiting)", DK_RUN, 0) X(spawn, "Spawn", DK_RUN, 0) \
    X(level_set, "Level: set (-1 debug room)", DK_VALUE, 0) X(set_daynight, "Day/night (0 day, 1 night, 2 night+spot)", DK_VALUE, 0) X(level_skip, "Level: skip", DK_RUN, 0) \
    X(time_pause, "Time: pause", DK_TOGGLE, 1) X(time_step, "Time: step", DK_VALUE, 1) X(time_scale, "Time: scale", DK_VALUE, 1) \
    X(hitboxes, "Show hitboxes", DK_TOGGLE, 1) X(counters, "Overlay counters", DK_TOGGLE, 1) X(free_fly, "Free-fly camera", DK_TOGGLE, 1) X(fly_to, "Fly: behind slot", DK_VALUE, 1) \
    X(force_game_over, "Force game over", DK_RUN, 0) \
    X(hide_flash, "Hide muzzle flash", DK_TOGGLE, 1) X(hide_shadows, "Hide shadows", DK_TOGGLE, 1) X(hide_particles, "Hide particles", DK_TOGGLE, 1) \
    X(hide_hud, "Hide HUD", DK_TOGGLE, 1) X(hide_gun, "Hide gun model", DK_TOGGLE, 1) X(hide_sky, "Hide sky", DK_TOGGLE, 1) \
    X(seed_restart, "Seed + restart", DK_VALUE, 0) \
    X(place, "Place unit (slot, x, z, yaw)", DK_RUN, 0) X(hold, "Hold unit AI (slot|kind|all)", DK_TOGGLE, 0)

#define ROW(n, l, k, v) { #n, l, k, v },
const DevItem DEV_ITEMS[] = { ITEMS(ROW) };
#define ID(n, l, k, v) D_##n,
enum { ITEMS(ID) };
int dev_nitems(void) { return (int)(sizeof DEV_ITEMS / sizeof *DEV_ITEMS); }

int dev_find(const char *name) {
    for (int i = 0; i < dev_nitems(); i++) if (!strcmp(DEV_ITEMS[i].name, name)) return i;
    return -1;
}

int (*dev_view_hook)(int, const DevArgs *, char *, size_t);
unsigned dev_restarts;

static const struct { const char *name; int kind; } SPAWN[] = {
    { "tank", GK_TANK }, { "apc1", GK_APC1 }, { "apc2", GK_APC2 }, { "apc3", GK_APC3 }, { "jet", GK_JET }, { "bomber", GK_BOMBER },
    { "cobra", GK_COBRA }, { "ch53", GK_CH53 }, { "c130", GK_C130 }, { "soldier", GK_SOLDIER }, { "crate", GK_CRATE }, { "grenade", GK_GRENADE },
};
int dev_spawn_kind(const char *name) {
    for (size_t i = 0; i < sizeof SPAWN / sizeof *SPAWN; i++) if (!strcasecmp(SPAWN[i].name, name)) return (int)i;
    return -1;
}

int dev_spawn_kind_gk(int i) { return i >= 0 && i < (int)(sizeof SPAWN / sizeof *SPAWN) ? SPAWN[i].kind : 0; }

const char *dev_kind_name(int k) {
    static const char *N[GK_COUNT] = { "none", "tank", "apc1", "apc2", "apc3", "jet", "cobra", "ch53", "c130", "bomber", "soldier", "crate",
        "ebullet", "eshell", "erocket", "grenade", "pbullet", "pshell", "missile", "flare", "bomb" };
    return k >= 0 && k < GK_COUNT ? N[k] : "?";
}

static int is_target(const GameEnt *e) {   /* spawned, alive enemy: not waiting for its spawn block, not already falling or dying */
    if (!e->active || !game_is_hostile(e->kind)) return 0;
    return e->kind == GK_SOLDIER ? (e->state != SO_DEAD && e->state != SO_DYING && e->state != SO_BLAST && e->state != SO_BURN) : e->state != GU_SPAWN && e->state != GU_DEAD_FALL && e->state != GU_WRECK;
}

static int kill_nearest(Game *g, int all, char *out, size_t n) {
    int killed = 0, before = g->enemy;
    do {
        GameEnt *best = NULL;
        for (int i = 0; i < GAME_MAX_ENTS; i++) if (is_target(&g->ents[i]) && (!best || hdist(&g->ents[i]) < hdist(best))) best = &g->ents[i];
        if (!best) break;
        hit_fx(g, best, 0, best->pos); apply_hit(g, best, 0); killed++;   /* the normal kill path: weights, debris, drops */
    } while (all);
    snprintf(out, n, "killed %d, enemy %d -> %d", killed, before, g->enemy);
    return killed ? 0 : -1;
}

/* SPEC-DEBUG-055: units still waiting run their own spawn block first (side ring, hp), so the kill path sees a real unit */
static int kill_level(Game *g, char *out, size_t n) {
    int woke = 0;
    for (int s = 0; s < GAME_LEVEL_ENTS; s++) {
        GameEnt *e = &g->ents[s];
        if (!game_is_hostile(e->kind) || e->kind == GK_SOLDIER || !(e->active ? e->state == GU_SPAWN : e->delay > 0)) continue;   /* a dead unit (inactive, no delay) stays dead */
        e->active = 1; e->delay = 0; e->state = GU_SPAWN; ai_unit(g, e); woke++;
    }
    int r = kill_nearest(g, 1, out, n);
    size_t l = strlen(out); snprintf(out + l, n - l, " (%d woken)", woke);
    return woke || !r ? 0 : -1;
}

static int set_ammo(Game *g, const DevArgs *a, char *out, size_t n) {
    int *w[4] = { &g->bullets, &g->shells, &g->missiles, &g->flares };
    if (a->value < 0 || a->value > 9999 || a->which < 0 || a->which > 4) { snprintf(out, n, "ammo must be 0..9999"); return -1; }
    for (int i = 0; i < 4; i++) if (!a->which || a->which == i + 1) *w[i] = (int)a->value;
    snprintf(out, n, "ammo %d %d %d %d", g->bullets, g->shells, g->missiles, g->flares);
    return 0;
}

static int spawn(Game *g, const DevArgs *a, char *out, size_t n) {
    int k = (int)a->value;
    if (k < 0 || k >= (int)(sizeof SPAWN / sizeof *SPAWN)) { snprintf(out, n, "bad kind"); return -1; }
    float x, z, d = a->dist > 0 ? (float)a->dist : 3000;
    if (a->has_pos) { x = (float)a->x; z = (float)a->z; } else { fwd(g->yaw, &x, &z); x *= d; z *= d; }
    if (fabsf(x) > 15000 || fabsf(z) > 15000) { snprintf(out, n, "outside the map"); return -1; }
    GameEnt *e = NULL;
    switch (SPAWN[k].kind) {
    case GK_SOLDIER: e = spawn_soldier(g, x, z, game_ground(g, x, z), SO_CHOOSE, -1); break;
    case GK_CRATE: e = ent_alloc(g, GK_CRATE); if (e) { e->active = 1; e->pos[0] = x; e->pos[2] = z; e->pos[1] = game_ground(g, x, z) + 1500; } break;
    case GK_GRENADE: e = ent_alloc(g, GK_GRENADE); if (e) { e->active = 1; e->pos[0] = x; e->pos[2] = z; e->pos[1] = game_ground(g, x, z) + 250; e->hp = 5; e->f[0] = 200; } break;   /* hangs there until stepped */
    default:
        for (int s = 0; s < GAME_LEVEL_ENTS && !e; s++) if (!g->ents[s].kind && slot_kind(s) == SPAWN[k].kind) e = &g->ents[s];
        if (!e) break;
        { short slot = e->slot; memset(e, 0, sizeof *e); e->slot = slot; e->parent = -1; }
        e->kind = (unsigned char)SPAWN[k].kind; e->active = 1; e->state = GU_SPAWN;
        ai_unit(g, e);   /* the kind's own spawn block (side ring, speed, hp, timers), then moved to the requested place */
        e->pos[0] = x; e->pos[2] = z; e->yaw = a->has_yaw ? (float)a->yaw : bearing(-x, -z);   /* yaw optional, default faces the origin */
        if (e->kind <= GK_APC3) e->pos[1] = game_ground(g, x, z);
        e->hold = a->hold;
    }
    if (!e) { snprintf(out, n, "no free slot for %s", SPAWN[k].name); return -1; }
    snprintf(out, n, "spawned %s slot %d at %.0f,%.0f", SPAWN[k].name, e->slot, x, z);
    return 0;
}

/* SPEC-DEBUG-102: move an existing unit without touching its state, hp or timers. y = absolute altitude, default: ground units follow the terrain. */
static int place(Game *g, const DevArgs *a, char *out, size_t n) {
    if (!a->has_slot || a->slot < 0 || a->slot >= GAME_MAX_ENTS) { snprintf(out, n, "slot must be 0..%d", GAME_MAX_ENTS - 1); return -1; }
    GameEnt *e = &g->ents[a->slot];
    if (!e->kind || !e->active) { snprintf(out, n, "slot %d is not active", a->slot); return -1; }
    if (a->has_pos) { e->pos[0] = (float)a->x; e->pos[2] = (float)a->z; if (!a->has_y && e->kind <= GK_APC3) e->pos[1] = game_ground(g, e->pos[0], e->pos[2]); }
    if (a->has_y) e->pos[1] = (float)a->y;
    if (a->has_yaw) e->yaw = (float)a->yaw;
    if (a->has_pitch) e->pitch = (float)a->pitch;
    snprintf(out, n, "placed slot %d at %.0f,%.0f,%.0f yaw %.1f", e->slot, e->pos[0], e->pos[1], e->pos[2], e->yaw);
    return 0;
}

/* SPEC-DEBUG-103: freeze (on, a->hold 1 or 2) or release the AI of one slot, every unit of a kind, or all units. Hits, damage, wrecks and ENEMY accounting keep running. */
static int hold(Game *g, const DevArgs *a, char *out, size_t n) {
    int mode = a->on ? (a->hold == 2 ? 2 : 1) : 0, cnt = 0;
    if (!a->has_slot && !a->kind_filter && !a->all) { snprintf(out, n, "hold needs slot, kind or all"); return -1; }
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        GameEnt *e = &g->ents[i];
        if (!e->kind || !game_is_hostile(e->kind)) continue;
        if (a->has_slot ? i != a->slot : (!a->all && e->kind != a->kind_filter)) continue;
        e->hold = mode; cnt++;
    }
    snprintf(out, n, "hold %d on %d unit(s)", mode, cnt);
    return cnt ? 0 : -1;
}

static int restart(Game *g, int level, unsigned seed, char *out, size_t n) {
    int keep[5] = { g->loose, g->invert, g->sound_on, g->cheat_ammo, g->cheat_shield };   /* run settings survive, as when the next level loads */
    if (game_init(g, g->world, level, seed)) { snprintf(out, n, "cannot load level %d", level); return -1; }
    g->loose = keep[0]; g->invert = keep[1]; g->sound_on = keep[2]; g->cheat_ammo = keep[3]; g->cheat_shield = keep[4];
    dev_restarts++;
    snprintf(out, n, "level %d seed %u", level, seed);
    return 0;
}

int dev_action(Game *g, int id, const DevArgs *a, char *out, size_t n) {
    int r = -1;
    if (id < 0 || id >= dev_nitems()) snprintf(out, n, "unknown action");
    else if (DEV_ITEMS[id].view) { if (dev_view_hook) r = dev_view_hook(id, a, out, n); else snprintf(out, n, "needs the engine"); }
    else if (!g || (g->level < 1 && g->level != GAME_DEBUG_LEVEL)) snprintf(out, n, "no game running");
    else switch (id) {
    case D_invulnerable: g->cheat_shield = a->on; snprintf(out, n, "invulnerable %s", a->on ? "on" : "off"); r = 0; break;
    case D_infinite_ammo: g->cheat_ammo = a->on; snprintf(out, n, "infinite ammo %s", a->on ? "on" : "off"); r = 0; break;
    case D_kill_next: r = kill_nearest(g, 0, out, n); break;
    case D_kill_all: r = kill_nearest(g, 1, out, n); break;
    case D_kill_level: r = kill_level(g, out, n); break;
    case D_set_shield:
        if (a->value < 0 || a->value > 100) snprintf(out, n, "shield must be 0..100");
        else { g->shield = (int)a->value; snprintf(out, n, "shield %d", g->shield); r = 0; }   /* 0: the sim's own lose check runs next tick */
        break;
    case D_set_ammo: r = set_ammo(g, a, out, n); break;
    case D_refill:
        g->bullets = g->lv.ammo[0]; g->shells = g->lv.ammo[1]; g->missiles = g->lv.ammo[2]; g->flares = g->lv.ammo[3];   /* the level's starting counts, as game_init */
        snprintf(out, n, "ammo %d %d %d %d", g->bullets, g->shells, g->missiles, g->flares); r = 0; break;
    case D_spawn: r = spawn(g, a, out, n); break;
    case D_place: r = place(g, a, out, n); break;
    case D_hold: r = hold(g, a, out, n); break;
    case D_level_set: r = a->value == GAME_DEBUG_LEVEL || (a->value >= 1 && a->value <= 99) ? restart(g, (int)a->value, g->seed, out, n) : (snprintf(out, n, "level must be -1 or 1..99"), -1); break;
    case D_set_daynight:
        if (a->value < 0 || a->value > 2) { snprintf(out, n, "value must be 0 (day), 1 (night) or 2 (night + searchlight)"); break; }
        g->lv.daytime = a->value == 0; g->lv.spotlight = a->value == 2;   /* the renderer reads both every frame */
        snprintf(out, n, "%s", a->value == 0 ? "day" : a->value == 1 ? "night" : "night with searchlight"); r = 0; break;
    case D_level_skip:
        if (g->level == GAME_DEBUG_LEVEL) snprintf(out, n, "the debug room has no end");
        else if (g->state >= GS_END_LOST) snprintf(out, n, "run is over");
        else { g->enemy = 0; g->state = GS_WON_COUNT; g->countdown = 1; snprintf(out, n, "level %d won, next on the following tick", g->level); r = 0; }   /* the normal advance */
        break;
    case D_force_game_over:
        g->cheat_shield = 0; g->shield = 0;
        if (g->state < GS_LOST_COUNT) { g->state = GS_LOST_COUNT; g->countdown = 150; }
        snprintf(out, n, "game over in %d ticks", g->countdown); r = 0; break;
    case D_seed_restart:
        r = a->value >= 0 && a->value <= 4294967295.0 ? restart(g, g->level, (unsigned)a->value, out, n) : (snprintf(out, n, "seed must be a uint32"), -1); break;
    default: snprintf(out, n, "not implemented");
    }
    printf("obh-dev: %s -> %s\n", id >= 0 && id < dev_nitems() ? DEV_ITEMS[id].name : "?", out);
    return r;
}

unsigned dev_state_hash(const Game *g) {   /* FNV-1a over what the sim evolves (SPEC-DEBUG-057); world pointer and level data are left out */
    unsigned h = 2166136261u;
    const struct { const void *p; size_t n; } part[] = {
        { &g->level, offsetof(Game, seed) - offsetof(Game, level) },     /* level, state, countdown, end_state, rng, tick */
        { &g->shield, offsetof(Game, events) - offsetof(Game, shield) }, /* HUD counters, flags, view, entities (all 4-byte fields: no padding) */
        { &g->soldier_ring, offsetof(Game, burn_slot) + sizeof g->burn_slot - offsetof(Game, soldier_ring) },   /* rings (soldier, bomb, cobra), frame_tmp, C130 stock, goals, fires */
    };
    for (size_t i = 0; i < sizeof part / sizeof *part; i++)
        for (size_t k = 0; k < part[i].n; k++) h = (h ^ ((const unsigned char *)part[i].p)[k]) * 16777619u;
    return h;
}
