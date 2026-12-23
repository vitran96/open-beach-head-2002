/* Enemy AI (spec/game/enemy-ai.md, spawning.md). Behaviour shape and numbers follow the spec; the air units and the ground units (SPEC-GAME-094..100)
   use the original's state numbers, the soldiers their own. All randomness through rnd(g). */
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
    s->pos[0] = x; s->pos[1] = y; s->pos[2] = z; s->state = state; if (parent >= 0 && (state == SO_FALL || s - g->ents < 0x1c6)) s->parent = parent; s->active = 1;
    s->yaw = bearing(-x, -z); s->timer = 0; s->anim = 87; s->speed = 4.0f; fwd(s->yaw, &s->vel[0], &s->vel[2]); return s;   /* heading toward the gun until a state sets its own */
}

/* ---- movement helpers ---- */
void move_fwd(GameEnt *e) { float x, z; fwd(e->yaw, &x, &z); e->pos[0] = (float)((double)e->pos[0] + (double)x * e->speed); e->pos[2] = (float)((double)e->pos[2] + (double)z * e->speed); }   /* x87: product and sum stay wide, one store rounding (0x413FB7, SPEC-GAME-123) */
static void ent_axes(const GameEnt *e, float c0[3], float c1[3], float c2[3]) {
    float cy = (float)cos(D2R(e->yaw)), sy = (float)sin(D2R(e->yaw)), cp = (float)cos(D2R(e->pitch)), sp = (float)sin(D2R(e->pitch)), cr = (float)cos(D2R(e->roll)), sr = (float)sin(D2R(e->roll));
    c0[0] = cr * cy + sr * sp * sy; c0[1] = sr * cp; c0[2] = -cr * sy + sr * sp * cy;
    c1[0] = -sr * cy + cr * sp * sy; c1[1] = cr * cp; c1[2] = sr * sy + cr * sp * cy;
    c2[0] = cp * sy; c2[1] = -sp; c2[2] = cp * cy;
}
static float toward(const GameEnt *e, float x, float z) { return bearing(x - e->pos[0], z - e->pos[2]); }
static float dist2(const GameEnt *e, float x, float z) { return hypotf(x - e->pos[0], z - e->pos[2]); }

/* BH2.exe 0x414b87/414c5e: acos(span / (float)sqrt(span^2 + d^2)) * 57.2957795, negated when a < b (keeps 0 when d^2 < float ulp). */
static float align_deg(float a, float b, float span) {
    float d = a - b, hyp = (float)sqrt((double)span * span + (double)d * d);
    double c = (double)span / hyp;
    float deg = (float)(acos(c > 1.0 ? 1.0 : c) * 57.2957795);
    return a < b ? -deg : deg;
}

/* ---- ground units (tank, APC1-3) ---- */
/* Vehicle placement (spec SPEC-GAME-091, BH2.exe 0x414344): four CORNER samples at (+-100 side, +-150 ahead); y = their mean. */
static void ground_fwd(float yaw, float *x, float *z) { double r = (double)yaw * 0.0174532925; *x = (float)-sin(r); *z = (float)-cos(r); }
static void ground_align(Game *g, GameEnt *e) {
    float fx, fz; ground_fwd(e->yaw, &fx, &fz); float rx = -fz, rz = fx;   /* right-hand side vector */
    float h[4];   /* front right, front left, back left, back right */
    static const float SIDE[4] = { 100, -100, -100, 100 }, AHEAD[4] = { 150, 150, -150, -150 };
    for (int i = 0; i < 4; i++) h[i] = game_ground(g, e->pos[0] + SIDE[i] * rx + AHEAD[i] * fx, e->pos[2] + SIDE[i] * rz + AHEAD[i] * fz);
    float front = (h[0] + h[1]) / 2, back = (h[2] + h[3]) / 2, right = (h[0] + h[3]) / 2, left = (h[1] + h[2]) / 2;
    e->pos[1] = (right + left) / 2;
    e->pitch = align_deg(front, back, 300.0f); e->roll = align_deg(right, left, 200.0f);
}

/* Ground unit states use the original's numbers (derived-2026-11-28.md D14, D15; spec SPEC-GAME-097). Tank and APC share 2..6 and the avoidance
   state; the tank's 7..0xB and the APC's 7..0x12 are different bodies. */
enum { G_START = 2, G_DRIVE, G_TURN, G_HOME, G_WANDER,
       T_BRAKE = 7, T_TURRET, T_GUN, T_FIRE, T_RESUME, T_AVOID,                                     /* tank orig 7..0xC */
       A_HALT = 7, A_HALTWAIT, A_RAMP, A_WAIT, A_CLOSE, A_BRAKE, A_TURRET, A_GUN, A_FIRE2, A_RESUME, A_AVOID, A_VOLLEY,   /* APC orig 7..0x12 */
       APC_PARKED = 0 };
#define GOAL_Y_TANK 860.0f
#define GOAL_Y_APC3 840.0f

/* Turret and gun return one step toward 0 (tail e, and the body of orig 4): yaw by clamp(yaw, +-1.5), pitch by itself when |pitch| <= 1, else by 0.5. */
static void turret_return(Game *g, GameEnt *e) {
    /* a non-zero angle goes through the frame local first (0x40593a, 0x4064b3, 0x407f9e copies; pitch 0x4059d1, 0x40654a, 0x408035) */
    if (e->turret_yaw != 0) g->frame_tmp = clampf(e->turret_yaw, -1.5f, 1.5f);
    e->turret_yaw -= clampf(e->turret_yaw, -1.5f, 1.5f);
    if (e->gun_pitch != 0) g->frame_tmp = fabsf(e->gun_pitch) <= 1.0f ? e->gun_pitch : (e->gun_pitch > 0 ? 0.5f : -0.5f);
    e->gun_pitch -= fabsf(e->gun_pitch) <= 1.0f ? e->gun_pitch : (e->gun_pitch > 0 ? 0.5f : -0.5f);
}

/* Shared tail of tank and APC (0x40620E, 0x407CEF): rate smoothing toward the held target f[3], yaw with the speed from before this tick's acceleration
   (the body, which runs first, may have set accel and f[3]), speed update, one move step, the turret return after a body that ended in state 3, placement. */
static void ground_tail(Game *g, GameEnt *e) {
    double rate = 0.9 * e->f[2] + 0.1 * e->f[3];      /* double chain (0x43A1B0, 0x43A010, yaw step 0x43A1B8), one float store each */
    e->f[2] = (float)rate;
    e->yaw = (float)(e->yaw + rate * e->speed * 0.0035);
    if (e->yaw > 180) e->yaw -= 360; else if (e->yaw < -180) e->yaw += 360;      /* the original keeps [-180, 180] */
    e->speed += e->accel;
    if (e->speed > 20) { e->speed = 20; e->accel = 0; }
    if (e->speed < 0) { e->speed = 0; e->accel = 0; }
    { float x, z; ground_fwd(e->yaw, &x, &z); e->pos[0] = (float)((double)e->pos[0] + (double)x * e->speed); e->pos[2] = (float)((double)e->pos[2] + (double)z * e->speed); }
    if (e->state == G_DRIVE && e->kind != GK_APC1) turret_return(g, e);
    ground_align(g, e);
}

/* Exit queue (SPEC-GAME-080/081): six soldiers appear behind the carrier at the given offsets (a negative offset is ahead), `dy` from its
   centre, heading reversed, and walk out one at a time: the private wait value (offset - base) grows by 6 while below 6, then the soldier
   sinks `sink` per tick; each slides 6 along its heading every tick (ai_soldier, SO_EXIT). */
static void exit_queue(Game *g, GameEnt *e, const float *off, float dy, float base, float sink) {
    float fx, fz; fwd(e->yaw, &fx, &fz);
    for (int i = 0; i < 6; i++) {
        GameEnt *s = spawn_soldier(g, e->pos[0] - fx * off[i], e->pos[2] - fz * off[i], e->pos[1] + dy, SO_EXIT, e->slot);
        if (!s) continue;
        s->yaw = e->yaw + 180; if (s->yaw >= 360) s->yaw -= 360; s->speed = 6; fwd(s->yaw, &s->vel[0], &s->vel[2]);
        s->f[2] = off[i] - base; s->f[3] = sink;
    }
}
static void deploy_soldiers(Game *g, GameEnt *e) {
    static const float OFF[6] = { 110, 50, -10, -70, -130, -190 };
    exit_queue(g, e, OFF, 40, 130, 2.4f);
    e->i[2] = 1;
}

/* Shot along the gun axis (no aim noise: the unit only fires once the axis is within dot >= 0.9996 of the player, states 0x9/0xE). */
static GameEnt *fire_along(Game *g, int slot, int kind, const float from[3], const float ax[3], float speed, int dmg, float radius, int life) {
    GameEnt *b;
    if (slot < 0) b = ent_alloc(g, kind);
    else {                                                  /* fixed slot (APC3 pods): overwrites the occupant (as the soldier overflow does) */
        b = &g->ents[slot];
        memset(b, 0, sizeof *b); b->kind = kind; b->slot = -1; b->parent = -1;
    }
    if (!b) return NULL;
    for (int i = 0; i < 3; i++) { b->pos[i] = from[i]; b->vel[i] = ax[i] * speed; }
    b->hp = dmg; b->f[0] = radius; b->i[0] = life; b->sub = life == 130; b->active = 1;   /* sub 1 = APC3 pod rocket (draws the MISSILE object) */
    return b;
}

static void gun_fwd(const GameEnt *e, float ax[3], float org[3], float *right);
/* Ground shot of a cmd request (tank 1; APC2 1; APC3 2), made by enemy_fire after the flight pass from the post-move pose. */
static void ground_fire(Game *g, GameEnt *e, int cmd) {
    (void)cmd;
    float ax[3], org[3], right[3]; gun_fwd(e, ax, org, right);   /* org = render position of the gun child (0x420600, 0x420913, 0x420B1B) */
    if (e->kind == GK_APC2) {                               /* bullet 200 ahead of the mount, 500/tick, along the axis */
        float p[3] = { org[0] + ax[0] * 201, org[1] + ax[1] * 201, org[2] + ax[2] * 201 };   /* -200 * col 2 plus the heading vector (0x4209AF) */
        fire_along(g, -1, GK_EBULLET, p, ax, 500, 1, 300, 0); return;
    }
    if (e->kind == GK_APC3) {                               /* BH2.exe @ 0x420aeb..0x420e0c: 1st volley (ammo!=0) -48*Col0 + 65*Col2, 2nd (ammo==0) +48*Col0 + 65*Col2; 280/tick, life 130 */
        float lat = e->i[3] ? -48.0f : 48.0f;
        float p[3] = { org[0] - ax[0] * 65 + right[0] * lat, org[1] - ax[1] * 65 + right[1] * lat, org[2] - ax[2] * 65 + right[2] * lat };
        fire_along(g, (e->i[3] ? 0x1d8 : 0x1dc) + (e->slot - 0x51), GK_EROCKET, p, ax, 280, 5, 300, 130); return;   /* fixed pod slots: base + hull index (SPEC-GAME-105, 116) */
    }
    GameEnt *s = ent_alloc(g, GK_ESHELL); if (!s) return;
    for (int i = 0; i < 3; i++) { s->pos[i] = org[i] + ax[i] * 241; s->vel[i] = ax[i] * 500;   /* -240 * col 2 plus the heading vector (0x4206A2) */ }
    s->hp = 5; s->f[0] = 250; s->active = 1;
    ev(g, EV_FX_MUZZLE, s->pos, 400); ev(g, EV_SND_CANNONFAR, s->pos, 0);
}

