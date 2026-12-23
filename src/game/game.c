/* Headless game simulation core: level load, player, projectiles, hits, win/lose
   (see spec/game, spec/re). No raylib; deterministic given seed + inputs. */
#include "game_int.h"
#include <stdlib.h>

/* first-tick pitch: BH2.exe @ 0x447824 starts at 0.0f in .bss and 0x4296d7 writes only yaw 180 (SPEC-GAME-040, VIS-15) */
#define T_START_PITCH 0.0f

/* ---------------- world / terrain ---------------- */
int game_world_load(GameWorld *w) {
    memset(w, 0, sizeof *w);
    int n = 0;
    if (obh_map_load("HMap1501x1501.hmap", &w->hmap) == 0 && obh_map_load("MMap1501x1501.mmap", &w->mmap) == 0) { w->have_maps = 1; n += 2; }
    else { obh_map_free(&w->hmap); obh_map_free(&w->mmap); memset(&w->hmap, 0, sizeof w->hmap); memset(&w->mmap, 0, sizeof w->mmap); }
    if (obh_shape_load("ShapeData", &w->shapes) == 0) { w->have_shapes = 1; n++; }
    return n;
}
void game_world_free(GameWorld *w) {
    if (w->have_maps) { obh_map_free(&w->hmap); obh_map_free(&w->mmap); }
    if (w->have_shapes) obh_shape_free(&w->shapes);
    memset(w, 0, sizeof *w);
}

#define MAPN 1501
/* shortcut: row 0 = minimum Z is a guess (spec/engine/terrain.md open question) */
float game_ground(const Game *g, float x, float z) {
    if (!g->world || !g->world->have_maps) return fabsf(x) < 15000 && fabsf(z) < 15000 ? 100.0f : 0.0f;
    if (fabsf(x) >= 15000 || fabsf(z) >= 15000) return 0;
    float fx = (x + 15000) / 20, fz = (z + 15000) / 20;
    int i = (int)fx, j = (int)fz; fx -= i; fz -= j;
    int i1 = i < MAPN - 1 ? i + 1 : i, j1 = j < MAPN - 1 ? j + 1 : j;
    const unsigned char *h = g->world->hmap.v;
    float a = h[j * MAPN + i], b = h[j * MAPN + i1], c = h[j1 * MAPN + i], d = h[j1 * MAPN + i1];
    return 8 * ((a + (b - a) * fx) * (1 - fz) + (c + (d - c) * fx) * fz);
}
float game_ground_cell(const Game *g, float x, float z) {   /* nearest cell, no interpolation (0x40C655, 0x4158C3); callers keep |x|,|z| < 15000 */
    if (!g->world || !g->world->have_maps) return 100;
    int i = (int)(((double)x + 15000.0) * 0.05), j = (int)(((double)z + 15000.0) * 0.05);   /* the sum stays wide before the multiply (x87, 0x41403F): a float sum would round 13439.9995 up to the next cell */
    i = i < 0 ? 0 : i > MAPN - 1 ? MAPN - 1 : i; j = j < 0 ? 0 : j > MAPN - 1 ? MAPN - 1 : j;   /* guard: an out-of-box caller reads the edge cell, never outside the array */
    return 8.0f * g->world->hmap.v[j * MAPN + i];
}
void game_ent_pos(const GameEnt *e, float out[3]) {
    memcpy(out, e->pos, 3 * sizeof(float));
    int crate = e->kind == GK_CRATE && e->parent >= 0;
    if (!crate && (e->kind != GK_SOLDIER || e->state != SO_FALL)) return;
    double d = crate ? 250.0 : 300.0;
    /* carrier = pos + (0,d,0); child at local (0,-d,0) of the carrier matrix, whose Y column is (sin(p) sin(Y), cos(p), sin(p) cos(Y)) (roll 0) */
    double sp = sin(D2R(e->pitch)), cp = cos(D2R(e->pitch)), yw = D2R(e->roll);   /* roll holds the carrier yaw while hanging (c130_drop) */
    out[0] -= (float)(d * sp * sin(yw)); out[1] += (float)(d - d * cp); out[2] -= (float)(d * sp * cos(yw));
}

int game_spot_on(const Game *g) { return g->lv.spotlight && g->shield >= 26; }
float game_cannon_recoil(const Game *g) {   /* original counter set to 8 on firing, +36 on the first tick then -12 per tick (0x4155A0); cannon_cd is 30 after the firing tick */
    static const float RC[8] = { 36, 72, 60, 48, 36, 24, 12, 0 };
    int k = 30 - g->cannon_cd;
    return g->cannon_cd > 0 && k >= 0 && k < 8 ? RC[k] : 0;
}
void game_gun_kick(const Game *g, float out[4]) {   /* 0x4154C1..0x415595 barrels, 0x415601..0x41568B pistol; indexed by the ticks left */
    static const float BARREL[7] = { 0, 0, 15, 30, 45, 60, 30 }, PITCH[6] = { 0, 0, 2, 3, 2, 0 }, BOLT[6] = { 0, 0, 8, 12, 8, 0 };
    out[0] = BARREL[g->kick[0]]; out[1] = BARREL[g->kick[1]]; out[2] = PITCH[g->kick[2]]; out[3] = BOLT[g->kick[2]];
}
int game_land(const Game *g, float x, float z) {
    if (!g->world || !g->world->have_maps) return 1;
    if (fabsf(x) >= 15000 || fabsf(z) >= 15000) return 0;
    return g->world->mmap.v[(int)((z + 15000) / 20) * MAPN + (int)((x + 15000) / 20)] < 0x20;
}

void game_view_dir(const Game *g, float o[3]) {
    double vy = D2R(g->yaw - g->shake), p = D2R(g->pitch);
    o[0] = (float)(-sin(vy) * cos(p)); o[1] = (float)sin(p); o[2] = (float)(-cos(vy) * cos(p));
}
static void mount_dir(const Game *g, float o[3]) {   /* unshaken Mount 0x13 forward (0x401abf, 0x44b5c8..e0) */
    double vy = D2R(g->yaw), p = D2R(g->pitch);   /* wide until the sine: at yaw 180 the sign of x must stay negative (SPEC-GAME-146) */
    o[0] = (float)(-sin(vy) * cos(p)); o[1] = (float)sin(p); o[2] = (float)(-cos(vy) * cos(p));
}
int game_is_hostile(int k) { return (k >= GK_TANK && k <= GK_C130) || k == GK_SOLDIER; }

/* ---------------- entities / events ---------------- */
/* orig 0x41a5c5 / 0x417e06 / 0x41bead / 0x41c921: six smoke puffs per ground impact, five rolls each: x, z (+-65.5), vx, vz (+-65.5), vy (0..98).
   The sim only needs the 30 rolls; the values go out as events so the renderer can draw the puffs (SPEC-ENGINE-080). */
static void debris_puffs(Game *g, const float p[3], float gy) {
    for (int k = 0; k < 6; k++) {
        float r[5]; for (int i = 0; i < 5; i++) r[i] = (float)rnd(g);
        float at[3] = { p[0] + (r[0] - 16384.0f) * 0.004f, gy, p[2] + (r[1] - 16384.0f) * 0.004f };
        ev(g, EV_FX_PUFF, at, 0);
        if (g->n_events && g->events[g->n_events - 1].type == EV_FX_PUFF) {
            float *v = g->events[g->n_events - 1].vel;
            v[0] = (r[2] - 16384.0f) * 0.004f; v[1] = r[4] * 0.003f; v[2] = (r[3] - 16384.0f) * 0.004f;
        }
    }
}

void ev(Game *g, int type, const float *pos, int arg) {
    if (g->n_events >= GAME_MAX_EVENTS || (!g->sound_on && type >= EV_SND_MG && type <= EV_SND_CANNONFAR)) return;   /* 0x43b07c == 1 */
    GameEvent *e = &g->events[g->n_events++];
    e->type = type; e->arg = arg; e->slot = -1; e->yaw = 0; e->vel[0] = e->vel[1] = e->vel[2] = e->aux[0] = e->aux[1] = e->aux[2] = 0;
    for (int i = 0; i < 3; i++) e->pos[i] = pos ? pos[i] : 0;
}
#define SLOT_SOLDIER_BASE 0x166
#define SLOT_SOLDIER_RING 96
#define SLOT_SHELL_BASE (GAME_MAX_ENTS - 6)
#define SLOT_BULLET_ROWS 80
#define SLOT_BULLET_BASE (SLOT_SHELL_BASE - SLOT_BULLET_ROWS)

