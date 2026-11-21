/* Game events -> sound + effect sprites; Game entities -> draw lists (guessed slot mappings are marked). */
#include "engine.h"
#include "tune.h"
#include <math.h>
#include <string.h>

#define NFX 256
static struct { int kind, born, life, frames; float p[3], size, rise; } FX[NFX];
static int now, nextfx;

void eng_fx_reset(void) { memset(FX, 0, sizeof FX); now = 0; }

static void spawn(int kind, const float *p, float size, int frames, float fps, float rise) {
    int i = nextfx++ % NFX;
    FX[i].kind = kind; FX[i].born = now; FX[i].frames = frames; FX[i].size = size; FX[i].rise = rise;
    FX[i].life = (int)(frames * T_TICK_HZ / fps) + 1;
    memcpy(FX[i].p, p, sizeof FX[i].p);
}

void eng_events(const Game *g) {
    now++;
    for (int i = 0; i < g->n_events; i++) {
        const GameEvent *e = &g->events[i];
        switch (e->type) {
        case EV_SND_MG: sfx_play(g->lv.altgun ? S_ANTIAIR : S_MACHINEGUN); break;    /* AltGun variant: guess */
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
        case EV_SND_SOLDEAD: sfx_play(S_SOLDEAD1 + (e->arg & 3)); break;             /* variant choice: guess */
        case EV_FX_EXPLOSION: {
            int big = e->arg >= GK_TANK && e->arg <= GK_C130 && e->arg != GK_APC1;
            spawn(big ? FX_EXPLODE_A : FX_EXPLODE_F, e->pos, big ? 700 : 350, big ? 32 : 16, T_EXPLODE_FPS, 0);
            break; }
        case EV_FX_SMOKE: spawn(FX_SMOKE, e->pos, 260, 1, 0.6f, 40); break;
        case EV_FX_DUST: spawn(FX_DIRT, e->pos, 220, 10, T_EXPLODE_FPS, 0); break;
        case EV_FX_MUZZLE: spawn(FX_FIRE, e->pos, 90, 4, 30, 0); break;
        case EV_FX_BLOOD: spawn(FX_BLOOD, e->pos, 160, 10, T_EXPLODE_FPS, 0); break;
        case EV_FX_DEBRIS: spawn(FX_EXPLODE_V, e->pos, 260, 12, T_EXPLODE_FPS, 0); break;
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
        if (grp < 2 && e->state == 0) continue;
        float c = fmaxf(fabsf(e->pos[0]), fabsf(e->pos[2]));
        if (d[grp] < 0 || c < d[grp]) d[grp] = c;
    }
    for (int i = 0; i < 7; i++) sfx_loop(i, d[i]);
}

static void add_model(EngScene *sc, int slot, const GameEnt *e, float yaw, float yaw2) {
    if (sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ slot, e->pos[0], e->pos[1], e->pos[2], yaw, yaw2 };
}
static void add_sprite(EngScene *sc, int kind, const float *p, float size, int frame) {
    if (sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ kind, p[0], p[1], p[2], size, frame };
}

void eng_scene(const Game *g, EngScene *sc) {
    sc->nm = sc->ns = 0;
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        const GameEnt *e = &g->ents[i];
        if (!e->kind || !e->active) continue;
        float yaw = e->yaw, v = atan2f(-e->vel[0], -e->vel[2]) * 180.0f / 3.14159265f;
        switch (e->kind) {
        case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3:
            add_model(sc, e->slot, e, yaw, e->turret_yaw);
            add_sprite(sc, FX_SHADOW, e->pos, 0, 0); break;
        case GK_COBRA: case GK_CH53:
            add_model(sc, e->slot, e, yaw, g->rotor[0]);                   /* rotor phase for linked children: guess */
            add_sprite(sc, FX_SHADOW, e->pos, 0, 0); break;
        case GK_JET: case GK_BOMBER: case GK_C130: add_model(sc, e->slot, e, yaw, g->rotor[1]); break;
        case GK_SOLDIER: {
            float p[3] = { e->pos[0], e->pos[1] + 100, e->pos[2] };       /* sprite centre; frame = state/anim: guess */
            add_sprite(sc, FX_SOLDIER, p, 200, e->state * 6 + e->anim / 4 % 6); break; }
        case GK_CRATE: add_model(sc, 454 + 4 * (e->sub & 3), e, 0, 0); break;   /* box slot per prize: guess */
        case GK_EBULLET: case GK_PBULLET: add_sprite(sc, FX_TRACER, e->pos, 140, 0); break;
        case GK_ESHELL: case GK_PSHELL: add_model(sc, 29, e, v, 0); break;
        case GK_EROCKET: add_model(sc, 480, e, v, 0); break;
        case GK_MISSILE: add_model(sc, 470, e, v, 0); break;
        case GK_GRENADE: add_model(sc, 531, e, 0, 0); break;
        case GK_BOMB: add_model(sc, 496, e, v, 0); break;
        case GK_FLARE: add_sprite(sc, FX_FLARE, e->pos, 320, 0); break;
        default: break;
        }
    }
    for (int i = 0; i < NFX; i++) {
        if (!FX[i].life || now - FX[i].born >= FX[i].life) continue;
        int t = now - FX[i].born;
        float p[3] = { FX[i].p[0], FX[i].p[1] + FX[i].rise * t / T_TICK_HZ, FX[i].p[2] };
        add_sprite(sc, FX[i].kind, p, FX[i].size, (int)(t * (FX[i].frames > 1 ? FX[i].frames : 1) / FX[i].life));
    }
}
