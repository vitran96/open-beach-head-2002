/* Enemy AI (spec/game/enemy-ai.md, spawning.md). Behaviour shape and numbers follow the spec;
   state numbering is our own. All randomness through rnd(g). */
#include "game_int.h"
#include <stdlib.h>

#define SLOT_C130 0xd2
#define SLOT_CH53 0xb2

static float rr(Game *g, float amp) { return (float)(rnd(g) - 16384) / 16384.0f * amp; } /* +-amp */
/* integer jitter as in the original: (rand >> k) - amp, uniform in [-amp, amp-1] (SPEC-GAME-024) */
static float jit(Game *g, int amp) { return (float)((rnd(g) * 2 * amp >> 15) - amp); }

int kind_group(int k) {
    switch (k) {
    case GK_TANK: return 0; case GK_APC1: case GK_APC2: case GK_APC3: return 1; case GK_JET: return 2;
    case GK_BOMBER: return 3; case GK_COBRA: return 4; case GK_CH53: return 5; case GK_C130: return 6;
    } return -1;
}
int side_of(Game *g, int group) { int s = g->lv.side[group]; return s ? s : 1 + (rnd(g) >> 13); }

/* side 1..4 -> yaw 180,0,90,270; unit starts `dist` out on that side, `lateral` along the edge */
void spawn_ring(Game *g, GameEnt *e, int side, float dist, float lateral) {
    (void)g;
    switch (side) {
    case 1: e->pos[0] = lateral; e->pos[2] = -dist; e->yaw = 180; break;
    case 2: e->pos[0] = lateral; e->pos[2] = dist; e->yaw = 0; break;
    case 3: e->pos[0] = dist; e->pos[2] = lateral; e->yaw = 90; break;
    default: e->pos[0] = -dist; e->pos[2] = lateral; e->yaw = 270; break;
    }
}

static void drop_unit(Game *g, GameEnt *e) { (void)g; e->kind = GK_NONE; e->active = 0; }

/* enemy bullet/rocket from `from` toward tgt + jitter (+-jx on each axis, integer jitter like the original) */
static GameEnt *fire_at(Game *g, int kind, const float from[3], const float tgt[3], float speed, int jx, int dmg, float radius) {
    GameEnt *b = ent_alloc(g, kind); if (!b) return NULL;
    float d[3] = { tgt[0] + (jx ? jit(g, jx) : 0) - from[0], tgt[1] + (jx ? jit(g, jx) : 0) - from[1], tgt[2] + (jx ? jit(g, jx) : 0) - from[2] };
    float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (l < 1) l = 1;
    for (int i = 0; i < 3; i++) { b->pos[i] = from[i]; b->vel[i] = d[i] / l * speed; }
    b->hp = dmg; b->f[0] = radius; b->active = 1;
    if (kind == GK_EROCKET) b->i[0] = 100;            /* rocket life: 100 ticks (0x4154B7) */
    return b;
}
GameEnt *fire_at_player(Game *g, int kind, const float from[3], float speed, float jitter, int dmg, float radius) {
    static const float P[3] = { 0, GAME_PLAYER_Y, 0 };
    return fire_at(g, kind, from, P, speed, (int)jitter, dmg, radius);
}

GameEnt *spawn_soldier(Game *g, float x, float z, float y, int state, int parent) {
    GameEnt *s = ent_alloc(g, GK_SOLDIER); if (!s) return NULL;
    s->pos[0] = x; s->pos[1] = y; s->pos[2] = z; s->state = state; s->parent = parent; s->active = 1;
    s->yaw = bearing(-x, -z); s->timer = 0; return s;
}

/* ---- movement helpers ---- */
static void move_fwd(GameEnt *e) { float x, z; fwd(e->yaw, &x, &z); e->pos[0] += x * e->speed; e->pos[2] += z * e->speed; }
static void turn_to(GameEnt *e, float heading, float maxrate) {
    float s = clampf(wrap180(heading - e->yaw), -maxrate, maxrate);
    e->yaw += s; e->roll = 30 * s;                 /* bank = 30 * yaw change (SPEC-GAME-010) */
    if (e->yaw < 0) e->yaw += 360; else if (e->yaw >= 360) e->yaw -= 360;
}
static void climb_to(GameEnt *e, float alt, float rate) {
    float d = clampf(alt - e->pos[1], -rate, rate); e->pos[1] += d;
    e->pitch = R2D(atan2f(d, e->speed > 1 ? e->speed : 1));
}
static float toward(const GameEnt *e, float x, float z) { return bearing(x - e->pos[0], z - e->pos[2]); }
static float dist2(const GameEnt *e, float x, float z) { return hypotf(x - e->pos[0], z - e->pos[2]); }

