/* Game events -> sound + effect sprites; Game entities -> draw lists (guessed slot mappings are marked). */
#include "engine.h"
#include "tune.h"
#include <math.h>
#include <string.h>
#include <raylib.h>

extern void gfx_set_altgun2_roll(float roll);   /* ponytail: set via eng_scene rather than widening EngView in engine.h/main.c */

/* rand>>12 -> offset from S_METALBIG: Metalbig, Metalbig, Metalshort, Metalshort, Ricocht1..3 (0x21 also loads Ricocht3.wav) */
static const unsigned char ARMOUR_PICK[8] = { 0, 0, 1, 1, 2, 3, 4, 4 };
int eng_armour_sound(int arg) { return S_METALBIG + ARMOUR_PICK[arg & 7]; }

#define NFX 256
static struct { int kind, born, life, frames, row; float p[3], size; } FX[NFX];
static int now, nextfx;
enum { RING_SPARK, RING_MUZZLE, RING_V, RING_A, RING_DIRT, RING_BLOOD, NRING };   /* row cursors of the effect pools: used, then advanced (0x43B058, 0x44787C ...) */
static const unsigned char RING_FIRST[NRING] = { [RING_MUZZLE] = 8 }, RING_LEN[NRING] = { 8, 8, 8, 8, 8, 4 };
static int ring_at[NRING];

/* Ground-impact black smoke (SPEC-ENGINE-080): 36-row ring (rows 120..155 of 0x447D40), each row moves and fades once per tick, 50 ticks. */
#define NPUFF 36
static struct { int live, age; float p[3], v[3], alpha; } PF[NPUFF];
static int nextpf;
static void puff_step(int i) {
    PF[i].p[0] += PF[i].v[0]; PF[i].p[1] += PF[i].v[1] + 3.0f; PF[i].p[2] += PF[i].v[2];
    PF[i].v[0] = (float)(PF[i].v[0] * 0.75); PF[i].v[1] = (float)(PF[i].v[1] * 0.85); PF[i].v[2] = (float)(PF[i].v[2] * 0.75);
    PF[i].alpha = (float)(PF[i].alpha - 0.02);
    if (++PF[i].age > 50) PF[i].live = 0;
}
int eng_puffs_live(void) { int n = 0; for (int i = 0; i < NPUFF; i++) n += PF[i].live; return n; }

/* Brass casings (SPEC-ENGINE-072): 6 MG models (29..34 / 0x1D..0x22) + 2 pistol models (35..36 / 0x23..0x24). */
#define NBRASS 8
static struct { int live, pistol; float p[3], v[3], rot[3], spin[3]; } BR[NBRASS];   /* rot persists per slot across casings, as the entity's angles do (0x4034DB) */
static int nextbr, nextpbr;

/* Intact blown-off tank turrets (0x31..0x3C, SPEC-GAME-015 / 132): seeded velocity + pitch/roll rates from g->turret[]. */
#define NTURRET 8
static struct { int live, slot; float p[3], drawn[3], v[3], yaw, pitch, roll, prate, rrate; } TU[NTURRET];   /* drawn: position before the last step, as the shatter pieces */
static int nexttu;

/* Smoke pools (SPEC-ENGINE-094): 0..119 missile exhaust 0x449700, 120..239 aircraft smoke 0x447D40[0..119], 60 ticks. */
#define NSMOKE 120
static struct { int live, age, missile; float p[3], size, grow, alpha, da, dy; } SM[NSMOKE * 2];
static int nextsm[2];
static void smoke_step(int i) {
    SM[i].p[1] += SM[i].dy; SM[i].size += SM[i].grow; SM[i].alpha -= SM[i].da;
    if (++SM[i].age > 60) SM[i].live = 0;
}

void eng_fx_reset(void) { memset(FX, 0, sizeof FX); memset(BR, 0, sizeof BR); memset(TU, 0, sizeof TU); memset(PF, 0, sizeof PF); memset(SM, 0, sizeof SM); nextpf = 0; nextsm[0] = nextsm[1] = 0; memset(ring_at, 0, sizeof ring_at); now = 0; }

