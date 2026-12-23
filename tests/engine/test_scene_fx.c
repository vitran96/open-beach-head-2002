/* VF-04/08/13: eng_scene / eng_events data path without a window. Hull pose copy (FX-30), bullet sprite 45, smoke life 60 ticks,
   missile model 470 + (sub & 1), flare sound = S_MISSILE (FX-43), tank turret fly-off, C130 prop flag (FX-41/33). */
#include "engine/engine.h"
#include <rlgl.h>
#include <raymath.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int last_snd = -1, n_snd;
void __wrap_sfx_play(int s) { last_snd = s; n_snd++; }   /* linked with -Wl,--wrap=sfx_play */

static EngModel M[16]; static EngSprite S[16]; static EngScene sc = { M, 0, 16, S, 0, 16 };
static Game *G;
static void emit(int type, const float *pos, int arg, int slot, float yaw) {
    G->n_events = 1; G->events[0] = (GameEvent){ type, { pos[0], pos[1], pos[2] }, arg, slot, yaw }; eng_events(G);
}
static void tick(void) { G->n_events = 0; eng_events(G); }
static int smoke_live(void) { eng_scene(G, &sc); int n = 0; for (int i = 0; i < sc.ns; i++) n += S[i].kind == FX_SMOKE; return n; }

int main(void) {
    G = calloc(1, sizeof *G);
    /* FX-30: add_model copies hull pitch / roll and the gun pitch */
    G->ents[0x25] = (GameEnt){ .kind = GK_TANK, .active = 1, .slot = 0x25, .pitch = 7, .roll = 9, .gun_pitch = -20, .turret_yaw = 33 };
    eng_scene(G, &sc);
    CHECK(sc.nm >= 1 && M[0].slot == 0x25 && M[0].pitch == 7 && M[0].roll == 9 && M[0].gun_pitch == -20 && M[0].yaw2 == 33 && !M[0].bare);
    G->ents[0x25].state = GU_WRECK; eng_scene(G, &sc); CHECK(M[0].bare == 1);      /* wreck: hull only */
    G->ents[0x25].kind = GK_NONE;

    /* FX-41/33: a crashing C130 (GU_DEAD_FALL, HP <= 0) is drawn with its props; instant kills remove the entity (no model) */
    G->ents[0xD2] = (GameEnt){ .kind = GK_C130, .active = 1, .slot = 0xD2, .state = GU_DEAD_FALL, .pos = { 0, 1000, 0 } };
    eng_scene(G, &sc); CHECK(sc.nm == 1 && M[0].slot == 0xD2 && M[0].bare == 0);
    G->ents[0xD2].kind = GK_NONE; eng_scene(G, &sc); CHECK(sc.nm == 0);

    /* FX-43: player bullet sprite 45, missile model 470 + (sub & 1) */
    G->ents[0x2f0] = (GameEnt){ .kind = GK_PBULLET, .active = 1, .slot = -1, .pos = { 1, 2, 3 } };
    eng_scene(G, &sc); CHECK(sc.ns == 1 && S[0].kind == FX_TRACER && S[0].size == 45);
    G->ents[0x2f0].kind = GK_NONE;
    for (int sub = 0; sub < 4; sub++) {
        G->ents[0x2f1] = (GameEnt){ .kind = GK_MISSILE, .active = 1, .slot = -1, .sub = (unsigned char)sub };
        eng_scene(G, &sc); CHECK(sc.nm == 1 && M[0].slot == 470 + (sub & 1));
    }
    G->ents[0x2f1].kind = GK_NONE;

    /* FX-43: smoke lives exactly 60 ticks */
    float o[3] = { 0, 500, 0 };
    emit(EV_FX_SMOKE, o, GK_JET, 0, 0);
    CHECK(smoke_live() == 1);
    for (int k = 1; k < 60; k++) { tick(); CHECK(smoke_live() == 1); }
    tick(); CHECK(smoke_live() == 0);

    /* SPEC-ENGINE-080: a ground-impact puff moves and fades once per tick: first update at spawn, x += vx, y += vy + 3, v *= (.75, .85, .75), alpha -= .02, gone after 50 updates */
    { void eng_fx_reset(void); eng_fx_reset();
      G->n_events = 1; G->events[0] = (GameEvent){ EV_FX_PUFF, { 10, 100, 20 }, 0, -1, 0, { 8, 40, -4 } }; eng_events(G);
      eng_scene(G, &sc); int n = 0, k = -1; for (int i = 0; i < sc.ns; i++) if (S[i].kind == FX_SMOKEB) { n++; k = i; }
      CHECK(n == 1 && S[k].size == 400 && fabsf(S[k].x - 18) < 1e-4f && fabsf(S[k].y - 143) < 1e-4f && fabsf(S[k].z - 16) < 1e-4f && fabsf(S[k].alpha - 0.98f) < 1e-5f);
      tick(); eng_scene(G, &sc); for (int i = 0; i < sc.ns; i++) if (S[i].kind == FX_SMOKEB) k = i;
      CHECK(fabsf(S[k].x - 24) < 1e-4f && fabsf(S[k].y - (143 + 34 + 3)) < 1e-3f && fabsf(S[k].alpha - 0.96f) < 1e-5f);
      for (int t = 2; t < 50; t++) { tick(); CHECK(eng_puffs_live() == 1); }
      tick(); CHECK(eng_puffs_live() == 0); }

    /* SPEC-ENGINE-081: a casing is drawn at its launch point the tick it spawns, then: free below 720, v.xz *= 0.97, vy -= 1, move, angles += spin (persisting per slot) */
    { void eng_fx_reset(void); eng_fx_reset();
      G->n_events = 1; G->events[0] = (GameEvent){ EV_FX_BRASS, { 0, 810, -45 }, 0, -1, 0, { 4, 3, 2 }, { 5, -6, 7 } }; eng_events(G);
      eng_scene(G, &sc); CHECK(sc.nm == 1 && M[0].slot == 29 && M[0].y == 810 && M[0].pitch == 0);
      tick(); eng_scene(G, &sc);
      CHECK(fabsf(M[0].x - 4 * 0.97f) < 1e-4f && fabsf(M[0].y - (810 + 3 - 1)) < 1e-4f && fabsf(M[0].z - (-45 + 2 * 0.97f)) < 1e-4f && M[0].pitch == 5 && M[0].yaw == -6 && M[0].roll == 7);
      for (int k = 0; k < 400; k++) tick();
      eng_scene(G, &sc); CHECK(sc.nm == 0); }

    /* SPEC-ENGINE-094: aircraft smoke starts at 160 (jet 240) and grows 6 per tick; SPEC-ENGINE-097: each puff takes the next ring row */
    { void eng_fx_reset(void); eng_fx_reset(); emit(EV_FX_SMOKE, o, GK_JET, 0, 0); emit(EV_FX_SMOKE, o, GK_COBRA, 0, 0); eng_scene(G, &sc);
      CHECK(sc.ns == 2 && S[0].size == 252 && S[1].size == 166 && S[0].row == 0 && S[1].row == 1); eng_fx_reset(); }

    /* FX-43: flare sound plays the missile launch sample */
    n_snd = 0; emit(EV_SND_FLARE, o, 0, 0, 0);
    CHECK(n_snd == 1 && last_snd == S_MISSILE);

    /* FX-33 / P3-02a: tank kill spawns ExplodeF 800 (16 frames 0..15, NOT ExplodeV 260) + flying turret (vy 40, -3 gravity/tick, 0.98 x/z drag) */
    float tp[3] = { 100, 3000, 200 };
    G->n_events = 2; G->events[0] = (GameEvent){ EV_FX_SPARK, { 100, 3000, 200 }, 800 }; G->events[1] = (GameEvent){ EV_FX_DEBRIS, { 100, 3000, 200 }, GK_TANK, 55, 30 }; eng_events(G);
    eng_scene(G, &sc);
    CHECK(sc.nm == 1 && M[0].slot == 55 && M[0].yaw == 30 && M[0].gun_pitch == -20 && M[0].y == 3000);
    CHECK(sc.ns == 1 && S[0].kind == FX_EXPLODE_F && S[0].size == 800 && S[0].frame == 0);
    tick(); eng_scene(G, &sc);                                                /* SPEC-ENGINE-091: drawn where it was before the step */
    CHECK(sc.nm == 1 && fabsf(M[0].y - 3000) < 1e-3f && fabsf(M[0].x - 100) <= 16 && fabsf(M[0].z - 200) <= 16);
    CHECK(sc.ns == 1 && S[0].kind == FX_EXPLODE_F && S[0].frame == 1);
    tick(); eng_scene(G, &sc); CHECK(fabsf(M[0].y - 3037) < 1e-3f);
    for (int k = 2; k < 15; k++) tick();
    eng_scene(G, &sc); CHECK(sc.ns == 1 && S[0].kind == FX_EXPLODE_F && S[0].frame == 15);
    tick(); eng_scene(G, &sc); CHECK(sc.ns == 0);

    /* P1-03c: detached g->turret[k] supplies seeded velocity and SPEC-GAME-132 pitch/roll rates */
    eng_fx_reset(); *G = (Game){ 0 };
    G->turret[6].parent = -1;
    G->turret[6].vel[0] = 12.5f; G->turret[6].vel[1] = 40.0f; G->turret[6].vel[2] = -8.25f;
    G->turret[6].prate = 1.25f; G->turret[6].rrate = -0.75f;
    emit(EV_FX_DEBRIS, tp, GK_TANK, 55, 30);
    tick(); tick(); eng_scene(G, &sc);                                        /* position of step 1, angles of step 2 */
    CHECK(sc.nm == 1 && fabsf(M[0].x - 112.25f) < 1e-3f && fabsf(M[0].y - 3037.0f) < 1e-3f && fabsf(M[0].z - 191.915f) < 1e-3f);
    CHECK(fabsf(M[0].pitch - 2.5f) < 1e-4f && fabsf(M[0].roll + 1.5f) < 1e-4f);
    for (int k = 1; k < 59; k++) tick();
    eng_scene(G, &sc); CHECK(sc.nm == 1 && fabsf(M[0].y - 50.0f) < 1e-2f);
    tick(); eng_scene(G, &sc); CHECK(sc.nm == 0);

    /* F9-burn: eng_soldier_frame for SO_BURN / SO_DEAD sub=6 vs sub=0, and FX_FIRE sprite emission */
    void eng_fx_reset(void);
    eng_fx_reset();
    GameEnt sol = { .kind = GK_SOLDIER, .active = 1, .state = SO_BURN, .anim = 247, .sub = 6 };
    CHECK(eng_soldier_frame(&sol) == 247);
    sol.state = SO_DEAD; sol.anim = 254; sol.sub = 6; CHECK(eng_soldier_frame(&sol) == 254);
    sol.sub = 0; CHECK(eng_soldier_frame(&sol) == 176);

    *G = (Game){ 0 };
    G->fires[0] = (GameFire){ .active = 1, .frame = 12, .pos = { 100, 200, 300 }, .w = 0.25f, .h = 0.50f };
    eng_scene(G, &sc);
    CHECK(sc.ns == 1 && S[0].kind == FX_FIRE && S[0].size == 70 && S[0].size_y == 180 && S[0].y == 200 && S[0].frame == 11);   /* SPEC-ENGINE-103: the picture before the counter's step */
    G->fires[0].h = 0.10f;
    eng_scene(G, &sc);
    CHECK(sc.ns == 1 && S[0].size == 70 && fabsf(S[0].size_y - 36) < 1e-4f && S[0].y == 200);

    /* VIS-22: independent GAME OVER / NEXT LEVEL banner flags */
    *G = (Game){ .level = 1, .state = GS_PLAY, .enemy = 10, .shield = 100 };
    CHECK(eng_banners(G) == 0);
    G->enemy = 0; CHECK(eng_banners(G) == HUD_BANNER_WON);
    G->shield = 0; CHECK(eng_banners(G) == (HUD_BANNER_WON | HUD_BANNER_LOST));
    G->enemy = 10; CHECK(eng_banners(G) == HUD_BANNER_LOST);
    G->level = GAME_DEBUG_LEVEL; G->enemy = 0; G->shield = 100; CHECK(eng_banners(G) == 0);
    G->shield = 0; CHECK(eng_banners(G) == HUD_BANNER_LOST);

    /* W2-C7a (SPEC-ENGINE-092): mode-5 crosshair ring blend dst' = src + dst * (1 - src) over bright and dark backgrounds */
    void gfx_blend_factors(int d3d_mode, int *src, int *dst);
    Color gfx_blend_eval(int d3d_mode, Color src, Color dst);
    { int sf = 0, df = 0; gfx_blend_factors(5, &sf, &df);
      CHECK(sf == RL_ONE && df == RL_ONE_MINUS_SRC_COLOR);
      Color ring = { 255, 0, 32, 255 }, mid = { 128, 0, 16, 255 }, bright = { 240, 240, 240, 255 }, dark = { 20, 20, 20, 255 };
      Color ob = gfx_blend_eval(5, ring, bright), od = gfx_blend_eval(5, ring, dark), om = gfx_blend_eval(5, mid, bright);
      CHECK(ob.r == 255 && ob.g == 240 && ob.b == 242);
      CHECK(od.r == 255 && od.g == 20 && od.b == 49);
      CHECK(om.r == 248 && om.g == 240 && om.b == 241); }

    /* W2-C7c (SPEC-ENGINE-094): SMOKEBLACK mode-2 subtractive blend dst' = dst * (1 - SmokeW * row.alpha), 6 fire streaks at 4 ground-hit sites, 0 on shatter */
    { void eng_fx_reset(void);
      int sf = 0, df = 0; gfx_blend_factors(2, &sf, &df);
      CHECK(sf == RL_ZERO && df == RL_ONE_MINUS_SRC_COLOR);
      Color sub = gfx_blend_eval(2, (Color){ 100, 100, 100, 255 }, (Color){ 200, 160, 120, 255 });
      CHECK(sub.r == 122 && sub.g == 97 && sub.b == 73);
      eng_fx_reset(); *G = (Game){ 0 };
      emit(EV_FX_DEBRIS, (float[3]){ 600, 0, 600 }, GK_APC1, 73, 0);
      CHECK(eng_puffs_live() == 0); }

    /* VIS-20: DirtHit alpha 0.5 day / 0.25 night through sprite_tint */
    { Color td = sprite_tint(FX_DIRT, 0), tn = sprite_tint(FX_DIRT, 1);
      CHECK(td.r == 128 && td.g == 128 && td.b == 128 && tn.r == 64 && tn.g == 64 && tn.b == 64); }

    /* P3-02c (KG 82a): parented GK_CRATE swings under its carrier (Parachute 294) via game_ent_pos; unparented stays level */
    *G = (Game){ 0 };
    G->ents[0x1c6] = (GameEnt){ .kind = GK_CRATE, .active = 1, .slot = -1, .sub = 2, .parent = 0, .pos = { 10, 500, 20 }, .pitch = 30, .roll = 90 };
    G->carrier[0].active = 1; G->carrier[0].pos[0] = 10; G->carrier[0].pos[1] = 750; G->carrier[0].pos[2] = 20; G->carrier[0].pitch = 30; G->carrier[0].yaw = 90;
    eng_scene(G, &sc);
    CHECK(sc.nm == 2 && M[1].slot == 294 && M[1].y == 750 && M[1].yaw == 90 && M[1].pitch == 30 && M[1].roll == 0);
    CHECK(M[0].slot == 462 && fabsf(M[0].x - (10 - 125)) < 1e-3f && fabsf(M[0].y - (500 + 250 - 250 * cosf(30 * 3.14159265f / 180))) < 1e-3f && M[0].yaw == 90 && M[0].pitch == 30 && M[0].roll == 0);
    /* SPEC-ENGINE-105: a thrown soldier carries its roll, others none */
    G->ents[0x166] = (GameEnt){ .kind = GK_SOLDIER, .active = 1, .state = SO_BLAST, .parent = -1, .roll = 40 }; eng_scene(G, &sc); CHECK(S[0].roll == 40);
    G->ents[0x166].state = SO_WALK; eng_scene(G, &sc); CHECK(S[0].roll == 0); G->ents[0x166].active = 0;
    G->ents[0x1c6].parent = -1; G->carrier[0].active = 0;
    eng_scene(G, &sc);
    CHECK(sc.nm == 1 && M[0].slot == 462 && M[0].x == 10 && M[0].y == 500 && M[0].z == 20 && M[0].yaw == 0);

    /* W2-SRC-3 (VIS-12, SPEC-ENGINE-094): missile SMOKEWHITE 0x449700 grows +3/tick from 40, drops y -= 2/tick, alpha 1 - 0.016 (day) / 0.25 - 0.004 (night) */
    { void eng_fx_reset(void); eng_fx_reset(); *G = (Game){ 0 };
      G->lv.daytime = 1;
      emit(EV_FX_SMOKE, (float[3]){ 10, 200, 30 }, GK_MISSILE, -1, 0);
      eng_scene(G, &sc);
      CHECK(sc.ns == 1 && S[0].kind == FX_SMOKE && fabsf(S[0].y - 198) < 1e-4f && fabsf(S[0].size - 43) < 1e-4f && fabsf(S[0].alpha - 0.984f) < 1e-4f);
      eng_fx_reset(); G->lv.daytime = 0;
      emit(EV_FX_SMOKE, (float[3]){ 10, 200, 30 }, GK_MISSILE, -1, 0);
      eng_scene(G, &sc);
      CHECK(sc.ns == 1 && S[0].kind == FX_SMOKE && fabsf(S[0].y - 198) < 1e-4f && fabsf(S[0].size - 43) < 1e-4f && fabsf(S[0].alpha - 0.246f) < 1e-4f); }
    /* WPN-20 (SPEC-ENGINE-077): slot 24 +Z recoil 72 moves muzzle closer to eye so it projects larger and lower than 0 */
    { Matrix gfx_weapon_matrix(const EngView *v, const ObhGeom *geom, int slot);
      ObhObject objs[25] = { 0 }; objs[24] = (ObhObject){ .used = 1, .link = 19, .instance = -1 };
      ObhGeom geom = { .objects = objs, .n_objects = 25 };
      EngView v0 = { .weapon = 1, .cannon_recoil = 0 }, v1 = { .weapon = 1, .cannon_recoil = 72 };
      Vector3 muzzle = { 0, -10, -120 };
      Vector3 p0 = Vector3Transform(muzzle, gfx_weapon_matrix(&v0, &geom, 24));
      Vector3 p1 = Vector3Transform(muzzle, gfx_weapon_matrix(&v1, &geom, 24));
      float d0 = -p0.z, d1 = -p1.z;
      CHECK(d0 > 0 && d1 > 0 && d1 < d0 && (p1.y - 800) / d1 < (p0.y - 800) / d0); }
    /* VIS-13 (SPEC-ENGINE-091): gfx_shatter_plan splits compiled commands (pre_cmds + polygon) at chunk 20 (APC) and 40 (air) */
    { int gfx_shatter_plan(const ObhGeom *geom, int slot, int chunk, int *out_counts, int max_pieces); ObhPoly wheel = { .type = 1, .n = 14 };   /* a wheel disc (more than 8 corners) is kept */
      ObhObject one = { .used = 1, .link = -1, .instance = -1, .copy = -1, .n_poly = 1 }; ObhGeom wg = { .objects = &one, .n_objects = 1, .polys = &wheel, .n_polys = 1 }; int c1[1] = { 0 };
      CHECK(gfx_shatter_plan(&wg, 0, 20, c1, 1) == 1 && c1[0] == 1); }
    { int gfx_shatter_plan(const ObhGeom *geom, int slot, int chunk, int *out_counts, int max_pieces);
      ObhPoly polys[45]; memset(polys, 0, sizeof polys);
      for (int i = 0; i < 45; i++) { polys[i].type = 1; polys[i].n = 3; polys[i].pre_cmds = (i % 10 == 0) ? 1 : 0; }
      ObhObject obj = { .used = 1, .link = -1, .instance = -1, .copy = -1, .first_poly = 0, .n_poly = 45 };
      ObhGeom geom = { .objects = &obj, .n_objects = 1, .polys = polys, .n_polys = 45 };
      int cnt20[16] = { 0 }, np20 = gfx_shatter_plan(&geom, 0, 20, cnt20, 16);
      int cnt40[16] = { 0 }, np40 = gfx_shatter_plan(&geom, 0, 40, cnt40, 16);
      CHECK(np20 == 3 && cnt20[0] == 18 && cnt20[1] == 18 && cnt20[2] == 9);
      CHECK(np40 == 2 && cnt40[0] == 36 && cnt40[1] == 9); }
    /* SPEC-ENGINE-096: one far-to-near list, buckets of 4; same bucket = pool order then age; soldiers are not in it */
    { typedef struct { int i, bucket, rank; } Ord; int gfx_effect_order(const float eye[3], const float dir[3], const EngSprite *sp, int n, const Ord **out);
      const float eye[3] = { 0 }, dir[3] = { 0, 0, -1 }; const Ord *o;
      EngSprite q[] = { { .kind = FX_SMOKEB, .z = -100 }, { .kind = FX_FIRE, .z = -900 }, { .kind = FX_SOLDIER, .z = -500 }, { .kind = FX_EXPLODE_F, .z = -401 }, { .kind = FX_EXPLODE_V, .z = -400 },
                        { .kind = FX_EXPLODE_F, .z = -402 }, { .kind = FX_BLOOD, .z = 50 } };
      static const int want[] = { 1, 4, 3, 5, 0 };
      CHECK(gfx_effect_order(eye, dir, q, 7, &o) == 5);
      for (int i = 0; i < 5; i++) CHECK(o[i].i == want[i]); }
    free(G); puts("scene fx ok"); return 0;
}