/* ---- ground units (tank, APC1-3) ---- */
static void ground_align(Game *g, GameEnt *e) {
    float fx, fz; fwd(e->yaw, &fx, &fz); float rx = -fz, rz = fx;   /* right-hand side vector */
    float hf = game_ground(g, e->pos[0] + fx * 150, e->pos[2] + fz * 150);
    float hb = game_ground(g, e->pos[0] - fx * 150, e->pos[2] - fz * 150);
    float hr = game_ground(g, e->pos[0] + rx * 100, e->pos[2] + rz * 100);
    float hl = game_ground(g, e->pos[0] - rx * 100, e->pos[2] - rz * 100);
    e->pos[1] = (hf + hb + hr + hl) / 4;
    e->pitch = R2D(atan2f(hf - hb, 300)); e->roll = R2D(atan2f(hr - hl, 200));
}

static void gun_axis(const GameEnt *e, float ax[3]) {
    float wy = e->yaw + e->turret_yaw, cp = cosf(D2R(e->gun_pitch));
    ax[0] = -sinf(D2R(wy)) * cp; ax[1] = sinf(D2R(e->gun_pitch)); ax[2] = -cosf(D2R(wy)) * cp;
}

static void deploy_soldiers(Game *g, GameEnt *e) {
    for (int i = 0; i < 6; i++) spawn_soldier(g, e->pos[0] + rr(g, 200), e->pos[2] + rr(g, 200), e->pos[1], SO_WALK, e->slot);
    e->i[2] = 1;
}

static void tank_fire(Game *g, GameEnt *e, int mount) {
    float ax[3]; gun_axis(e, ax);
    float org[3] = { e->pos[0], e->pos[1] + 170, e->pos[2] };
    if (e->kind == GK_APC2) { fire_at_player(g, GK_EBULLET, org, 500, 100, 1, 300); return; }   /* fires along the gun axis; aim tolerance dot >= 0.9996 ~ +-100 at range */
    if (e->kind == GK_APC3) {                               /* two pods at X=-+48 */
        float rx = ax[2], rz = -ax[0];
        float p[3] = { org[0] + rx * 48 * mount, org[1], org[2] + rz * 48 * mount };
        fire_at_player(g, GK_EROCKET, p, 280, 0, 5, 300); return;   /* rocket speed 280, life 100 (0x4154B7); aimed along the pod axis = at the player */
    }
    GameEnt *s = ent_alloc(g, GK_ESHELL); if (!s) return;
    for (int i = 0; i < 3; i++) { s->pos[i] = org[i] + ax[i] * 240; s->vel[i] = ax[i] * 500; }
    s->hp = 5; s->f[0] = 250; s->active = 1;
    ev(g, EV_FX_MUZZLE, s->pos, e->kind); ev(g, EV_SND_CANNONFAR, s->pos, 0);
}