static GameEnt *alloc_slot(Game *g, int i, int kind) {
    GameEnt *e = &g->ents[i];
    memset(e, 0, sizeof *e); e->kind = kind; e->slot = -1; e->parent = -1;
    return e;
}
GameEnt *ent_alloc(Game *g, int kind) {
    if (kind == GK_ESHELL || kind == GK_PSHELL)   /* six-row ring 0x447854 shared by tank and player shells; a live occupant is replaced (SPEC-GAME-121) */
        { int r = g->shell_ring; g->shell_ring = (r + 1) % 6; return alloc_slot(g, SLOT_SHELL_BASE + r, kind); }
    if (kind == GK_EBULLET || kind == GK_PBULLET)   /* 80-row ring 0x462260, cursor 0x447850 wraps above 79 and is also advanced by the temporary crouch rifle shot (SPEC-GAME-124) */
        { int r = g->bullet_ring; g->bullet_ring = (r + 1) % SLOT_BULLET_ROWS; return alloc_slot(g, SLOT_BULLET_BASE + r, kind); }
    if (kind == GK_SOLDIER) {   /* linear non-wrapping cursor 0x166.. (0x447D20, reset at 0x4292db); overflow >= 0x1C6 overwrites slot without running ai_soldier (SPEC-GAME-141) */
        int s = SLOT_SOLDIER_BASE + g->soldier_ring++;
        if (s >= GAME_MAX_ENTS) return NULL;
        int prev_parent = s >= 0x1c6 ? g->ents[s].parent : -1;
        GameEnt *e = alloc_slot(g, s, kind);
        if (s >= 0x1c6) e->parent = prev_parent;
        return e;
    }
    for (int i = GAME_LEVEL_ENTS; i < SLOT_SOLDIER_BASE; i++)
        if (g->ents[i].kind == GK_NONE) return alloc_slot(g, i, kind);
    for (int i = SLOT_SOLDIER_BASE + SLOT_SOLDIER_RING; i < SLOT_BULLET_BASE; i++)
        if (g->ents[i].kind == GK_NONE) return alloc_slot(g, i, kind);
    return NULL;   /* pool full: drop the spawn */
}

/* ---------------- geometry: ray test (ray.c) ---------------- */
int shape_of(int k) {
    switch (k) { case GK_TANK: return 0; case GK_APC1: case GK_APC2: case GK_APC3: return 1; case GK_JET: return 2;
    case GK_BOMBER: return 3; case GK_COBRA: return 4; case GK_CH53: return 5; case GK_C130: return 6; }
    return -1;
}
static float bound_radius(int k, int pk) {
    switch (k) { case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3: return 500; case GK_JET: return 670;
    case GK_BOMBER: return (pk == GK_PSHELL || pk == GK_ESHELL) ? 640 : 1100; case GK_COBRA: return 590; case GK_CH53: return 900; case GK_C130: return 1270; case GK_SOLDIER: return 500; }
    return 700;   /* carrier / crate (0x43a33c) */
}

/* Part index hit by the ray on entity e, or -1. The gate uses the post-move endpoint against c directly (BH2.exe @ 0x41670e, 0x418a36). Pose (SPEC-GAME-109/115):
   tank and APC are tested un-rotated, every other kind rotated, both at the world position c (this tick's, after the AI moved the unit). */
static int ent_hit_shape(const Game *g, const GameEnt *e, int si, const float c[3], float rad, const float end[3], const GameRay *ray) {
    float dx = end[0] - c[0], dy = end[1] - c[1], dz = end[2] - c[2];
    if (sqrtf(dx * dx + dy * dy + dz * dz) > rad) return -1;
    if (si < 0 || !g->world || !g->world->have_shapes || si >= g->world->shapes.n_shapes) return 0;
    float E[9];
    if (e->kind >= GK_TANK && e->kind <= GK_APC3) for (int i = 0; i < 9; i++) E[i] = i % 4 == 0;
    else ent_matrix(e->yaw, e->pitch, e->roll, E);
    return ray_shape_hit(&g->world->shapes, si, E, c, ray);
}
static int ent_hit(const Game *g, const GameEnt *e, int pk, const float end[3], const GameRay *ray) {
    return ent_hit_shape(g, e, shape_of(e->kind), e->pos, bound_radius(e->kind, pk), end, ray);
}
static int targetable(const GameEnt *e) {
    if (!e->active) return 0;
    if (e->kind >= GK_TANK && e->kind <= GK_BOMBER) return e->state != GU_SPAWN;   /* a falling hull is still hit and chased: the loops test only the active flag (SPEC-GAME-143) */
    if (e->kind == GK_SOLDIER) return e->state != SO_DEAD && e->state != SO_DYING && e->state != SO_BLAST && e->state != SO_BURN;
    return e->kind == GK_CRATE;
}

/* SPEC-GAME-086: a player bullet kills a soldier (state >= 2) only inside a box in the bullet's own frame: lateral < 30 horizontally,
   -500..0 along the flight (the stretch just covered), -130..-10 along the frame's up axis (feet below the bullet). e = end point, v = velocity. */
static int soldier_hit(const GameEnt *t, const float e[3], const float v[3]) {
    float hl = hypotf(v[0], v[2]), vl = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (vl < 1e-3f) return 0;
    float hx = hl > 1e-3f ? v[0] / hl : 0, hz = hl > 1e-3f ? v[2] / hl : 1, sp = v[1] / vl, cp = hl / vl;
    float dx = t->pos[0] - e[0], dy = t->pos[1] - e[1], dz = t->pos[2] - e[2];
    float along_h = dx * hx + dz * hz, lat = dx * -hz + dz * hx;
    float along = along_h * cp + dy * sp, up = -along_h * sp + dy * cp;
    return fabsf(lat) < 30 && along > -500 && along < 0 && up > -130 && up < -10;
}

/* ---------------- damage ---------------- */
void player_hurt(Game *g, int amt) {
    g->shield -= amt; if (g->shield < 0) g->shield = 0;
    if (amt >= 5) g->shake = 2.0f;
    if (amt == 1) { if (g->sound_on) ev(g, EV_SND_ARMOUR, NULL, rnd(g) >> 12); }   /* bullet hits sound like metal, shells like ExHit; the roll is made only with sound on (flag 0x43B07C, 0x4163B5) */
    else ev(g, EV_SND_HITPLAYER, NULL, amt);
}
void enemy_sub(Game *g, int w) { g->enemy -= w; if (g->enemy < 0) g->enemy = 0; }

/* A soldier caught by a blast (bomb, rocket, missile; states 0x46..0x4A, SPEC-ENGINE-010a) is thrown outward: horizontal speed 0.05 x
   offset from the blast, upward 20 + 0..16, then drag 0.98 and gravity 2 per tick (ai.c); one of five poses from rand>>12.
   anim = sprite counter, timer = the counter's ceiling. Rand draws keep the original order: lift, one spare, pose. */
void soldier_blast(Game *g, GameEnt *t, const float p[3]) {
    static const int POSE[8][2] = { { 138, 145 }, { 138, 145 }, { 146, 153 }, { 146, 153 }, { 154, 161 }, { 154, 161 }, { 222, 229 }, { 270, 274 } };
    enemy_sub(g, 1);
    t->vel[0] = (t->pos[0] - p[0]) * 0.05f; t->vel[2] = (t->pos[2] - p[2]) * 0.05f;
    t->vel[1] = 20 + rnd(g) * 0.0005f; t->roll = t->rrate = (rnd(g) - 16384) * 0.0005f;   /* the body spins from this tick on (SPEC-ENGINE-105) */
    int r = rnd(g) >> 12;
    t->state = SO_BLAST; t->anim = POSE[r][0]; t->timer = POSE[r][1]; t->speed = 0;
}

static void explode_snd(Game *g, const float p[3]) {
    float z = fabsf(p[2]);
    ev(g, EV_FX_EXPLOSION, p, 0);
    ev(g, z < 1001 ? EV_SND_EXCLOSE : z < 4000 ? EV_SND_EXFAR : EV_SND_EXMUFFLE, p, 0);
}
/* Kill weights: the part of the level total this unit carries that is not delivered separately
   (soldiers count 1 each when they die). shortcut: APC vehicle/turret weights merged (5 or 6 + cargo). */