static void brass_one(int i) {                 /* 0x422EC4 (MG) / 0x423007 (pistol): freed below 720 before moving, then drag, gravity, move; angles += spin (0x4034DB) */
    if (BR[i].p[1] < 720) { BR[i].live = 0; return; }
    float drag = BR[i].pistol ? 0.99f : 0.97f;
    BR[i].v[0] *= drag; BR[i].v[2] *= drag; BR[i].v[1] -= 1;
    for (int a = 0; a < 3; a++) { BR[i].p[a] += BR[i].v[a]; BR[i].rot[a] += BR[i].spin[a]; }
}
/* The game event carries the launch (position, velocity, spin rates: SPEC-GAME-120, SPEC-ENGINE-081). No first update at spawn: the pair at t14 (b5-fire-altgun) matches the original to the pixel only without it. */
static void brass(const GameEvent *e) {
    int pistol = e->arg != 0, i = pistol ? 6 + (nextpbr++ & 1) : (nextbr++ % 6);
    BR[i].live = 1; BR[i].pistol = pistol;
    memcpy(BR[i].p, e->pos, sizeof BR[i].p); memcpy(BR[i].v, e->vel, sizeof BR[i].v); memcpy(BR[i].spin, e->aux, sizeof BR[i].spin);
}
static void brass_step(void) {
    for (int i = 0; i < NBRASS; i++) if (BR[i].live) brass_one(i);
    for (int i = 0; i < NTURRET; i++) {
        if (!TU[i].live) continue;
        if (TU[i].p[1] < 0) { TU[i].live = 0; continue; }
        memcpy(TU[i].drawn, TU[i].p, sizeof TU[i].drawn);
        TU[i].v[0] *= 0.98f; TU[i].v[2] *= 0.98f;
        TU[i].v[1] -= 3.0f;
        for (int a = 0; a < 3; a++) TU[i].p[a] += TU[i].v[a];
        TU[i].pitch += TU[i].prate; TU[i].roll += TU[i].rrate;
    }
}

static void spawn(int kind, int ring, const float *p, float size, int frames) {   /* one frame per tick */
    int i = nextfx++ % NFX;
    FX[i].kind = kind; FX[i].born = now; FX[i].frames = frames; FX[i].size = size;
    FX[i].row = RING_FIRST[ring] + ring_at[ring]++ % RING_LEN[ring];
    memcpy(FX[i].p, p, sizeof FX[i].p);
}