static void ai_ground(Game *g, GameEnt *e) {
    int tank = e->kind == GK_TANK, apc = !tank;
    int aggr = g->lv.aggression[0];
    if (e->state == GU_SPAWN) {
        int side = side_of(g, kind_group(e->kind));
        for (int t = 0; t < 64; t++) {                      /* cap retries (original loops forever) */
            spawn_ring(g, e, side, 7500 + (rnd(g) >> 4), (rnd(g) >> 1) - 8192);
            if (game_land(g, e->pos[0], e->pos[2])) break;
        }
        e->speed = 0; e->f[0] = (rnd(g) >> 3) - 2048; e->f[1] = (rnd(g) >> 3) - 2048;
        e->f[2] = 0; e->i[0] = 0; e->i[1] = 400 + (rnd(g) >> 8); e->i[2] = 0; e->i[3] = 2; e->timer = 0;
        e->turret_yaw = e->gun_pitch = 0; e->state = 2; ground_align(g, e); return;
    }
    float gx = e->f[0], gz = e->f[1];
    if (apc && !e->i[2]) { gx = gz = 0; }                  /* APCs head for the player until deployed */
    int driving = e->state == 2;
    float accel = driving ? 0.5f : -0.5f;
    if (e->state == 5 && e->timer <= 0) accel = 0.5f;
    e->speed = clampf(e->speed + accel, 0, 20);

    /* steering */
    float tgt = 0;
    if (driving || e->state == 3) {
        float err = wrap180(toward(e, gx, gz) - e->yaw);
        tgt = fabsf(err) < 0.5f ? 0 : clampf(err * 2, -24, 24);
        if (fabsf(err) < 0.5f) e->yaw = toward(e, gx, gz);
        if (e->i[0] > 0) { e->i[0]--; tgt = e->f[3]; }       /* wander turn */
    }
    e->f[2] = 0.1f * tgt + 0.9f * e->f[2];
    e->yaw += e->f[2] * e->speed * 0.0035f;
    if (e->yaw < 0) e->yaw += 360; else if (e->yaw >= 360) e->yaw -= 360;
    move_fwd(e); ground_align(g, e);

    float bx, bz;
    switch (e->state) {
    case 2: {
        if (dist2(e, gx, gz) < 400 && !(apc && !e->i[2])) { e->f[0] = (rnd(g) >> 3) - 2048; e->f[1] = (rnd(g) >> 3) - 2048; }
        if (fabsf(e->pos[0]) > 10000 || fabsf(e->pos[2]) > 10000) { e->f[0] = (rnd(g) >> 3) - 2048; e->f[1] = (rnd(g) >> 3) - 2048; }
        if (apc && !e->i[2]) {
            if (hdist(e) < 2800 || --e->i[1] <= 0) deploy_soldiers(g, e);
        }
        int r6 = rnd(g) >> 6;
        if (r6 == 310 || r6 == 311) { e->i[0] = 30 + (rnd(g) >> 9); e->f[3] = (rnd(g) >> 11) - 7.5f; }
        int armed = tank || e->kind == GK_APC2 || (e->kind == GK_APC3 && e->i[3] > 0);
        int w = e->kind == GK_APC3 ? 4 : aggr + 1;
        if (armed && r6 >= 320 && r6 < 320 + w) e->state = 3;
        /* turret returns to neutral while driving */
        e->turret_yaw -= clampf(e->turret_yaw, -1.5f, 1.5f); e->gun_pitch -= clampf(e->gun_pitch, -1.5f, 1.5f);
        break; }
    case 3: if (e->speed <= 0) e->state = 4; break;           /* braking */
    case 4: {                                                  /* aim turret at the origin */
        bx = -e->pos[0]; bz = -e->pos[2];
        float berr = wrap180(bearing(bx, bz) - e->yaw - e->turret_yaw);
        if (fabsf(berr) > 0.25f) { e->turret_yaw += clampf(berr, -1.5f, 1.5f); break; }
        float el = R2D(atan2f(GAME_PLAYER_Y - (e->pos[1] + 170), hypotf(bx, bz)));
        float perr = el - e->gun_pitch;
        if (fabsf(perr) > 1.1f) e->gun_pitch += clampf(perr, -0.5f, 0.5f);
        else { e->state = 5; e->timer = 75; }
        break; }
    case 5:
        e->timer--;
        if (tank && e->timer == 15) tank_fire(g, e, 0);
        if (e->kind == GK_APC2 && e->timer <= 20 && e->timer >= 14 && !(e->timer & 1)) tank_fire(g, e, 0);
        if (e->kind == GK_APC3 && e->timer == 15) { tank_fire(g, e, -1); tank_fire(g, e, 1); e->i[3]--; }
        if (e->timer <= 0) e->state = 2;
        break;
    }
}