void ev_unit(Game *g, int type, const GameEnt *e) {
    ev(g, type, e->pos, e->kind);
    if (g->n_events && g->events[g->n_events - 1].type == type) { GameEvent *v = &g->events[g->n_events - 1]; v->slot = e->slot; v->yaw = e->yaw; v->aux[0] = e->pitch; v->aux[1] = e->roll; }
}
/* orig 0x4232fa / 0x4237f2: 6 rolls per debris piece; pieces = ceil(display-list records / chunk) of the hull (SPEC-GAME-112). Values are not kept. */
/* shortcut: piece counts are constants read from Geometry.3D, upgrade if meshes ever become data-driven. */
void shatter_rolls(Game *g, int kind) {
    int n = kind == GK_JET || kind == GK_C130 ? 9 : kind == GK_BOMBER ? 10 : kind == GK_COBRA ? 12
          : kind == GK_CH53 ? 15 : kind == GK_APC1 || kind == GK_APC2 || kind == GK_APC3 ? 13 : 0;
    if (!n) return;   /* GK_TANK has no hull shatter; keep any earlier unit's shatter_n from the same tick */
    g->shatter_n = n < 16 ? n : 16;
    int air = kind != GK_APC1 && kind != GK_APC2 && kind != GK_APC3;   /* 0x423570 (air) vs 0x423ac0 (APC): C integer divisions, pitch/yaw/roll rate, x, z, y vel */
    int dr = air ? 2000 : 1000, dv = air ? 200 : 800;
    for (int i = 0; i < n; i++) {
        int a = (rnd(g) - 16384) / dr, b = (rnd(g) - 16384) / dr, c = (rnd(g) - 16384) / dr;
        int x = (rnd(g) - 16384) / dv, z = (rnd(g) - 16384) / dv;
        int y = air ? (rnd(g) - 16384) / 200 : rnd(g) / 500 + 20;
        if (i < 16) { float *q = g->shatter[i]; q[0] = a; q[1] = b; q[2] = c; q[3] = x; q[4] = y; q[5] = z; }
    }
}
/* SPEC-GAME-127 / 132: the flight starts at vy 40; each tick subtracts 3 then moves, so the kill-tick sample is hull + 37 and the steps are 34, 31, 28 ... */
static const float TURRET_VY0 = 40.0f;
static const float TURRET_G = 3.0f;
static void destroy(Game *g, GameEnt *e, int instant) {
    int w = 0;
    switch (e->kind) {
    case GK_TANK: w = 10; break;
    case GK_JET: case GK_COBRA: w = (instant ? 10 : 0); break;   /* falling Jet/Cobra subtracts -10 on crash impact (FX-38) */
    case GK_APC1: w = e->i[2] ? 0 : 6; break;
    case GK_APC2: case GK_APC3: w = 5 + (e->i[2] ? 0 : 6); break;
    case GK_CH53: w = e->i[0] || e->state == GU_DEAD_FALL ? 0 : 6; break;   /* state > 7 pays nothing (0x415E44) */
    case GK_C130: if (instant) { int *st = g->c130_left[e->slot - 0xd2]; w = st[4] + st[5]; st[4] = st[5] = 0; } break;   /* crash entry subtracts at terrain impact (0x40a6be) */
    }
    enemy_sub(g, w);
    if (e->kind >= GK_APC1 && e->kind <= GK_APC3) g->burn_slot = e->slot;
    if (!instant) { e->state = GU_DEAD_FALL; e->vel[1] = 0; if (e->kind == GK_JET || e->kind == GK_COBRA || e->kind == GK_CH53) e->i[3] = 1; return; }
    shatter_rolls(g, e->kind);
    ev(g, EV_SND_EXFAR, e->pos, 0);
    if (e->kind == GK_TANK) {                       /* the turret is blown off, the hull stays as an inert wreck (SPEC-GAME-015) */
        /* SPEC-GAME-118 / 132: the turret's four rolls, in draw order: pitch rate, roll rate (/8000), x speed, z speed (/1000). A wreck hit again makes none. */
        int pr = rnd(g) - 16384, rr = rnd(g) - 16384;
        int vx = rnd(g) - 16384, vz = rnd(g) - 16384;
        ev_unit(g, EV_FX_DEBRIS, e); g->events[g->n_events - 1].slot = e->slot + 0xC; g->events[g->n_events - 1].yaw = e->turret_yaw;   /* debris = the turret object; it keeps its own aim angle, not the hull's heading (SPEC-GAME-147) */
        int ti = e->slot - 0x25;   /* SPEC-GAME-127 / 132: the attached turret is detached at the hull, rising TURRET_VY0 */
        if (ti >= 0 && ti < 12) {
            g->turret[ti].parent = -1; memcpy(g->turret[ti].pos, e->pos, sizeof e->pos);
            g->turret[ti].vel[0] = vx / 1000.0f; g->turret[ti].vel[2] = vz / 1000.0f; g->turret[ti].vel[1] = TURRET_VY0;
            g->turret[ti].prate = pr / 8000.0f; g->turret[ti].rrate = rr / 8000.0f;
        }
        e->state = GU_WRECK; e->i[2] = 0; e->gun_pitch = -20; e->accel = -1;   /* 0x418BD2 / 0x41AC72 */
    }
    else if (e->kind <= GK_APC3) { ev_unit(g, EV_FX_DEBRIS, e); e->kind = GK_NONE; e->active = 0; }
    else { ev_unit(g, EV_FX_EXPLOSION, e); e->kind = GK_NONE; e->active = 0; }
}
/* What a hit shows (SPEC-GAME-144): `at` is the projectile's position before this tick's move, in front of the hull. EV_FX_SPARK arg = flash size.
   A bullet sparks on every unit it touches, killed or not; a shell or missile flashes only on a tank or crate. */
void hit_fx(Game *g, const GameEnt *t, int bullet, const float at[3]) {
    int k = t->kind, size = 0;
    if (k == GK_SOLDIER) { ev(g, EV_FX_BLOOD, at, 0); return; }
    if (k == GK_CRATE || (k == GK_TANK && !bullet)) size = 800;
    else if (bullet) size = k == GK_JET || k == GK_BOMBER || k == GK_C130 ? 500 : 200;
    if (size) ev(g, EV_FX_SPARK, at, size);
}
void apply_hit(Game *g, GameEnt *e, int part) {
    switch (e->kind) {
    case GK_SOLDIER:
        if (e->state == SO_FALL) { enemy_sub(g, 1); e->kind = GK_NONE; e->active = 0; break; }
        /* the hit makes one roll (the sound); the pose is chosen on the soldier's next tick (orig 0x3C, 0x413B01..0x413C56): a soldier hit in strafe / run A -> pose 4, B -> 5, in a rifle hold (0x1E, 0x26) -> 3, else rand>>13 picks 0 (50 %), 1, 2 (ai.c SO_DYING) */
        { int c = -1;
          if ((e->state == SO_STRAFE || e->state == SO_RUN)) c = e->i[3] ? 5 : 4;
          else if ((e->state == SO_RIFLE) && e->i[2] == 1) c = 3;
          e->i[3] = c; e->i[2] = 1; }
        e->state = SO_DYING; e->timer = 14; enemy_sub(g, 1);
        if (g->sound_on) { int r = rnd(g) >> 12; if (!(r & 1)) ev(g, EV_SND_SOLDEAD, e->pos, r >> 1); }   /* only with sound on (0x416621) */   /* rand>>12 even -> Soldead1..4, odd silent */
        break;
    case GK_CRATE:
        if (!e->i[1]) {   /* 4th mdrop slot 0x1D5 skips missiles, countdown=150, msg_prize, Prize.wav (0x4161a3..0x4161f2, 0x418803..0x41884f) */
            switch (e->sub) {
            case PRIZE_SHIELD: g->shield = g->shield + 15 > 100 ? 100 : g->shield + 15; break;
            case PRIZE_BULLETS: g->bullets = g->bullets + 50 > 500 ? 500 : g->bullets + 50; break;
            case PRIZE_SHELLS: g->shells = g->shells + 4 > 20 ? 20 : g->shells + 4; break;
            default: g->missiles = g->missiles + 2 > 20 ? 20 : g->missiles + 2; break;
            }
            g->countdown = 150; g->msg_prize = e->sub; ev(g, EV_SND_PRIZE, e->pos, e->sub);
        }
        e->kind = GK_NONE; e->active = 0;
        break;
    case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3: case GK_BOMBER: destroy(g, e, 1); break;
    default:   /* aircraft: part 0 kills (instant shatter), parts 1/2 remove 2/1 HP, >=3 deals 0 HP (0x416ca0, 0x417850) */
        if (part == 0) destroy(g, e, 1);
        else if (part <= 2 && e->hp > 0) { e->hp -= part == 1 ? 2 : 1; if (e->hp <= 0) destroy(g, e, 0); }
    }
}

/* A player projectile touched t (shape part, position p, `from` before the move). Returns 1 when it is consumed (behaviour-damage.md section 2, SPEC-GAME-060):
   bullets (pool 0x462260) never hurt tanks/APCs (spark only), need Y < 750 for ground targets and Y >= 750 for jets/cobras/C130;
   a bomber dies to anything; shells and missiles kill on any polygon. */
int projectile_hit(Game *g, GameEnt *t, int part, int pk, const float from[3], const float p[3]) {
    int bullet = pk == GK_PBULLET || pk == GK_EBULLET;
    if (t->kind == GK_TANK && t->state == GU_WRECK) {
        hit_fx(g, t, bullet, from); if (!bullet) ev(g, EV_SND_EXFAR, p, 0);
        return 1;
    }
    int k = t->kind, ground = k <= GK_APC3 || (k == GK_SOLDIER && t->state != SO_FALL);
    int air = k == GK_JET || k == GK_COBRA || k == GK_CH53 || k == GK_C130 || k == GK_BOMBER || (k == GK_SOLDIER && t->state == SO_FALL);
    int is_shell = pk == GK_PSHELL || pk == GK_ESHELL;
    if (bullet || is_shell) {   /* 0x4164C3 / 0x4189CF: Y < 750 gates ground targets; CH53 & SO_FALL carriers tested before Y < 750 for bullets (0x415a0a..0x416347) and shells (0x4181DD..0x41891A) */
        int skip_air = air && k != GK_CH53 && k != GK_SOLDIER;
        if ((ground && p[1] >= 750) || (skip_air && p[1] < 750)) return 0;
    }
    hit_fx(g, t, bullet, from);
    if (bullet) {
        if (k <= GK_APC3) return 1;
    } else part = 0;
    if (bullet && t->kind == GK_CH53 && part == 0 && (t->state == 7 || t->state == 8)) g->burn_slot = t->slot;
    apply_hit(g, t, part);
    return 1;
}