void eng_events(const Game *g) {
    now++; gfx_shatter_step(); brass_step();
    for (int i = 0; i < NPUFF; i++) if (PF[i].live) puff_step(i);
    for (int i = 0; i < NSMOKE * 2; i++) if (SM[i].live) smoke_step(i);
    for (int i = 0; i < g->n_events; i++) {
        const GameEvent *e = &g->events[i];
        switch (e->type) {
        case EV_SND_MG: sfx_play(e->arg ? S_MACHINEGUN : S_ANTIAIR); break;          /* twin gun = AntiAir; AltGun/AltGun2 = MachineGun (0x41efa0 / 0x41f499 / 0x41f98b) */
        case EV_SND_ARMOUR: sfx_play(S_METALBIG + ARMOUR_PICK[e->arg & 7]); break;   /* S_METALBIG..S_RICOCHT4 are consecutive */
        case EV_SND_CANNONFAR: sfx_play(S_CANNONFAR); break;
        case EV_SND_PISTOL: sfx_play(S_PISTOL); break;
        case EV_SND_CANNON: sfx_play(S_CANNONCLOSE); break;
        case EV_SND_MISSILE: sfx_play(S_MISSILE); break;
        case EV_SND_RIFLE: sfx_play(S_RIFLE); break;
        case EV_SND_EXCLOSE: sfx_play(S_EXCLOSE); break;
        case EV_SND_EXFAR: sfx_play(S_EXFAR); break;
        case EV_SND_EXMUFFLE: sfx_play(S_EXMUFFLE); break;
        case EV_SND_FLARE: sfx_play(S_MISSILE); break;
        case EV_SND_HITPLAYER: sfx_play(S_EXHIT); break;
        case EV_SND_CRASH: sfx_crash(e->pos[2]); break;
        case EV_SND_PRIZE: sfx_play(S_PRIZE); break;
        case EV_SND_SOLDEAD: sfx_play(S_SOLDEAD1 + (e->arg & 3)); break;
        /* sizes = quad size x scale from BH2.exe (SPEC-ENGINE-040); one frame per tick */
        case EV_FX_EXPLOSION:
            if (e->arg) { spawn(FX_EXPLODE_A, RING_A, e->pos, 1600, 32);   /* unit destroyed: ExplodeA, 400 x 4.0 */
                          gfx_shatter(e->slot, e->pos, e->aux[0], e->yaw, e->aux[1], 40, g->shatter, g->shatter_n); }   /* aircraft: chunks of 40 records */
            else spawn(FX_EXPLODE_V, RING_V, e->pos, 800, 12);   /* ground impact: ExplodeV (stands on the ground, 800 tall), 12 frames */
            break;
        case EV_FX_SMOKE: {   /* SMOKEWHITE 0x449700 (missile) / 0x447D40[0..119] (aircraft), SPEC-ENGINE-094 */
            int m = e->arg == GK_MISSILE, i = (m ? 0 : NSMOKE) + (nextsm[m]++ % NSMOKE);
            int day = g->lv.daytime || !m;
            SM[i].live = 1; SM[i].age = 0; SM[i].missile = m;
            memcpy(SM[i].p, e->pos, sizeof SM[i].p);
            SM[i].size = m ? 40.0f : e->arg == GK_JET ? 240.0f : 160.0f; SM[i].grow = m ? 3.0f : 6.0f; SM[i].dy = m ? -2.0f : 0.0f;
            SM[i].alpha = day ? 1.0f : 0.25f; SM[i].da = day ? 0.016f : 0.004f;
            smoke_step(i);
            break; }
        case EV_FX_DUST: spawn(FX_DIRT, RING_DIRT, e->pos, 160, 10); break;          /* DirtHit 80 x 100 x 2.0, 10 frames, bottom-anchored */
        case EV_FX_MUZZLE:                                                   /* ExplodeF quad, size = arg (30 gun, 120 cannon, 50 pistol, 400 tank), 4 active post-tick frames */
            if (e->arg) spawn(FX_EXPLODE_F, RING_MUZZLE, e->pos, e->arg < 400 ? e->arg * g->flash_pct / 100 : e->arg, 4);   /* comfort scale on the player's flashes only (SPEC-GAME-072) */
            else spawn(FX_EXPLODE_F, RING_MUZZLE, e->pos, 60, 4);                    /* soldier rifle (0x411FBE) */
            break;
        case EV_FX_SPARK: spawn(FX_EXPLODE_F, RING_SPARK, e->pos, e->arg, 16); break;   /* ExplodeF spark 0x477740[0..7], 16 frames (FX-33) */
        case EV_FX_PUFF: { int i = nextpf; nextpf = (nextpf + 1) % NPUFF;            /* the spawn tick already runs the row's first update (spawn precedes the 0x421D18 loop) */
                           PF[i].live = 1; PF[i].age = 0; PF[i].alpha = 1; memcpy(PF[i].p, e->pos, sizeof PF[i].p); memcpy(PF[i].v, e->vel, sizeof PF[i].v);
                           puff_step(i); break; }
        case EV_FX_BRASS: brass(e); break;
        case EV_FX_BLOOD: spawn(FX_BLOOD, RING_BLOOD, e->pos, 100, 10); break;      /* Blood 200 x 0.5 */
        case EV_FX_DEBRIS:                                                           /* ground unit: 20 pieces for APCs; Tank turret blows off intact */
                           if (e->arg != GK_TANK && (fabsf(e->pos[0]) > 400 || fabsf(e->pos[2]) > 400))   /* 0x4237F2: the ExplodeA fireball only beyond 400 (SPEC-ENGINE-091) */
                               spawn(FX_EXPLODE_A, RING_A, e->pos, 1600, 32);
                           if (e->arg == GK_TANK) {
                               int ti = nexttu++ % NTURRET, k = e->slot - 0x31;
                               TU[ti].live = 1; TU[ti].slot = e->slot; TU[ti].yaw = e->yaw; memcpy(TU[ti].drawn, e->pos, sizeof TU[ti].drawn);
                               if (k >= 0 && k < 12 && g->turret[k].parent < 0) {
                                   memcpy(TU[ti].p, g->turret[k].active ? g->turret[k].pos : e->pos, sizeof TU[ti].p);
                                   memcpy(TU[ti].v, g->turret[k].vel, sizeof TU[ti].v);
                                   TU[ti].prate = g->turret[k].prate; TU[ti].rrate = g->turret[k].rrate;
                                   TU[ti].pitch = g->turret[k].active ? TU[ti].prate : 0;
                                   TU[ti].roll  = g->turret[k].active ? TU[ti].rrate : 0;
                               } else {
                                   TU[ti].pitch = TU[ti].roll = 0;
                                   memcpy(TU[ti].p, e->pos, sizeof TU[ti].p);
                                   TU[ti].v[0] = 0; TU[ti].v[1] = 40; TU[ti].v[2] = 0;
                                   TU[ti].prate = TU[ti].rrate = 0;
                               }
                           } else gfx_shatter(e->slot, e->pos, e->aux[0], e->yaw, e->aux[1], 20, g->shatter, g->shatter_n);
                           break;
        default: break;
        }
    }
}