/* ---- soldiers ---- */
static void ai_soldier(Game *g, GameEnt *s) {
    s->anim++;
    float gh = game_ground(g, s->pos[0], s->pos[2]);
    float d = hdist(s);
    switch (s->state) {
    case SO_FALL:
        s->pos[1] -= 2.6f;
        if (s->pos[1] <= gh) { s->pos[1] = gh; s->state = SO_IDLE; s->timer = 30 + (rnd(g) & 31); }
        break;
    case SO_WALK: {
        if (!s->i[0]) { s->f[0] = d > 2500 ? (rnd(g) >> 3) - 2048 : 0; s->f[1] = d > 2500 ? (rnd(g) >> 3) - 2048 : 0; s->i[0] = 1; }
        float dx = s->f[0] - s->pos[0], dz = s->f[1] - s->pos[2], l = hypotf(dx, dz);
        if (d < 1200 || l < 20) { s->state = SO_IDLE; s->timer = 30 + (rnd(g) & 31); break; }
        s->yaw = bearing(dx, dz); s->pos[0] += dx / l * 4; s->pos[2] += dz / l * 4;
        s->pos[1] = game_ground(g, s->pos[0], s->pos[2]);
        break; }
    case SO_IDLE:
        if (--s->timer > 0) break;
        if (d > 1250) { s->state = SO_WALK; s->f[0] = s->f[1] = 0; s->i[0] = 1; break; }
        { int r = rnd(g) >> 11;                                /* 0..15 */
          s->timer = 20;
          s->state = (r == 13) ? SO_GRENADE : r < 8 ? SO_RIFLE : SO_CROUCH; }
        break;
    case SO_RIFLE: case SO_CROUCH: case SO_GRENADE:
        if (--s->timer > 0) break;
        {
            float org[3] = { s->pos[0], s->pos[1] + (s->state == SO_CROUCH ? 100 : 80), s->pos[2] };
            if (s->state == SO_GRENADE) {
                GameEnt *gr = ent_alloc(g, GK_GRENADE);
                if (gr) {
                    float tx = rr(g, 300), tz = rr(g, 300), dx = tx - s->pos[0], dz = tz - s->pos[2], l = hypotf(dx, dz) + 1;
                    float T = l / 40;                          /* ballistic with gravity 1/tick */
                    gr->pos[0] = org[0]; gr->pos[1] = s->pos[1] + 120; gr->pos[2] = org[2];
                    gr->vel[0] = dx / T; gr->vel[2] = dz / T;
                    gr->vel[1] = (GAME_PLAYER_Y - gr->pos[1] + 0.5f * T * T) / T;
                    gr->hp = 5; gr->f[0] = 200; gr->active = 1;
                }
            } else {
                /* Rifle shots are instant (0x411ee7..): a tracer flash 20 units toward the player, the Rifle
                   sample every shot, and a 26.75% chance (rand > 24000) of -1 shield; no flying bullet. */
                float l = hdist(s) + 1, tr[3] = { s->pos[0] - s->pos[0] / l * 20, org[1], s->pos[2] - s->pos[2] / l * 20 };
                ev(g, EV_SND_RIFLE, org, 0); ev(g, EV_FX_MUZZLE, tr, GK_SOLDIER);
                if (rnd(g) > 24000) player_hurt(g, 1);
            }
        }
        s->state = SO_IDLE; s->timer = 30 + (rnd(g) & 31);
        break;
    case SO_DYING:
        if (--s->timer <= 0) { s->kind = GK_NONE; s->active = 0; }
        break;
    }
}

/* ---- aircraft ---- */
static void air_dead(Game *g, GameEnt *e) {
    e->vel[1] -= 1; e->pos[1] += e->vel[1]; e->speed *= 0.99f; move_fwd(e);
    e->roll += rr(g, 6); e->pitch = clampf(e->pitch - 0.5f, -60, 0);
    if (!(g->tick % 3)) ev(g, EV_FX_SMOKE, e->pos, e->kind);
    if (e->pos[1] < game_ground(g, e->pos[0], e->pos[2]) + 100) {
        ev(g, EV_FX_EXPLOSION, e->pos, e->kind); ev(g, EV_SND_CRASH, e->pos, e->kind);
        drop_unit(g, e);
    }
}