/* ---------------- level load ---------------- */
int slot_kind(int s) {
    if (s >= 0x25 && s < 0x31) return GK_TANK;
    if (s >= 0x49 && s < 0x4d) return GK_APC1;
    if (s >= 0x4d && s < 0x51) return GK_APC2;
    if (s >= 0x51 && s < 0x55) return GK_APC3;
    if (s >= 0x75 && s < 0x85) return GK_JET;
    if (s >= 0x85 && s < 0x8e) return GK_BOMBER;
    if (s >= 0x8e && s < 0x9a) return GK_COBRA;
    if (s >= 0xb2 && s < 0xba) return GK_CH53;
    if (s >= 0xd2 && s < 0xda) return GK_C130;
    return GK_NONE;   /* orphaned overrun slots are ignored */
}

static void load_level(Game *g, const ObhLevel *lv, int n) {
    memset(g->ents, 0, sizeof g->ents); memset(g->turret, 0, sizeof g->turret);
    memset(g->c130_left, 0, sizeof g->c130_left); memset(g->carrier, 0, sizeof g->carrier);
    memset(g->fires, 0, sizeof g->fires); g->burn_slot = 0;
    g->lv = *lv; g->level = n; g->state = GS_PLAY; g->win_emitted = 0;
    g->shield = 100; g->enemy = g->enemy_total = lv->threat;
    g->bullets = lv->ammo[0]; g->shells = lv->ammo[1]; g->missiles = lv->ammo[2]; g->flares = lv->ammo[3];
    g->clip = 15; g->countdown = 150; g->msg_prize = -1;
    g->weapon = g->bullets ? 0 : 2;   /* every level load selects the MG (0x429201 wmode=0; orig tank-shot s1 t414: 1 -> 0), pistol when no rounds (0x42A350) */
    g->rail_loaded[0] = g->rail_loaded[1] = 0; g->bomber_ready = lv->bombers;
    g->yaw = 180; g->pitch = T_START_PITCH; g->shake = 0; g->gun_phase = 1; g->cannon_cd = g->pistol_held = 0; memset(g->kick, 0, sizeof g->kick);   /* Frame 0 runs 0x401af0 before 0x4050F1 (phase 0->1) */
    g->altgun2_spin = 0; g->altgun2_roll = 0;
    g->soldier_ring = 0;   /* 0x447868/0x44786c rocket rings persist across levels (0x429201) */
    for (int i = 0; i < GAME_MAX_ENTS; i++) { g->ents[i].slot = i < GAME_LEVEL_ENTS ? i : -1; g->ents[i].parent = -1; }
    for (int s = 0; s < GAME_LEVEL_ENTS; s++) {
        int k = slot_kind(s);
        if (!k || !obh_unit_exists(lv, s)) continue;
        GameEnt *e = &g->ents[s];
        e->kind = k; e->active = lv->units[s].active ? 1 : 0; e->delay = lv->units[s].delay; e->state = GU_SPAWN;
        if (k == GK_TANK) g->turret[s - 0x25].parent = s;   /* SPEC-GAME-127: the live turret is attached to its tank (active with it) */
    }
    g->n_events = 0;
    ev(g, EV_LEVEL_START, NULL, n);
    enemy_ai(g);                                            /* Delay-less (active=1) units run GU_SPAWN at t=0 (0x401e9a before 0x4050F1 at 0x40206b) */
}

/* After level 99 the original formats Level_%d with (n % 10) + 91 (BH2.exe @ 0x4297EA..0x429831, SPEC-UI-086); level 109 asks for Level_100 (absent on disc -> next_level ends cleanly via GS_END_WON instead of crashing on NULL FILE* as at 0x433cbc). */
int level_file(int n) { return n > 99 ? n % 10 + 91 : n; }
int game_init_level(Game *g, const GameWorld *w, const ObhLevel *lv, int n, unsigned seed) {
    memset(g, 0, sizeof *g);
    g->world = w; g->rng = g->seed = seed; g->sound_on = 1;
    g->soldier_pct = g->flash_pct = 100;
    load_level(g, lv, n);
    return 0;
}
int game_init(Game *g, const GameWorld *w, int level, unsigned seed) {
    static ObhLevel lv;   /* large; sim is single-threaded */
    if (level == GAME_DEBUG_LEVEL) {   /* built here, no Level file: empty room, day, full ammo, bombers and the second gun on */
        memset(&lv, 0, sizeof lv); lv.ammo[0] = 500; lv.ammo[1] = lv.ammo[2] = lv.ammo[3] = 20;
        lv.daytime = lv.crosshair = lv.bombers = 1; lv.altgun = 1;
        lv.has_aggression = 1; lv.aggression[0] = 320; lv.aggression[1] = 500; lv.aggression[2] = 40; lv.aggression[3] = 50;   /* as an `Aggression 0 0 0 0` line: the narrowest windows, not shut */
        return game_init_level(g, w, &lv, level, seed);
    }
    if (obh_level_load(level_file(level), &lv) < 0) return -1;
    return game_init_level(g, w, &lv, level, seed);
}

/* ---------------- player ---------------- */
/* flash = world size of the muzzle flash quad (0 = none), drawn `rise` above the bullet's start: SPEC-ENGINE-072 / 081 */
static GameEnt *pshot(Game *g, int kind, float speed, float ahead, float side, int flash, float rise) {
    GameEnt *b = ent_alloc(g, kind); if (!b) return NULL;
    float f[3]; mount_dir(g, f);
    double vy = D2R(g->yaw); float r[3] = { (float)cos(vy), 0, (float)-sin(vy) };
    float d[3] = { f[0], f[1], f[2] };
    float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    b->pos[0] = f[0] * ahead + r[0] * side; b->pos[1] = GAME_PLAYER_Y + f[1] * ahead; b->pos[2] = f[2] * ahead + r[2] * side;
    for (int i = 0; i < 3; i++) b->vel[i] = d[i] / l * speed;
    b->active = 1;
    if (flash) {   /* the flash row copies the bullet's position and adds a world-space rise (AltGun +10 at 0x41F18B, cannon +10, pistol +4): no forward offset (SPEC-ENGINE-081) */
        float fp[3] = { b->pos[0], b->pos[1] + rise, b->pos[2] };
        ev(g, EV_FX_MUZZLE, fp, flash);
    }
    return b;
}