void eng_loops(const Game *g) {                 /* SPEC-ENGINE-033: nearest active member, Chebyshev distance */
    float d[7]; for (int i = 0; i < 7; i++) d[i] = -1;
    for (int i = 0; i < GAME_LEVEL_ENTS; i++) {
        const GameEnt *e = &g->ents[i];
        if (!e->active) continue;
        int grp;
        switch (e->kind) {
        case GK_TANK: grp = 0; break; case GK_APC1: case GK_APC2: case GK_APC3: grp = 1; break;
        case GK_JET: grp = 2; break; case GK_BOMBER: grp = 3; break; case GK_COBRA: grp = 4; break;
        case GK_CH53: grp = 5; break; case GK_C130: grp = 6; break; default: continue;
        }
        if (grp < 2 && (e->state == 0 || e->state == GU_WRECK)) continue;
        float c = fmaxf(fabsf(e->pos[0]), fabsf(e->pos[2]));
        if (d[grp] < 0 || c < d[grp]) d[grp] = c;
    }
    for (int i = 0; i < 7; i++) sfx_loop(i, d[i]);
}


/* Soldier sprite frame = the original's per-soldier counter, which indexes the two Film strips as one 306-frame sheet
   (strip 0 = 0..206, strip 1 = 207..305). Counter values per state were read from the handlers (SPEC-ENGINE-010a);
   our coarse states map onto them, one frame per tick. */
int eng_soldier_frame(const GameEnt *e) {
    switch (e->state) {
    case SO_FALL: return 230;                                    /* hanging under the parachute */
    case SO_LAND: { int k = 10 - e->timer; return 231 + (k < 0 ? 0 : k > 8 ? 8 : k); }                /* touch-down 231..239, one frame per tick, the last held */
    case SO_CHOOSE: case SO_FAR: case SO_WALK: case SO_NEAR: case SO_IDLE: case SO_RIFLE: case SO_CROUCH:
    case SO_AIM: case SO_STRAFE: case SO_RUN: case SO_RECOVER: case SO_GRENADE:
        return e->anim;                                          /* the AI keeps the counter: walk and rest loop 79..92, stand fire 125..137, crouch 118..124..118 */
    case SO_BURN:
    case SO_BLAST: return e->anim;                              /* thrown by a blast: the counter itself, 138..145, 146..153, 154..161, 222..229 or 270..274 */
    case SO_DEAD: if (e->sub == 6) return e->anim;
    /* fall through */
    case SO_DYING: { static const int start[6] = { 162, 177, 192, 207, 240, 255 };   /* orig 0x3D..0x3F random, 0x40 (rifle hold), 0x41 (strafe / run A), 0x42 (B) */
        return start[e->sub < 0 || e->sub > 5 ? 0 : e->sub] + (e->state == SO_DEAD ? 14 : 14 - e->timer); }   /* 14 frames, then final corpse frame in SO_DEAD */
    }
    return 87;
}

