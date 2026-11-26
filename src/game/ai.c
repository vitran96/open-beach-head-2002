/* Enemy AI (spec/game/enemy-ai.md, spawning.md). Behaviour shape and numbers follow the spec;
   state numbering is our own. All randomness through rnd(g). */
#include <string.h>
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
    s->yaw = bearing(-x, -z); s->timer = 0; s->anim = 87; s->speed = 4.0f; return s;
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
static void ent_axes(const GameEnt *e, float c0[3], float c1[3], float c2[3]) {
    float cy = cosf(D2R(e->yaw)), sy = sinf(D2R(e->yaw)), cp = cosf(D2R(e->pitch)), sp = sinf(D2R(e->pitch)), cr = cosf(D2R(e->roll)), sr = sinf(D2R(e->roll));
    c0[0] = cr * cy + sr * sp * sy; c0[1] = sr * cp; c0[2] = -cr * sy + sr * sp * cy;
    c1[0] = -sr * cy + cr * sp * sy; c1[1] = cr * cp; c1[2] = sr * sy + cr * sp * cy;
    c2[0] = cp * sy; c2[1] = -sp; c2[2] = cp * cy;
}
static float toward(const GameEnt *e, float x, float z) { return bearing(x - e->pos[0], z - e->pos[2]); }
static float dist2(const GameEnt *e, float x, float z) { return hypotf(x - e->pos[0], z - e->pos[2]); }

/* ---- ground units (tank, APC1-3) ---- */
/* Vehicle placement (spec SPEC-GAME-091, BH2.exe 0x414344): four CORNER samples at (+-100 side, +-150 ahead); y = their mean. */
static void ground_align(Game *g, GameEnt *e) {
    float fx, fz; fwd(e->yaw, &fx, &fz); float rx = -fz, rz = fx;   /* right-hand side vector */
    float h[4];   /* front right, front left, back left, back right */
    static const float SIDE[4] = { 100, -100, -100, 100 }, AHEAD[4] = { 150, 150, -150, -150 };
    for (int i = 0; i < 4; i++) h[i] = game_ground(g, e->pos[0] + SIDE[i] * rx + AHEAD[i] * fx, e->pos[2] + SIDE[i] * rz + AHEAD[i] * fz);
    float front = (h[0] + h[1]) / 2, back = (h[2] + h[3]) / 2, right = (h[0] + h[3]) / 2, left = (h[1] + h[2]) / 2;
    e->pos[1] = (right + left) / 2;
    e->pitch = R2D(atan2f(front - back, 300)); e->roll = R2D(atan2f(right - left, 200));
}

/* Shared tail of tank and APC (0x40620E): rate smoothing, yaw, one move step, placement. */
static void ground_tail(Game *g, GameEnt *e, float tgt, float speed0) {
    e->f[2] = 0.1f * tgt + 0.9f * e->f[2];
    e->yaw += e->f[2] * speed0 * 0.0035f;                 /* yaw uses the speed from before this tick's acceleration, the move uses the new one */
    if (e->yaw < 0) e->yaw += 360; else if (e->yaw >= 360) e->yaw -= 360;
    move_fwd(e); ground_align(g, e);
}

static void gun_axis(const GameEnt *e, float ax[3]) {
    float wy = e->yaw + e->turret_yaw, cp = cosf(D2R(e->gun_pitch));
    ax[0] = -sinf(D2R(wy)) * cp; ax[1] = sinf(D2R(e->gun_pitch)); ax[2] = -cosf(D2R(wy)) * cp;
}

/* Exit queue (SPEC-GAME-080/081): six soldiers appear behind the carrier at the given offsets (a negative offset is ahead), `dy` from its
   centre, heading reversed, and walk out one at a time: the private wait value (offset - base) grows by 6 while below 6, then the soldier
   sinks `sink` per tick; each slides 6 along its heading every tick (ai_soldier, SO_EXIT). */
static void exit_queue(Game *g, GameEnt *e, const float *off, float dy, float base, float sink) {
    float fx, fz; fwd(e->yaw, &fx, &fz);
    for (int i = 0; i < 6; i++) {
        GameEnt *s = spawn_soldier(g, e->pos[0] - fx * off[i], e->pos[2] - fz * off[i], e->pos[1] + dy, SO_EXIT, e->slot);
        if (!s) continue;
        s->yaw = e->yaw + 180; if (s->yaw >= 360) s->yaw -= 360;
        s->f[2] = off[i] - base; s->f[3] = sink;
    }
}
static void deploy_soldiers(Game *g, GameEnt *e) {
    static const float OFF[6] = { 110, 50, -10, -70, -130, -190 };
    exit_queue(g, e, OFF, 40, 130, 2.4f);
    e->i[2] = 1;
}
enum { APC_PARKED = 0, APC_STOPPING = 6, APC_RAMP, APC_WAIT };   /* ground unit states after the drive/aim/fire states 2..5; APC1 ends parked (state 0) */

/* Shot along the gun axis (no aim noise: the unit only fires once the axis is within dot >= 0.9996 of the player, states 0x9/0xE). */
static GameEnt *fire_along(Game *g, int kind, const float from[3], const float ax[3], float speed, int dmg, float radius, int life) {
    GameEnt *b = ent_alloc(g, kind); if (!b) return NULL;
    for (int i = 0; i < 3; i++) { b->pos[i] = from[i]; b->vel[i] = ax[i] * speed; }
    b->hp = dmg; b->f[0] = radius; b->i[0] = life; b->sub = life == 130; b->active = 1;   /* sub 1 = APC3 pod rocket (draws the MISSILE object) */
    return b;
}

static void tank_fire(Game *g, GameEnt *e, int mount) {
    float ax[3]; gun_axis(e, ax);
    float org[3] = { e->pos[0], e->pos[1] + 170, e->pos[2] };
    if (e->kind == GK_APC2) {                               /* bullet 200 ahead of the mount, 500/tick, along the axis */
        float p[3] = { org[0] + ax[0] * 200, org[1] + ax[1] * 200, org[2] + ax[2] * 200 };
        fire_along(g, GK_EBULLET, p, ax, 500, 1, 300, 0); return;
    }
    if (e->kind == GK_APC3) {                               /* one rocket per volley, pod X = -+48, +65*Col2 (-65 fwd); 280/tick, life 130 */
        float y = D2R(e->yaw + e->turret_yaw), rx = cosf(y), rz = -sinf(y);
        float p[3] = { org[0] - ax[0] * 65 + rx * 48 * mount, org[1] - ax[1] * 65, org[2] - ax[2] * 65 + rz * 48 * mount };
        fire_along(g, GK_EROCKET, p, ax, 280, 5, 300, 130); return;
    }
    GameEnt *s = ent_alloc(g, GK_ESHELL); if (!s) return;
    for (int i = 0; i < 3; i++) { s->pos[i] = org[i] + ax[i] * 240; s->vel[i] = ax[i] * 500; }
    s->hp = 5; s->f[0] = 250; s->active = 1;
    ev(g, EV_FX_MUZZLE, s->pos, 400); ev(g, EV_SND_CANNONFAR, s->pos, 0);
}

/* Spawn ring with the rolls in the original's order: lateral first, then distance (BH2.exe @ 0x40660A; C leaves argument order unspecified). */
static void spawn_ring_rolled(Game *g, GameEnt *e, int side, float base, int dshift) {
    float lat = (float)(rnd(g) >> 1) - 8192;
    float dist = base + (float)(rnd(g) >> dshift);
    spawn_ring(g, e, side, dist, lat);
}

/* Air ring (BH2.exe 0x40AB55, 0x40CF29, 0x40EE88): rolls lateral, distance, then the side only when the level side is 0; the position is the
   rotation of (lateral, distance) by the yaw of that side, not an axis switch. Ground units keep spawn_ring_rolled. */