/* SPEC-GAME-145: an empty rail takes a missile from stock once its own missile is gone, left rail first */
static void rails_reload(Game *g) {
    int spare = g->missiles - g->rail_loaded[0] - g->rail_loaded[1], busy[2] = { 0 };
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
        if (g->ents[i].active && g->ents[i].kind == GK_MISSILE) busy[g->ents[i].sub & 1] = 1;
    for (int r = 0; r < 2; r++) if (spare > 0 && !g->rail_loaded[r] && !busy[r]) { g->rail_loaded[r] = 1; spare--; }
}
static void fire_select(Game *g, const GameInput *in) {
    if (in->next_weapon) {
        /* REA 0x4013F4..0x401480: MG -> cannon; pistol -> cannon; cannon -> MG if rounds, else pistol if clip, else MG. Shells are never read. */
        g->weapon = g->weapon != 1 ? 1 : g->bullets > 0 ? 0 : g->clip > 0 ? 2 : 0;
        g->gun_phase = 0;   /* 0x401404: Spacebar weapon cycle resets phase */
    }
    if (in->pistol) g->weapon = 2;
    rails_reload(g);
    if (in->missile && g->missiles > 0 && (g->rail_loaded[0] || g->rail_loaded[1])) {
        int rail = !g->rail_loaded[0];   /* left first (0x401612..0x401654) */
        GameEnt *m = pshot(g, GK_MISSILE, MISSILE_SPEED, 0, rail ? 100 : -100, 0, 0);
        if (m) { m->pos[1] = GAME_PLAYER_Y; m->sub = rail; m->i[0] = 131; m->i[3] = 1; /* life reads 130 after this launch tick, which also counts one off (0x4154B7, 0x420233, SPEC-GAME-146); i[3]: launch tick, no move */ g->rail_loaded[rail] = 0; if (!g->cheat_ammo) g->missiles--; ev(g, EV_SND_MISSILE, m->pos, 0); }
    }
    if (in->flare && g->lv.daytime == 0 && g->flares > 0) {   /* a flare is only a light (SPEC-GAME-031); at most 4 in flight, the oldest is replaced */
        GameEnt *fl = NULL; int live = 0; unsigned best = ~0u;
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) {
            GameEnt *r = &g->ents[i];
            if (r->kind != GK_FLARE) continue;
            live++; if ((unsigned)r->i[2] < best) { best = (unsigned)r->i[2]; fl = r; }
        }
        if (live < 4) fl = ent_alloc(g, GK_FLARE);
        if (fl) {
            float f[3], ap = fabsf(g->pitch); mount_dir(g, f);
            float sp = ap >= 60 ? (80 - ap) * 10 : 200;   /* launch speed falls to 0 at 80 degrees pitch */
            memset(fl, 0, sizeof *fl); fl->kind = GK_FLARE; fl->slot = -1; fl->parent = -1; fl->active = 1;
            fl->pos[1] = 800; fl->i[2] = (int)++g->flare_serial; fl->i[3] = 1;
            for (int i = 0; i < 3; i++) fl->vel[i] = f[i] * sp;
            if (!g->cheat_ammo) g->flares--;
            ev(g, EV_SND_FLARE, NULL, 0);
        }
    }
    if (in->bomber && g->bomber_ready) {                     /* the raid: all 9 bombers at once on one random heading (SPEC-GAME-027) */
        float heading = (float)(rnd(g) >> 7) * 1.40625f;
        for (int s = 0x85; s < 0x8e; s++) {
            GameEnt *b = &g->ents[s];
            memset(b, 0, sizeof *b); b->kind = GK_BOMBER; b->slot = s; b->parent = -1; b->active = 1; b->state = GU_SPAWN; b->yaw = heading;
        }
        g->bomber_ready = 0;
    }
    if (g->cannon_cd > 0) g->cannon_cd--;
    for (int i = 0; i < 3; i++) if (g->kick[i] > 0) g->kick[i]--;
}

/* SPEC-GAME-117: the gun, shell and pistol shots are made late in the tick (request flags 0x463CE4 / 0x463DDC / 0x463D60 / 0x463E58 are consumed at 0x41EFCA..0x41FD..., after the
   bullet and shell flight loops), so such a projectile sits at its muzzle in the record of the tick it is fired and first moves the next tick; every muzzle is 1 further ahead
   (the extra -1 * forward term at 0x463C90 / 0x463D0C / 0x463E04). Missile (launched at 0x420183 before its loop 0x420233) and flare stay in the input side. */
/* The 4 casing rolls, in the original's order: raw vertical component, then three spins (rand - 0x4000) >> 10 (0x41F26F..0x41F414). The launch vector (cos yaw, rand, -sin yaw) x 16384
   is scaled to length 6; the casing starts 2 velocities beyond its muzzle point. Only the event carries the values (visual). */
static void brass_launch(Game *g) {
    GameEvent *e = NULL;
    for (int i = g->n_events - 1; i >= 0 && !e; i--) if (g->events[i].type == EV_FX_BRASS) e = &g->events[i];
    float a = D2R(g->yaw), h[3] = { cosf(a) * 16384, (float)rnd(g), -sinf(a) * 16384 };
    float n = 6 / sqrtf(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]), sp[3];
    int sh = e && e->arg ? 9 : 10;
    for (int i = 0; i < 3; i++) sp[i] = (float)((rnd(g) - 0x4000) >> sh);
    if (!e) return;
    for (int i = 0; i < 3; i++) { e->vel[i] = h[i] * n; e->aux[i] = sp[i]; }
    e->pos[0] += e->vel[0] * 2; e->pos[2] += e->vel[2] * 2;
}
static int fire_shots(Game *g, const GameInput *in) {   /* returns 1 when a brass casing was ejected (SPEC-GAME-120: its 4 rolls come last in the tick) */
    int brass = 0, dec = g->cheat_ammo ? 0 : 1, fire = in->fire && !g->fire_suppressed;
    if (g->weapon == 0) {
        int alt = g->lv.altgun, shot = alt ? g->gun_phase == 0 : (g->gun_phase == 0 || g->gun_phase == 3);
        g->gun_phase = (g->gun_phase + 1) % (alt ? 3 : 7);   /* free-running phase (0x44784c, 0x401af0..0x401c5f) */
        if (shot && g->bullets > 0 && fire) {
            float side = alt ? 8 : (g->gun_phase == 1 ? -30 : 30);   /* barrels alternate */
            if (!alt) g->kick[side > 0] = 6;
            if (pshot(g, GK_PBULLET, 500, alt ? 81 : 221, side, 30, alt ? 10 : 0)) {
                g->bullets -= dec; ev(g, EV_SND_MG, NULL, alt);
                if (alt == 2) g->altgun2_spin = 2;
                if (alt) { brass = 1; float f[3], br[3]; mount_dir(g, f);   /* brass: 45 ahead of the mount, height 810 (+ launch velocity x 2 in brass_launch) */
                    br[0] = f[0] * 45; br[1] = f[1] * 45 + 810; br[2] = f[2] * 45; ev(g, EV_FX_BRASS, br, 0); g->events[g->n_events - 1].yaw = g->yaw; }
            }
        }
    } else if (g->weapon == 1) {
        if (fire && g->shells > 0 && g->gun_phase == 0) {
            int live = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) live += g->ents[i].kind == GK_PSHELL;
            if (live < 6 && pshot(g, GK_PSHELL, 400, 266, 0, 120, 10)) { g->shells -= dec; g->gun_phase = 1; g->cannon_cd = 30; ev(g, EV_SND_CANNON, NULL, 0); }
        }
        if (g->gun_phase > 0 && ++g->gun_phase > 30) g->gun_phase = 0;   /* 0x401cc6..0x401cee */
    } else if (g->weapon == 2) {
        if (fire && !g->pistol_held && g->clip > 0 && g->gun_phase == 0 && pshot(g, GK_PBULLET, 400, 101, 5, 50, 4)) {
            g->pistol_held = 1; g->kick[2] = 5; g->clip--; brass = 1; ev(g, EV_SND_PISTOL, NULL, 0);   /* clip decrements even under cheat_ammo (0x4154B7) */
            float f[3], br[3]; mount_dir(g, f);
            br[0] = f[0] * 90; br[1] = f[1] * 90 + 800; br[2] = f[2] * 90; ev(g, EV_FX_BRASS, br, 1); g->events[g->n_events - 1].yaw = g->yaw;
        }
        if (!fire) g->pistol_held = 0;
        if (++g->gun_phase > 3) g->gun_phase = 0;   /* 0x401d63..0x401d82 */
    }
    return brass;
}

static void player_input(Game *g, const GameInput *in) {
    float x = clampf(in->mouse_x, -320, 319);
    g->yaw -= g->loose ? fabsf(x / 20) * x * 0.002f : x * 0.02f;
    while (g->yaw < 0) g->yaw += 360;
    while (g->yaw > 360) g->yaw -= 360;   /* 360.0 exact stays 360.0 (0x401a9a) */
    g->pitch = clampf(g->pitch - (g->invert ? -in->mouse_dy : in->mouse_dy) * 0.2f, -25, 80);
    fire_select(g, in);
}

/* ---------------- projectiles ---------------- */
static float blast_soldiers(Game *g, const float p[3], float radius) {
    float d = (float)sqrt((double)p[0] * p[0] + (double)p[2] * p[2]);   /* 0x41BDEA..0x41BE0C: horizontal distance to the player */
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) {
        GameEnt *t = &g->ents[i];
        if (t->kind != GK_SOLDIER || t->state == SO_FALL || !targetable(t)) continue;   /* orig states 2..0x29 */
        float dx = t->pos[0] - p[0], dz = t->pos[2] - p[2];
        d = (float)sqrt((double)dx * dx + (double)dz * dz);             /* 0x41C0C7 stores into the same local before the < radius test */
        if (d < radius) soldier_blast(g, t, p);
    }
    return d;
}

/* Ordnance impact (0x4154B7 loop A, SPEC-GAME-033): only live ground soldiers within 500 (horizontal) are killed; vehicles are not
   scanned by this routine. An impact costs 5 shield and shakes the view when the shared distance local is under 300: that local is the
   horizontal distance to the player, overwritten by the distance to every soldier in states 2..0x29 (slot order), so the last one decides. */
static void bomb_blast(Game *g, const float p[3], int player_horiz) {
    explode_snd(g, p);
    float d = blast_soldiers(g, p, 500);
    if (player_horiz && d < 300) player_hurt(g, 5);                     /* 0x41C3EE */
}

/* Player missile (0x4154B7, SPEC-GAME-032): 280 per tick, life 130. Guidance only above Y=800 and once the life counter is under
   120: the aircraft whose direction is within cos >= 0.8 of the heading (best cosine) is chased, pitch and yaw each turned by at
   most 5 degrees per tick. */