/* Spawn ring with X rolled before Z (0x405311..0x40543b, 0x406945..0x406a83): North/South roll lat then dist; East/West roll dist then lat. */
static void spawn_ring_rolled(Game *g, GameEnt *e, int side, float base, int dshift) {
    float lat, dist;
    if (side >= 3) {
        dist = base + (float)(rnd(g) >> dshift);
        lat = (float)(rnd(g) >> 1) - 8192;
    } else {
        lat = (float)(rnd(g) >> 1) - 8192;
        dist = base + (float)(rnd(g) >> dshift);
    }
    spawn_ring(g, e, side, dist, lat);
}

/* Air ring (BH2.exe 0x40AB55, 0x40CF29, 0x40EE88): rolls lateral, distance, then the side only when the level side is 0; the position is the
   rotation of (lateral, distance) by the yaw of that side, not an axis switch. Ground units keep spawn_ring_rolled. */
static void air_ring(Game *g, GameEnt *e, int group) {
    static const float YAW[4] = { 180, 0, 90, 270 };
    float lat = (float)(rnd(g) >> 1) - 8192;
    float dist = (float)(rnd(g) >> 1) + 32000;
    e->yaw = YAW[side_of(g, group) - 1];
    double r = (float)((double)e->yaw * 0.0174532925), sn = sin(r), cs = cos(r);   /* the angle is stored as a float before sin/cos (0x40CFF3, 0x40AC1F, 0x40EF53, 0x40973F, 0x40C873) */
    e->pos[0] = (float)(sn * dist + cs * lat); e->pos[2] = (float)(cs * dist - sn * lat);
    g->frame_tmp = (float)r;                                   /* the same float local [ebp-0x48] (0x40AC25, 0x40CFF9, 0x40EF59) */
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

/* Gun axis (forward = -column 2 of hull * turret * gun), optional right (column 0), and the gun's render origin. */
static void gun_fwd(const GameEnt *e, float ax[3], float org[3], float *right) {
    float h0[3], h1[3], h2[3], t0[3], t1[3], t2[3], q0[3], q1[3], q2[3], v[3];
    GameEnt t = { 0 }, q = { 0 }; t.yaw = e->turret_yaw; q.pitch = e->gun_pitch;
    ent_axes(e, h0, h1, h2); ent_axes(&t, t0, t1, t2); ent_axes(&q, q0, q1, q2);
    for (int i = 0; i < 3; i++) v[i] = t0[i] * q2[0] + t1[i] * q2[1] + t2[i] * q2[2];
    /* shortcut: the gun child offsets are Translate lines of Geometry.3D (tank gun (0, 119, -110), APC2 gun (0, 175.5, -47), APC3 pod base (0, 192, 0)), model data, hard-coded here and duplicating what src/engine/gfx.c child_pose loads; upgrade when the sim loads the models (then read them from the shapes). Turned by the turret yaw. */
    float ly = e->kind == GK_TANK ? 119 : e->kind == GK_APC2 ? 175.5f : 192, lz = e->kind == GK_TANK ? -110 : e->kind == GK_APC2 ? -47 : 0, lo[3];
    for (int i = 0; i < 3; i++) lo[i] = ly * t1[i] + lz * t2[i];
    for (int i = 0; i < 3; i++) {
        ax[i] = -(h0[i] * v[0] + h1[i] * v[1] + h2[i] * v[2]);
        if (right) right[i] = h0[i] * t0[0] + h1[i] * t0[1] + h2[i] * t0[2];
        org[i] = e->pos[i] + h0[i] * lo[0] + h1[i] * lo[1] + h2[i] * lo[2];
    }
}
static int outside_box(const GameEnt *e) { return fabsf(e->pos[0]) > 10000 || fabsf(e->pos[2]) > 10000; }

/* Box exit (orig 3 step 4): a new goal (two rolls), held turn rate +-24 by the sign of the wrapped heading error (0 gives +24), orig 4. */
static void box_exit(Game *g, GameEnt *e) {
    e->f[0] = (float)(rnd(g) >> 3) - 2048; e->f[1] = (float)(rnd(g) >> 3) - 2048;
    e->f[3] = wrap180(toward(e, e->f[0], e->f[1]) - e->yaw) < 0 ? -24 : 24;
    e->state = G_TURN;
}

/* Turret aim (tank orig 8, APC orig 0xD): error to the goal minus the hull yaw, wrapped once, minus the turret yaw (not wrapped again). */
static void aim_turret(GameEnt *e, int next) {
    float err = wrap180(toward(e, e->f[0], e->f[1]) - e->yaw) - e->turret_yaw;
    if (fabsf(err) > 0.25f) e->turret_yaw += clampf(err, -1.5f, 1.5f); else { e->timer = 0; e->state = next; }
}
/* Gun aim (tank orig 9, APC orig 0xE): step +-0.5 by dir.y against fwd.y until the axis is within 0.9996 of the goal direction, or until the first step that
   reverses the direction (unsigned timer compare: the timer counts steps up and down, the very first step never ends it). */
static void aim_gun(GameEnt *e, float goal_y, int wait, int next) {
    float ax[3], org[3], d[3]; gun_fwd(e, ax, org, NULL);
    d[0] = e->f[0] - org[0]; d[1] = goal_y - org[1]; d[2] = e->f[1] - org[2];
    float inv = (float)(1.0 / sqrt((double)d[0] * d[0] + (double)d[1] * d[1] + (double)d[2] * d[2]));
    for (int i = 0; i < 3; i++) d[i] *= inv;
    if ((long double)ax[0] * d[0] + (long double)ax[1] * d[1] + (long double)ax[2] * d[2] >= 0.9996) { e->timer = wait; e->state = next; return; }
    unsigned old = (unsigned)e->timer;
    if (d[1] > ax[1]) { e->gun_pitch += 0.5f; e->timer++; } else { e->gun_pitch -= 0.5f; e->timer--; }
    if (old != 0 && (unsigned)e->timer < old) { e->timer = wait; e->state = next; }
}

/* orig 3 (tank 0x405529, APC 0x406B76): dice, wander, aim or halt, box test; see SPEC-GAME-097/098. */
static void ground_drive(Game *g, GameEnt *e) {
    int tank = e->kind == GK_TANK, aggr = g->lv.aggression[0];
    if (g->ground_min && hdist(e) < g->ground_min && (tank || e->state == G_DRIVE)) {   /* comfort stop-and-aim at the minimum distance (SPEC-GAME-071); port only */
        if (tank || e->i[2]) e->accel = -0.5f;
        e->state = tank ? T_BRAKE : e->i[2] ? A_BRAKE : A_HALT; return;
    }
    int r6 = rnd(g) >> 6;
    if (r6 == (tank ? 310 : 320) || r6 == (tank ? 311 : 321)) {   /* rate first, then the timer (0x40554E) */
        e->f[3] = (float)(rnd(g) >> 11) - 7.5f; e->timer = 30 + (rnd(g) >> 9); e->state = G_WANDER;
    }
    if (tank) {                                                   /* three independent ifs: the box test comes last and overrides state 6 or 7 */
        if (r6 >= 320 && r6 <= aggr) { e->accel = -0.5f; e->state = T_BRAKE; }
        if (outside_box(e)) box_exit(g, e);
        return;
    }
    if (outside_box(e)) { box_exit(g, e); return; }               /* nothing below runs */
    if (!e->i[2]) {                                               /* carrying: halt inside 2800 or when the lifetime is spent; no aim roll */
        e->i[1]--;
        if (e->i[1] < 0 || hypotf(e->pos[0], e->pos[2]) < 2800) e->state = A_HALT;
        return;
    }
    if (e->state == G_WANDER) return;                             /* the wander roll of this tick skips the aim rolls (0x406E8C, 0x406EE7) */
    if (e->kind != GK_APC3) r6 = rnd(g) >> 6, r6 = r6 >= 320 && r6 <= aggr;                  /* slots below 0x51 */
    else if (e->i[3] > 0) r6 = rnd(g) >> 6, r6 = r6 >= 160 && r6 <= 163;                    /* APC3 with volleys left */
    else r6 = 0;
    if (r6) { e->accel = -0.5f; e->state = A_BRAKE; }
}

static void tank_body(Game *g, GameEnt *e) {
    (void)g;
    switch (e->state) {
    case T_BRAKE: if (e->speed == 0) { e->f[0] = e->f[1] = 0; e->state = T_TURRET; } break;   /* goal (0, 860, 0) */
    case T_TURRET: aim_turret(e, T_GUN); break;
    case T_GUN: aim_gun(e, GOAL_Y_TANK, 75, T_FIRE); break;
    case T_FIRE: if (--e->timer == 15) e->cmd = 1; if (e->timer <= 0) e->state = T_RESUME; break;
    case T_RESUME: e->accel = 0.5f; e->state = G_DRIVE; break;
    }
}

static void apc_body(Game *g, GameEnt *e) {
    int apc3 = e->kind == GK_APC3;
    switch (e->state) {
    case A_HALT: if (outside_box(e)) e->state = G_DRIVE; else { e->accel = -0.5f; e->state = A_HALTWAIT; } break;   /* the target rate is not touched (gap 69) */
    case A_HALTWAIT: if (e->speed == 0) e->state = A_RAMP; break;
    case A_RAMP: e->ramp += 2; if (e->ramp >= 120) { e->timer = 90; deploy_soldiers(g, e); e->state = A_WAIT; } break;
    case A_WAIT: if (--e->timer <= 0) e->state = e->kind == GK_APC1 ? APC_PARKED : A_CLOSE; break;
    case A_CLOSE: e->ramp -= 2; if (e->ramp <= 0) { e->ramp = 0; e->accel = 0.5f; e->state = G_DRIVE; } break;   /* standing still, 60 ticks (gap 71) */
    case A_BRAKE: if (e->speed == 0) { e->f[0] = e->f[1] = 0; e->state = A_TURRET; } break;
    case A_TURRET: aim_turret(e, A_GUN); break;
    case A_GUN: aim_gun(e, apc3 ? GOAL_Y_APC3 : GOAL_Y_TANK, 60, apc3 ? A_VOLLEY : A_FIRE2); break;
    case A_FIRE2:                                                /* 4 shots at the new timer 20, 18, 16, 14 */
        e->timer--;
        if (e->timer <= 20 && e->timer >= 14 && !(e->timer & 1)) e->cmd = 1;
        if (e->timer <= 0) e->state = A_RESUME;
        break;
    case A_VOLLEY:                                               /* one rocket per volley at 20; ammo!=0 -> -48*Col0, ammo==0 -> +48*Col0 */
        if (--e->timer == 20) { e->i[3]--; e->cmd = 2; }
        if (e->timer <= 0) e->state = A_RESUME;
        break;
    case A_RESUME: e->accel = 0.5f; e->state = G_DRIVE; break;
    }
}

static void ai_ground(Game *g, GameEnt *e) {
    int tank = e->kind == GK_TANK;
    if (e->state == GU_WRECK) { ground_tail(g, e); return; }   /* orig state 0: the shared tail only; the kill left accel -1, the turn rate and its target keep running (SPEC-GAME-118) */
    if (e->state == GU_SPAWN) {
        if (e->kind == GK_APC3) (void)rnd(g);               /* radar child (slot + 0x20) yaw_rate = (rand() >> 12) + 4.0f (0x4066a3..0x4066cd) */
        int side = side_of(g, kind_group(e->kind));
        for (int t = 0; t < 64; t++) {                      /* cap retries (original loops forever) */
            spawn_ring_rolled(g, e, side, 7500, 4);
            if (game_land(g, e->pos[0], e->pos[2])) break;
        }
        e->speed = e->accel = 0;
        e->f[0] = e->f[1] = e->f[2] = e->f[3] = 0; e->i[0] = 0; e->i[1] = 0; e->i[2] = 0; e->i[3] = 2; e->cmd = 0;   /* no goal or lifetime roll here (0x40660A, 0x405235) */
        e->turret_yaw = e->gun_pitch = e->ramp = 0; e->state = G_START; e->timer = 0; ground_align(g, e); return;
    }
    switch (e->state) {
    case G_START: if (!tank) e->i[1] = 400 + (rnd(g) >> 8); e->accel = 0.5f; e->state = G_DRIVE; break;   /* the APC rolls its lifetime here (0x406B38) */
    case G_DRIVE: ground_drive(g, e); break;
    case G_TURN:                                             /* held +-24 until heading . goal > 0.99, the tank returns its turret meanwhile */
        { float hx, hz, d[2] = { e->f[0] - e->pos[0], e->f[1] - e->pos[2] }, l = sqrtf(d[0] * d[0] + d[1] * d[1]);
          fwd(e->yaw, &hx, &hz);
          if ((hx * d[0] + hz * d[1]) / l > 0.99f) { e->f[3] = 0; e->state = G_HOME; } }
        if (tank) turret_return(g, e);
        break;
    case G_HOME: if (fabsf(e->pos[0]) < 10000 && e->pos[2] < 10000) e->state = G_DRIVE; break;   /* z without fabs, as the original (0x405A67, 0x4070C3) */
    case G_WANDER: if (--e->timer <= 0) { e->f[3] = 0; e->state = G_DRIVE; } break;
    default: if (tank) tank_body(g, e); else apc_body(g, e); break;
    }
    ground_tail(g, e);
}

/* Avoidance pass (tank orig 0xC 0x408092, APC orig 0x11 0x408A3E; D16), once per tick after both unit loops, each unit in state 3 or the avoidance state. */
static void avoid_pass(Game *g, int tank) {
    static const float PT[4][2] = { { -200, -200 }, { -200, 200 }, { 200, 200 }, { 200, -200 } };
    int av = tank ? T_AVOID : A_AVOID;
    for (int s = 0; s < GAME_LEVEL_ENTS; s++) {
        GameEnt *e = &g->ents[s];
        if (!e->active || e->hold || (tank ? e->kind != GK_TANK : (e->kind < GK_APC1 || e->kind > GK_APC3))) continue;
        if (e->state != G_DRIVE && e->state != av) continue;
        float min = 40000.0f, hx, hz; fwd(e->yaw, &hx, &hz);
        for (int block = 0; block < 3; block++) {
            int n = block == 2 ? 4 : GAME_LEVEL_ENTS;
            for (int j = 0; j < n; j++) {
                float ox, oz, thr;
                if (block == 2) { ox = PT[j][0]; oz = PT[j][1]; thr = 0.9f; }
                else {
                    const GameEnt *o = &g->ents[j];
                    int want_tank = (block == 0) != tank;      /* tank pass: APCs first, then tanks; APC pass: tanks first, then APCs */
                    if (o == e || !o->active || (want_tank ? o->kind != GK_TANK : (o->kind < GK_APC1 || o->kind > GK_APC3))) continue;
                    ox = o->pos[0]; oz = o->pos[2]; thr = 0.95f;
                }
                float dx = ox - e->pos[0], dz = oz - e->pos[2];
                if (!(fabsf(dx) < 1500 && fabsf(dz) < 1500)) continue;
                float dist = sqrtf(dx * dx + dz * dz);
                if (!((hx * dx + hz * dz) / dist > thr)) continue;
                if (e->state != av) { e->f[3] = 12; if (rnd(g) < 0x4000) e->f[3] = -12; e->state = av; }
                if (dist < min) min = dist;
            }
        }
        if (e->state == av && min == 40000.0f) { e->f[3] = 0; e->state = G_DRIVE; }
    }
}

/* ---- soldiers (SPEC-GAME-083..085, spec/re/derived-2026-11-28.md D19) ----
   Our SO_* are the original's states: EXIT orig 9 (CH53 orig 5), CHOOSE 0x11, FAR 0x12, WALK 0x13, NEAR 0x14, AIM 0x15/0x16 (i[3] = sense),
   STRAFE / RUN 0x17..0x1A, RECOVER 0x1B/0x1C, IDLE 0x24, RIFLE 0x1D..0x1F / 0x25 / 0x26, CROUCH 0x20..0x22 / 0x27 / 0x28 (i[2] = phase
   raise, hold, lower; i[1] = settled), GRENADE 0x23 / 0x29. A body runs first, the common step (so_common, 0x413F7C) after it. */
static int inside(const GameEnt *s, float r) { return fabsf(s->pos[0]) < r && fabsf(s->pos[2]) < r; }
static void so_wrap(GameEnt *s) { if (s->anim > 92) s->anim = 79; }
/* heading unit vector as the original builds it (0x4110B3..0x41110B, x87): float differences, 1 / sqrt in double rounded to float, then a float product; kept in vel[0], vel[2] */
static void so_dir(GameEnt *s, float dx, float dz) {
    double len = sqrt((double)dx * dx + (double)dz * dz);
    float inv = len > 0 ? (float)(1.0 / len) : 0;
    s->vel[0] = dx * inv; s->vel[2] = dz * inv;
}
/* choose (0x11): a new goal (random point while radial >= 2500, else the gun), heading, speed 4, then the box tests pick walk / far / near. */
static void so_choose(Game *g, GameEnt *s) {
    float gx = 0, gz = 0;
    if (hdist(s) >= 2500) { gx = (float)(rnd(g) >> 3) - 2048; gz = (float)(rnd(g) >> 3) - 2048; }
    s->f[0] = gx; s->f[1] = gz;
    s->yaw = bearing(gx - s->pos[0], gz - s->pos[2]); s->speed = 4.0f; s->state = SO_WALK;
    so_dir(s, gx - s->pos[0], gz - s->pos[2]);
    if (fabsf(s->pos[0]) > 2500 || fabsf(s->pos[2]) > 2500) s->state = SO_FAR;   /* strict: exactly 2500 is not far (0x41114E) */
    if (inside(s, 1200)) s->state = SO_NEAR;
    s->anim++; so_wrap(s);
}
/* the roll walk and near make on every tick (0x411398, 0x41150D); only the value seen at counter 88 counts */
static int so_roll(Game *g, const GameEnt *s) { int r = rnd(g) >> 11; return s->anim == 88 ? r : -1; }
/* aim A / B (0x15 / 0x16): the rifle comes up, the soldier keeps its speed (D19) */
static void so_aim(GameEnt *s, int sense) { s->state = SO_AIM; s->i[3] = sense; s->anim = sense ? 1 : 14; }
/* strafe / run loops: counter range, end-roll counter per (run, sense B) */
static const struct { int lo, hi, roll; } LOOP[2][2] = { { { 51, 64, 64 }, { 65, 78, 78 } }, { { 27, 38, 30 }, { 39, 50, 47 } } };
/* rifle shot (SPEC-GAME-021b): tracer flash 20 toward the gun, Rifle sample, 26.75 % of -1 shield, no flying bullet */
static void so_shoot(Game *g, GameEnt *s, float h) {
    float org[3] = { s->pos[0], s->pos[1] + h, s->pos[2] };
    float l = hdist(s) + 1, tr[3] = { s->pos[0] - s->pos[0] / l * 20, org[1], s->pos[2] - s->pos[2] / l * 20 };
    ev(g, EV_SND_RIFLE, org, 0); ev(g, EV_FX_MUZZLE, tr, 0);   /* arg 0: tracer flash */
    if (rnd(g) > 24000) player_hurt(g, 1);
}
/* fire poses: raise to 137 (stand) / 124 (crouch), hold 60 ticks with the shot at 15, lower (temporary) or hold on with a new wait (settled) */
static void so_pose(GameEnt *s, int state, int first) { s->state = state; s->speed = 0; s->anim = first; s->i[2] = 0; }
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
static void so_launch(Game *g, GameEnt *s, int settled) {
    float tg[3];
    tg[0] = (float)(rnd(g) >> 6) - 256; tg[1] = 1024 + (float)(rnd(g) >> 5); tg[2] = (float)(rnd(g) >> 6) - 256;
    /* BH2.exe @ 0x41272f..0x41280f, 0x41320f..0x413315: direction uses soldier pos[1] (feet), spawn pos uses pos[1] + 120 */
    GameEnt *b = soldier_grenade(g, s->pos, tg, settled ? 20.0f + (float)(rnd(g) >> 11) : 40.0f);
    if (b) b->pos[1] += 120;
}
static void so_tangent(GameEnt *s, int b) {
    double len = sqrt((double)s->pos[0] * s->pos[0] + (double)s->pos[2] * s->pos[2]);
    float inv = len > 0 ? (float)(1.0 / len) : 0, nx = s->pos[0] * inv, nz = s->pos[2] * inv;   /* tangent to the circle around the gun, opposite senses for A and B */
    s->vel[0] = b ? nz : -nz; s->vel[2] = b ? -nx : nx; s->yaw = bearing(s->vel[0], s->vel[2]);
}

/* common step (0x413F7C, D17), after the body with the state it left: slide along the heading, then the nearest cell height (states >= 0x11) */
/* shortcut: SoldierSpeed (soldier_pct, port-only comfort option) also scales the move of the tick on which an exit soldier lands (its state is already CHOOSE there); exact at the default 100, upgrade if the option needs the original's tick split. */
static void so_common(Game *g, GameEnt *s) {
    if (s->state <= SO_FALL || s->state == SO_BLAST) return;
    if (s->state != SO_DYING && s->state != SO_LAND) {
        float v = s->speed * (s->state == SO_EXIT ? 100 : g->soldier_pct) / 100;
        s->pos[0] = (float)((double)s->pos[0] + (double)s->vel[0] * v); s->pos[2] = (float)((double)s->pos[2] + (double)s->vel[2] * v);   /* x87 keeps the product wide before the store */
    }
    if (s->state != SO_EXIT && s->state != SO_LAND) s->pos[1] = game_ground_cell(g, s->pos[0], s->pos[2]);
    if (s->state == SO_BURN && s->i[0] >= 0 && s->i[0] < GAME_MAX_FIRES) {
        GameFire *f = &g->fires[s->i[0]];
        fire_track_xz(f, s);
        if (s->i[2] < 2) f->pos[1] = s->pos[1] + 60.0f;
    }
}

/* a child lands: its carrier becomes inactive (the carrier it follows now, after any overwrite, SPEC-GAME-136 d, e) */
static void carrier_release(Game *g, GameEnt *e) { if (e->parent >= 0) { g->carrier[e->parent].active = 0; e->parent = -1; } }

static void ai_soldier(Game *g, GameEnt *s) {
    switch (s->state) {
    case SO_DEAD:
        if (g->pitch > 20.0f) { s->kind = GK_NONE; s->active = 0; }
        break;
    case SO_FALL:                                                /* carrier_pass (0x4108ff) updates pitch swing and y -= 10 before soldier pass (0x410b67) */
        s->anim++;
        { float gh = game_ground_cell(g, s->pos[0], s->pos[2]); if (s->pos[1] < gh) { carrier_release(g, s); s->pos[1] = gh; s->state = SO_LAND; s->timer = 10; s->anim = 230; s->speed = 0; } }   /* spawn_soldier sets speed=4; SO_LAND stays still until SO_CHOOSE */
        break;
    case SO_LAND:
        s->anim++;
        if (--s->timer <= 0) { s->state = SO_CHOOSE; s->anim = 87; }
        break;
    case SO_EXIT:                                                /* orig 9 / 5: wait, then sink; the landing is tested on sinking ticks only, against the nearest cell before this tick's move */
        s->anim = 87;
        if (s->f[2] >= 6) {
            s->pos[1] = (float)((double)s->pos[1] - (double)lrintf(s->f[3] * 10) / 10);
            if (s->pos[1] < game_ground_cell(g, s->pos[0], s->pos[2])) { s->state = SO_CHOOSE; s->f[2] = s->f[3] = 0; }
        } else s->f[2] += 6;
        break;
    case SO_CHOOSE: so_choose(g, s); break;
    case SO_FAR:
        if (inside(s, 2500)) s->state = SO_CHOOSE;
        s->anim++; so_wrap(s);
        break;
    case SO_WALK: {
        s->anim++; so_wrap(s);
        if (inside(s, 1200)) { s->state = SO_CHOOSE; break; }
        int r = so_roll(g, s);
        if (r == 2 || r == 4) so_aim(s, r == 4); else if (r == 6) so_pose(s, SO_RIFLE, 125);
        break; }
    case SO_NEAR: {
        s->anim++; so_wrap(s);
        if (hdist(s) < 700) { s->speed = 0; s->state = SO_IDLE; s->i[1] = 1; break; }
        int r = so_roll(g, s);
        if (r == 1 || r == 3) so_aim(s, r == 3); else if (r == 5) so_pose(s, SO_RIFLE, 125); else if (r == 9) so_pose(s, SO_CROUCH, 118);
        else if (r == 13) { s->state = SO_GRENADE; s->speed = 0; s->anim = 93; s->i[1] = 0; }
        break; }
    case SO_IDLE:                                                /* settled (0x24): at counter 88 (before the increment) one roll picks the permanent role */
        if (s->anim == 88) {
            int r = rnd(g) >> 13; s->speed = 0; s->i[1] = 1; s->i[0] = 1 + r;   /* i[0]: 1 stand rifle, 2 and 3 crouch rifle, 4 grenadier */
            if (r == 0) so_pose(s, SO_RIFLE, 125); else if (r < 3) so_pose(s, SO_CROUCH, 118);
            else { s->state = SO_GRENADE; s->anim = 93; s->timer = 90; }
        }
        if (s->state == SO_IDLE) { s->anim++; so_wrap(s); }
        break;
    case SO_AIM:
        s->anim++;
        if (s->anim > (s->i[3] ? 6 : 19)) {
            int run = rnd(g) >= 10000;                           /* 30.5 % strafe, 69.5 % run */
            s->state = run ? SO_RUN : SO_STRAFE; if (run) s->speed = 8.0f; s->anim = LOOP[run][s->i[3]].lo;
        }
        break;
    case SO_STRAFE: case SO_RUN: {
        int run = s->state == SO_RUN, b = s->i[3];
        so_tangent(s, b);
        if (s->anim == LOOP[run][b].roll && rnd(g) > 28000) { s->state = SO_RECOVER; s->anim = b ? 8 : 21; if (run) s->speed = 4.0f; break; }
        s->anim++; if (s->anim > LOOP[run][b].hi) s->anim = LOOP[run][b].lo;
        break; }
    case SO_RECOVER:                                             /* 0x1B / 0x1C: no shot, keeps sliding along the last tangent */
        s->anim++;
        if (s->anim > (s->i[3] ? 13 : 26)) { s->anim = 87; s->state = SO_CHOOSE; }
        break;
    case SO_RIFLE: case SO_CROUCH: {
        int crouch = s->state == SO_CROUCH;
        if (s->i[2] == 0) { s->anim++; if (s->anim == (crouch ? 124 : 137)) { s->timer = 60; s->i[2] = 1; } }
        else if (s->i[2] == 1) {
            s->timer--;
            if (s->timer == 15) { so_shoot(g, s, crouch ? 100 : 80); if (crouch && !s->i[1]) g->bullet_ring = (g->bullet_ring + 1) % 80; }   /* state 0x21 (0x412425) advances the bullet cursor, no row is written (SPEC-GAME-124) */
            if (s->timer == 0) { if (s->i[1]) s->timer = 30 + (rnd(g) >> 10); else s->i[2] = 2; }
        } else { s->anim--; if (s->anim < (crouch ? 118 : 125)) { s->anim = 87; s->state = SO_CHOOSE; } }
        break; }
    case SO_GRENADE:                                             /* near throw 0x23 (speed 40) or settled grenadier 0x29 (wait 90, speed 20..35) */
        if (s->i[1]) {
            if (--s->timer <= 0) { s->anim++; if (s->anim > 117) { s->anim = 93; s->timer = 90; } if (s->anim == 107) so_launch(g, s, 1); }
        } else { s->anim++; if (s->anim > 117) { s->anim = 87; s->state = SO_CHOOSE; } else if (s->anim == 107) so_launch(g, s, 0); }
        break;
    case SO_BLAST:   /* counter climbs to its ceiling and holds; thrown flight until it falls below Y = 0 (SPEC-ENGINE-010a, BH2.exe @ 0x41422A) */
        if (s->pos[1] < 0) { s->kind = GK_NONE; s->active = 0; break; }
        s->anim++; if (s->anim > s->timer) s->anim = s->timer;
        s->vel[0] *= 0.98f; s->vel[2] *= 0.98f; s->vel[1] -= 2; s->roll += s->rrate;
        for (int c = 0; c < 3; c++) s->pos[c] += s->vel[c];
        break;
    case SO_DYING:
        s->anim++;
        if (s->i[2]) { s->i[2] = 0; if (s->i[3] < 0) { int r = rnd(g) >> 13; s->i[3] = r < 2 ? 0 : r - 1; } s->sub = s->i[3]; break; }   /* the dispatch tick (orig 0x3C): pose A / B / C by rand>>13 or by the state at the hit */
        if (--s->timer <= 0) s->state = SO_DEAD;                 /* BH2.exe @ 0x410BD0: corpse stays active in orig 0 until pitch > 20.0f */
        break;
    case SO_BURN: {
        static const struct { int lo, hi, tbase, cstart, cend; double drop; } B[3] = {
            { 27, 38, 4, 240, 254, 4.65 },
            { 39, 50, 6, 255, 269, 4.65 },
            { 279, 289, 4, -1, 305, 4.375 },
        };
        int v = s->i[1] < 0 || s->i[1] > 2 ? 2 : s->i[1];
        GameFire *f = (s->i[0] >= 0 && s->i[0] < GAME_MAX_FIRES) ? &g->fires[s->i[0]] : NULL;
        if (s->i[2] == 0) {
            s->anim = v < 2 ? B[v].lo : (rnd(g) >> 11) + 275;
            s->speed = v < 2 ? 8.0f : 0.0f;
            s->timer = (rnd(g) >> 12) + B[v].tbase;
            s->i[2] = 1;
        } else if (s->i[2] == 1) {
            if (v < 2) so_tangent(s, v);
            s->anim++;
            if (s->anim == B[v].hi && --s->timer == 0) {
                if (B[v].cstart >= 0) { s->anim = B[v].cstart; s->speed = 0; }
                s->i[2] = 2;
            } else if (s->anim > B[v].hi && s->anim != B[v].cstart) s->anim = B[v].lo;
        } else if (s->i[2] == 2) {
            s->anim++;
            if (f) f->pos[1] = (float)((double)f->pos[1] - B[v].drop);
            if (s->anim >= B[v].cend) { s->anim = B[v].cend; enemy_sub(g, 1); s->i[2] = 3; }
        } else {
            if (f) {
                f->h = (float)((double)f->h - 0.01);
                if ((double)f->h >= 0.02) break;
                f->active = 0;
            }
            s->state = SO_DEAD; s->sub = 6;
        }
        break; }
    }
    if (s->kind == GK_SOLDIER) so_common(g, s);
}

/* ---- aircraft ---- */
/* shortcut: the port's own crash fall for C130; jet (orig 0xF/0x10), cobra (orig 0xE/0xF), and CH53 (orig 0xD/0xE) use their shared tails */
static void air_dead(Game *g, GameEnt *e) {
    e->vel[1] -= 1; e->pos[1] += e->vel[1]; e->speed *= 0.99f; move_fwd(e);
    e->roll += rr(g, 6); e->pitch = clampf(e->pitch - 0.5f, -60, 0);
    { float sx = jit(g, 64), sy = jit(g, 32), sz = jit(g, 64);   /* integer jitter (rand>>8)-64 / (rand>>9)-32 as the original; X, Y, Z rolled in this order */
      float sp[3] = { e->pos[0] + sx, e->pos[1] + sy, e->pos[2] + sz }; ev(g, EV_FX_SMOKE, sp, e->kind); }
    float h_off = e->kind == GK_COBRA ? 200 : e->kind == GK_CH53 ? 300 : 100;
    if (e->pos[1] < game_ground(g, e->pos[0], e->pos[2]) + h_off) {
        shatter_rolls(g, e->kind);
        ev_unit(g, EV_FX_EXPLOSION, e); ev(g, EV_SND_CRASH, e->pos, e->kind);
        if (e->kind == GK_JET || e->kind == GK_COBRA) {
            enemy_sub(g, 10);
            if (fabsf(e->pos[0]) < 300 && fabsf(e->pos[2]) < 300) { g->shield = g->shield > 5 ? g->shield - 5 : 0; g->shake = 2.0f; }   /* view shake and -5 only, no ExHit (BH2.exe @ 0x40C0B6) */
        } else if (e->kind == GK_C130) {
            int *st = g->c130_left[e->slot - 0xd2]; enemy_sub(g, st[4] + st[5]); st[4] = st[5] = 0;   /* 0x40a6be: crash ground impact subtracts undelivered troops */
        }
        g->burn_slot = e->slot;
        drop_unit(g, e);
    }
}

/* Cobra orig 0xE/0xF (0x40E0D6/0x40E15E) and CH53 orig 0xD/0xE (0x40FEBB/0x40FF43) shot-down start & crash fall; falls through to the unit's shared tail. */
static void crash_step(Game *g, GameEnt *e, float h_off) {
    if (e->i[3]) {
        e->i[3] = 0; e->accel = -1; e->vyt = -1;
        e->tturn = (float)(rnd(g) >> 13); e->tprate = (float)((rnd(g) >> 10) - 16);
        e->vel[1] = 0;
        return;
    }
    if (g->tick & 1) {   /* 0x44789C == 0 (every 2nd frame starting at frame 2 = g->tick 1) */
        float sx = jit(g, 64), sy = jit(g, 32), sz = jit(g, 64);
        float sp[3] = { e->pos[0] + sx, e->pos[1] + sy, e->pos[2] + sz };
        ev(g, EV_FX_SMOKE, sp, e->kind);
    }
    e->vel[1] -= 1; e->pos[1] += e->vel[1];
    float ground = fabsf(e->pos[0]) < 15000 && fabsf(e->pos[2]) < 15000 ? game_ground_cell(g, e->pos[0], e->pos[2]) : 0;
    if (e->pos[1] < ground + h_off) {
        shatter_rolls(g, e->kind);
        if (e->kind == GK_COBRA && fabsf(e->pos[0]) < 300 && fabsf(e->pos[2]) < 300) {
            g->shield = g->shield > 5 ? g->shield - 5 : 0; g->shake = 2.0f;
        }
        ev_unit(g, EV_FX_EXPLOSION, e); ev(g, EV_SND_CRASH, e->pos, e->kind);
        if (e->kind == GK_COBRA) enemy_sub(g, 10);
        g->burn_slot = e->slot;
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
/* Heading to the (0,0) goal the original way (0x40B001..0x40B0FF): acos of the normalised -dz in double, sign from dx.
   round_dz = 1 reads dz*inv through a stored float (the snap, 0x40B826); the state-9 tests use the unrounded product (0x40B077). */
static float home_bearing(const GameEnt *e, int round_dz) {
    float dx = 0 - e->pos[0], dz = 0 - e->pos[2], inv = (float)(1.0 / sqrt((double)dx * dx + (double)dz * dz));
    double n = round_dz ? (double)(float)(dz * (double)inv) : dz * (double)inv;
    float b = (float)(acos(-n) * 57.2957795);   /* double constant 0x43A170 (not 180/pi), as the cobra and CH53 */ return dx > 0 ? -b : b;
}
/* Heading error to (0,0): the > 180 test sees the unrounded difference, the subtraction the stored float (0x40B0A0..0x40B0FF). */
static float home_err(const GameEnt *e) {
    double d = (double)home_bearing(e, 0) - e->yaw; float s = (float)d;
    if (d > 180) s = (float)((double)s - 360);
    if (s < -180) s = (float)((double)s + 360);
    return s;
}
#define JET_PR(e) ((e)->prate)
#define JET_TPR(e) ((e)->tprate)
static void ai_jet(Game *g, GameEnt *e) {
    int aggr = g->lv.aggression[1];
    int spawned = e->state == GU_SPAWN;                        /* the spawn tick runs the shared tail only, no state body (0x40ACF4 -> 0x40C1F8) */
    if (spawned) {
        e->pos[1] = 2000 + (rnd(g) >> 3); e->speed = 160 + (rnd(g) >> 10);
        air_ring(g, e, 2);
        e->f[2] = e->pos[1]; e->f[3] = 0; e->i[0] = 0; e->state = J_CRUISE; e->hp = 4; JET_PR(e) = JET_TPR(e) = e->tturn = 0;
    }
    int out20 = fabsf(e->pos[0]) > 20000 || fabsf(e->pos[2]) > 20000, out16 = fabsf(e->pos[0]) > 16000 || fabsf(e->pos[2]) > 16000;
    float turn = (e->state == J_TURN || e->state == J_CLIMB || e->state == J_RETURN || e->state == GU_DEAD_FALL) ? e->tturn : 0, tgt = e->f[2];   /* tturn is held until a state writes it (+-2 on entry to orig 9) */
    switch (spawned ? 0 : e->state) {
    case J_CRUISE: {
        int r6 = rnd(g) >> 6;
        if (r6 == 100 && !out20) { turn = e->tturn = ((rnd(g) >> 12) - 3.5f) * 0.75f; e->i[0] = (rnd(g) >> 9) + 30; e->state = J_TURN; }
        else if (r6 == 300 && !out20) {                        /* turn while changing altitude (0x40ADBA): climb above 6000 descends, below 4000 climbs, between: pitch rate stays */
            turn = e->tturn = (float)(rnd(g) >> 13) - 1.5f; e->i[0] = (rnd(g) >> 9) + 30; e->state = J_CLIMB;
            if (e->pos[1] > 6000) JET_TPR(e) = -1;
            if (e->pos[1] < 4000) JET_TPR(e) = 1;
        } else if (r6 == 400) { tgt = 2000 + (rnd(g) >> 4); JET_TPR(e) = tgt > e->pos[1] ? 1 : -1; e->state = J_ALT; }   /* 0x40AECB */
        else if (r6 >= 500 && r6 <= aggr && out16) {           /* orig 9 entry (0x40B105): the +-2 target is set once from the sign of the heading error to (0,0), 0 counts as positive */
            { float he = home_err(e); g->frame_tmp = he; turn = e->tturn = he >= 0 ? 2 : -2; }   /* fcomp / test ah,1 / je (0x40B11D): NaN falls into the negative branch */ e->i[0] = 180; e->state = J_RETURN;
        }
        break; }
    case J_FACE: {
        float err = wrap180(toward(e, e->f[0], e->f[1]) - e->yaw);
        turn = (float)e->i[0];                                 /* sign rolled once at the turn-back (D7); leaving zeroes only the target rate */
        if ((float)cos(D2R(err)) > 0.99f) { turn = 0; e->state = J_INBOUND; }
        break; }
    case J_INBOUND:
        if (fabsf(e->pos[0]) < 25000 && fabsf(e->pos[2]) < 25000) { e->state = J_CRUISE; }
        break;
    case J_TURN: if (--e->i[0] <= 0) { turn = e->tturn = 0; e->state = J_LEVEL; } break;
    case J_CLIMB:                                              /* state 7 (0x40B40D): timed; ends the tick after Y < 2500 */
        if (fabsf(e->pitch) > 20) JET_PR(e) = JET_TPR(e) = 0;
        if (e->pos[1] < 2500) e->i[0] = 1;
        if (--e->i[0] <= 0) {
            turn = e->tturn = 0; e->state = J_LEVEL;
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
    case J_RETURN: {                                           /* orig 9 (0x40B635): the target stays +-2 (set on entry); 180 ticks at most */
        float err = home_err(e);
        if (--e->i[0] <= 0) { turn = e->tturn = 0; e->state = J_CRUISE; break; }
        g->frame_tmp = err;                                    /* 0x40B794 (last write of the bearing sequence from 0x40B6F4) */
        if (!(fabsf(err) >= 0.5f)) {                           /* NaN counts as aligned (0x40B7B3); aligned: one roll, always discarded for jets (ammo 0, 0x40B7D9), then snap onto the bearing */
            turn = e->tturn = 0; e->f[3] = 0; (void)rnd(g); e->yaw = home_bearing(e, 1); e->state = J_AIM;
        } else if (fabsf(err) < 32) e->f[3] = err * 0.0625f;   /* inside 32 deg the current rate is written directly (0x40B92A) */
        break; }
    case J_AIM: {                                              /* orig 12 (0x40BA47): dive on the pitch-rate model, no timer write */
        float dx = -e->pos[0], dy = GAME_PLAYER_Y - e->pos[1], dz = -e->pos[2];
        float len = sqrtf(dx * dx + dy * dy + dz * dz);        /* 3D distance */
        float el = (float)asin(dy / len); if (el > 0) el = -el;   /* never aims above the horizon */
        JET_TPR(e) = el - 0.05f;
        if (fabs(e->pitch - el * 57.2957795) < 0.5) { JET_PR(e) = JET_TPR(e) = 0; e->state = J_FIRE; }
        if (len < 6000 || e->pos[1] < 1800) { JET_TPR(e) = 1.5f; e->state = J_PULL; }   /* overrides the exit above, prate stays 0 if that fired */
        break; }
    case J_FIRE:                                               /* orig 13 (0x40BBF6): burst on the stale state-9 timer, pitch frozen (rates 0) */
        if (!(e->i[0] & 1)) e->cmd = 1;                        /* every 2nd tick; the shot itself is made by enemy_fire after the flight pass */
        if (--e->i[0] <= 0) { JET_TPR(e) = 1.0f; e->state = J_PULL; }
        if (e->pos[1] < 1800) { JET_TPR(e) = 1.5f; e->state = J_PULL; }
        if (e->pitch < -25 && e->pos[1] < 5000) { JET_TPR(e) = 1.5f; e->state = J_PULL; }   /* last write wins: 1.5 replaces the timeout's 1.0 */
        break;
    case J_PULL:                                               /* orig 14 (0x40BCFC): pitch up until > 15 deg, hand over to orig 7 above Y 2200; no timer write (orig 7 runs on the stale one) */
        if (e->pitch > 15.0f) JET_TPR(e) = 0;
        if (e->pos[1] > 2200) { JET_TPR(e) = 0; e->state = J_CLIMB; }
        break;
    case GU_DEAD_FALL:                                         /* orig 0xF/0x10 (0x40BD69/0x40BDF2): fall & smoke every 2nd frame, crash at ground + 100 */
        if (e->i[3]) {
            e->i[3] = 0; turn = e->tturn = (float)(rnd(g) >> 13) - 1.5f;
            JET_TPR(e) = -(float)((rnd(g) >> 14) + 1); e->rrate = (float)(rnd(g) >> 11) - 7.5f;
        } else {
            if (g->tick & 1) {                                 /* 0x44789C == 0 */
                float sx = jit(g, 64), sy = jit(g, 32), sz = jit(g, 64);
                float sp[3] = { e->pos[0] + sx, e->pos[1] + sy, e->pos[2] + sz };
                ev(g, EV_FX_SMOKE, sp, e->kind);
            }
            if (e->pitch < -20.0f) JET_TPR(e) = 0;
            float ground = fabsf(e->pos[0]) < 15000 && fabsf(e->pos[2]) < 15000 ? game_ground_cell(g, e->pos[0], e->pos[2]) : 0;
            if (e->pos[1] < ground + 100.0f) {
                shatter_rolls(g, e->kind);
                if (fabsf(e->pos[0]) < 300 && fabsf(e->pos[2]) < 300) { g->shield = g->shield > 5 ? g->shield - 5 : 0; g->shake = 2.0f; }
                ev_unit(g, EV_FX_EXPLOSION, e); ev(g, EV_SND_CRASH, e->pos, e->kind);
                enemy_sub(g, 10); g->burn_slot = e->slot; drop_unit(g, e);
            }
        }
        break;
    }
    e->f[3] = (float)(0.92 * e->f[3] + 0.08 * turn); e->f[2] = tgt;   /* shared tail (0x40C1F8): double 0.92 / 0.08 (0x43A230/0x43A238), one rounding to float */
    e->roll = 30 * e->f[3] + e->rrate;   /* rrate is 0 until a jet crash entry sets it */
    e->yaw += e->f[3]; if (e->yaw > 180) e->yaw -= 360; if (e->yaw < -180) e->yaw += 360;   /* the original keeps yaw in [-180, 180]: the error tests wrap at the edge (jet-long seed 2 t1148) */
    JET_PR(e) = (float)(0.92 * JET_PR(e) + 0.08 * JET_TPR(e));
    e->pitch += JET_PR(e);
    {   /* nose = -(matrix column 2) as floats; pos += nose * speed as one wide multiply-add rounded once (0x40C381..0x40C480) */
        float sp = (float)sin(D2R(e->pitch)), cp = (float)cos(D2R(e->pitch)), sy = (float)sin(D2R(e->yaw)), cy = (float)cos(D2R(e->yaw));
        float nx = -(cp * sy), nz = -(cp * cy);
        e->pos[0] = (float)(e->pos[0] + (double)nx * e->speed);
        e->pos[1] = (float)(e->pos[1] + (double)sp * e->speed);
        e->pos[2] = (float)(e->pos[2] + (double)nz * e->speed);
    }
    if (e->state == J_CRUISE && (fabsf(e->pos[0]) > 25000 || fabsf(e->pos[2]) > 25000)) {   /* turn-back check after the move (0x40C48C): sign, goal x, goal z */
        e->state = J_FACE; JET_TPR(e) = 0; e->i[0] = rnd(g) > 0x4000 ? 2 : -2;
        e->f[0] = (float)(rnd(g) >> 2) - 4096; e->f[1] = (float)(rnd(g) >> 2) - 4096;
    }
    if (e->pos[1] < 2240 && e->state < J_AIM) {                /* low-altitude probe (0x40C595): look 4000 ahead, pull up when 8*cell + 200 > Y */
        float fx, fz, cp = (float)cos(D2R(e->pitch)); fwd(e->yaw, &fx, &fz);
        float px = e->pos[0] + fx * cp * 4000, pz = e->pos[2] + fz * cp * 4000;
        float ground = fabsf(px) < 15000 && fabsf(pz) < 15000 ? game_ground_cell(g, px, pz) : 800;
        if (ground + 200 > e->pos[1]) { JET_TPR(e) = 1; e->tturn = 0; e->state = J_PULL; }   /* 0x40C702: target 1.0 and tturn 0 */
    }
}

/* Cobra (jump table 0x41527C, spec/re/derived-2026-11-27.md D10, SPEC-GAME-095): orig 2 cruise, 3 turn-back (turn until the nose points at the goal), 4 back to the arena,
   5 hover turn, 6 altitude change (always one tick), 9 rocket-run face, 10 (0xA) rocket volley, 11 (0xB) gun-run face, 12 (0xC) hold, 13 (0xD) burst, 8 exit run.
   State numbers here are the original's. Dice R = rand>>7 per tick in the cruise state. Turn target, pitch-rate target, acceleration and vertical target are held fields
   (tturn, tprate, accel, vyt) that a state writes once; the shared tail below runs after every body. The goal is vel[0] / vel[2] (x, z); vel[1] is the burst aim height. */
/* Cobra bearing as BH2.exe computes it (0x40D9E9..0x40DAFC, snap 0x40DB5E): 1/len rounded to float, acos in double of -dz/len (unrounded
   for the error, float-rounded for the snap), * 57.2957795, negated when dx > 0; the > 180 test sees the unrounded difference. */
static float cobra_err(const GameEnt *e, float gx, float gz) {
    float dx = gx - e->pos[0], dz = gz - e->pos[2], inv = (float)(1.0 / sqrt((double)dx * dx + (double)dz * dz));
    float a = (float)(acos(-((double)dz * inv)) * 57.2957795); if (dx > 0) a = -a;
    double d = (double)a - e->yaw; float err = (float)d;
    if (d > 180) err -= 360;
    if (err < -180) err += 360;
    return err;
}
static float cobra_snap(const GameEnt *e, float gx, float gz) {
    float dx = gx - e->pos[0], dz = gz - e->pos[2], inv = (float)(1.0 / sqrt((double)dx * dx + (double)dz * dz));
    float y = (float)(acos(-(double)(float)(dz * inv)) * 57.2957795); if (dx * inv > 0) y = -y;
    if (y > 180) y -= 360;
    if (y < -180) y += 360;
    return y;
}
static void ai_cobra(Game *g, GameEnt *e) {
    int gA = g->lv.aggression[2];
    int spawned = e->state == GU_SPAWN;                         /* the spawn tick runs the (turn-back) tail only (0x40D0B8 -> 0x40E60F) */
    if (spawned) {
        e->pos[1] = 1500 + (rnd(g) >> 5); e->speed = 140;
        air_ring(g, e, 4);
        e->f[2] = e->pos[1]; e->f[3] = 0; e->i[0] = 0; e->state = 2; e->hp = 8; e->i[1] = 0; e->pitch = 0;
        e->tturn = e->prate = e->tprate = e->vy = e->vyt = e->accel = 0;
    }
    int in15 = fabsf(e->pos[0]) < 15000 && fabsf(e->pos[2]) < 15000;
    float ax = fabsf(e->pos[0]), az = fabsf(e->pos[2]);
    float err = cobra_err(e, e->vel[0], e->vel[2]);   /* heading error to the goal (states 9, 11) */
    switch (spawned ? 0 : e->state) {
    case 2: {
        int R = rnd(g) >> 7;
        int zone = ax <= 12000 && e->pos[2] <= 3000 && e->pos[2] >= -12000 && (ax > 4000 || az > 4000);   /* not too close to the player */
        if (R == 20 && in15) { e->tturn = (float)(rnd(g) >> 13) - 1.5f; e->timer = (rnd(g) >> 7) + 30; e->state = 5; }
        if (R == 30) { e->f[2] = 1000 + (rnd(g) >> 5); e->vyt = e->f[2] > e->pos[1] ? 1.0f : -1.0f; e->state = 6; }
        if (R >= 40 && R <= gA && zone && e->speed >= 130) {   /* gun run: face the origin, +-2 by the sign of the error (0x40D2E4..0x40D458) */
            e->vel[0] = e->vel[2] = 0; err = cobra_err(e, 0, 0); g->frame_tmp = err;   /* 0x40D3FF */
            e->tturn = err >= 0 ? 2.0f : -2.0f;   /* NaN: -2 (0x40D420, 0x40D633) */ e->tprate = 25.0f; e->accel = -2.0f; e->state = 11;
        }
        if (R >= 50 && R <= 53 && (ax > 10000 || az > 10000) && e->speed >= 130) {   /* rocket run (0x40D4F7..0x40D65B) */
            e->vel[0] = e->vel[2] = 0; err = cobra_err(e, 0, 0); g->frame_tmp = err;   /* 0x40D612 */
            e->tturn = err >= 0 ? 2.0f : -2.0f;   /* NaN: -2 (0x40D420, 0x40D633) */ e->timer = 150; e->state = 9;
        }
        break; }
    case 3: {                                                   /* orig 3 (0x40D66A): the heading is the direction stored by last tick's tail */
        float fx, fz, gx = e->vel[0] - e->pos[0], gz = e->vel[2] - e->pos[2], l = sqrtf(gx * gx + gz * gz);
        fwd(e->yaw, &fx, &fz);
        if (l > 0 && (fx * gx + fz * gz) / l > 0.98f) { e->tturn = 0; e->state = 4; }
        break; }
    case 4: if (ax < 20000 && az < 20000) e->state = 2; break;  /* orig 4 (0x40D7AB): both axes strictly inside */
    case 5: if (--e->timer <= 0) { e->tturn = 0; e->state = 2; } break;
    case 6: e->vyt = 0; e->state = 2; break;                    /* both height tests of 0x40D872 / 0x40D8B4 hold for every height: one tick */
    case 11: case 9: {                                          /* face the goal: aligned -> next state, inside 32 deg the current rate is err/16 */
        if (e->state == 9 && --e->timer <= 0) { e->tturn = 0; e->state = 2; break; }
        g->frame_tmp = err;                                     /* 0x40DAF9 (state 9), 0x40DDEE (state 11), after the timer test */
        if (!(fabsf(err) >= 0.5f)) {                            /* NaN counts as aligned (0x40DB18, 0x40DE0D) */
            e->tturn = 0; e->f[3] = 0; e->yaw = cobra_snap(e, e->vel[0], e->vel[2]);
            if (e->state == 11) { e->timer = (rnd(g) >> 9) + 60; e->state = 12; }          /* hold 60..123 ticks */
            else { e->timer = 34; e->state = 10; }
        } else if (fabsf(err) < 32.0f) e->f[3] = 0.0625f * err;
        break; }
    case 10:                                                    /* volley: a rocket at T = 32, 24, 16, 8 (CMD every 8th tick) */
        if (!(e->timer & 7)) e->cmd = 2;
        if (--e->timer <= 0) e->state = 2;
        break;
    case 12:
        if (--e->timer <= 0) {                                  /* one aim point per burst: X,Z -128..127, Y 672..927 */
            e->vel[0] = (float)((rnd(g) >> 7) - 128); e->vel[1] = (float)((rnd(g) >> 7) + 672); e->vel[2] = (float)((rnd(g) >> 7) - 128);
            e->timer = (rnd(g) >> 10) + 16; e->state = 13;      /* burst 16..47 ticks */
        }
        break;
    case 13:
        if (!(e->timer & 3)) e->cmd = 1;                        /* every 4th tick */
        if (--e->timer <= 0) { e->timer = 60; e->accel = 2; e->tprate = -25; e->state = 8; e->vel[1] = 0; }
        break;
    case 8: if (--e->timer <= 0) e->state = 2; break;           /* accelerating and nose down, set once on entry */
    case GU_DEAD_FALL: crash_step(g, e, 200); break;
    }
    /* shared tail (0x40E60F): smoothing, pitch rewritten from the speed, yaw, wobble, move, then the turn-back check */
    e->f[3] = (float)(0.95 * e->f[3] + 0.05 * e->tturn);          /* doubles 0.95 / 0.05 (0x43A1E0 / 0x43A150), one rounding (0x40E621) */
    e->prate = (float)(0.95 * e->prate + 0.05 * e->tprate);
    if (!(e->state >= 9 && e->state <= 10) && fabsf(e->prate) > 22) e->tprate = 0;
    e->pitch = (float)((double)e->speed * -0.05 + e->prate);   /* double -0.05 (0x43A318: cobra 0x40E6E0, CH53 0x41044D), one rounding */
    float yaw0 = e->yaw; e->yaw += e->f[3]; if (e->yaw > 180) e->yaw -= 360; if (e->yaw < -180) e->yaw += 360;
    e->roll = (float)(((double)e->yaw - yaw0) * e->speed * 0.215);   /* wide product, one rounding (0x40E7C6..0x40E7FC, 0x43A320) */              /* difference of the wrapped yaw, so the +-180 crossing tick is not wrapped (0x40E60F..) */
    hover_wobble(g, e, &e->pitch, 1.5f);                        /* below speed 30 (0x40E81F), no state guard */
    float cp = (float)cos(D2R(e->pitch)), dx, dz; fwd(e->yaw, &dx, &dz); dx *= cp; dz *= cp;
    e->speed += e->accel;
    if (e->speed > 140) { e->speed = 140; e->accel = 0; }
    if (e->speed < 0) { e->speed = 0; e->accel = 0; }
    e->pos[0] = (float)(e->pos[0] + (double)dx * e->speed);            /* nose * speed + pos in one wide step (0x40EAD4..0x40EB7E) */
    e->vy = (float)(0.9 * e->vy + 0.1 * e->vyt);                       /* doubles 0.9 / 0.1 (0x43A1B0 / 0x43A010) */
    e->pos[1] = (float)(e->pos[1] + (double)(float)sin(D2R(e->pitch)) * e->vy);   /* the height moves only through the vertical speed along the nose */
    e->pos[2] = (float)(e->pos[2] + (double)dz * e->speed);
    if (e->state == 2 && (fabsf(e->pos[0]) > 20000 || fabsf(e->pos[2]) > 20000)) {   /* turn-back (0x40EB99): sign, goal x, goal z */
        e->state = 3; e->tturn = rnd(g) > 0x4000 ? 2.0f : -2.0f;
        e->vel[0] = (float)(rnd(g) >> 4) - 1024; e->vel[2] = (float)(rnd(g) >> 4) - 1024;
    }
}

/* CH53 (jump table 0x4152CC, spec/re/derived-2026-11-27.md D9, SPEC-GAME-096). State numbers are the original's: 2 goal pick, 3 fly straight until inside the 20000 box,
   4 fly straight until an axis is within 4800 of the goal, 5 turn and descend toward the goal, 6 final descent, 7 ramp opens and six soldiers leave, 8 90-tick wait,
   9 ramp closes, 10 wait for 1500 m, 11 climb out, 12 leave. Turn target, pitch-rate target, acceleration and vertical target are held fields; the shared tail runs after
   every body. */
static void ai_ch53(Game *g, GameEnt *e) {
    int idx = e->slot - SLOT_CH53;
    int spawned = e->state == GU_SPAWN;                         /* the spawn tick runs the shared tail only (0x40F018 -> 0x41039A), no rand in it */
    if (spawned) {
        e->pos[1] = 2500 + (rnd(g) >> 6); e->speed = 140; e->hp = 8;   /* speed and max 140 (0x40EE15); nothing raises the max */
        air_ring(g, e, 5);
        e->f[0] = e->f[1] = 0; e->state = 2; e->i[0] = 0; e->timer = 0;
        e->tturn = e->prate = e->tprate = e->vy = e->vyt = e->accel = 0; e->f[3] = 0; e->pitch = 0;
    }
    float x = e->pos[0], z = e->pos[2], d = dist2(e, e->f[0], e->f[1]);   /* start-of-tick position for every test of the body */
    float err = wrap180(toward(e, e->f[0], e->f[1]) - e->yaw);
    int inbox = fabsf(x) < 15000 && fabsf(z) < 15000;
    float ground = inbox ? game_ground_cell(g, x, z) : 0, h = e->pos[1] - ground;   /* outside the map the ground is taken as 0 (0x40F4C0) */
    switch (spawned ? -1 : e->state) {
    case 0: drop_unit(g, e); break;                                /* orig 0 (0x40ECF8): clears active and runs the shared tail one last time */
    case 2: {                                                  /* goal pick: two rolls per try (x then z), pushed out by 2500, no retry limit (0x40F01D) */
        float gx = 0, gz = 0;
        for (int t = 0; t < 100000; t++) {                     /* shortcut: the original never gives up; a world with no land would hang it, 100000 tries is far beyond any real map */
            float rx = (float)((rnd(g) >> 6) * 40 - 10240); float rz = (float)((rnd(g) >> 6) * 40 - 10240);
            gx = rx > 0 ? rx + 2500 : rx - 2500; gz = rz > 0 ? rz + 2500 : rz - 2500;
            int ok = game_land(g, gx, gz);
            for (int o = 0; o < 8 && ok; o++) {
                const GameEnt *p = &g->ents[SLOT_CH53 + o];
                if (o < idx && p->kind == GK_CH53 && p->active && p->state > GU_SPAWN && hypotf(p->f[0] - gx, p->f[1] - gz) < 1000) ok = 0;
            }
            if (ok) break;
        }
        e->f[0] = gx; e->f[1] = gz; e->state = 3;
        break; }
    case 3: if (fabsf(x) < 20000 && fabsf(z) < 20000) e->state = 4; break;
    case 4:
        if (fabsf(e->f[0] - x) < 4800 || fabsf(e->f[1] - z) < 4800) {
            /* 0x40F313 divides by the frame local [ebp-0x48] that earlier CH53 slots of this pass left; a NaN bearing takes the -2 branch */
            float dzz = e->f[1] - z, dxx = e->f[0] - x;
            float v = (float)(acos(-((double)dzz / g->frame_tmp)) * 57.2957795); if (dxx > 0) v = -v;   /* the quotient stays wide (0x40F313, rounded copy only to [ebp-0xa0]) */
            double dv = (double)v - e->yaw; v = (float)dv;       /* the > 180 test sees the unrounded difference (0x40F366), the -360 the stored float */
            if (dv > 180) v = (float)((double)v - 360);
            if (v < -180) v = (float)((double)v + 360);
            g->frame_tmp = v; e->tturn = v >= 0 ? 2.0f : -2.0f; e->timer = 1; e->state = 5;
        }
        break;
    case 5: case 6:
        g->frame_tmp = d;                                       /* 0x40F45D / 0x40F90C */
        if (d < 4830) {
            if (e->state == 6) g->frame_tmp = h;                    /* 0x40FA6B */
            if (e->timer == 1) { e->accel = -2; e->tprate = 25; e->vyt = -2.3f; e->timer = 0; }   /* descent starts once: brake, nose up, sink */
            if (e->state == 5 && h < 700) { e->vyt = -0.25f; e->tturn = e->f[3] = 0; e->state = 6; break; }
            if (e->state == 6) {
                if (h < 338) { e->pos[1] = ground + 338; e->timer = 90; e->speed = 0; e->vy = e->vyt = 0; e->state = 7; break; }
                if (h < 700) e->vyt = -0.25f;
                break;
            }
        }
        if (e->state == 5) {
            g->frame_tmp = fabsf(err) >= 0.5f && fabsf(err) < 32 ? err * 0.0625f : err;   /* 0x40F636..0x40F808 */
            if (fabsf(err) < 0.5f) { e->tturn = e->f[3] = 0; e->state = 6; e->yaw = toward(e, e->f[0], e->f[1]); }
            else if (fabsf(err) < 32) {                        /* turn rate chases err/16, at most 0.125 per tick */
                float want = err * 0.0625f, df = want - e->f[3];
                e->f[3] = fabsf(df) <= 0.125f ? want : e->f[3] + (df > 0 ? 0.125f : -0.125f);
            }
        }
        break;
    case 7:                                                    /* ramp opens (+2 per tick to 35), then the 6 soldiers leave */
        e->ramp = clampf(e->ramp + 2, 0, 35);
        if (e->ramp >= 35) {
            static const float OFF[6] = { 290, 210, 130, 50, -30, -110 };
            exit_queue(g, e, OFF, -270, 310, 2.6f);
            e->i[0] = 1; e->state = 8; e->timer = 90;
        }
        break;
    case 8: if (--e->timer <= 0) e->state = 9; break;           /* 90-tick wait after the release */
    case 9: e->ramp = clampf(e->ramp - 2, 0, 35); if (e->ramp <= 0) { e->vyt = 1; e->state = 10; } break;
    case 10:
        if (e->pos[1] > 1500) { e->tturn = e->yaw > 0 ? -1.0f : 1.0f; e->accel = 2; e->tprate = -25; e->state = 11; }
        break;
    case 11: if (e->pos[1] > 4000) { e->tturn = 0; e->vyt = 0; e->state = 12; } break;
    case 12:
        /* BH2.exe @ 0x40FEAC..0x40ECF8: orig 12 sets state = 0 and runs tail; next tick orig 0 clears active and runs tail once more; never respawns (delay <= 0) */
        if (fabsf(x) > 60000 || fabsf(z) > 60000) e->state = 0;
        break;
    case GU_DEAD_FALL: crash_step(g, e, 300); break;
    }
    /* shared tail (0x41039A): smoothing, pitch rewritten from the speed, yaw, wobble, move */
    e->f[3] = 0.95f * e->f[3] + 0.05f * e->tturn;
    e->prate = 0.95f * e->prate + 0.05f * e->tprate;
    if (fabsf(e->prate) > 22) e->tprate = 0;
    e->pitch = (float)((double)e->speed * -0.05 + e->prate);   /* double -0.05 (0x43A318: cobra 0x40E6E0, CH53 0x41044D), one rounding */
    float yaw0 = e->yaw; e->yaw += e->f[3]; if (e->yaw > 180) e->yaw -= 360; if (e->yaw < -180) e->yaw += 360;
    e->roll = (e->yaw - yaw0) * 30;
    if (!(e->state >= 7 && e->state <= 9)) {
        if (e->speed < 30) g->frame_tmp = (float)(1.0 / (e->speed + 1.0f));   /* 0x41062E; crash-state writes (0x410112, 0x4101F9) left out: shortcut, only matters if a shot-down CH53 precedes a turning one in the same tick */
        hover_wobble(g, e, &e->pitch, 1.0f);
    }   /* below speed 30, never while the ramp works (0x410586, 0x41059C) */
    float cp = (float)cos(D2R(e->pitch)), dx, dz; fwd(e->yaw, &dx, &dz);
    e->speed += e->accel;
    if (e->speed > 140) { e->speed = 140; e->accel = 0; }
    if (e->speed < 0) { e->speed = 0; e->accel = 0; }
    e->pos[0] += dx * cp * e->speed;
    e->vy = e->vy * 0.9f + e->vyt;                              /* no 0.1 factor on the target here (the cobra has one) */
    e->pos[1] += e->vy;
    e->pos[2] += dz * cp * e->speed;
}

/* Shots requested by the units' cmd field (original +0x60), made after the flight pass of the same tick (0x4154B7: flight first, creation later), so a shot spawned this tick
   starts moving next tick and is placed from the post-move position and matrix. Slot order. */
static void bomb_drop(Game *g, GameEnt *e);
void enemy_fire(Game *g) {
    for (int s = 0; s < GAME_LEVEL_ENTS; s++) {
        GameEnt *e = &g->ents[s]; int cmd = e->cmd; e->cmd = 0;
        if (!cmd || !e->active) continue;
        if (e->kind >= GK_TANK && e->kind <= GK_APC3) { ground_fire(g, e, cmd); continue; }
        if (e->kind == GK_BOMBER) { bomb_drop(g, e); continue; }
        if (e->kind != GK_JET && e->kind != GK_COBRA) continue;
        float c0[3], c1[3], c2[3]; ent_axes(e, c0, c1, c2);
        if (e->kind == GK_JET) {                                /* 801 ahead (-800*Col2 - Col2 at 0x420f29), 50 down; jitter -32..31 per axis */
            float org[3] = { e->pos[0] - c2[0] * 801 - c1[0] * 50, e->pos[1] - c2[1] * 801 - c1[1] * 50, e->pos[2] - c2[2] * 801 - c1[2] * 50 };
            fire_at_player(g, GK_EBULLET, org, 500, 32, 1, 300);
        } else if (cmd == 1) {                                  /* 601 ahead (-600 * Col2 plus the -1 * Col2 term, 0x421438..0x42156c, SPEC-GAME-126), 190 down, at the burst aim point; jitter -64..63 */
            float org[3] = { e->pos[0] - c2[0] * 601 - c1[0] * 190, e->pos[1] - c2[1] * 601 - c1[1] * 190, e->pos[2] - c2[2] * 601 - c1[2] * 190 };
            fire_at(g, GK_EBULLET, org, e->vel, 500, 64, 1, 300);
        } else {
            float dir[3] = { -c2[0], -c2[1], -c2[2] };
            int rs = g->cobra_rocket_ring, pod = (g->cobra_rocket_ring++ & 1) ? -1 : 1;   /* shared 12-slot ring 0..11 (0x447868, 0x42180B..0x4219FB); rocket entity 0x1E0 + ring, a live occupant is overwritten (SPEC-GAME-119) */
            if (g->cobra_rocket_ring > 11) g->cobra_rocket_ring = 0;
            float p[3] = { e->pos[0] + c0[0] * 105 * pod - c1[0] * 165, e->pos[1] + c0[1] * 105 * pod - c1[1] * 165, e->pos[2] + c0[2] * 105 * pod - c1[2] * 165 };
            fire_along(g, 0x1e0 + rs, GK_EROCKET, p, dir, 280, 5, 300, 100);
        }
    }
}

/* One drop (BH2.exe 0x409A9F..0x40A263): ONE roll, k = min(r>>12, 4); an empty stock falls back troops, h, a, p, m (0x409B78..0x409C27).
   Returns 0 when everything is empty: troops2 becomes the first wave and no drop happens (0x40A26E). */
static int c130_drop(Game *g, GameEnt *e, int idx) {
    int *st = g->c130_left[idx];
    int k = rnd(g) >> 12; if (k > 4) k = 4;
    if (st[k] <= 0) k = st[4] > 0 ? 4 : st[0] > 0 ? 0 : st[1] > 0 ? 1 : st[2] > 0 ? 2 : st[3] > 0 ? 3 : -1;
    if (k < 0) { st[4] = st[5]; st[5] = 0; return 0; }
    st[k]--;
    /* every drop takes the next carrier of the shared ring; the oldest is overwritten in place (SPEC-GAME-136 a, b). carrier_pass makes it swing and fall. */
    int ci = g->carrier_ring++ & 63;
    g->carrier[ci].active = 1; g->carrier[ci].pos[0] = e->pos[0]; g->carrier[ci].pos[1] = e->pos[1]; g->carrier[ci].pos[2] = e->pos[2];
    g->carrier[ci].yaw = e->yaw; g->carrier[ci].pitch = 45.0f; g->carrier[ci].prate = 0.0f;
    if (k == 4) {
        GameEnt *s = spawn_soldier(g, e->pos[0], e->pos[2], e->pos[1] - 300, SO_FALL, ci); g->carrier[ci].child = s ? (int)(s - g->ents) : 0;   /* local offset (0, -300, 0) under the carrier, no rolls (0x40A164) */
    }
    else {
        /* BH2.exe 0x40A059..0x40A13A / 0x409E0D: fixed 4-slot ring per prize kind at 0x1c6 + 4*k + (ring & 3) (SPEC-GAME-141);
           Only the 4th mdrop slot (0x1D5) gives no missiles (0x4161AC) -> i[1] = 1. */
        int ring = g->crate_ring[k]++ & 3;
        GameEnt *c = &g->ents[0x1c6 + k * 4 + ring];
        g->carrier[ci].child = (int)(c - g->ents);   /* the carrier that held this slot's last crate stays up empty (SPEC-GAME-148) */
        memset(c, 0, sizeof *c);
        c->kind = GK_CRATE; c->slot = -1;
        c->pos[0] = e->pos[0]; c->pos[1] = e->pos[1] - 250; c->pos[2] = e->pos[2]; c->sub = k; c->active = 1; c->parent = ci;
        c->i[0] = (int)g->crate_ring[k]; c->i[1] = k == 3 && ring == 3;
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
        if (c->far_flag) lane += lane < 0 ? -4096 : 4096;        /* 0x4096a9..0x409730: lane < 0 shifts -4096 (incl. -4096 -> -8192), else +4096 */
        float r = (float)((double)yaw * 0.0174532925);          /* 0x409733: double 0x43A130 truncated to float32 before CRT double sin/cos */
        g->frame_tmp = r;                                       /* 0x409745 */
        double sn = sin(r), cs = cos(r);
        e->pos[0] = (float)(sn * (double)dist + cs * (double)lane);
        e->pos[2] = (float)(cs * (double)dist - sn * (double)lane);
        e->yaw = yaw;
        e->state = 2; e->timer = 8; e->i[0] = 0; e->i[1] = c->passes;
    }
    else if (e->state == 0) {
        drop_unit(g, e);                                           /* orig 0 (0x409452): clears active and runs the tail one last time */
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
    e->yaw = wrap180(e->yaw);                                      /* 0x40A89C..0x40A90D: [-180, 180] wrap before 0x4045AF yaw matrix & move */
    int *st = g->c130_left[idx];
    /* the pass end tests the pre-move pose: the original's record shows |Z| 48039 still in state 4 at the crossing tick (ticks 603/604, seed 1 c130-alt) */
    if (e->state && e->i[0] && (fabsf(e->pos[0]) > 48000 || fabsf(e->pos[2]) > 48000)) {
        if (--e->i[1] <= 0) {   /* passes only (0x40A2F6); an empty plane still flies its passes; sets state = 0 (0x40A35E) for one final orig-0 tail tick */
            g->enemy -= st[4] + st[5]; if (g->enemy < 0) g->enemy = 0;   /* undelivered troops never land */
            st[4] = st[5] = 0; e->state = 0;
        } else {
            e->yaw = wrap180(e->yaw + 180); e->i[0] = 0;
        }
    }
    move_fwd(e);
}

/* ---- friendly bomber (key B), states from the table at 0x415264: 2 inbound, 3 random delay, 4 four drops, 5 fly out ---- */
static void bomb_drop(Game *g, GameEnt *e) {   /* SPEC-GAME-114: made by enemy_fire after the flight pass, from the post-move pose; global 24-slot ring (0x44786C) */
    int ring = g->bomb_ring; g->bomb_ring = (ring + 1) % 24;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)       /* the ring slot's old bomb is overwritten silently */
        if (g->ents[i].kind == GK_BOMB && g->ents[i].i[1] == ring) { g->ents[i].kind = GK_NONE; g->ents[i].active = 0; }
    GameEnt *b = ent_alloc(g, GK_BOMB); if (!b) return;
    float fx, fz; fwd(e->yaw, &fx, &fz);
    float side = (ring & 1) ? -40 : 40;                         /* odd ring slot -40, even +40 along the side axis (0x43A488, 0x43A0B4) */
    b->pos[0] = e->pos[0] - fz * side; b->pos[1] = e->pos[1]; b->pos[2] = e->pos[2] + fx * side;
    b->vel[0] = fx; b->vel[1] = 0; b->vel[2] = fz; b->f[1] = e->speed; b->i[1] = ring;   /* horizontal push = carrier speed, -1 per tick */
    b->active = 1;
}
static void ai_bomber(Game *g, GameEnt *e) {
    if (e->state == GU_SPAWN) {
        e->pos[1] = 2240 + (rnd(g) >> 4); e->speed = 200;               /* e->yaw = the raid heading, set when B is pressed */
        float lat = (float)(rnd(g) >> 2) - 4096;                          /* lateral first, then distance (0x40C79A) */
        float dist = 65000 + 4 * (float)rnd(g);
        double r = (float)((double)e->yaw * 0.0174532925), sn = sin(r), cs = cos(r);   /* float angle, double products (SPEC-GAME-113, 0x40C873..0x40C932) */
        e->pos[0] = (float)(sn * dist + cs * lat); e->pos[2] = (float)(cs * dist - sn * lat);
        g->frame_tmp = (float)r;                                          /* [ebp-0x48] written at 0x40C879 */
        e->state = 2; e->timer = 0; e->hp = 4;
    }
    switch (e->state) {
    case 2: if (hdist(e) < 18000) { e->timer = rnd(g) >> 10; e->state = 3; } break;
    case 3: if (--e->timer <= 0) { e->timer = 32; e->state = 4; } break;
    case 4:
        if (!(e->timer & 7)) e->cmd = 2;                        /* T = 32, 24, 16, 8; enemy_fire makes the bomb */
        if (--e->timer <= 0) e->state = 5;
        break;
    case 5:
        if (fabsf(e->pos[0]) > 60000 || fabsf(e->pos[2]) > 60000) { drop_unit(g, e); return; }
        break;
    }
    move_fwd(e);
}

static void ai_crate(Game *g, GameEnt *c) {   /* carrier_pass (0x4108ff) already dropped the carrier by 10; 0x410a76 tests carrier_y - 300 (c->pos[1] - 50) < nearest cell */
    if (c->pos[1] - 50.0f < game_ground_cell(g, c->pos[0], c->pos[2])) { carrier_release(g, c); c->kind = GK_NONE; c->active = 0; }
}

static void carrier_pass(Game *g) {   /* BH2.exe @ 0x4108ff..0x4109c3: carriers swing and fall, then their children (crates, hanging troopers) follow the carrier they are linked to */
    for (int ci = 0; ci < 64; ci++) {
        if (!g->carrier[ci].active) continue;
        g->carrier[ci].prate = (float)((double)g->carrier[ci].prate * 0.992 + (double)(-g->carrier[ci].pitch) * 0.008);
        g->carrier[ci].pitch += g->carrier[ci].prate;
        g->carrier[ci].pos[1] -= 10.0f;
    }
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) {
        GameEnt *e = &g->ents[i];
        int crate = e->kind == GK_CRATE;
        if (!e->active || e->hold == 1 || e->parent < 0 || !(crate || (e->kind == GK_SOLDIER && e->state == SO_FALL))) continue;
        const int ci = e->parent;   /* local offset (0, -250) crate, (0, -300) trooper; the trooper's swing is game_ent_pos */
        e->pos[0] = g->carrier[ci].pos[0]; e->pos[1] = g->carrier[ci].pos[1] - (crate ? 250.0f : 300.0f); e->pos[2] = g->carrier[ci].pos[2];
        e->pitch = g->carrier[ci].pitch;
        e->roll = g->carrier[ci].yaw;   /* hanging children (trooper, crate) keep carrier yaw in roll while hanging (game_ent_pos) */
    }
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

static void ai_run(Game *g, GameEnt *e) {
    if (!e->active || e->hold == 1) return;            /* dev hold (SPEC-DEBUG-103): AI does not run, no rand calls */
    if (e->hold == 2) {                                /* body frozen, turret/gun/timers still run */
        float p[3] = { e->pos[0], e->pos[1], e->pos[2] }, yaw = e->yaw, pitch = e->pitch, roll = e->roll;
        ai_unit(g, e);
        memcpy(e->pos, p, sizeof p); e->yaw = yaw; e->pitch = pitch; e->roll = roll; e->speed = 0;
        return;
    }
    ai_unit(g, e);
}
static void ai_kind_range(Game *g, int lo, int hi, int k0, int k1) {
    for (int i = lo; i < hi; i++)
        if (g->ents[i].kind >= k0 && g->ents[i].kind <= k1) ai_run(g, &g->ents[i]);
}
void enemy_ai(Game *g) {   /* BH2.exe @ 0x4051C8 pass order: Tanks/APCs -> avoid -> C130 -> Jet/Bomber -> Cobra -> CH53 -> Crate -> Soldier */
    ai_kind_range(g, 0, GAME_LEVEL_ENTS, GK_TANK, GK_APC3);
    avoid_pass(g, 1); avoid_pass(g, 0);
    ai_kind_range(g, 0, GAME_LEVEL_ENTS, GK_C130, GK_C130);
    ai_kind_range(g, 0, GAME_LEVEL_ENTS, GK_JET, GK_JET);
    ai_kind_range(g, 0, GAME_MAX_ENTS, GK_BOMBER, GK_BOMBER);
    ai_kind_range(g, 0, GAME_LEVEL_ENTS, GK_COBRA, GK_COBRA);
    ai_kind_range(g, 0, GAME_LEVEL_ENTS, GK_CH53, GK_CH53);
    carrier_pass(g);
    ai_kind_range(g, GAME_LEVEL_ENTS, GAME_MAX_ENTS, GK_CRATE, GK_CRATE);
    ai_kind_range(g, GAME_LEVEL_ENTS, 0x1c6, GK_SOLDIER, GK_SOLDIER);   /* BH2.exe 0x410b79 stops soldier AI at slot 0x1c5 (SPEC-GAME-141) */
}