static void ai_jet(Game *g, GameEnt *e) {
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    if (e->state == GU_SPAWN) {
        e->pos[1] = 2000 + (rnd(g) >> 3); e->speed = 160 + (rnd(g) >> 10);
        spawn_ring(g, e, side_of(g, 2), 32000 + (rnd(g) >> 1), (rnd(g) >> 1) - 8192);
        e->f[0] = rr(g, 4096); e->f[1] = rr(g, 4096); e->f[2] = e->pos[1]; e->state = 2; e->hp = 4;
    }
    float d = dist2(e, e->f[0], e->f[1]);
    float hd = toward(e, e->f[0], e->f[1]), err = fabsf(wrap180(hd - e->yaw));
    float tgt;
    switch (e->state) {
    case 2:                                                    /* approach + firing run */
        turn_to(e, hd, 2);
        tgt = d >= 12000 ? e->f[2] : 1000 + (e->f[2] - 1000) * d / 12000;
        if (d < 12000 && err < 10 && !(g->tick & 3)) fire_at_player(g, GK_EBULLET, e->pos, 500, 32, 1, 300);   /* every 4th tick, jitter -32..31 (SPEC-GAME-024) */
        if (d < 1500 || (err > 90 && d < 12000)) { e->state = 3; }
        break;
    case 3:                                                    /* leave */
        tgt = 3000;
        if (fabsf(e->pos[0]) > 25000 || fabsf(e->pos[2]) > 25000) { e->state = 4; e->f[0] = rr(g, 4096); e->f[1] = rr(g, 4096); }
        break;
    default:                                                   /* turn around */
        turn_to(e, hd, 2); tgt = e->f[2];
        if (err < 10) e->state = 2;
        break;
    }
    float gh = game_ground(g, e->pos[0] + 0, e->pos[2]);        /* terrain avoidance (simplified: no probe) */
    if (tgt < gh + 500) tgt = gh + 500;
    climb_to(e, tgt, 25); move_fwd(e);
}

static void ai_cobra(Game *g, GameEnt *e) {
    int gA = g->lv.aggression[2], gR = g->lv.aggression[3];
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    if (e->state == GU_SPAWN) {
        e->pos[1] = 1500 + (rnd(g) >> 5); e->speed = 140;
        spawn_ring(g, e, side_of(g, 4), 32000 + (rnd(g) >> 1), (rnd(g) >> 1) - 8192);
        e->f[2] = 1000 + (rnd(g) >> 5); e->state = 2; e->hp = 8; e->i[1] = 0; e->timer = 0;
        float a = D2R((float)(rnd(g) % 360)), r = 5000 + (rnd(g) % 4000);
        e->f[0] = r * cosf(a); e->f[1] = r * sinf(a);
    }
    if (e->i[1] > 0) e->i[1]--;
    int R = rnd(g) >> 7;
    int zone = fabsf(e->pos[0]) <= 12000 && e->pos[2] >= -12000 && e->pos[2] <= 3000;
    float org[3] = { e->pos[0], e->pos[1] - 100, e->pos[2] };
    if (e->state == 2) {
        turn_to(e, toward(e, e->f[0], e->f[1]), 2);
        e->speed = clampf(e->speed + 2, 0, 140);
        if (dist2(e, e->f[0], e->f[1]) < 1500) {
            float a = D2R((float)(rnd(g) % 360)), r = 5000 + (rnd(g) % 4000);
            e->f[0] = r * cosf(a); e->f[1] = r * sinf(a); e->f[2] = 1000 + (rnd(g) >> 5);
        }
        if (zone && e->speed >= 130 && R >= 40 && R <= 40 + gA) { e->state = 3; e->timer = 60 + (rnd(g) >> 9); }
        else if (R >= 50 && R <= 50 + gR && e->i[1] == 0 && hdist(e) < 14000) {
            fire_at_player(g, GK_EROCKET, org, 280, 0, 5, 300); e->i[1] = 150;   /* rocket run, simplified: speed 280 (0x4154B7), life 100 */
        }
    } else if (e->state == 3) {                                /* attack run, hold: face the player (60..123 ticks) */
        turn_to(e, toward(e, 0, 0), 2); e->speed = clampf(e->speed - 2, 0, 140);
        e->pitch = 25;
        if (--e->timer <= 0) {                                 /* pick the aim point once per burst: X,Z -128..127, Y 672..927 (SPEC-GAME-023) */
            e->vel[0] = (float)((rnd(g) >> 7) - 128); e->vel[1] = (float)((rnd(g) >> 7) + 672); e->vel[2] = (float)((rnd(g) >> 7) - 128);
            e->timer = (rnd(g) >> 10) + 16; e->state = 4;      /* burst length 16..47 ticks */
        }
    } else {                                                   /* burst: a bullet every 4th tick, jitter -64..63 around the aim point */
        turn_to(e, toward(e, 0, 0), 2); e->speed = clampf(e->speed - 2, 0, 140);
        if (!(e->timer & 3)) fire_at(g, GK_EBULLET, org, e->vel, 500, 64, 1, 300);
        if (--e->timer <= 0) { e->state = 2; e->vel[0] = e->vel[1] = e->vel[2] = 0; }
    }
    float gh = game_ground(g, e->pos[0], e->pos[2]);
    climb_to(e, fmaxf(e->f[2], gh + 400), 10); move_fwd(e);
}