static int is_aircraft(int k) { return k == GK_JET || k == GK_BOMBER || k == GK_COBRA || k == GK_CH53 || k == GK_C130; }
/* Yaw error as the original computes it (0x41A055..0x41A145, SPEC-GAME-146): acos(-z) of the 3D unit vectors, not the compass bearing, and the wrap by 360 starts at
   40 degrees, not 180, so a missile more than 40 degrees off turns the other way. */
static float missile_yaw(float x, float z) { float a = R2D(acosf(clampf(-z, -1, 1))); return x > 0 ? -a : a; }
float game_missile_turn(const float to[3], const float dir[3]) {
    float d = missile_yaw(to[0], to[2]) - missile_yaw(dir[0], dir[2]);
    d = d > 40 ? d - 360 : d < -40 ? d + 360 : d;
    return clampf(d, -MISSILE_TURN, MISSILE_TURN);
}
static void missile_guide(Game *g, GameEnt *b) {
    if (b->i[0] >= 120 || b->pos[1] <= 800) return;
    float sp = sqrtf(b->vel[0] * b->vel[0] + b->vel[1] * b->vel[1] + b->vel[2] * b->vel[2]);
    if (sp < 1) return;
    const GameEnt *tg = NULL; float best = 0.8f, to[3] = { 0 };
    for (int j = 0; j < GAME_LEVEL_ENTS; j++) {
        const GameEnt *t = &g->ents[j];
        if (!targetable(t) || !is_aircraft(t->kind)) continue;
        float d[3] = { t->pos[0] - b->pos[0], t->pos[1] - b->pos[1], t->pos[2] - b->pos[2] };
        float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l < 1) continue;
        float c = (d[0] * b->vel[0] + d[1] * b->vel[1] + d[2] * b->vel[2]) / (l * sp);
        if (c >= best) { best = c; tg = t; for (int i = 0; i < 3; i++) to[i] = d[i] / l; }
    }
    if (!tg) return;
    float yaw = bearing(b->vel[0], b->vel[2]), pit = R2D(asinf(clampf(b->vel[1] / sp, -1, 1)));
    float dy = game_missile_turn(to, (float[3]){ b->vel[0] / sp, b->vel[1] / sp, b->vel[2] / sp });
    float dp = clampf(R2D(asinf(clampf(to[1], -1, 1))) - pit, -MISSILE_TURN, MISSILE_TURN);
    yaw += dy; pit += dp;
    double cp = cos(D2R(pit)) * sp;
    b->vel[0] = (float)(-sin(D2R(yaw)) * cp); b->vel[1] = (float)(sin(D2R(pit)) * sp); b->vel[2] = (float)(-cos(D2R(yaw)) * cp);
}
/* after the move: returns 1 when the missile is gone. Low (Y<800): tanks/APCs within 500 + shape hit, CH53 within 900 + shape hit;
   high: any aircraft within 300 is destroyed. Terrain: ground blast, soldiers within 400 die. */
static int missile_hit(Game *g, GameEnt *b, const float from[3], float ground) {
    if (b->pos[1] < ground) {
        if (fabsf(b->pos[0]) > 400 || fabsf(b->pos[2]) > 400) debris_puffs(g, b->pos, ground);   /* 6x5 debris rolls before soldier blast (0x41a583..0x41a73d) */
        ev(g, EV_FX_EXPLOSION, b->pos, 0); ev(g, EV_SND_EXMUFFLE, b->pos, 0);   /* 0x41a55d: unconditional ExMuffle */
        blast_soldiers(g, b->pos, 400);
        return 1;
    }
    GameRay ray = { { 0 }, { 0 }, 280 };                      /* heading as is, origin 280 behind the post-move pos (SPEC-GAME-108, 0x41AACA) */
    { float sp = sqrtf(b->vel[0] * b->vel[0] + b->vel[1] * b->vel[1] + b->vel[2] * b->vel[2]);
      for (int c = 0; c < 3; c++) { ray.d[c] = sp > 0 ? b->vel[c] / sp : 0; ray.o[c] = (double)b->pos[c] - 280.0 * ray.d[c]; } }
    for (int j = 0; j < GAME_LEVEL_ENTS; j++) {
        GameEnt *t = &g->ents[j];
        if (!targetable(t)) continue;
        float d = sqrtf((t->pos[0] - b->pos[0]) * (t->pos[0] - b->pos[0]) + (t->pos[1] - b->pos[1]) * (t->pos[1] - b->pos[1]) + (t->pos[2] - b->pos[2]) * (t->pos[2] - b->pos[2]));
        int hit = 0;
        if (b->pos[1] < 800) hit = ((t->kind <= GK_APC3 && d < 500) || (t->kind == GK_CH53 && d < 900)) && ent_hit(g, t, GK_MISSILE, b->pos, &ray) >= 0;
        else hit = is_aircraft(t->kind) && d < 300;
        if (hit) {
            hit_fx(g, t, 0, from);
            if (t->kind == GK_TANK && t->state == GU_WRECK) ev(g, EV_SND_EXFAR, b->pos, 0);
            else apply_hit(g, t, 0);
            return 1;
        }
    }
    return --b->i[0] <= 0;
}
/* Flares (0x4154B7, SPEC-GAME-031): ballistic launch (vy loses 2 per tick while still >= 0), after 20 ticks and once falling the
   flare deploys: straight down at 7.5 per tick (20 above Y=4000) as a point light; it ends on the terrain. No effect on enemies. */
static void flare_step(Game *g, GameEnt *f) {
    if (f->i[3]) { f->i[3] = 0; return; }   /* the flight loop (0x41D253) runs before the launch (0x420396): a new flare first moves and ages next tick (SPEC-GAME-125) */
    for (int c = 0; c < 3; c++) f->pos[c] += f->vel[c];
    if (!f->i[1] && f->vel[1] >= 0) f->vel[1] -= 2;
    f->i[0]++;
    if (!f->i[1] && f->i[0] > 20 && f->vel[1] < 0) { f->i[1] = 1; f->vel[0] = f->vel[2] = 0; f->vel[1] = f->pos[1] > 4000 ? -20.0f : -7.5f; }
    int dead = 0;
    if (fabsf(f->pos[0]) >= 15000 || fabsf(f->pos[2]) >= 15000) dead = f->pos[1] < 0;
    else dead = f->pos[1] < game_ground_cell(g, f->pos[0], f->pos[2]);
    if (dead) { f->kind = GK_NONE; f->active = 0; }
}

/* Bullets and shells against the parachutes (0x415e96..0x416347, 0x4186c5): the test is on the carrier, and the hit takes the carrier and the slot last dropped
   under it, also when that slot now hangs under another carrier (SPEC-GAME-148). */
static void canopy_pass(Game *g, GameEnt *b, const GameRay *ray, int *dead) {
    for (int ci = 0; ci < 64; ci++) {
        if (!g->carrier[ci].active) continue;
        GameEnt cr = { 0 }; cr.pitch = g->carrier[ci].pitch; cr.yaw = g->carrier[ci].yaw;
        int part = ent_hit_shape(g, &cr, 7, g->carrier[ci].pos, 700, b->pos, ray);
        if (part < 0) continue;
        int c = g->carrier[ci].child; GameEnt *t = &g->ents[c];
        *dead = 1; g->carrier[ci].active = 0;
        float at[3] = { (float)ray->o[0], (float)ray->o[1], (float)ray->o[2] };
        if (c >= 0x1c6 && c <= 0x1d5) { t->kind = GK_CRATE; t->sub = (c - 0x1c6) / 4; t->i[1] = c == 0x1d5; }   /* the prize goes by slot number, crate there or not */
        if (t->kind == GK_CRATE) projectile_hit(g, t, part, b->kind, at, b->pos);
        else if (c) { if (b->kind == GK_PBULLET || b->kind == GK_EBULLET) ev(g, EV_FX_BLOOD, at, 0); else ev(g, EV_FX_SPARK, at, 800); enemy_sub(g, 1); t->kind = GK_NONE; t->active = 0; }   /* a trooper slot always counts, whatever became of him */
        if (t->parent == ci) t->parent = -1;
    }
}
/* mode: 0 = ent_hit(kind_lo..kind_hi), 1 = crate / hanging trooper without a carrier (dev menu; shape 7), 2 = ground soldiers (soldier_hit, first hit only) */
static void proj_pass(Game *g, GameEnt *b, const GameRay *ray, int kind_lo, int kind_hi, int mode, int *dead) {
    for (int j = 0; j < GAME_MAX_ENTS; j++) {
        GameEnt *t = &g->ents[j];
        if (mode != 2 && !targetable(t)) continue;   /* mode 2 has its own gate: dying and blasted soldiers stop bullets too (SPEC-GAME-086) */
        int part;
        if (mode == 1) {
            if (t->parent >= 0 || (t->kind != GK_CRATE && !(t->kind == GK_SOLDIER && t->state == SO_FALL))) continue;
            GameEnt cr = *t; float pc[3] = { t->pos[0], t->pos[1] + (t->kind == GK_CRATE ? 250 : 300), t->pos[2] };
            part = ent_hit_shape(g, &cr, 7, pc, 700, b->pos, ray);
        } else if (mode == 2) {
            if (!t->active || t->kind != GK_SOLDIER || t->state == SO_DEAD || t->state == SO_FALL) continue;   /* state >= 2 (0x4249e9) */
            part = soldier_hit(t, b->pos, b->vel) ? 0 : -1;
            if (part >= 0 && (t->state == SO_DYING || t->state == SO_BLAST || t->state == SO_BURN)) { *dead = 1; break; }   /* 0x41652f, 0x416546..0x416559: bullet cleared, no kill */
        } else {
            if (t->kind < kind_lo || t->kind > kind_hi) continue;
            part = ent_hit(g, t, b->kind, b->pos, ray);
        }
        if (part >= 0 && projectile_hit(g, t, part, b->kind, (float[3]){ (float)ray->o[0], (float)ray->o[1], (float)ray->o[2] }, b->pos)) {
            *dead = 1;
            if (mode == 2) break;   /* 0x424897 returns at most one soldier per bullet */
        }
    }
}