static void air_ring(Game *g, GameEnt *e, int group) {
    static const float YAW[4] = { 180, 0, 90, 270 };
    float lat = (float)(rnd(g) >> 1) - 8192;
    float dist = (float)(rnd(g) >> 1) + 32000;
    e->yaw = YAW[side_of(g, group) - 1];
    double r = (double)e->yaw * 0.0174532925, sn = sin(r), cs = cos(r);
    e->pos[0] = (float)(sn * dist + cs * lat); e->pos[2] = (float)(cs * dist - sn * lat);
}

/* Hover wobble below speed 30 (cobra 0x40E81F, CH53 0x4105A2): five sums of the four shared phases scaled by 1/(speed+1); yaw untouched.
   The CH53 pitch factor is 1.0, the cobra's 1.5. */
static void hover_wobble(const Game *g, GameEnt *e, float *pitch, float pitch_k) {
    if (e->speed >= 30.0f) return;
    float s[4]; for (int i = 0; i < 4; i++) s[i] = (float)sin(g->wob[i] * 0.0174532925);
    float k = (float)(1.0 / (e->speed + 1.0f));
    e->roll += (s[2] + s[3]) * k * 2.0f;
    *pitch += (s[0] + s[1] + s[2]) * k * pitch_k;
    e->pos[1] += (s[0] + s[1]) * k * 2.0f;
    e->pos[0] += (s[0] + s[2]) * k * 2.0f;
    e->pos[2] += (s[1] + s[2]) * k * 2.0f;
}

static void ai_ground(Game *g, GameEnt *e) {
    int tank = e->kind == GK_TANK, apc = !tank;
    int aggr = g->lv.aggression[0];
    if (e->state == GU_WRECK) { e->speed = fmaxf(e->speed - 1, 0); move_fwd(e); ground_align(g, e); return; }   /* brakes at -1 per tick, no AI */
    if (e->state == GU_SPAWN) {
        int side = side_of(g, kind_group(e->kind));
        for (int t = 0; t < 64; t++) {                      /* cap retries (original loops forever) */
            spawn_ring_rolled(g, e, side, 7500, 4);
            if (game_land(g, e->pos[0], e->pos[2])) break;
        }
        e->speed = 0;
        e->f[0] = e->f[1] = e->f[2] = 0; e->i[0] = 0; e->i[1] = 0; e->i[2] = 0; e->i[3] = 2;   /* no goal or lifetime roll here (0x40660A, 0x405235) */
        e->turret_yaw = e->gun_pitch = e->ramp = 0; e->state = 2; e->timer = -1; ground_align(g, e); return;   /* timer -1 marks the one silent state-2 tick below */
    }
    int first = e->state == 2 && e->timer == -1;   /* original state 2: one silent tick that starts driving; the APC rolls its lifetime here (0x406B38), the Tank rolls nothing (0x405504) */
    if (first) { if (apc) e->i[1] = 400 + (rnd(g) >> 8); e->timer = 0; }
    float gx = e->f[0], gz = e->f[1];
    int driving = e->state == 2;
    int turning = e->i[0] > 0;   /* wander turn running at the start of this tick: no dice (original state 6) */
    const float speed0 = e->speed;
    float accel = driving ? 0.5f : -0.5f;
    if (e->state == 5 && e->timer <= 0) accel = 0.5f;
    e->speed = clampf(e->speed + accel, 0, 20);

    /* steering */
    float tgt = 0;
    if (driving || e->state == 3) {
        int has_goal = !(gx == 0 && gz == 0);
        float err = has_goal ? wrap180(toward(e, gx, gz) - e->yaw) : 0;
        tgt = !has_goal || fabsf(err) < 0.5f ? 0 : clampf(err * 2, -24, 24);
        if (apc) tgt = e->timer == 1 ? e->f[3] : 0;   /* APCs never steer toward the player or a goal on their own (0x406B76); only the out-of-box turn (timer 1 = original state 4) holds +-24 */
        if (e->i[0] > 0) { tgt = e->i[0] > 1 ? e->f[3] : 0; e->i[0]--; }   /* wander turn: the tick whose timer reaches 0 sets the target back to 0 (0x407122) */
        int avoiding = 0;
        if (driving) {                                       /* Tank 0xC / APC 0x11 collision avoidance (<1500 units, +-200 origin, FX-32) */
            float fx, fz; fwd(e->yaw, &fx, &fz);
            for (int j = 0; j < GAME_LEVEL_ENTS; j++) {
                const GameEnt *o = &g->ents[j];
                if (o == e || !o->active || o->kind < GK_TANK || o->kind > GK_APC3 || o->state == GU_WRECK) continue;
                float dx = o->pos[0] - e->pos[0], dz = o->pos[2] - e->pos[2], d = hypotf(dx, dz);
                if (d > 1 && d < 1500 && (fx * dx + fz * dz) / d > 0.95f) { tgt = (fx * dz - fz * dx) > 0 ? 24 : -24; avoiding = 1; }
            }
            for (int k = 0; k < 4; k++) {
                float ox = (k & 1 ? 200.0f : -200.0f) - e->pos[0], oz = (k & 2 ? 200.0f : -200.0f) - e->pos[2], d = hypotf(ox, oz);
                if (d > 1 && d < 1500 && (fx * ox + fz * oz) / d > 0.9f) { tgt = (fx * oz - fz * ox) > 0 ? 24 : -24; avoiding = 1; }
            }
        }
        if (has_goal && !apc && !avoiding && e->i[0] <= 0 && fabsf(err) < 0.5f) e->yaw = toward(e, gx, gz);
    }
    const float s_rate = e->f[2], s_yaw = e->yaw, s_x = e->pos[0], s_z = e->pos[2];   /* a wander roll below re-runs the tail with its new target (the original's state body runs before the tail) */
    ground_tail(g, e, tgt, speed0);

    if (first) return;
    float bx, bz;
    switch (e->state) {
    case 2: {   /* the original's state body runs before the move: position tests use the position at the start of the tick (s_x, s_z) */
        if (g->ground_min && hdist(e) < g->ground_min) { e->state = apc && !e->i[2] ? APC_STOPPING : 3; break; }   /* comfort: stop-and-aim cycle at the minimum distance (SPEC-GAME-071) */
        if (apc) {
            /* APC state machine (BH2.exe 0x406B76 state 3, 0x406F4F state 4, 0x407090 state 5); timer: 0 = state 3, 1 = state 4 (goal turn), 2 = state 5 (wait for the box).
               State 3 order: wander dice, then the box test (outside: new goal, +-24, nothing else this tick), then halt (carrying) or aim rolls. The new target
               already drives this tick's tail. */
            float retarget = 0; int retail = 0;
            if (e->timer == 1) {
                if (cosf(D2R(wrap180(bearing(gx - s_x, gz - s_z) - s_yaw))) > 0.99f) { e->timer = 2; retail = 1; }   /* heading . goal > 0.99: target 0 */
            } else if (e->timer == 2) {
                if (fabsf(s_x) < 10000 && s_z < 10000) e->timer = 0;   /* the original tests z without fabs here (0x4070C3) */
            } else if (!turning) {
                int r6 = rnd(g) >> 6, wrolled = 0;
                if (r6 == 320 || r6 == 321) {   /* rate first, then the timer (0x406B9B) */
                    e->f[3] = (rnd(g) >> 11) - 7.5f; e->i[0] = 30 + (rnd(g) >> 9); retarget = e->f[3]; retail = 1; wrolled = 1;
                }
                if (fabsf(s_x) > 10000 || fabsf(s_z) > 10000) {
                    e->f[0] = (rnd(g) >> 3) - 2048; e->f[1] = (rnd(g) >> 3) - 2048;
                    e->f[3] = wrap180(bearing(e->f[0] - s_x, e->f[1] - s_z) - s_yaw) < 0 ? -24 : 24;
                    e->timer = 1; e->i[0] = 0; retarget = e->f[3]; retail = 1;
                } else if (!e->i[2]) {                         /* carrying: halt inside 2800 or when the 400..527 lifetime is spent (0x406E3D) */
                    e->i[1]--;
                    if (e->i[1] < 0 || hypotf(s_x, s_z) < 2800) e->state = APC_STOPPING;
                } else if (wrolled) {   /* the wander roll made this tick state 6: no aim roll (0x406E86, 0x406EE1) */
                } else if (e->kind != GK_APC3) { int ra = rnd(g) >> 6; if (ra >= 320 && ra <= aggr) e->state = 3; }   /* slots below 0x51: APC1 and APC2 (0x406E8F); APC1 never drives deployed, it parks */
                else if (e->i[3] > 0) { int ra = rnd(g) >> 6; if (ra >= 160 && ra < 164) e->state = 3; }
            }
            if (retail) { e->f[2] = s_rate; e->yaw = s_yaw; e->pos[0] = s_x; e->pos[2] = s_z; ground_tail(g, e, retarget, speed0); }
            if (e->state == APC_STOPPING) break;
        } else if (!turning) {   /* tank: a wander turn is the original's state 6 and only counts its timer, none of the state-3 body runs */
            /* Dice first (BH2.exe @ 0x405529): ONE roll for wander and aim; the box test follows (0x4055D4, SPEC-GAME-092) */
            int r6 = rnd(g) >> 6;
            if (r6 == 310 || r6 == 311) {   /* rate first, then the timer (0x40554E) */
                e->f[3] = (rnd(g) >> 11) - 7.5f; e->i[0] = 30 + (rnd(g) >> 9);
                e->f[2] = s_rate; e->yaw = s_yaw; e->pos[0] = s_x; e->pos[2] = s_z; ground_tail(g, e, e->f[3], speed0);   /* the new target already drives this tick's tail */
            }
            if (r6 >= 320 && r6 <= aggr) e->state = 3;
            if (hypotf(gx - s_x, gz - s_z) < 400) { e->f[0] = (rnd(g) >> 3) - 2048; e->f[1] = (rnd(g) >> 3) - 2048; }   /* shortcut: not found in the original state-3 bytes (KNOWN-GAPS 67), kept from the earlier port */
            if (fabsf(s_x) > 10000 || fabsf(s_z) > 10000) { e->f[0] = (rnd(g) >> 3) - 2048; e->f[1] = (rnd(g) >> 3) - 2048; }
        }
        /* turret returns to neutral while driving */
        e->turret_yaw -= clampf(e->turret_yaw, -1.5f, 1.5f); e->gun_pitch -= clampf(e->gun_pitch, -1.5f, 1.5f);
        if (e->kind != GK_APC1 && e->ramp > 0) e->ramp = fmaxf(e->ramp - 2, 0);   /* APC1 stays open */
        break; }
    case APC_STOPPING: if (e->speed <= 0) e->state = APC_RAMP; break;
    case APC_RAMP:                                             /* ramp rises 2 degrees per tick to 120 */
        e->ramp += 2;
        if (e->ramp >= 120) { deploy_soldiers(g, e); e->state = APC_WAIT; e->timer = 90; }
        break;
    case APC_WAIT:
        if (--e->timer > 0) break;
        if (e->kind == GK_APC1) e->state = APC_PARKED;          /* parks for good, still a target */
        else e->state = 2;                                      /* APC2/3 drive on like tanks, closing the ramp 2 per tick as they go */
        break;
    case 3: if (e->speed <= 0) e->state = 4; break;           /* braking */
    case 4: {                                                  /* aim turret at the origin */
        bx = -e->pos[0]; bz = -e->pos[2];
        float berr = wrap180(bearing(bx, bz) - e->yaw - e->turret_yaw);
        if (fabsf(berr) > 0.25f) { e->turret_yaw += clampf(berr, -1.5f, 1.5f); break; }
        float aim_y = e->kind == GK_APC3 ? 840.0f : 860.0f;
        float el = R2D(atan2f(aim_y - (e->pos[1] + 170), hypotf(bx, bz)));
        float perr = el - e->gun_pitch, ax[3], to[3] = { bx, aim_y - (e->pos[1] + 170), bz };
        float tl = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) + 1e-3f; gun_axis(e, ax);
        if ((ax[0] * to[0] + ax[1] * to[1] + ax[2] * to[2]) / tl < 0.9996f) e->gun_pitch += (perr > 0 ? 0.5f : -0.5f);   /* pitch hunts +-0.5 until dot >= 0.9996 */
        else { e->state = 5; e->timer = tank ? 75 : 60; }
        break; }
    case 5:
        e->timer--;
        if (tank && e->timer == 15) tank_fire(g, e, 0);
        if (e->kind == GK_APC2 && e->timer <= 20 && e->timer >= 14 && !(e->timer & 1)) tank_fire(g, e, 0);   /* 4 shots at T=20,18,16,14 */
        if (e->kind == GK_APC3 && e->timer == 20) { e->i[3]--; tank_fire(g, e, e->i[3] ? -1 : 1); }          /* volley 1 left pod, volley 2 right */
        if (e->timer <= 0) e->state = 2;
        break;
    }
}