static void ai_ch53(Game *g, GameEnt *e) {
    int idx = e->slot - SLOT_CH53;
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    if (e->state == GU_SPAWN) {
        e->pos[1] = 2500 + (rnd(g) >> 6) % 500; e->speed = 168; e->hp = 8;
        spawn_ring(g, e, side_of(g, 5), 32000 + (rnd(g) >> 1), (rnd(g) >> 1) - 8192);
        float gx = 0, gz = 0;
        for (int t = 0; t < 32; t++) {
            gx = ((rnd(g) & 1) ? -1 : 1) * (2500 + 20 * (rnd(g) >> 6)); gz = ((rnd(g) & 1) ? -1 : 1) * (2500 + 20 * (rnd(g) >> 6));
            int ok = game_land(g, gx, gz);
            for (int o = 0; o < 8 && ok; o++) {
                const GameEnt *p = &g->ents[SLOT_CH53 + o];
                if (o != idx && p->kind == GK_CH53 && p->active && p->state > GU_SPAWN && hypotf(p->f[0] - gx, p->f[1] - gz) < 1000) ok = 0;
            }
            if (ok) break;
        }
        e->f[0] = gx; e->f[1] = gz; e->state = 2; e->i[0] = 0; e->timer = 0;
    }
    float d = dist2(e, e->f[0], e->f[1]), gh = game_ground(g, e->pos[0], e->pos[2]);
    switch (e->state) {
    case 2:                                                    /* enter and approach */
        turn_to(e, toward(e, e->f[0], e->f[1]), 3);
        if (d < 4800) e->speed = clampf(e->speed - 4, 0, 168);
        climb_to(e, d < 4830 ? gh + 338 : fmaxf(e->pos[1], gh + 600), 12);
        if (d < 4830 && e->speed <= 0 && e->pos[1] <= gh + 340) { e->state = 3; e->timer = 90; }
        break;
    case 3: if (--e->timer <= 0) { e->state = 4; e->timer = 90; } break;
    case 4:                                                    /* ramp down, release 6 soldiers once */
        e->gun_pitch = clampf(e->gun_pitch + 2, 0, 35);
        if (!e->i[0]) {
            float fx, fz; fwd(e->yaw, &fx, &fz);
            for (int i = 0; i < 6; i++) {
                float off = 290 - 80 * i;                      /* behind the helicopter along its axis */
                float x = e->pos[0] - fx * off, z = e->pos[2] - fz * off;
                spawn_soldier(g, x, z, game_ground(g, x, z), SO_WALK, e->slot);
            }
            e->i[0] = 1;
        }
        if (--e->timer <= 0) e->state = 5;
        break;
    case 5:                                                    /* close ramp, climb out */
        e->gun_pitch = clampf(e->gun_pitch - 2, 0, 35);
        turn_to(e, bearing(e->pos[0], e->pos[2]), 3);
        e->speed = clampf(e->speed + 3, 0, 168); e->pitch = 25;
        climb_to(e, 3000, 8);
        /* shortcut: the original respawns and repeats; cargo is spent so we just despawn */
        if (fabsf(e->pos[0]) > 60000 || fabsf(e->pos[2]) > 60000) { drop_unit(g, e); return; }
        break;
    }
    move_fwd(e);
}

static void c130_drop(Game *g, GameEnt *e, int idx) {
    int *st = g->c130_left[idx];
    int k = rnd(g) >> 12; if (k > 4) k = 4;
    if (st[k] <= 0) { for (k = 0; k < 5 && st[k] <= 0; k++); if (k == 5) return; }
    st[k]--;
    if (k == 4) spawn_soldier(g, e->pos[0] + rr(g, 30), e->pos[2] + rr(g, 30), e->pos[1] - 100, SO_FALL, e->slot);
    else {
        GameEnt *c = ent_alloc(g, GK_CRATE);
        if (c) { c->pos[0] = e->pos[0]; c->pos[1] = e->pos[1] - 250; c->pos[2] = e->pos[2]; c->sub = k; c->active = 1; c->parent = e->slot; }
    }
}