static void burn_pass(Game *g) {
    int idx = g->burn_slot;
    g->burn_slot = 0;
    if (idx <= 0 || idx >= GAME_LEVEL_ENTS) return;
    float bx = g->ents[idx].pos[0], bz = g->ents[idx].pos[2];
    for (int i = SLOT_SOLDIER_BASE; i < SLOT_SOLDIER_BASE + SLOT_SOLDIER_RING; i++) {
        GameEnt *s = &g->ents[i];
        if (!s->active || s->kind != GK_SOLDIER || s->state == SO_DEAD || s->state == SO_DYING || s->state == SO_BLAST || s->state == SO_BURN) continue;
        double dx = (double)s->pos[0] - bx, dz = (double)s->pos[2] - bz;
        if (!(sqrt(dx * dx + dz * dz) < 600.0f)) continue;
        if (s->state == SO_RIFLE && s->i[2] == 1) { s->kind = GK_NONE; s->active = 0; enemy_sub(g, 1); continue; }
        int fi = g->fire_cursor;
        if (fi < 0 || fi >= GAME_MAX_FIRES) fi = 0;
        g->fire_cursor = fi + 1 > 11 ? 0 : fi + 1;
        GameFire *f = &g->fires[fi];
        f->active = 1; f->w = 0.25f; f->h = 0.50f; f->frame = rnd(g) >> 10;
        fire_track_xz(f, s); f->pos[1] = s->pos[1] + 60.0f;
        s->i[0] = fi;
        s->i[1] = (s->state == SO_AIM || s->state == SO_STRAFE || s->state == SO_RUN) ? (s->i[3] ? 1 : 0) : 2;
        s->i[2] = 0; s->sub = 6; s->state = SO_BURN;
    }
}

static void fire_step(Game *g) {
    for (int i = 0; i < GAME_MAX_FIRES; i++)
        if (g->fires[i].active && ++g->fires[i].frame > 37) g->fires[i].frame = 0;
}

/* the 200 sphere around (0, 800, 0): player hit, projectile freed (SPEC-GAME-085) */
static int proj_sphere(Game *g, const GameEnt *b) {
    float dd = sqrtf((b->pos[0]) * (b->pos[0]) + (b->pos[1] - GAME_PLAYER_Y) * (b->pos[1] - GAME_PLAYER_Y) + (b->pos[2]) * (b->pos[2]));
    if (!(dd < b->f[0])) return 0;
    player_hurt(g, b->hp); return 1;
}

static void update_projectiles(Game *g) {
    static const float P[3] = { 0, GAME_PLAYER_Y, 0 };
    /* the bullet loop (0x4156d2) walks rows 0..79 and runs before the other pools; the rest keep slot order (SPEC-GAME-124) */
    for (int n = 0; n < GAME_MAX_ENTS - GAME_LEVEL_ENTS; n++) {
        int i = n < SLOT_BULLET_ROWS ? SLOT_BULLET_BASE + n : GAME_LEVEL_ENTS + n - SLOT_BULLET_ROWS;
        if (n >= SLOT_BULLET_ROWS && i >= SLOT_BULLET_BASE) i += SLOT_BULLET_ROWS;
        GameEnt *b = &g->ents[i];
        if (!b->active) continue;
        int k = b->kind;
        if (k < GK_EBULLET) continue;
        float a[3] = { b->pos[0], b->pos[1], b->pos[2] };
        if (k == GK_FLARE) { flare_step(g, b); continue; }
        if (k == GK_MISSILE) { if (!b->i[3]) ev(g, EV_FX_SMOKE, a, GK_MISSILE); missile_guide(g, b); }   /* the puff is left behind before the move, so the first one sits at the launcher (0x419C5C) */
        if (k == GK_BOMB) {                                     /* ballistic ordnance: horizontal push f[1] fades 1/tick, fall accelerates 1.5/tick */
            b->pos[0] += b->vel[0] * b->f[1]; b->pos[2] += b->vel[2] * b->f[1]; b->pos[1] += b->vel[1];
            b->vel[1] -= 1.5f; if ((b->f[1] -= 1) < 0) b->f[1] = 0;
        } else {
            if (k == GK_GRENADE) b->vel[1] -= 1;                 /* grenade: gravity first, then the move (SPEC-GAME-085) */
            if (k == GK_MISSILE && b->i[3]) b->i[3] = 0;         /* launch tick: the record shows the muzzle, first move + smoke next tick (SPEC-GAME-125 / WPN-14) */
            else for (int c = 0; c < 3; c++) b->pos[c] += b->vel[c];
        }
        GameRay ray = { { a[0], a[1], a[2] }, { 0 }, k == GK_PSHELL || k == GK_ESHELL ? 400 : 500 };   /* SPEC-GAME-108: velocity before this tick's gravity */
        { const double K = ray.len == 400 ? 0.0025 : 0.002; for (int c = 0; c < 3; c++) ray.d[c] = (float)((double)b->vel[c] * K); }
        if (k != GK_EROCKET && k != GK_MISSILE && k != GK_BOMB && k != GK_GRENADE) b->vel[1] -= 0.16f;
        int dead = 0, is_shell = k == GK_PSHELL || k == GK_ESHELL, is_bullet = k == GK_PBULLET || k == GK_EBULLET;
        int inbox = fabsf(b->pos[0]) < 15000 && fabsf(b->pos[2]) < 15000;
        float gh = inbox ? game_ground_cell(g, b->pos[0], b->pos[2]) : 0;   /* all projectile pools test nearest-cell height inside |x|,|z| < 15000 (derived-2026-11-27-a.md §2) */
        if (k == GK_EROCKET && --b->i[0] <= 0) dead = 1;                    /* expiry clears active and falls through to bounds & terrain checks (0x41bae9, 0x41c654) */
        if (is_shell || is_bullet) {                                        /* pools 0x476E00 & 0x462260: active tested once, bounds/terrain fall through to all passes without stopping on hit */
            if (b->pos[0] < -25000 || b->pos[0] > 25000 || b->pos[2] < -25000 || b->pos[2] > 25000 || b->pos[1] > 10000) dead = 1;   /* strict > (0x417ba6, 0x415815: test ah,0x41) */
            else if (!inbox) { if (b->pos[1] < 0) dead = 1; }
            else if (b->pos[1] < gh) {
                dead = 1;
                float dp[3] = { b->pos[0], gh, b->pos[2] };
                ev(g, EV_FX_DUST, dp, k);
                if (is_shell) {
                    if (fabsf(b->pos[0]) > 400 || fabsf(b->pos[2]) > 400) debris_puffs(g, b->pos, gh);
                    ev(g, EV_FX_EXPLOSION, dp, 0); ev(g, EV_SND_EXMUFFLE, b->pos, 0);   /* stands on the ground cell (0x417D20) */
                    blast_soldiers(g, b->pos, 400);
                }
            }
            proj_pass(g, b, &ray, GK_CH53, GK_CH53, 0, &dead);
            canopy_pass(g, b, &ray, &dead);
            proj_pass(g, b, &ray, 0, 0, 1, &dead);
            if (is_shell || k == GK_EBULLET) {   /* shortcut: the bytes have no owner filter (0x41634c); a player bullet is never within 300 of the player after its first move */
                float dd = sqrtf((b->pos[0] - P[0]) * (b->pos[0] - P[0]) + (b->pos[1] - P[1]) * (b->pos[1] - P[1]) + (b->pos[2] - P[2]) * (b->pos[2] - P[2]));
                if (dd < (is_shell ? 250.0f : b->f[0])) { player_hurt(g, is_shell ? 5 : b->hp); dead = 1; }
            }
            if (b->pos[1] < 750.0f) {
                if (is_bullet) proj_pass(g, b, &ray, 0, 0, 2, &dead);
                proj_pass(g, b, &ray, GK_TANK, GK_TANK, 0, &dead);
                proj_pass(g, b, &ray, GK_APC1, GK_APC3, 0, &dead);
            } else {
                proj_pass(g, b, &ray, GK_JET, GK_JET, 0, &dead);
                proj_pass(g, b, &ray, GK_BOMBER, GK_BOMBER, 0, &dead);
                proj_pass(g, b, &ray, GK_COBRA, GK_COBRA, 0, &dead);
                proj_pass(g, b, &ray, GK_C130, GK_C130, 0, &dead);
            }
        } else if (fabsf(b->pos[0]) > 25000 || fabsf(b->pos[2]) > 25000 || b->pos[1] > 10000) dead = 1;
        else if (!inbox && b->pos[1] < 0) dead = 1;                         /* outside 15000: only y < 0 frees silently (L49). shortcut: for grenades this y < 0 rule is unproven (the grenade pass has no bounds block), upgrade when the grenade pass past 0x41d253 is read */
        else if (k == GK_MISSILE) { dead = missile_hit(g, b, a, gh); }
        else {
            int sphere = k == GK_GRENADE && proj_sphere(g, b);      /* grenade: sphere first, ground only if not freed (0x41d10f); an expired rocket still falls through to the ground */
            if (sphere) dead = 1;
            else if (b->pos[1] < gh) {
                dead = 1;
                if (k == GK_BOMB || k == GK_EROCKET) {                      /* Cobra rockets/Bombs (0x41be90) & APC3 rockets (0x41c8fb): 30 debris rolls when sqrt(x^2+z^2) > 400, before soldier blast (L45) */
                    if (hypotf(b->pos[0], b->pos[2]) > 400) debris_puffs(g, b->pos, gh);
                    bomb_blast(g, b->pos, !(k == GK_EROCKET && b->sub));    /* Cobra/Bomb check horizontal < 300; APC3 checks 3D < 300 below (0x41ce5d) */
                }
                else if (k == GK_GRENADE) { float ep[3] = { b->pos[0], gh, b->pos[2] }; ev(g, EV_FX_EXPLOSION, ep, 0); }   /* lands on the cell height (0x41d24e) */
                else ev(g, EV_FX_DUST, b->pos, k);
            }
            if ((k == GK_EROCKET && b->sub) || (!dead && k >= GK_EBULLET && k <= GK_GRENADE && k != GK_EROCKET && k != GK_GRENADE)) {
                if (proj_sphere(g, b)) dead = 1;
            }
        }
        if (dead) { b->kind = GK_NONE; b->active = 0; }
    }
    burn_pass(g);
    fire_step(g);
}