/* ---- soldiers (SPEC-GAME-083) ---- */
/* choose (0x11): a new goal (random point while radial >= 2500, else the gun), heading, speed 4, then the box tests pick walk / far / near. */
static void so_choose(Game *g, GameEnt *s) {
    float gx = 0, gz = 0;
    if (hdist(s) >= 2500) { gx = (float)(rnd(g) >> 3) - 2048; gz = (float)(rnd(g) >> 3) - 2048; }
    s->f[0] = gx; s->f[1] = gz;
    s->yaw = bearing(gx - s->pos[0], gz - s->pos[2]); s->speed = 4.0f; s->state = SO_WALK;
    if (fabsf(s->pos[0]) > 2500 || fabsf(s->pos[2]) > 2500) s->state = SO_FAR;
    else if (fabsf(s->pos[0]) < 1200 && fabsf(s->pos[2]) < 1200) s->state = SO_NEAR;
}
/* one walking tick: slide along the heading (comfort scale SPEC-GAME-070), wrap the 79..92 counter; returns 1 on counter 88 (the once-per-14-ticks roll) */
static void so_move(Game *g, GameEnt *s) {
    float fx, fz; fwd(s->yaw, &fx, &fz);
    float v = s->speed * g->soldier_pct / 100;
    s->pos[0] += fx * v; s->pos[2] += fz * v; s->pos[1] = game_ground(g, s->pos[0], s->pos[2]);
}
static int so_step(Game *g, GameEnt *s) {
    so_move(g, s);
    if (s->anim > 92) s->anim = 79;
    return s->anim == 88;
}
/* aim A / B (SPEC-GAME-084): the rifle comes up for 6 ticks (A counter 14..20, B 1..7), standing still */
static void so_aim(GameEnt *s, int sense) { s->state = SO_AIM; s->i[3] = sense; s->speed = 0; s->anim = sense ? 0 : 13; }
/* strafe / run loops: counter range, end-roll counter and speed per (state, sense) */
static const struct { int lo, hi, roll; } LOOP[2][2] = { { { 51, 64, 64 }, { 65, 78, 78 } }, { { 27, 38, 30 }, { 39, 50, 47 } } };   /* [run][sense B] */
/* rifle shot (SPEC-GAME-021b): tracer flash 20 toward the gun, Rifle sample, 26.75 % of -1 shield, no flying bullet */
static void so_shoot(Game *g, GameEnt *s, float h) {
    float org[3] = { s->pos[0], s->pos[1] + h, s->pos[2] };
    float l = hdist(s) + 1, tr[3] = { s->pos[0] - s->pos[0] / l * 20, org[1], s->pos[2] - s->pos[2] / l * 20 };
    ev(g, EV_SND_RIFLE, org, 0); ev(g, EV_FX_MUZZLE, tr, 0);   /* arg 0: tracer flash */
    if (rnd(g) > 24000) player_hurt(g, 1);
}
/* temporary fire poses: stand 125..137 (fires at 137), crouch 118..124 up, fires, back down to 118; i[1] = 1 for a settled soldier (returns to it), else *choose* */
static void so_pose(GameEnt *s, int state, int first) { s->state = state; s->speed = 0; s->anim = first - 1; s->i[2] = 0; }
static void so_end(Game *g, GameEnt *s) {
    s->anim = 87; s->speed = 0; s->state = s->i[1] ? SO_IDLE : SO_CHOOSE;
    if (s->i[1]) s->timer = s->i[0] == 4 ? 90 : 30 + (rnd(g) >> 10);   /* settled: grenadier waits 90, riflemen 30..61 */
}
/* grenade launch (SPEC-GAME-085): from `from` toward `target` at `speed`; 8 rows, a ninth launch overwrites the oldest */
GameEnt *soldier_grenade(Game *g, const float from[3], const float target[3], float speed) {
    GameEnt *old = NULL; int n = 0;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) { GameEnt *e = &g->ents[i]; if (e->kind == GK_GRENADE && e->active) { n++; if (!old || e->i[1] < old->i[1]) old = e; } }
    if (n >= 8) { old->kind = GK_NONE; old->active = 0; }
    GameEnt *b = ent_alloc(g, GK_GRENADE); if (!b) return NULL;
    float d[3] = { target[0] - from[0], target[1] - from[1], target[2] - from[2] }, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (l < 1e-3f) l = 1;
    for (int c = 0; c < 3; c++) { b->pos[c] = from[c]; b->vel[c] = d[c] / l * speed; }
    b->hp = 5; b->f[0] = 200; b->i[1] = (int)++g->grenade_serial; b->active = 1;
    return b;
}
static void so_throw(GameEnt *s, int first) { s->state = SO_GRENADE; s->speed = 0; s->anim = first - 1; }   /* counter first..117, launch on 107 */