static void add_model(EngScene *sc, int slot, const GameEnt *e, float yaw, float yaw2) {
    int bare = (e->kind == GK_TANK && e->state == GU_WRECK);
    if (sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ slot, e->pos[0], e->pos[1], e->pos[2], yaw, yaw2, bare, e->ramp, e->pitch, e->roll, e->gun_pitch };
}
static void add_sprite_xy(EngScene *sc, int kind, const float *p, float w, float h, int frame) {
    if (sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ kind, p[0], p[1], p[2], w, frame, h, 0, 0, 0 };
}
static void add_sprite(EngScene *sc, int kind, const float *p, float size, int frame) {
    add_sprite_xy(sc, kind, p, size, 0, frame);
}

/* Shadow object of a unit slot (SPEC-ENGINE-073): tanks 0x25.. -> 250.., APCs 0x49.. -> 262.., cobras 0x8E.. -> 274.., CH53 0xB2.. -> 286..;
   active while |X|,|Z| < 14000. Sprite size carries the yaw, frame the object. */
static void add_shadow(EngScene *sc, const GameEnt *e, float yaw) {
    static const int base[4][3] = { { 0x25, 0x31, 250 }, { 0x49, 0x55, 262 }, { 0x8E, 0x9A, 274 }, { 0xB2, 0xBA, 286 } };
    if (fabsf(e->pos[0]) >= 14000 || fabsf(e->pos[2]) >= 14000) return;
    for (int i = 0; i < 4; i++)
        if (e->slot >= base[i][0] && e->slot < base[i][1]) { add_sprite(sc, FX_SHADOW, e->pos, yaw, base[i][2] + e->slot - base[i][0]); return; }
}