/* ---------------- step ---------------- */
static void next_level(Game *g) {
    int n = g->level + 1, f = level_file(n);
    static ObhLevel lv;
    if (obh_level_load(f, &lv) < 0) { g->state = GS_END_WON; g->end_state = 2; return; }
    load_level(g, &lv, n);
}

/* shortcut: the measured horizontal drift (s1 starts near (-2.4, +9.7) per tick and decays about 0.98 per tick; the 4 rolls set it) is not modelled, so the terrain sample stays at the hull's x/z and the removal tick can be early; upgrade by porting the speed roll. */
static void turret_step(Game *g) {
    for (int i = 0; i < 12; i++) {
        if (g->turret[i].parent >= 0) { g->turret[i].active = g->ents[g->turret[i].parent].active; continue; }   /* attached: shown while its tank is active, does not move */
        if (!g->turret[i].active) continue;
        if (g->turret[i].pos[1] < 0) { g->turret[i].active = 0; continue; }   /* SPEC-GAME-132: flat ground 0, gone the tick after y first goes below 0 */
        g->turret[i].vel[0] *= 0.98f; g->turret[i].vel[2] *= 0.98f;   /* shortcut: 0.98 from REA, to confirm by the position compare */
        g->turret[i].vel[1] -= TURRET_G;
        for (int a = 0; a < 3; a++) g->turret[i].pos[a] += g->turret[i].vel[a];
    }
}
void game_step(Game *g, const GameInput *in) {
    g->n_events = 0;
    if (g->state >= GS_END_LOST) return;
    if (in->quit) { g->state = GS_END_QUIT; g->end_state = 1; return; }   /* before the pause test: Esc works while paused */
    if (in->pause) g->paused = !g->paused;
    if (g->paused) return;
    if (!in->fire) g->fire_suppressed = 0;
    if (in->loose_toggle) g->loose = !g->loose;
    if (in->invert) { g->invert = !g->invert; g->pitch = -g->pitch; }
    if (in->sound_toggle) g->sound_on = !g->sound_on;
    if (in->cheat_ammo) g->cheat_ammo = !g->cheat_ammo;
    if (in->cheat_shield) g->cheat_shield = !g->cheat_shield;
    if (in->clear_enemy) g->enemy = 0;
    if (g->state == GS_PLAY) player_input(g, in);
    if (fabs((double)g->shake) >= 0.1) { g->view_shake = g->shake; g->shake = (float)((double)g->shake * -0.85); } else g->view_shake = g->shake = 0;   /* 0x403d6b..0x403dac: double 0.1 (0x43a010) & -0.85 (0x43a138) */
    if (g->cheat_shield) g->shield = 100;

    for (int s = 0; s < GAME_LEVEL_ENTS; s++) {                     /* activation countdown before enemy_ai (0x4050F1, SPEC-GAME-004 / FT-32) */
        GameEnt *e = &g->ents[s];
        if (e->kind == GK_NONE || e->kind == GK_BOMBER || e->active || e->delay <= 0) continue;
        if (--e->delay == 0) { e->active = 1; e->state = GU_SPAWN; }
    }
    { static const double WD[4] = { 4.1, 6.0, 9.5, 12.2 };          /* hover wobble phases: 0x401F8F runs after enemy_ai on frame 0 (load_level), so advancing before enemy_ai in game_step gives tick T the exact phase T*WD */
      for (int i = 0; i < 4; i++) g->wob[i] = (float)(g->wob[i] + WD[i]);
      for (int i = 0; i < 4; i++) if (g->wob[i] > 360) g->wob[i] -= 360; }
    enemy_ai(g);
    update_projectiles(g);
    int brass = g->state == GS_PLAY ? fire_shots(g, in) : 0;
    enemy_fire(g);
    if (brass) brass_launch(g);   /* SPEC-GAME-120 / SPEC-ENGINE-081: casing velocity y and 3 spin rolls (0x41F26F.., 0x41F763.., 0x41FEE4..) */
    /* Per-tick clamping (BH2.exe @ 0x4154B7, FX-43) */
    if (g->shield > 100) g->shield = 100; else if (g->shield < 0) g->shield = 0;
    if (g->bullets > 500) g->bullets = 500; else if (g->bullets < 0) g->bullets = 0;
    if (g->shells > 20) g->shells = 20; else if (g->shells < 0) g->shells = 0;
    if (g->missiles > 20) g->missiles = 20; else if (g->missiles < 0) g->missiles = 0;
    if (g->flares > 20) g->flares = 20; else if (g->flares < 0) g->flares = 0;
    rails_reload(g);   /* the original does it while drawing the panel, at the end of the frame (0x40276E) */

    /* Win & lose checks run sequentially on shared countdown 0x447d24 (0x402978..0x402a18, SPEC-GAME-103) */
    int won = g->level != GAME_DEBUG_LEVEL && g->enemy <= 0;
    if (won) {
        if (in->fire) g->fire_suppressed = 1;   /* BH2.exe @ 0x402978..0x40299B: clear held-fire latch ds:0x4478dc on enemy < 0.5 until button release */
        if (!g->win_emitted) { g->win_emitted = 1; ev(g, EV_LEVEL_WON, NULL, g->level); }
        if (--g->countdown <= 0) { next_level(g); won = -1; }
    }
    if (won >= 0) {
        if (g->shield <= 0) {
            g->shield = 0;
            if (--g->countdown <= 0) { g->state = GS_END_LOST; g->end_state = 0; ev(g, EV_GAME_OVER, NULL, 0); }
        }
        if (g->state < GS_END_LOST) {
            if (g->level != GAME_DEBUG_LEVEL && !g->cheat_ammo && !g->bullets && !g->shells && !g->missiles && !g->clip)
                if (g->countdown > 90 && --g->countdown == 90 && g->enemy > 0) g->shield = 0;   /* 0x402070..0x4020cf */
            g->state = g->shield <= 0 ? GS_LOST_COUNT : (won ? GS_WON_COUNT : GS_PLAY);
        }
    }

    turret_step(g);
    if (g->altgun2_spin > 0) { g->altgun2_roll -= 30.0f; g->altgun2_spin--; }
    for (int i = 0; i < GAME_MAX_ENTS; i++) if (g->ents[i].active) g->ents[i].age++;
    g->tick++;
}