static void ai_soldier(Game *g, GameEnt *s) {
    s->anim++;
    float gh = game_ground(g, s->pos[0], s->pos[2]);
    switch (s->state) {
    case SO_FALL:                                                /* the hanging soldier sits 300 below its carrier, which falls 10 per tick with 0.992 damping (SPEC-GAME-082, FX-36) */
        s->pos[0] += s->vel[0]; s->pos[2] += s->vel[2];
        s->vel[0] *= 0.992f; s->vel[2] *= 0.992f;
        s->pos[1] -= 10;
        if (s->pos[1] < gh) { s->pos[1] = gh; s->state = SO_LAND; s->timer = 10; }
        break;
    case SO_LAND:
        if (--s->timer <= 0) { s->state = SO_CHOOSE; s->anim = 87; }
        break;
    case SO_EXIT: {
        float fx, fz; fwd(s->yaw, &fx, &fz); s->pos[0] += fx * 6; s->pos[2] += fz * 6;
        if (s->f[2] < 6) s->f[2] += 6; else s->pos[1] -= s->f[3];
        if (s->pos[1] < gh) { s->pos[1] = gh; s->state = SO_CHOOSE; s->anim = 87; s->f[2] = s->f[3] = 0; }   /* lands: choose */
        break; }
    case SO_CHOOSE: so_choose(g, s); break;
    case SO_FAR:
        so_step(g, s);
        if (fabsf(s->pos[0]) < 2500 && fabsf(s->pos[2]) < 2500) s->state = SO_CHOOSE;
        break;
    case SO_WALK:
        if (so_step(g, s) && !(fabsf(s->pos[0]) < 1200 && fabsf(s->pos[2]) < 1200)) {
            int r = rnd(g) >> 11;                                /* 0..15 */
            if (r == 2 || r == 4) so_aim(s, r == 4); else if (r == 6) so_pose(s, SO_RIFLE, 125);
        } else if (fabsf(s->pos[0]) < 1200 && fabsf(s->pos[2]) < 1200) s->state = SO_CHOOSE;
        break;
    case SO_NEAR:
        if (so_step(g, s)) {
            if (hdist(s) < 700) { s->speed = 0; s->state = SO_IDLE; s->i[1] = 1; break; }
            int r = rnd(g) >> 11;                                
            if (r == 1 || r == 3) so_aim(s, r == 3); else if (r == 5) so_pose(s, SO_RIFLE, 125); else if (r == 9) so_pose(s, SO_CROUCH, 118); else if (r == 13) { so_throw(s, 93); s->i[3] = 40; }
        } else if (hdist(s) < 700) { s->speed = 0; s->state = SO_IDLE; s->i[1] = 1; }
        break;
    case SO_IDLE:                                                /* settled (SPEC-GAME-085): shuffle 79..92; the first roll at counter 88 picks a permanent role */
        if (s->anim > 92) s->anim = 79;
        if (!s->i[0]) {
            if (s->anim != 88) break;
            s->i[0] = 1 + (rnd(g) >> 13);                        /* 1 stand rifle, 2 and 3 crouch rifle, 4 grenadier */
            s->timer = s->i[0] == 4 ? 90 : 15;
            break;
        }
        if (--s->timer > 0) break;
        if (s->i[0] == 4) { so_throw(s, 94); s->anim = 94; s->i[3] = 0; }
        else so_pose(s, s->i[0] == 1 ? SO_RIFLE : SO_CROUCH, s->i[0] == 1 ? 125 : 118);
        break;
    case SO_AIM:
        if (s->anim >= (s->i[3] ? 7 : 20)) {
            int run = rnd(g) >= 10000;                           /* 30.5 % strafe, 69.5 % run */
            s->state = run ? SO_RUN : SO_STRAFE; s->speed = run ? 8.0f : 4.0f; s->anim = LOOP[run][s->i[3]].lo - 1;
        }
        break;
    case SO_STRAFE: case SO_RUN: {
        int run = s->state == SO_RUN, b = s->i[3];
        float l = hdist(s) + 1e-3f, nx = s->pos[0] / l, nz = s->pos[2] / l;   /* tangent to the circle around the gun, opposite senses for A and B */
        s->yaw = bearing(b ? nz : -nz, b ? -nx : nx);
        so_move(g, s);
        if (s->anim > LOOP[run][b].hi) s->anim = LOOP[run][b].lo;
        if (s->anim == LOOP[run][b].roll && rnd(g) > 28000) { s->speed = 4.0f; s->state = SO_RECOVER; s->anim = (b ? 8 : 21) - 1; }
        break; }
    case SO_RECOVER:                                             /* fire and recover: 6 ticks (A 21..26, B 8..13), then choose */
        if (s->anim >= (s->i[3] ? 13 : 26)) { so_shoot(g, s, 80); so_end(g, s); }
        break;
    case SO_RIFLE:
        if (s->anim >= 137) { so_shoot(g, s, 80); so_end(g, s); }
        break;
    case SO_CROUCH:
        if (s->i[2]) { s->anim -= 2; if (s->anim <= 118) so_end(g, s); }                 /* counting back down */
        else if (s->anim >= 124) { so_shoot(g, s, 100); s->i[2] = 1; }
        break;
    case SO_GRENADE:                                             /* counter climbs to 117, the grenade leaves on 107; near throw speed 40, grenadier 20..35 */
        if (s->anim == 107) {
            float from[3] = { s->pos[0], s->pos[1] + 120, s->pos[2] }, tg[3];
            tg[0] = (float)(rnd(g) >> 6) - 256; tg[1] = 1024 + (float)(rnd(g) >> 5); tg[2] = (float)(rnd(g) >> 6) - 256;
            soldier_grenade(g, from, tg, s->i[3] ? 40.0f : 20.0f + (float)(rnd(g) >> 11));
        }
        if (s->anim > 117) so_end(g, s);
        break;
    case SO_BLAST:   /* counter climbs to its ceiling and holds; thrown flight until it falls below Y = 0 (SPEC-ENGINE-010a) */
        if (s->anim > s->timer) s->anim = s->timer;   /* anim was already stepped above */
        s->vel[0] *= 0.98f; s->vel[2] *= 0.98f; s->vel[1] -= 2;
        for (int c = 0; c < 3; c++) s->pos[c] += s->vel[c];
        if (s->pos[1] < 0) { s->kind = GK_NONE; s->active = 0; }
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
    { float sx = jit(g, 64), sy = jit(g, 32), sz = jit(g, 64);   /* integer jitter (rand>>8)-64 / (rand>>9)-32 as the original; X, Y, Z rolled in this order */
      float sp[3] = { e->pos[0] + sx, e->pos[1] + sy, e->pos[2] + sz }; ev(g, EV_FX_SMOKE, sp, e->kind); }
    float h_off = e->kind == GK_COBRA ? 200 : e->kind == GK_CH53 ? 300 : 100;
    if (e->pos[1] < game_ground(g, e->pos[0], e->pos[2]) + h_off) {
        ev_unit(g, EV_FX_EXPLOSION, e); ev(g, EV_SND_CRASH, e->pos, e->kind);
        if (e->kind == GK_JET || e->kind == GK_COBRA) {
            enemy_sub(g, 10);
            if (fabsf(e->pos[0]) < 300 && fabsf(e->pos[2]) < 300) { g->shield = g->shield > 5 ? g->shield - 5 : 0; g->shake = 2.0f; }   /* view shake and -5 only, no ExHit (BH2.exe @ 0x40C0B6) */
        }
        drop_unit(g, e);
    }
}

/* Jet (states from the jump table at 0x415210, spec/game/states.md): 2 cruise, 5 timed turn, 6 level out, 7 climb/descend turn, 8 altitude
   change, 9 return to (0,800,0), 12 gun-run aim, 13 gun-run fire (every 2nd tick), 14 pull-up. The ordnance run (states 10/11) needs the per-unit
   counter at +0x6C, which nothing ever initialises for jets, so it is unreachable in the original and is not modelled. */
#define J_CRUISE 2
#define J_FACE 3
#define J_INBOUND 4
#define J_TURN 5
#define J_LEVEL 6
#define J_CLIMB 7
#define J_ALT 8
#define J_RETURN 9
#define J_AIM 12
#define J_FIRE 13
#define J_PULL 14
#define JET_PR(e) ((e)->vel[0])     /* pitch rate and target pitch rate (state +0x48 / +0x4C); vel[1] is the crash fall speed */
#define JET_TPR(e) ((e)->vel[2])
static void ai_jet(Game *g, GameEnt *e) {
    int aggr = g->lv.aggression[1];
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    int spawned = e->state == GU_SPAWN;                        /* the spawn tick runs the shared tail only, no state body (0x40ACF4 -> 0x40C1F8) */
    if (spawned) {
        e->pos[1] = 2000 + (rnd(g) >> 3); e->speed = 160 + (rnd(g) >> 10);
        air_ring(g, e, 2);
        e->f[2] = e->pos[1]; e->f[3] = 0; e->i[0] = 0; e->state = J_CRUISE; e->hp = 4; JET_PR(e) = JET_TPR(e) = 0;
    }
    int out20 = fabsf(e->pos[0]) > 20000 || fabsf(e->pos[2]) > 20000, out16 = fabsf(e->pos[0]) > 16000 || fabsf(e->pos[2]) > 16000;
    float turn = (e->state == J_TURN || e->state == J_CLIMB) ? e->f[0] : 0, tgt = e->f[2];
    switch (spawned ? 0 : e->state) {
    case J_CRUISE: {
        int r6 = rnd(g) >> 6;
        if (r6 == 100 && !out20) { turn = e->f[0] = ((rnd(g) >> 12) - 3.5f) * 0.75f; e->i[0] = (rnd(g) >> 9) + 30; e->state = J_TURN; }
        else if (r6 == 300 && !out20) {                        /* turn while changing altitude (0x40ADBA): climb above 6000 descends, below 4000 climbs, between: pitch rate stays */
            turn = e->f[0] = (float)(rnd(g) >> 13) - 1.5f; e->i[0] = (rnd(g) >> 9) + 30; e->state = J_CLIMB;
            if (e->pos[1] > 6000) JET_TPR(e) = -1;
            if (e->pos[1] < 4000) JET_TPR(e) = 1;
        } else if (r6 == 400) { tgt = 2000 + (rnd(g) >> 4); JET_TPR(e) = tgt > e->pos[1] ? 1 : -1; e->state = J_ALT; }   /* 0x40AECB */
        else if (r6 >= 500 && r6 <= aggr && out16) { e->f[0] = 0; e->f[1] = 0; e->i[0] = 180; e->state = J_RETURN; }
        break; }
    case J_FACE: {
        float err = wrap180(toward(e, e->f[0], e->f[1]) - e->yaw);
        turn = (float)e->i[0];                                 /* sign rolled once at the turn-back (D7); leaving zeroes only the target rate */
        if (cosf(D2R(err)) > 0.99f) { turn = 0; e->state = J_INBOUND; }
        break; }
    case J_INBOUND:
        if (fabsf(e->pos[0]) < 25000 && fabsf(e->pos[2]) < 25000) { e->state = J_CRUISE; }
        break;
    case J_TURN: if (--e->i[0] <= 0) { turn = e->f[0] = 0; e->state = J_LEVEL; } break;
    case J_CLIMB:                                              /* state 7 (0x40B40D): timed; ends the tick after Y < 2500 */
        if (fabsf(e->pitch) > 20) JET_PR(e) = JET_TPR(e) = 0;
        if (e->pos[1] < 2500) e->i[0] = 1;
        if (--e->i[0] <= 0) {
            turn = e->f[0] = 0; e->state = J_LEVEL;
            if (e->pitch > 1) JET_TPR(e) = -1;
            if (e->pitch < -1) JET_TPR(e) = 1;
        }
        break;
    case J_ALT:                                                /* state 8 (0x40B52A): reaching the goal height reverses the pitch rate and levels out */
        if (fabsf(e->pitch) > 10) JET_PR(e) = JET_TPR(e) = 0;
        if (e->pitch <= 0 && e->pos[1] <= tgt) { JET_TPR(e) = 1; e->state = J_LEVEL; }
        if (e->pitch > 0 && e->pos[1] >= tgt) { JET_TPR(e) = -1; e->state = J_LEVEL; }
        break;
    case J_LEVEL:                                              /* state 6 (0x40B34D): snap the nose flat inside 0.5 deg, damp inside 5 deg */
        turn = 0;
        if (fabsf(e->pitch) < 0.5f) { e->pitch = 0; e->state = J_CRUISE; }
        if (fabsf(e->pitch) < 5) { e->pitch *= 0.75f; JET_PR(e) = JET_TPR(e) = 0; }
        break;
    case J_RETURN: {                                           /* turn up to 2 deg/tick toward the player, 180 ticks at most */
        float err = wrap180(toward(e, 0, 0) - e->yaw);
        if (--e->i[0] <= 0) { turn = 0; e->state = J_CRUISE; break; }
        if (fabsf(err) < 0.5f) { turn = 0; e->f[3] = 0; e->yaw = toward(e, 0, 0); e->state = J_AIM; }
        else turn = err > 0 ? 2 : -2;
        break; }
    case J_AIM: case J_FIRE: {
        float d3 = sqrtf(e->pos[0] * e->pos[0] + (e->pos[1] - GAME_PLAYER_Y) * (e->pos[1] - GAME_PLAYER_Y) + e->pos[2] * e->pos[2]);
        turn = 0; tgt = GAME_PLAYER_Y;                         /* nose follows the straight line to (0,800,0) */
        if (e->state == J_AIM) {
            float want_p = R2D(atan2f(GAME_PLAYER_Y - e->pos[1], hdist(e) + 1));
            if (fabsf(want_p - e->pitch) < 0.5f) e->state = J_FIRE;
        } else {
            if (!(e->i[0] & 1)) {
                float c0[3], c1[3], c2[3]; ent_axes(e, c0, c1, c2);
                float org[3] = { e->pos[0] - c2[0] * 800 - c1[0] * 50, e->pos[1] - c2[1] * 800 - c1[1] * 50, e->pos[2] - c2[2] * 800 - c1[2] * 50 };
                fire_at_player(g, GK_EBULLET, org, 500, 32, 1, 300);   /* every 2nd tick; jitter -32..31 per axis (0x4154B7) */
            }
            e->i[0]--;
        }
        if (d3 < 6000 || e->pos[1] < 1800 || e->i[0] <= 0) {
            JET_TPR(e) = e->state == J_FIRE && e->i[0] <= 0 && e->pos[1] >= 1800 ? 1.0f : 1.5f;   /* 0x40BC49 timer end 1.0; 0x40BBD7 / 0x40BC8F 1.5 */
            tgt = e->pos[1]; e->state = J_PULL;
        }
        break; }
    case J_PULL:                                               /* state 14 (0x40BCFC): pitch up until > 15 deg, hand over to state 7 above Y 2200 */
        tgt = e->pos[1];                                       /* no altitude goal of its own: cruise resumes where the climb ends */
        if (e->pitch > 15.0f) JET_TPR(e) = 0;
        if (e->pos[1] > 2200) { JET_TPR(e) = 0; e->i[0] = 1; e->state = J_CLIMB; }
        break;
    }
    e->f[3] = 0.08f * turn + 0.92f * e->f[3]; e->f[2] = tgt;
    e->roll = 30 * e->f[3];
    e->yaw += e->f[3]; if (e->yaw < 0) e->yaw += 360; else if (e->yaw >= 360) e->yaw -= 360;
    float prev_p = e->pitch, hs = 1;
    if (e->state != J_AIM && e->state != J_FIRE) {             /* pitch-rate model (0x40C1F8): rate = 0.92 rate + 0.08 target, pitch += rate, the nose vector moves the jet */
        JET_PR(e) = 0.92f * JET_PR(e) + 0.08f * JET_TPR(e);
        e->pitch += JET_PR(e); hs = cosf(D2R(e->pitch));
        e->pos[1] += e->speed * sinf(D2R(e->pitch));
    } else {
        climb_to(e, tgt, e->speed * fabsf(e->pos[1] - GAME_PLAYER_Y) / (hdist(e) + 1));   /* shortcut: the gun-run states 12/13 still follow the line to the player directly, the original steers them by pitch rate (0x40BA47..0x40BCFB) */
        e->pitch = 0.08f * e->pitch + 0.92f * prev_p;
    }
    { float sp = e->speed; e->speed = sp * hs; move_fwd(e); e->speed = sp; }
    if (e->state == J_CRUISE && (fabsf(e->pos[0]) > 25000 || fabsf(e->pos[2]) > 25000)) {   /* turn-back check after the move (0x40C48C): sign, goal x, goal z */
        e->state = J_FACE; e->i[0] = rnd(g) > 0x4000 ? 2 : -2;
        e->f[0] = (float)(rnd(g) >> 2) - 4096; e->f[1] = (float)(rnd(g) >> 2) - 4096;
    }
    if (e->pos[1] < 2240 && e->state < J_AIM) {                /* low-altitude probe (0x40C595): look 4000 ahead, pull up when 8*cell + 200 > Y */
        float fx, fz, cp = cosf(D2R(e->pitch)); fwd(e->yaw, &fx, &fz);
        float px = e->pos[0] + fx * cp * 4000, pz = e->pos[2] + fz * cp * 4000;
        float ground = fabsf(px) < 15000 && fabsf(pz) < 15000 ? game_ground_cell(g, px, pz) : 800;
        if (ground + 200 > e->pos[1]) { JET_TPR(e) = 1; e->state = J_PULL; }
    }
}

/* Cobra (jump table 0x41527C, spec/game/states.md): 2 cruise, 5 hover turn, 6 altitude change, 8 exit run, 9 rocket-run face, 10 rocket volley,
   11 gun-run face, 12 hold, 13 burst. Dice R = rand>>7 per tick in the cruise state. */
static void ai_cobra(Game *g, GameEnt *e) {
    int gA = g->lv.aggression[2];
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    int spawned = e->state == GU_SPAWN;                         /* the spawn tick runs the shared tail only (0x40D0B8 -> 0x40E60F), no rand in it */
    if (spawned) {
        e->pos[1] = 1500 + (rnd(g) >> 5); e->speed = 140;
        air_ring(g, e, 4);
        e->f[2] = e->pos[1]; e->f[3] = 0; e->i[0] = 0; e->state = 2; e->hp = 8; e->i[1] = 0; e->pitch = 0;
    }
    float turn = e->state == 5 ? e->f[0] : 0, tgt = e->f[2], accel = 0, pitch_t = 0;
    float c0[3], c1[3], c2[3]; ent_axes(e, c0, c1, c2);
    float org[3] = { e->pos[0] - c2[0] * 600 - c1[0] * 190, e->pos[1] - c2[1] * 600 - c1[1] * 190, e->pos[2] - c2[2] * 600 - c1[2] * 190 };
    int in15 = fabsf(e->pos[0]) < 15000 && fabsf(e->pos[2]) < 15000;
    float ax = fabsf(e->pos[0]), az = fabsf(e->pos[2]);
    switch (spawned ? 0 : e->state) {
    case 2: {
        int R = rnd(g) >> 7;
        int zone = ax <= 12000 && e->pos[2] <= 3000 && e->pos[2] >= -12000 && (ax > 4000 || az > 4000);   /* not too close to the player */
        if (R == 20 && in15) { turn = e->f[0] = (float)(rnd(g) >> 13) - 1.5f; e->i[0] = (rnd(g) >> 7) + 30; e->state = 5; }
        else if (R == 30) { tgt = 1000 + (rnd(g) >> 5); e->state = 6; }
        else if (R >= 40 && R <= gA && zone && e->speed >= 130) { e->state = 11; }          /* gun run */
        else if (R >= 50 && R <= 53 && (ax > 10000 || az > 10000) && e->speed >= 130) { e->i[0] = 150; e->state = 9; }   /* rocket run */
        else if (e->i[3] && (ax > 20000 || az > 20000)) {                   /* strayed out: turn back toward the arena */
            float err = wrap180(toward(e, 0, 0) - e->yaw); turn = fabsf(err) < 2 ? 0 : err > 0 ? 2 : -2;
            if (fabsf(err) < 2) e->i[3] = 0;
        }
        if (e->state == 2 && (ax > 20000 || az > 20000) && e->pos[0] * -sinf(D2R(e->yaw)) + e->pos[2] * -cosf(D2R(e->yaw)) > 0) e->i[3] = 1;   /* heading away */
        break; }
    case 5: if (--e->i[0] <= 0) { turn = e->f[0] = 0; e->state = 2; } break;
    case 6: if (fabsf(e->pos[1] - tgt) < 20) e->state = 2; break;
    case 11: case 9: {                                          /* face the player (+-2 deg/tick), then run / volley */
        float err = wrap180(toward(e, 0, 0) - e->yaw);
        accel = e->state == 11 ? -2 : 0; pitch_t = e->state == 11 ? 25 : 0;
        if (e->state == 9 && --e->i[0] <= 0) { turn = 0; e->state = 2; break; }
        if (fabsf(err) < 0.5f) {
            turn = 0; e->f[3] = 0; e->yaw = toward(e, 0, 0);
            if (e->state == 11) { e->timer = (rnd(g) >> 9) + 60; e->state = 12; }          /* hold 60..123 ticks */
            else { e->timer = 34; e->state = 10; }
        } else if (fabsf(err) < 32.0f) turn = 0.0625f * err;
        else turn = err > 0 ? 2 : -2;
        break; }
    case 10:                                                    /* volley: a rocket at T = 32, 24, 16, 8 (CMD every 8th tick) */
        if (!(e->timer & 7)) {
            float dir[3] = { -c2[0], -c2[1], -c2[2] };
            int pod = (e->i[1]++ & 1) ? 1 : -1;                 /* pods +-105 * Col 0 lateral, -165 * Col 1 local down (FX-39) */
            float p[3] = { e->pos[0] + c0[0] * 105 * pod - c1[0] * 165, e->pos[1] + c0[1] * 105 * pod - c1[1] * 165, e->pos[2] + c0[2] * 105 * pod - c1[2] * 165 };
            fire_along(g, GK_EROCKET, p, dir, 280, 5, 300, 100);
        }
        if (--e->timer <= 0) e->state = 2;
        break;
    case 12:
        if (--e->timer <= 0) {                                  /* one aim point per burst: X,Z -128..127, Y 672..927 */
            e->vel[0] = (float)((rnd(g) >> 7) - 128); e->vel[1] = (float)((rnd(g) >> 7) + 672); e->vel[2] = (float)((rnd(g) >> 7) - 128);
            e->timer = (rnd(g) >> 10) + 16; e->state = 13;      /* burst 16..47 ticks */
        }
        accel = -2; pitch_t = 25;
        break;
    case 13:
        if (!(e->timer & 3)) fire_at(g, GK_EBULLET, org, e->vel, 500, 64, 1, 300);   /* every 4th tick, jitter -64..63 */
        accel = -2;
        if (--e->timer <= 0) { e->timer = 60; e->state = 8; e->vel[0] = e->vel[1] = e->vel[2] = 0; }
        break;
    case 8: accel = 2; pitch_t = -25; if (--e->timer <= 0) { e->state = 2; } break;       /* accelerate and fly through */
    }
    e->f[3] = 0.05f * turn + 0.95f * e->f[3]; e->f[2] = tgt;
    e->speed = clampf(e->speed + accel, 0, 140);
    float np = 0.05f * (e->pitch + clampf(pitch_t - e->pitch, -2, 2)) + 0.95f * e->pitch;
    e->roll = 30 * e->f[3]; e->yaw += e->f[3]; if (e->yaw < 0) e->yaw += 360; else if (e->yaw >= 360) e->yaw -= 360;
    float gh = game_ground(g, e->pos[0], e->pos[2]);
    climb_to(e, fmaxf(tgt, gh + 400), 10);
    e->pitch = np;                                              /* climb_to derives a pitch from the climb: keep the smoothed nose angle */
    hover_wobble(g, e, &e->pitch, 1.5f);                        /* below speed 30 (0x40E81F); after climb_to so its altitude pull does not undo the Y part */
    move_fwd(e);
}

static void ai_ch53(Game *g, GameEnt *e) {
    int idx = e->slot - SLOT_CH53;
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    int spawned = e->state == GU_SPAWN;                         /* the spawn tick runs the shared tail only (0x40F018 -> 0x41039A), no rand in it */
    if (spawned) {
        e->pos[1] = 2500 + (rnd(g) >> 6); e->speed = 140; e->hp = 8;   /* speed and max 140 (0x40EE15); nothing raises the max */
        air_ring(g, e, 5);
        e->f[0] = e->f[1] = 0; e->state = 2; e->i[0] = 0; e->timer = -1;   /* timer -1: the goal is rolled on the next tick (original state 2, 0x40F01D) */
    }
    int goal_tick = !spawned && e->state == 2 && e->timer == -1;
    if (goal_tick) {
        float gx = 0, gz = 0;
        for (int t = 0; t < 32; t++) {
            gx = ((rnd(g) & 1) ? -1 : 1) * (2500 + 20 * (rnd(g) >> 6)); gz = ((rnd(g) & 1) ? -1 : 1) * (2500 + 20 * (rnd(g) >> 6));
            int ok = game_land(g, gx, gz);
            for (int o = 0; o < 8 && ok; o++) {
                const GameEnt *p = &g->ents[SLOT_CH53 + o];
                if (o < idx && p->kind == GK_CH53 && p->active && p->state > GU_SPAWN && hypotf(p->f[0] - gx, p->f[1] - gz) < 1000) ok = 0;
            }
            if (ok) break;
        }
        e->f[0] = gx; e->f[1] = gz; e->timer = 0;
    }
    float d = dist2(e, e->f[0], e->f[1]), gh = game_ground(g, e->pos[0], e->pos[2]);
    switch (spawned || goal_tick ? 0 : e->state) {
    case 2:                                                    /* enter and approach */
        turn_to(e, toward(e, e->f[0], e->f[1]), 3);
        if (d < 4800) e->speed = clampf(e->speed - 4, 0, 140);
        climb_to(e, d < 4830 ? gh + 338 : fmaxf(e->pos[1], gh + 600), 12);
        if (d < 4830 && e->speed <= 0 && e->pos[1] <= gh + 340) { e->state = 3; e->timer = 0; }
        break;
    case 3:                                                    /* ramp opens (+2 per tick to 35), then the 6 soldiers leave */
        e->ramp = clampf(e->ramp + 2, 0, 35);
        if (e->ramp >= 35) {
            static const float OFF[6] = { 290, 210, 130, 50, -30, -110 };
            exit_queue(g, e, OFF, -270, 310, 2.6f);
            e->i[0] = 1; e->state = 4; e->timer = 90;
        }
        break;
    case 4: if (--e->timer <= 0) e->state = 5; break;           /* 90-tick wait after the release */
    case 5:                                                    /* close ramp, climb out */
        e->ramp = clampf(e->ramp - 2, 0, 35);
        turn_to(e, bearing(e->pos[0], e->pos[2]), 3);
        e->speed = clampf(e->speed + 3, 0, 140); e->pitch = 25;
        climb_to(e, 3000, 8);
        /* shortcut: the original respawns and repeats; cargo is spent so we just despawn */
        if (fabsf(e->pos[0]) > 60000 || fabsf(e->pos[2]) > 60000) { drop_unit(g, e); return; }
        break;
    }
    if (e->state == 2 || (e->state == 5 && e->ramp <= 0)) { float p = e->pitch; hover_wobble(g, e, &p, 1.0f); e->pitch = p; }   /* not while the ramp works (original states 7..9, 0x410586) */
    move_fwd(e);
}

/* One drop (BH2.exe 0x409A9F..0x40A263): ONE roll, k = min(r>>12, 4); an empty stock falls back troops, h, a, p, m (0x409B78..0x409C27).
   Returns 0 when everything is empty: troops2 becomes the first wave and no drop happens (0x40A26E). */
static int c130_drop(Game *g, GameEnt *e, int idx) {
    int *st = g->c130_left[idx];
    int k = rnd(g) >> 12; if (k > 4) k = 4;
    if (st[k] <= 0) k = st[4] > 0 ? 4 : st[0] > 0 ? 0 : st[1] > 0 ? 1 : st[2] > 0 ? 2 : st[3] > 0 ? 3 : -1;
    if (k < 0) { st[4] = st[5]; st[5] = 0; return 0; }
    st[k]--;
    if (k == 4) {
        GameEnt *s = spawn_soldier(g, e->pos[0], e->pos[2], e->pos[1] - 300, SO_FALL, e->slot);   /* local offset (0, -300, 0) under the carrier, no rolls (0x40A164) */
        if (s) { float fx, fz; fwd(e->yaw, &fx, &fz); s->vel[0] = fx * e->speed; s->vel[2] = fz * e->speed; }
    }
    else {
        /* BH2.exe 0x40A059..0x40A13A / 0x409E0D: each prize kind has a ring of 4 slots; a new drop overwrites the oldest, there is no cap.
           Only the 4th mdrop slot (0x1D5) gives no missiles (0x4161AC) -> i[1] = 1. */
        GameEnt *c = NULL; int cnt = 0;
        for (int j = 0; j < GAME_MAX_ENTS; j++) if (g->ents[j].active && g->ents[j].kind == GK_CRATE && g->ents[j].sub == k) {
            cnt++; if (!c || g->ents[j].i[0] < c->i[0]) c = &g->ents[j];
        }
        if (cnt < 4) c = ent_alloc(g, GK_CRATE);
        if (c) {
            int ring = g->crate_ring[k]++ & 3;
            c->pos[0] = e->pos[0]; c->pos[1] = e->pos[1] - 250; c->pos[2] = e->pos[2]; c->sub = k; c->active = 1; c->parent = e->slot;
            c->i[0] = (int)g->crate_ring[k]; c->i[1] = k == 3 && ring == 3;
        }
    }
    return 1;
}

static void ai_c130(Game *g, GameEnt *e) {
    int idx = e->slot - SLOT_C130;
    if (e->state == GU_DEAD_FALL) { air_dead(g, e); return; }
    if (e->state == GU_SPAWN) {
        const ObhC130 *c = &g->lv.c130[idx];
        int *st = g->c130_left[idx];
        st[0] = c->hdrop; st[1] = c->adrop; st[2] = c->pdrop; st[3] = c->mdrop; st[4] = c->troops1; st[5] = c->troops2;   /* troops2 = second wave */
        e->pos[1] = 4000 + (rnd(g) >> 4); e->speed = 140; e->hp = 8;
        static const float c130_yaws[5] = { 0, 180, 0, 90, 270 };
        float yaw = g->lv.side[6] == 0 ? (rnd(g) >> 7) * 1.40625f : c130_yaws[g->lv.side[6] <= 4 ? g->lv.side[6] : 0];
        float dist = 32000 + (rnd(g) >> 1);
        int lane = (rnd(g) >> 2) - 4096;
        if (c->far_flag && abs(lane) < 4096) lane += lane >= 0 ? 4096 : -4096;   /* far planes fly beside the player's axis */
        float r = D2R(yaw), sn = sinf(r), cs = cosf(r);
        e->pos[0] = sn * dist + cs * lane; e->pos[2] = cs * dist - sn * lane;
        e->yaw = yaw;
        e->state = 2; e->timer = 8; e->i[0] = 0; e->i[1] = c->passes;
    }
    else {
        /* Original states 2/3 (0x409809, 0x4099F3), both on the position BEFORE this tick's move: the box test (strict) arms the drops with timer 1,
           the next tick counts it down and drops when d > 800 (the timer is not clamped), then every 8 ticks. i[0]: 0 = state 2, 1 = state 3, 2 = state 4 (all spent, flying out). */
        float box = g->lv.c130[idx].far_flag ? 9000 : 5000, d = hdist(e);
        if (!e->i[0]) {
            if (fabsf(e->pos[0]) < box && fabsf(e->pos[2]) < box) {
                const ObhC130 *c = &g->lv.c130[idx]; int *st = g->c130_left[idx];
                e->i[0] = 1; e->timer = 1;
                st[0] = c->hdrop; st[1] = c->adrop; st[2] = c->pdrop; st[3] = c->mdrop;   /* every arming refills the crate stock from the level (0x4098A7, 0x40999A); troops are not refilled */
            }
        }
        else if (e->i[0] == 1 && --e->timer <= 0 && d > 800) { if (c130_drop(g, e, idx)) e->timer = 8; else e->i[0] = 2; }
    }
    move_fwd(e);
    int *st = g->c130_left[idx];
    if (e->i[0] && (fabsf(e->pos[0]) > 48000 || fabsf(e->pos[2]) > 48000)) {
        if (--e->i[1] <= 0) {   /* passes only (0x40A2F6); an empty plane still flies its passes */
            g->enemy -= st[4] + st[5]; if (g->enemy < 0) g->enemy = 0;   /* undelivered troops never land */
            st[4] = st[5] = 0; drop_unit(g, e); return;
        }
        e->yaw = fmodf(e->yaw + 180, 360); e->i[0] = 0;
    }
}

/* ---- friendly bomber (key B), states from the table at 0x415264: 2 inbound, 3 random delay, 4 four drops, 5 fly out ---- */
static void bomb_drop(Game *g, GameEnt *e) {
    GameEnt *b = ent_alloc(g, GK_BOMB); if (!b) return;
    float fx, fz; fwd(e->yaw, &fx, &fz);
    float side = (e->i[2]++ & 1) ? -40 : 40;                   /* ring parity picks the pod: +-40 along the side axis */
    b->pos[0] = e->pos[0] - fz * side; b->pos[1] = e->pos[1]; b->pos[2] = e->pos[2] + fx * side;
    b->vel[0] = fx; b->vel[1] = 0; b->vel[2] = fz; b->f[1] = e->speed;   /* horizontal push = carrier speed, -1 per tick */
    b->active = 1;
}
static void ai_bomber(Game *g, GameEnt *e) {
    if (e->state == GU_SPAWN) {
        e->pos[1] = 2240 + (rnd(g) >> 4); e->speed = 200;               /* e->yaw = the raid heading, set when B is pressed */
        float fx, fz, lat = (float)(rnd(g) >> 2) - 4096;                  /* lateral first, then distance (0x40C79A) */
        float dist = 65000 + 4 * (float)rnd(g); fwd(e->yaw, &fx, &fz);
        e->pos[0] = -fx * dist - fz * lat; e->pos[2] = -fz * dist + fx * lat;
        e->state = 2; e->i[2] = 0; e->timer = 0; e->hp = 4;
    }
    switch (e->state) {
    case 2: if (hdist(e) < 18000) { e->timer = rnd(g) >> 10; e->state = 3; } break;
    case 3: if (--e->timer <= 0) { e->timer = 32; e->state = 4; } break;
    case 4:
        if (!(e->timer & 7)) bomb_drop(g, e);                  /* T = 32, 24, 16, 8 */
        if (--e->timer <= 0) e->state = 5;
        break;
    case 5:
        if (fabsf(e->pos[0]) > 60000 || fabsf(e->pos[2]) > 60000) { drop_unit(g, e); return; }
        break;
    }
    move_fwd(e);
}

static void ai_crate(Game *g, GameEnt *c) {
    c->pos[1] -= 10;                                           /* carrier falls 10/tick */
    if (c->pos[1] < game_ground(g, c->pos[0], c->pos[2]) + 300) { c->kind = GK_NONE; c->active = 0; }
}

void ai_unit(Game *g, GameEnt *e) {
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

void enemy_ai(Game *g) {
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        GameEnt *e = &g->ents[i];
        if (!e->active) continue;
        if (e->hold == 1) continue;                    /* dev hold (SPEC-DEBUG-103): the AI does not run, no rand calls */
        if (e->hold == 2) {                            /* body frozen, turret/gun/timers still run */
            float p[3] = { e->pos[0], e->pos[1], e->pos[2] }, yaw = e->yaw, pitch = e->pitch, roll = e->roll;
            ai_unit(g, e);
            memcpy(e->pos, p, sizeof p); e->yaw = yaw; e->pitch = pitch; e->roll = roll; e->speed = 0;
            continue;
        }
        ai_unit(g, e);
    }
}
