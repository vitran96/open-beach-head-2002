/* Game events -> sound + effect sprites; Game entities -> draw lists (guessed slot mappings are marked). */
#include "engine.h"
#include "tune.h"
#include <math.h>
#include <string.h>
#include <raylib.h>

/* rand>>12 -> offset from S_METALBIG: Metalbig, Metalbig, Metalshort, Metalshort, Ricocht1..4 (jump table 0x4232be) */
static const unsigned char ARMOUR_PICK[8] = { 0, 0, 1, 1, 2, 3, 4, 5 };

#define NFX 256
static struct { int kind, born, life, frames; float p[3], size, rise; } FX[NFX];
static int now, nextfx;

/* Brass casings (SPEC-ENGINE-072): 6 pooled models, Geometry objects 29..34; cosmetic, so the engine owns them (random spin and drift). */
#define NBRASS 6
static struct { int live; float p[3], v[3], yaw, spin; } BR[NBRASS];
static int nextbr;

void eng_fx_reset(void) { memset(FX, 0, sizeof FX); memset(BR, 0, sizeof BR); now = 0; }

static float rnd1(void) { return (float)GetRandomValue(-1000, 1000) / 1000; }
static void brass(const float *p, float yaw) {
    int i = nextbr++ % NBRASS; float a = yaw * 3.14159265f / 180;
    BR[i].live = 1; memcpy(BR[i].p, p, sizeof BR[i].p);
    BR[i].v[0] = 6 * cosf(a); BR[i].v[2] = -6 * sinf(a);      /* sideways, to the right of the view; speed 6 */
    BR[i].v[1] = 0; BR[i].yaw = 0; BR[i].spin = 16 * rnd1();
}
static void brass_step(void) {
    for (int i = 0; i < NBRASS; i++) {
        if (!BR[i].live) continue;
        BR[i].v[0] *= 0.97f; BR[i].v[2] *= 0.97f; BR[i].v[1] -= 1;
        for (int a = 0; a < 3; a++) BR[i].p[a] += BR[i].v[a];
        BR[i].yaw += BR[i].spin;
        if (BR[i].p[1] < 720) BR[i].live = 0;
    }
}

static void spawn(int kind, const float *p, float size, int frames, float fps, float rise) {
    int i = nextfx++ % NFX;
    FX[i].kind = kind; FX[i].born = now; FX[i].frames = frames; FX[i].size = size; FX[i].rise = rise;
    FX[i].life = (int)(frames * T_TICK_HZ / fps + 0.999f);   /* one frame per tick: a 5-frame strip lives 5 ticks */
    memcpy(FX[i].p, p, sizeof FX[i].p);
}