static void ai_c130(Game *g, GameEnt *e) {
    int idx = e->slot - SLOT_C130;
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    if (e->state == GU_SPAWN) {
        const ObhC130 *c = &g->lv.c130[idx];
        int *st = g->c130_left[idx];
        st[0] = c->hdrop; st[1] = c->adrop; st[2] = c->pdrop; st[3] = c->mdrop; st[4] = c->troops1 + c->troops2;
        e->pos[1] = 4000 + (rnd(g) >> 4); e->speed = 136; e->hp = 8;
        spawn_ring(g, e, side_of(g, 6), 32000 + (rnd(g) >> 1), (rnd(g) >> 1) - 8192);
        float amp = c->far_flag ? 9000 : 5000;
        e->yaw = toward(e, rr(g, amp), rr(g, amp));
        e->state = 2; e->timer = 8; e->i[0] = 0; e->i[1] = c->passes;
    }
    move_fwd(e);
    int *st = g->c130_left[idx];
    if (e->timer > 0) e->timer--;
    float d = hdist(e);
    if (d < 9000) e->i[0] = 1;                                 /* guess: drops only inside the arena */
    if (e->i[0] && d < 9000 && d > 800 && e->timer == 0) { c130_drop(g, e, idx); e->timer = 8; }
    if (e->i[0] && (fabsf(e->pos[0]) > 48000 || fabsf(e->pos[2]) > 48000)) {
        int left = st[0] + st[1] + st[2] + st[3] + st[4];
        if (--e->i[1] <= 0 || !left) {
            g->enemy -= st[4]; if (g->enemy < 0) g->enemy = 0;   /* undelivered troops never land */
            st[4] = 0; drop_unit(g, e); return;
        }
        e->yaw = fmodf(e->yaw + 180, 360); e->i[0] = 0;
    }
}

/* ---- friendly bomber (key B) ---- */
static void ai_bomber(Game *g, GameEnt *e) {
    if (e->state == GU_SPAWN) {
        e->pos[1] = 2240 + (rnd(g) >> 3); e->speed = 200;
        spawn_ring(g, e, 1 + (rnd(g) >> 13), 65000, rr(g, 4096));
        e->yaw = toward(e, rr(g, 2000), rr(g, 2000)); e->state = 2; e->i[0] = 0; e->timer = 0; e->hp = 4;
    }
    move_fwd(e);
    float d = hdist(e);
    if (d < 9000) e->i[0] = 1;
    if (e->i[0] && d > 70000) { drop_unit(g, e); return; }
    if (e->timer > 0) { e->timer--; return; }
    if (d > 9000) return;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) {     /* soldiers, ground units below */
        const GameEnt *t = &g->ents[i];
        if (t->kind != GK_SOLDIER || !t->active || t->state == SO_FALL || t->state == SO_DYING) continue;
        if (hypotf(t->pos[0] - e->pos[0], t->pos[2] - e->pos[2]) < 1500) goto drop;
    }
    for (int i = 0x25; i < 0x55; i++) {
        const GameEnt *t = &g->ents[i];
        if (t->kind >= GK_TANK && t->kind <= GK_APC3 && t->active && hypotf(t->pos[0] - e->pos[0], t->pos[2] - e->pos[2]) < 1500) goto drop;
    }
    return;
drop: {
        GameEnt *b = ent_alloc(g, GK_BOMB);
        if (b) { memcpy(b->pos, e->pos, sizeof b->pos); float fx, fz; fwd(e->yaw, &fx, &fz); b->vel[0] = fx * e->speed; b->vel[2] = fz * e->speed; b->active = 1; }
        e->timer = 12;
    }
}

static void ai_crate(Game *g, GameEnt *c) {
    c->pos[1] -= 10;                                           /* carrier falls 10/tick */
    if (c->pos[1] < game_ground(g, c->pos[0], c->pos[2]) + 300) { c->kind = GK_NONE; c->active = 0; }
}

void enemy_ai(Game *g) {
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        GameEnt *e = &g->ents[i];
        if (!e->active) continue;
        switch (e->kind) {
        case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3: ai_ground(g, e); break;
        case GK_JET: ai_jet(g, e); break;
        case GK_COBRA: ai_cobra(g, e); break;
        case GK_CH53: ai_ch53(g, e); break;
        case GK_C130: ai_c130(g, e); break;
        case GK_BOMBER: ai_bomber(g, e); break;
        case GK_SOLDIER: ai_soldier(g, e); break;
        case GK_CRATE: ai_crate(g, e); break;
        default: break;
        }
    }
}