void eng_scene(const Game *g, EngScene *sc) {
    gfx_set_altgun2_roll(g->altgun2_roll);
    sc->nm = sc->ns = 0;
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        const GameEnt *e = &g->ents[i];
        if (!e->kind || !e->active) continue;
        float yaw = e->yaw, v = atan2f(-e->vel[0], -e->vel[2]) * 180.0f / 3.14159265f;
        switch (e->kind) {
        case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3:
            add_model(sc, e->slot, e, yaw, e->turret_yaw);
            add_shadow(sc, e, yaw); break;
        case GK_COBRA: case GK_CH53:
            add_model(sc, e->slot, e, yaw, (float)e->age);
            add_shadow(sc, e, yaw); break;
        case GK_JET: case GK_BOMBER: case GK_C130: add_model(sc, e->slot, e, yaw, (float)e->age); break;
        case GK_SOLDIER: {
            float p[3]; game_ent_pos(e, p);
            if (e->state == SO_FALL) {                          /* SPEC-ENGINE-093: S.mat = C.mat * S.mat tilts the bottom-anchored (0..127) quad center (0, +63.5, 0) */
                double d2r = 3.14159265358979323846 / 180.0, sp = sin(e->pitch * d2r), cp = cos(e->pitch * d2r), yw = e->roll * d2r, h = T_SOLDIER_H * 0.5;
                p[0] += (float)(h * sp * sin(yw)); p[1] += (float)(h * cp); p[2] += (float)(h * sp * cos(yw));
            } else p[1] += T_SOLDIER_H * 0.5f;                  /* SPEC-ENGINE-086: quad x -64..64, y 0..127 on the entity position, no scale */
            int f = eng_soldier_frame(e);
            add_sprite_xy(sc, f < 207 ? FX_SOLDIER : FX_SOLDIER2, p, T_SOLDIER_W, T_SOLDIER_H, f < 207 ? f : f - 207);
            if (e->state == SO_BLAST && sc->ns) sc->s[sc->ns - 1].roll = e->roll;   /* SPEC-ENGINE-105 */
            break; }
        case GK_CRATE: {
            GameEnt c = *e; c.roll = 0;
            if (e->parent >= 0) {
                game_ent_pos(e, c.pos);
            }
            add_model(sc, 454 + 4 * (e->sub & 3), &c, e->parent >= 0 ? e->roll : 0, 0);
        } break;   /* entity index = Geometry object: HealthBoxes 454, Ammo 458, Projectile 462, Missile 466 (4 copies each) */
        case GK_EBULLET: add_sprite(sc, FX_TRACER, e->pos, 45, 0); break;     /* TRACERS 30 x 1.5 */
        case GK_PBULLET: add_sprite(sc, FX_TRACER, e->pos, 45, 0); break;     /* TRACERS 30 x 1.5 (FX-43) */
        case GK_ESHELL: case GK_PSHELL: add_model(sc, 29, e, v, 0); break;
        case GK_EROCKET: add_model(sc, e->sub ? 472 : 480, e, v, 0); break;   /* APC3 pods own entities 0x1D8.. (MISSILE objects), cobra pods 0x1E0.. (ROCKETS) */
        case GK_MISSILE: add_model(sc, 470 + (e->sub & 1), e, v, 0); break;     /* launcher entities 0x1D6/0x1D7 = objects 470/471 (FX-43) */
        case GK_GRENADE: add_sprite(sc, FX_GRENADE, e->pos, 16, 0); break;   /* Grenades quad 16 x 30 as a camera-facing sprite (SPEC-ENGINE-076): the model's quad has no vertices of its own */
        case GK_BOMB: add_model(sc, 496, e, v, 0); break;       /* ordnance entities 0x1F0.. = BOMBS objects 496.. */
        case GK_FLARE: add_sprite(sc, FX_FLARE, e->pos, e->i[1] ? 450 : 30, 0); break;   /* FLARES 30 x 1.0 in flight, x 15.0 once deployed (light) */
        default: break;
        }
    }
    for (int i = 0; i < NBRASS; i++)
        if (BR[i].live && sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ 29 + i, BR[i].p[0], BR[i].p[1], BR[i].p[2], BR[i].rot[1], 0, 0, 0, BR[i].rot[0], BR[i].rot[2], 0 };
    for (int i = 0; i < NTURRET; i++)
        if (TU[i].live && sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ TU[i].slot, TU[i].drawn[0], TU[i].drawn[1], TU[i].drawn[2], TU[i].yaw, 0, 0, 0, TU[i].pitch, TU[i].roll, -20 };
    for (int i = 0; i < NFX; i++) {
        int t = now - FX[i].born;
        if (t >= FX[i].frames || sc->ns >= sc->scap) continue;
        sc->s[sc->ns++] = (EngSprite){ FX[i].kind, FX[i].p[0], FX[i].p[1], FX[i].p[2], FX[i].size, t, FX[i].kind == FX_DIRT ? FX[i].size * 1.25f : 0, 0, FX[i].row, 0 };
    }
    for (int i = 0; i < NPUFF; i++)
        if (PF[i].live && sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ FX_SMOKEB, PF[i].p[0], PF[i].p[1], PF[i].p[2], 400, 0, 0, PF[i].alpha, 120 + i, 0 };   /* SMOKEBLACK quad 400 x scale 1.0, ring rows 120..155 */
    for (int i = 0; i < NSMOKE * 2; i++)
        if (SM[i].live && sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ FX_SMOKE, SM[i].p[0], SM[i].p[1], SM[i].p[2], SM[i].size, SM[i].missile, 0, SM[i].alpha, i % NSMOKE, 0 };
    for (int i = 0; i < 64; i++) {                              /* SPEC-ENGINE-085: every carrier is a Parachute (294), with or without a child, tilted by the swing */
        if (!g->carrier[i].active) continue;
        GameEnt c = { 0 }; memcpy(c.pos, g->carrier[i].pos, sizeof c.pos); c.pitch = g->carrier[i].pitch;
        add_model(sc, 294, &c, g->carrier[i].yaw, 0);
    }
    for (int i = 0; i < GAME_MAX_FIRES; i++) {
        const GameFire *f = &g->fires[i];
        if (!f->active) continue;
        if (sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ FX_FIRE, f->pos[0], f->pos[1], f->pos[2], 280.0f * f->w, (f->frame + 37) % 38, 360.0f * f->h, 0, i, 0 };   /* the picture is taken before the counter advances (0x421FD5..0x422024) */
    }
}