void eng_events(const Game *g) {
    now++; gfx_shatter_step(); brass_step();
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
        case EV_SND_HITPLAYER: sfx_play(S_EXHIT); break;
        case EV_SND_CRASH: sfx_play(S_EXBIG); break;
        case EV_SND_PRIZE: sfx_play(S_PRIZE); break;
        case EV_SND_SOLDEAD: sfx_play(S_SOLDEAD1 + (e->arg & 3)); break;
        /* sizes = quad size x scale from BH2.exe (SPEC-ENGINE-040); one frame per tick */
        case EV_FX_EXPLOSION:
            if (e->arg) { spawn(FX_EXPLODE_A, e->pos, 1600, 32, T_FX_FPS, 0);   /* unit destroyed: ExplodeA, 400 x 4.0 */
                          gfx_shatter(e->slot, e->pos, e->yaw, 40); }           /* aircraft: 40 pieces */
            else { float p[3] = { e->pos[0], e->pos[1] + 400, e->pos[2] };    /* ground impact: ExplodeV (stands on the ground, 800 tall), 12 frames */
                   spawn(FX_EXPLODE_V, p, 800, 12, T_FX_FPS, 0); }
            break;
        case EV_FX_SMOKE: spawn(FX_SMOKE, e->pos, e->arg == GK_MISSILE ? 100 : 260, 1, 0.6f, 40); break;   /* SMOKEWHITE 200 x 0.2 growing to x 1.1 */
        case EV_FX_DUST: { float p[3] = { e->pos[0], e->pos[1] + 100, e->pos[2] };   /* DirtHit 80 x 2.0, 10 frames, bottom-anchored */
                           spawn(FX_DIRT, p, 160, 10, T_FX_FPS, 0); break; }
        case EV_FX_MUZZLE:                                                   /* ExplodeF quad, size = arg (30 gun, 120 cannon, 50 pistol, 400 tank), first 5 frames */
            if (e->arg) spawn(FX_EXPLODE_F, e->pos, e->arg < 400 ? e->arg * g->flash_pct / 100 : e->arg, 5, T_FX_FPS, 0);   /* comfort scale on the player's flashes only (SPEC-GAME-072) */
            else spawn(FX_TRACER, e->pos, 45, 1, 6.9f, 0);                  /* soldier rifle: tracer flash for 5 ticks */
            break;
        case EV_FX_BRASS: brass(e->pos, e->yaw); break;
        case EV_FX_BLOOD: spawn(FX_BLOOD, e->pos, 100, 10, T_FX_FPS, 0); break;      /* Blood 200 x 0.5 */
        case EV_FX_DEBRIS: spawn(FX_EXPLODE_V, e->pos, 260, 12, T_FX_FPS, 0);        /* ground unit: dust + 40 pieces (20 for APCs) */
                           gfx_shatter(e->slot, e->pos, e->yaw, e->arg == GK_TANK ? 40 : 20); break;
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


/* Draw distance: an entity is drawn only when its horizontal distance to the view centre is below a per-class limit
   (visibility pass in 0x4154B7, SPEC-ENGINE-008). Returns 0 for classes without a limit. */
float eng_draw_limit(int kind) {
    switch (kind) {
    case GK_TANK: return 5288; case GK_APC1: case GK_APC2: case GK_APC3: return 5268;
    case GK_COBRA: return 5590; case GK_CH53: return 5933; case GK_C130: return 6270;
    case GK_JET: return 5670; case GK_BOMBER: return 6100;
    case GK_EBULLET: case GK_ESHELL: case GK_EROCKET: return 5130;
    case GK_CRATE: return 5300;
    case GK_MISSILE: case GK_FLARE: return 5144;
    }
    return 0;
}

/* Soldier sprite frame = the original's per-soldier counter, which indexes the two Film strips as one 306-frame sheet
   (strip 0 = 0..206, strip 1 = 207..305). Counter values per state were read from the handlers (SPEC-ENGINE-010a);
   our coarse states map onto them, one frame per tick. */
int eng_soldier_frame(const GameEnt *e) {
    int el = 20 - e->timer; if (el < 0) el = 0;                  /* ticks since a pose started (all poses start at timer 20) */
    switch (e->state) {
    case SO_FALL: return 27 + e->anim % 12;                      /* parachute loop 27..38 */
    case SO_WALK: case SO_IDLE: return 79 + e->anim % 14;        /* walk and rest shuffle share 79..92 */
    case SO_RIFLE: return el < 6 ? 14 + el : 51 + (el - 6) % 14; /* raise 14..19, aim loop 51..64 */
    case SO_CROUCH: return 118 + (el < 6 ? el : 6);              /* 118..124 */
    case SO_GRENADE: return 93 + (el < 14 ? el : 14);            /* throw 93..107 */
    case SO_BLAST: return e->anim;                              /* thrown by a blast: the counter itself, 138..145, 146..153, 154..161, 222..229 or 270..274 */
    case SO_DYING: { static const int start[3] = { 162, 177, 192 };
        return start[e->sub % 3] + 14 - e->timer; }              /* 14 frames, one per tick */
    }
    return 87;
}

static void add_model(EngScene *sc, int slot, const GameEnt *e, float yaw, float yaw2) {
    if (sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ slot, e->pos[0], e->pos[1], e->pos[2], yaw, yaw2, e->kind == GK_TANK && e->state == GU_WRECK };
}
static void add_sprite(EngScene *sc, int kind, const float *p, float size, int frame) {
    if (sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ kind, p[0], p[1], p[2], size, frame };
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
    sc->nm = sc->ns = 0;
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        const GameEnt *e = &g->ents[i];
        if (!e->kind || !e->active) continue;
        float lim = eng_draw_limit(e->kind);
        if (lim && hypotf(e->pos[0], e->pos[2]) > lim) continue;
        float yaw = e->yaw, v = atan2f(-e->vel[0], -e->vel[2]) * 180.0f / 3.14159265f;
        switch (e->kind) {
        case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3:
            add_model(sc, e->slot, e, yaw, e->turret_yaw);
            add_shadow(sc, e, yaw); break;
        case GK_COBRA: case GK_CH53:
            add_model(sc, e->slot, e, yaw, g->rotor[0]);                   /* rotor phase for linked children: guess */
            add_shadow(sc, e, yaw); break;
        case GK_JET: case GK_BOMBER: case GK_C130: add_model(sc, e->slot, e, yaw, g->rotor[1]); break;
        case GK_SOLDIER: {
            float p[3] = { e->pos[0], e->pos[1] + 100, e->pos[2] };       /* sprite centre; frame = state/anim: guess */
            int f = eng_soldier_frame(e);
            add_sprite(sc, f < 207 ? FX_SOLDIER : FX_SOLDIER2, p, 200, f < 207 ? f : f - 207); break; }
        case GK_CRATE: add_model(sc, 454 + 4 * (e->sub & 3), e, 0, 0); break;   /* entity index = Geometry object: HealthBoxes 454, Ammo 458, Projectile 462, Missile 466 (4 copies each) */
        case GK_EBULLET: add_sprite(sc, FX_TRACER, e->pos, 45, 0); break;     /* TRACERS 30 x 1.5 */
        case GK_PBULLET: add_sprite(sc, FX_TRACER, e->pos, 60, 0); break;     /* PROJECTILES 30 x 2.0 */
        case GK_ESHELL: case GK_PSHELL: add_model(sc, 29, e, v, 0); break;
        case GK_EROCKET: add_model(sc, e->sub ? 472 : 480, e, v, 0); break;   /* APC3 pods own entities 0x1D8.. (MISSILE objects), cobra pods 0x1E0.. (ROCKETS) */
        case GK_MISSILE: add_model(sc, 470, e, v, 0); break;     /* launcher entities 0x1D6/0x1D7 = objects 470/471 */
        case GK_GRENADE: add_model(sc, 531, e, 0, 0); break;
        case GK_BOMB: add_model(sc, 496, e, v, 0); break;       /* ordnance entities 0x1F0.. = BOMBS objects 496.. */
        case GK_FLARE: add_sprite(sc, FX_FLARE, e->pos, e->i[1] ? 450 : 30, 0); break;   /* FLARES 30 x 1.0 in flight, x 15.0 once deployed (light) */
        default: break;
        }
    }
    for (int i = 0; i < NBRASS; i++)
        if (BR[i].live && sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ 29 + i, BR[i].p[0], BR[i].p[1], BR[i].p[2], BR[i].yaw, 0, 0 };
    for (int i = 0; i < NFX; i++) {
        if (!FX[i].life || now - FX[i].born >= FX[i].life) continue;
        int t = now - FX[i].born;
        float p[3] = { FX[i].p[0], FX[i].p[1] + FX[i].rise * t / T_TICK_HZ, FX[i].p[2] };
        add_sprite(sc, FX[i].kind, p, FX[i].size, (int)(t * (FX[i].frames > 1 ? FX[i].frames : 1) / FX[i].life));
    }
}
