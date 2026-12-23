/* Headless sim tests: synthetic levels (no game data); the real-Level_01 bot runs only if assets exist. */
#include "obh/game.h"
void player_hurt(Game *g, int amount);   /* internal, see src/game/game_int.h */
void move_fwd(GameEnt *e);   /* internal, see src/game/game_int.h */
void apply_hit(Game *g, GameEnt *e, int part);
int projectile_hit(Game *g, GameEnt *t, int part, int pk, const float from[3], const float p[3]);
GameEnt *spawn_soldier(Game *g, float x, float z, float y, int state, int parent);
GameEnt *ent_alloc(Game *g, int kind);
void ai_unit(Game *g, GameEnt *e);
void enemy_ai(Game *g);
void enemy_fire(Game *g);
void soldier_blast(Game *g, GameEnt *t, const float p[3]);
GameEnt *soldier_grenade(Game *g, const float from[3], const float target[3], float speed);
GameEnt *fire_at_player(Game *g, int kind, const float from[3], float speed, float jitter, int dmg, float radius);
int level_file(int n);
typedef struct { double o[3], d[3], len; } GameRay;   /* src/game/game_int.h */
int ray_shape_hit(const ObhShapeData *sd, int si, const float E[9], const float rp[3], const GameRay *ray);
void ent_matrix(float yaw, float pitch, float roll, float E[9]);
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../fuzz.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static Game *mk(const char *text, const GameWorld *w, unsigned seed) {
    static ObhLevel lv; Game *g = malloc(sizeof *g);
    CHECK(obh_level_parse(text, strlen(text), &lv) == 0);
    CHECK(game_init_level(g, w, &lv, 1, seed) == 0);
    return g;
}
static void steps(Game *g, const GameInput *in, int n) { while (n--) game_step(g, in); }
static int count_ev(const Game *g, int type) { int c = 0, n; const GameEvent *e = game_events(g, &n); while (n--) c += e[n].type == type; return c; }

static void test_load_and_delay(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nObjectInc\nDelay 100\nObject C130\ntroops1 3\ntroops2 2\nEnd\n", NULL, 1);
    CHECK(g->enemy == 10 + 10 + 5 && g->enemy_total == 25);
    CHECK(g->shield == 100 && g->bullets == 400 && g->weapon == 0 && g->clip == 15 && g->yaw == 180);
    CHECK(g->ents[0x25].active && !g->ents[0x26].active && g->ents[0x26].delay == 100 && g->ents[0xd2].active);
    GameInput in = { 0 };
    steps(g, &in, 99); CHECK(!g->ents[0x26].active);
    steps(g, &in, 1);  CHECK(g->ents[0x26].active);     /* appears on the 100th tick */
    free(g);
}

static void test_aim(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    CHECK(g->yaw == 180.0f && g->pitch == 0.0f);      /* VIS-15: start yaw 180, pitch 0.0f */
    GameInput in = { 0 };
    in.mouse_x = 100; game_step(g, &in);
    CHECK(fabsf(g->yaw - 178) < 1e-3f);                  /* X>0 decreases yaw 0.02*X */
    in.mouse_x = 0; in.mouse_dy = 1000; steps(g, &in, 1); CHECK(g->pitch == -25);
    in.mouse_dy = -1000; game_step(g, &in); CHECK(g->pitch == 80);
    g->shake = 2; in.mouse_dy = 0; game_step(g, &in);
    CHECK(fabsf(g->shake + 1.7f) < 1e-4f);
    free(g);
}

static void test_weapons(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameInput in = { 0 }; in.fire = 1;
    steps(g, &in, 7); CHECK(g->bullets == 398);            /* 2 shots per 7 ticks */
    in.fire = 0; game_step(g, &in);
    in.next_weapon = 1; game_step(g, &in); CHECK(g->weapon == 1);
    in.next_weapon = 0; in.fire = 1; game_step(g, &in); CHECK(g->shells == 4);
    steps(g, &in, 29); CHECK(g->shells == 4); game_step(g, &in); CHECK(g->shells == 3);  /* 30-tick cooldown */
    in.fire = 0; in.pistol = 1; game_step(g, &in); in.pistol = 0; CHECK(g->weapon == 2); /* gun_phase was 2 -> 3 */
    in.fire = 1; game_step(g, &in); CHECK(g->clip == 15); /* phase 3 holds off & wraps 0 without latching pistol_held */
    game_step(g, &in); CHECK(g->clip == 14); steps(g, &in, 5); CHECK(g->clip == 14); /* needs release */
    free(g);
}

static void test_kill_and_prize(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    game_step(g, &in);                                    /* tank spawns on first AI tick */
    GameEnt *t = &g->ents[0x25]; CHECK(t->state != GU_SPAWN && hypotf(t->pos[0], t->pos[2]) > 7000);
    /* teleport the tank in front of the muzzle and fire */
    t->pos[0] = 0; t->pos[2] = 3000; t->pos[1] = 100; t->speed = 0; t->state = 4;
    in.fire = 1; g->yaw = 180; g->pitch = -11.7f;
    steps(g, &in, 12);
    CHECK(g->enemy == 10 && g->ents[0x25].kind == GK_TANK);   /* machine gun: spark only (SPEC-GAME-060) */
    t->pos[2] = 3000; t->speed = 0; t->state = 4; in.next_weapon = 1; game_step(g, &in); in.next_weapon = 0;
    steps(g, &in, 12);
    CHECK(g->enemy == 0 && g->ents[0x25].kind == GK_TANK && g->ents[0x25].state == GU_WRECK);   /* cannon shell kills; the hull stays */
    CHECK(g->state == GS_WON_COUNT);
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    in.fire = 1;
    /* prize crate */
    GameEnt *c = &g->ents[GAME_LEVEL_ENTS]; memset(c, 0, sizeof *c);
    c->kind = GK_CRATE; c->active = 1; c->sub = PRIZE_SHELLS; c->pos[2] = 3000; c->pos[1] = 800; c->slot = -1;
    c->parent = 0; g->carrier[0].active = 1; g->carrier[0].child = (int)(c - g->ents); g->carrier[0].pos[1] = 1050; g->carrier[0].pos[2] = 3000;   /* crate hangs 250 under its carrier (SPEC-GAME-136) */
    g->shells = 1; g->pitch = 0; steps(g, &in, 12);
    CHECK(g->shells == 5 && g->countdown > 0);
    free(g);
    /* one shared counter: a prize during the level-end countdown restarts it at 150 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    memset(&in, 0, sizeof in);
    g->enemy = 0; steps(g, &in, 31);
    CHECK(g->state == GS_WON_COUNT && g->countdown == 119);
    c = &g->ents[GAME_LEVEL_ENTS]; memset(c, 0, sizeof *c);
    c->kind = GK_CRATE; c->active = 1; c->sub = PRIZE_SHELLS; c->pos[2] = 3000; c->pos[1] = 800; c->slot = -1;
    apply_hit(g, c, 0);
    CHECK(g->countdown == 150);
    free(g);
}

/* comfort options (SPEC-GAME-070/071): off by default; soldier speed scales, tanks stop at the minimum distance */
/* SPEC-ENGINE-010a: a blasted soldier is thrown away from the blast, its counter holds at the pose ceiling, and it is removed below Y = 0 */
static void test_soldier_blast(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 3);
    GameEnt *s = spawn_soldier(g, 100, 2000, 300, SO_WALK, -1); int e0 = g->enemy;
    float p[3] = { 0, 0, 2000 };
    soldier_blast(g, s, p);
    CHECK(g->enemy == e0 - 1 && s->state == SO_BLAST && s->vel[0] == 5 && s->vel[1] >= 20 && s->timer - s->anim >= 4 && s->timer - s->anim <= 8);
    int ceil = s->timer, t = 0, maxanim = 0;
    for (; s->kind && t < 300; t++) { game_step(g, &(GameInput){ 0 }); if (s->kind) maxanim = s->anim > maxanim ? s->anim : maxanim; }
    CHECK(!s->kind && t < 300 && s->pos[0] > 100 && maxanim == ceil);
    free(g);
}

static void test_comfort(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    CHECK(g->soldier_pct == 100 && g->ground_min == 0 && g->flash_pct == 100);
    game_step(g, &in);
    GameEnt *t = &g->ents[0x25];
    g->ground_min = 3000; t->pos[0] = 0; t->pos[2] = 2000; t->state = 3; t->timer = 0; t->speed = 10;   /* orig 3: drive */
    game_step(g, &in);
    CHECK(t->state == 7 && t->speed == 9.5f);           /* braking (orig 7) into the aim cycle instead of driving closer; the brake already acts on this tick */
    GameEnt *s = spawn_soldier(g, 0, 5000, 0, SO_WALK, -1);
    g->soldier_pct = 50; float z0 = s->pos[2]; s->vel[2] = -1;   /* heading toward the gun */
    game_step(g, &in);
    CHECK(fabsf(fabsf(s->pos[2] - z0) - 2.0f) < 0.01f);
    free(g);
}

/* behaviour-damage.md section 2: projectile x target -> consumed, HP, ENEMY delta (shape parts via projectile_hit) */
static void test_damage_matrix(void) {
    static const struct { const char *obj; int slot, pk, part; float y; int pass, enemy_d, hp_d, dead; } T[] = {
        /* tank/APC: bullets never hurt, consumed with a spark; a high bullet flies on */
        { "TANK", 0x25, GK_PBULLET, 0, 100, 0, 0, 0, 0 }, { "APC1", 0x49, GK_PBULLET, 1, 100, 0, 0, 0, 0 },
        { "TANK", 0x25, GK_PBULLET, 0, 800, 1, 0, 0, 0 },
        { "TANK", 0x25, GK_PSHELL, 2, 100, 0, -10, 0, 1 }, { "APC1", 0x49, GK_PSHELL, 2, 100, 0, -6, 0, 1 },
        { "APC2", 0x4d, GK_PSHELL, 1, 100, 0, -11, 0, 1 },
        /* jet: part 0 kills, parts 1/2 cost 2/1 HP; below 750 bullets miss; shells kill on any part */
        { "JET", 0x75, GK_PBULLET, 0, 1500, 0, -10, 0, 1 }, { "JET", 0x75, GK_PBULLET, 1, 1500, 0, 0, -2, 0 },
        { "JET", 0x75, GK_PBULLET, 2, 1500, 0, 0, -1, 0 }, { "JET", 0x75, GK_PBULLET, 0, 400, 1, 0, 0, 0 },
        { "JET", 0x75, GK_PSHELL, 2, 1500, 0, -10, 0, 1 },
        /* cobra, bomber */
        { "COBRA", 0x8e, GK_PBULLET, 1, 1500, 0, 0, -2, 0 }, { "COBRA", 0x8e, GK_PSHELL, 1, 1500, 0, -10, 0, 1 },
        { "BOMBERS", 0x85, GK_PBULLET, 2, 1500, 0, 0, 0, 1 },
    };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        char lv[160]; snprintf(lv, sizeof lv, "Ammo 400 5 10 0\nDaytime\n%s%s\nEnd\n", T[i].slot == 0x85 ? "Bombers\nObject TANK\nDelay 9000\n" : "Object ", T[i].slot == 0x85 ? "" : T[i].obj);
        Game *g = mk(lv, NULL, 1);
        GameEnt *e = &g->ents[T[i].slot];
        if (T[i].slot == 0x85) { memset(e, 0, sizeof *e); e->kind = GK_BOMBER; e->active = 1; e->slot = 0x85; e->hp = 8; }
        e->state = 4; e->hp = e->hp ? e->hp : 8;
        int en = g->enemy, hp = e->hp; float p[3] = { 0, T[i].y, 3000 };
        int used = projectile_hit(g, e, T[i].part, T[i].pk, p, p);
        CHECK(used == !T[i].pass && g->enemy - en == T[i].enemy_d && e->hp - hp == T[i].hp_d && (e->kind == GK_NONE || e->state == GU_DEAD_FALL || e->state == GU_WRECK) == T[i].dead);
        free(g);
    }
}

/* SPEC-GAME-015: a killed tank leaves an inert wreck that brakes to a stop and is never hit again */
static void test_tank_wreck(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameEnt *t = &g->ents[0x25]; GameInput in = { 0 };
    game_step(g, &in);
    t->active = 1; t->pos[0] = 0; t->pos[2] = 3000; t->yaw = 0; t->speed = 5.5f; t->state = 4; t->hp = 8;
    float p[3] = { 0, 100, 3000 };
    projectile_hit(g, t, 2, GK_PSHELL, p, p);
    CHECK(t->kind == GK_TANK && t->state == GU_WRECK && g->enemy == 0);
    float z0 = t->pos[2]; steps(g, &in, 3);
    steps(g, &in, 20); CHECK(t->speed == 0 && t->pos[2] != z0);
    float zs = t->pos[2]; steps(g, &in, 10); CHECK(t->pos[2] == zs && t->state == GU_WRECK);   /* stopped for good */
    /* a wreck is not a target: a shell flying through it neither destroys it again nor spawns debris */
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->pos[0] = t->pos[0]; sh->pos[1] = t->pos[1] + 100; sh->pos[2] = t->pos[2] - 300;
    sh->vel[2] = 500; sh->hp = 5; sh->f[0] = 250; sh->active = 1;
    int debris = 0; for (int k = 0; k < 4; k++) { game_step(g, &in); for (int i = 0; i < g->n_events; i++) debris += g->events[i].type == EV_FX_DEBRIS || (g->events[i].type == EV_FX_EXPLOSION && g->events[i].slot == 0x25); }
    CHECK(t->kind == GK_TANK && t->state == GU_WRECK && !debris);
    free(g);
}

/* SPEC-GAME-027: B launches all 9 bombers at once on one heading, 65000.. away, speed 200 */
static void test_bomber_raid(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nBombers\nObject TANK\nDelay 9000\nEnd\n", NULL, 5);
    GameInput in = { 0 }; in.bomber = 1; game_step(g, &in);
    int n = 0, same = 1; float r_min = 1e9f;
    for (int s = 0x85; s < 0x8e; s++) {
        const GameEnt *b = &g->ents[s]; n += b->kind == GK_BOMBER && b->active;
        same &= b->yaw == g->ents[0x85].yaw; if (hypotf(b->pos[0], b->pos[2]) < r_min) r_min = hypotf(b->pos[0], b->pos[2]);
    }
    CHECK(n == 9 && same && !g->bomber_ready && r_min > 60000 && g->ents[0x85].speed == 200);
    free(g);
}

/* SPEC-GAME-023: the cobra rocket window is the fixed dice range 50..53 (about 4/256 per tick), whatever the level's 4th aggression value says */
static void test_cobra_rocket_window(void) {
    Game *g = mk("Ammo 400 5 10 0\nAggression 3 4 3 9\nDaytime\nObject COBRA\nEnd\n", NULL, 2);
    GameInput in = { 0 }; game_step(g, &in);
    GameEnt *c = &g->ents[0x8e]; int hits = 0;
    for (int t = 0; t < 20000; t++) {
        c->state = 2; c->speed = 140; c->pos[0] = 12500; c->pos[1] = 2000; c->pos[2] = 0; c->active = 1; g->ents[0x8e].hp = 8;
        game_step(g, &in); hits += c->state == 9;
    }
    CHECK(hits > 150 && hits < 450);          /* 4/256 -> ~312; the old 50..59 window gives ~780 */
    free(g);
}

/* SPEC-GAME-028: C130 speed 140, far planes spawn beside the axis, troops2 becomes the wave when troops1 is spent */
static void test_c130_waves(void) {
    int ok = 1;
    for (unsigned seed = 1; seed <= 40; seed++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\nfar\ntroops1 1\ntroops2 2\nEnd\n", NULL, seed);
        GameInput in = { 0 }; game_step(g, &in);
        const GameEnt *e = &g->ents[0xd2];
        float r = e->yaw * (3.14159265f / 180.0f), perp = fabsf(e->pos[0] * cosf(r) - e->pos[2] * sinf(r));
        ok &= e->speed == 140 && perp >= 4000 && g->c130_left[0][4] == 1 && g->c130_left[0][5] == 2;
        free(g);
    }
    CHECK(ok);
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\ntroops1 1\ntroops2 2\nEnd\n", NULL, 3);
    GameInput in = { 0 }; game_step(g, &in);
    g->c130_left[0][0] = g->c130_left[0][1] = g->c130_left[0][2] = g->c130_left[0][3] = 0;   /* only troops left: every drop is a trooper */
    GameEnt *e = &g->ents[0xd2]; e->pos[0] = 1000; e->pos[2] = 3000; e->speed = 0; e->timer = 0; e->i[0] = 1;
    for (int t = 0; t < 20; t++) game_step(g, &in);
    CHECK(g->c130_left[0][4] == 2 && g->c130_left[0][5] == 0 && e->i[0] == 2);   /* the one wave-1 trooper dropped; one empty roll later wave 2 moves up and the plane flies out (0x40A26E) */
    free(g);
}

/* SPEC-GAME-030: CH53 ramp opens (18 ticks), then 6 soldiers leave, then the 90-tick wait */
static void test_ch53_unload(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nEnd\n", NULL, 4);
    GameInput in = { 0 }; game_step(g, &in);
    GameEnt *h = &g->ents[0xb2]; h->state = 7; h->speed = 0; h->ramp = 0; h->pos[1] = 800; h->pos[0] = 3000; h->pos[2] = 3000; h->i[0] = 0;
    int first = -1, release = -1, five = -1, soldiers = 0;
    for (int t = 1; t <= 200 && five < 0; t++) {
        game_step(g, &in);
        soldiers = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) soldiers += g->ents[i].kind == GK_SOLDIER;
        if (soldiers && first < 0) { first = t; release = soldiers; }
        if (h->state == 9) five = t;
    }
    CHECK(first == 18 && release == 6);                       /* ramp 0 -> 36 at +2 per tick */
    CHECK(five - first >= 89 && five - first <= 91);          /* then the 90-tick wait */
    free(g);
}

/* SPEC-GAME-016: APC halts inside 2800, brakes, 60-tick ramp, six soldiers in a line, 90-tick wait; APC1 parks, APC2 drives on */
static void test_apc_deploy(void) {
    static const char *const OBJ[2] = { "APC1", "APC2" };
    for (int k = 0; k < 2; k++) {
        char lv[96]; snprintf(lv, sizeof lv, "Ammo 400 5 10 0\nDaytime\nObject %s\nEnd\n", OBJ[k]);
        Game *g = mk(lv, NULL, 3); GameInput in = { 0 };
        int slot = k ? 0x4d : 0x49;
        game_step(g, &in);
        GameEnt *e = &g->ents[slot];
        e->pos[0] = 0; e->pos[2] = 6000; e->yaw = 0; e->speed = 20; e->state = 3; e->timer = 0; e->i[1] = 500; e->f[0] = e->f[1] = 0; e->turret_yaw = 0;
        g->shield = 100; g->cheat_shield = 1;
        int t = 0, stop_t = -1, ramp_t = -1; float halt = 0;
        for (; t < 400; t++) {
            game_step(g, &in);
            if (stop_t < 0 && e->state == 7) { stop_t = t; halt = hypotf(e->pos[0], e->pos[2]); }
            if (ramp_t < 0 && e->state == 9) ramp_t = t;
            if (e->state == 10) break;
        }
        CHECK(stop_t > 0 && halt < 2800 && halt > 2000);             /* stops as it crosses 2800, then brakes */
        CHECK(ramp_t > stop_t && t - ramp_t >= 59 && t - ramp_t <= 61);   /* 60-tick ramp (2 degrees per tick to 120) */
        int n = 0, ok = 1; float fx = -sinf((e->yaw * 0.017453293f)), fz = -cosf((e->yaw * 0.017453293f)); float seen[6] = { 0 };
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) {
            const GameEnt *s = &g->ents[i]; if (s->kind != GK_SOLDIER) continue;
            float dx = s->pos[0] - e->pos[0], dz = s->pos[2] - e->pos[2], along = dx * fx + dz * fz, side = dx * fz - dz * fx;
            ok &= s->state == SO_EXIT;
            if (n < 6) seen[n] = along; n++; ok &= fabsf(side) < 10;
        }
        static const float want[6] = { -110, -50, 10, 70, 130, 190 };   /* behind the centre, SPEC-GAME-080 */
        CHECK(n == 6 && ok);
        for (int i = 0; i < 6; i++) { int hit = 0; for (int j = 0; j < 6; j++) hit |= fabsf(seen[j] - want[i]) < 10; CHECK(hit); }
        steps(g, &in, 89); CHECK(e->state == 10);                       /* orig 0xA: 90-tick wait */
        steps(g, &in, 2);
        if (k == 0) { CHECK(e->state == 0); steps(g, &in, 300); CHECK(e->state == 0 && e->speed == 0); }   /* APC1 parked for good */
        else {                                                  /* APC2: orig 0xB closes the ramp standing still for 60 ticks, then drives (gap 71) */
            float x0 = e->pos[0], z0 = e->pos[2];
            CHECK(e->state == 11 && e->ramp < 120 && e->speed == 0);
            steps(g, &in, 58); CHECK(e->state == 11 && e->ramp > 0 && e->pos[0] == x0 && e->pos[2] == z0);
            game_step(g, &in); CHECK(e->state == 3 && e->ramp == 0);
            game_step(g, &in); CHECK(e->speed > 0);
        }
        free(g);
    }
}

/* SPEC-UI-086: after level 99 the original maps n to (n % 10) + 91 (109 -> Level_100, missing on disc) */
static void test_after_99(void) {
    CHECK(level_file(99) == 99);
    CHECK(level_file(100) == 91);
    CHECK(level_file(108) == 99);
    CHECK(level_file(109) == 100);
    CHECK(level_file(110) == 91);
    Game *g = malloc(sizeof *g);
    if (game_init(g, NULL, 99, 1) == 0) {
        GameInput in = { 0 }; in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
        steps(g, &in, 150);
        CHECK(g->state == GS_PLAY && g->level == 100);
        CHECK(game_init(g, NULL, 108, 1) == 0 && g->level == 108);
        in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
        steps(g, &in, 150);
        CHECK(g->state == GS_END_WON && g->end_state == 2);
        CHECK(game_init(g, NULL, 109, 1) < 0);
        CHECK(game_init(g, NULL, 110, 1) == 0 && g->level == 110);
    }
    free(g);
}

static void test_flow(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
    CHECK(g->state == GS_WON_COUNT && g->enemy == 0);
    steps(g, &in, 150);                                    /* next level (real file or end) */
    CHECK(g->state == GS_PLAY && g->level == 2);
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    g->shield = 0; game_step(g, &in);
    CHECK(g->state == GS_LOST_COUNT); steps(g, &in, 150);
    CHECK(g->state == GS_END_LOST && g->end_state == 0);
    free(g);
    g = mk("Ammo 0 0 0 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);   /* no ammo at all: pistol, then out (0x402070) */
    g->clip = 0; game_step(g, &in); CHECK(g->state == GS_PLAY && g->countdown == 149);
    steps(g, &in, 59); CHECK(g->shield == 0 && g->countdown == 90 && g->state == GS_LOST_COUNT);   /* shield forced to 0 when countdown hits 90 */
    steps(g, &in, 90); CHECK(g->state == GS_END_LOST && g->end_state == 0);
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    in.quit = 1; game_step(g, &in); CHECK(g->state == GS_END_QUIT && g->end_state == 1);
    free(g);
    for (int mode = 0; mode < 2; mode++) {                 /* Esc while paused and in the lose countdown (SPEC-GAME-061) */
        g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
        in = (GameInput){ 0 };
        if (mode) { g->shield = 0; game_step(g, &in); CHECK(g->state == GS_LOST_COUNT); }
        else { in.pause = 1; game_step(g, &in); in.pause = 0; CHECK(g->paused); }
        in.quit = 1; game_step(g, &in); CHECK(g->state == GS_END_QUIT && g->end_state == 1);
        free(g);
    }
}

static void test_damage_sources(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    player_hurt(g, 5); CHECK(g->shield == 95 && g->shake == 2.0f);
    free(g);
}


/* Soldier rifle = instant roll (no flying bullet): 26.75% per shot, -1 shield, armour sound with pick 0..7. */
/* SPEC-ENGINE-072: flash size per weapon in the event, brass only for AltGun, none for the missile */
static void test_muzzle_flash(void) {
    int want[3] = { 30, 120, 50 };
    float wy[3] = { 810, 810, 804 };   /* flash height at pitch 0: the 820 eye line minus the tuned drop (10 AltGun / 10 cannon / 16 pistol); the shot itself starts at 800 */
    for (int w = 0; w < 3; w++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
        GameInput in = { 0 }; g->weapon = w; g->gun_phase = 0; g->lv.altgun = w == 0; in.fire = 1;
        int flash = 0, brass = 0, n; const GameEvent *e; float fy = 0; g->pitch = 0;
        game_step(g, &in); e = game_events(g, &n);
        for (int i = 0; i < n; i++) { if (e[i].type == EV_FX_MUZZLE) { flash = e[i].arg; fy = e[i].pos[1]; } brass += e[i].type == EV_FX_BRASS; }
        CHECK(flash == want[w]); CHECK(brass == (w == 0 || w == 2)); CHECK(fabsf(fy - wy[w]) < 0.5f);
        free(g);
    }
}

/* SPEC-ENGINE-081: the flash copies the bullet's start and rises by a world-space offset (no forward offset, also under pitch); the casing launch is a 6-long vector
   (cos yaw, raw roll, -sin yaw) with spins (rand - 0x4000) >> 10, starting 2 velocities past 45 ahead of the mount at height 810 + 45 * dir.y. */
static int roll_n(unsigned seed, int n); static int rolls_between(unsigned a, unsigned b);
static void test_flash_brass_launch(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameInput in = { 0 }; g->weapon = 0; g->gun_phase = 0; g->lv.altgun = 1; in.fire = 1; g->pitch = 20;
    unsigned before = g->rng; game_step(g, &in);
    int n; const GameEvent *e = game_events(g, &n), *fl = NULL, *br = NULL; const GameEnt *bl = NULL;
    for (int i = 0; i < n; i++) { if (e[i].type == EV_FX_MUZZLE) fl = &e[i]; if (e[i].type == EV_FX_BRASS) br = &e[i]; }
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_PBULLET) bl = &g->ents[i];
    CHECK(fl && br && bl);
    CHECK(fabsf(fl->pos[0] - bl->pos[0]) < 1e-3f && fabsf(fl->pos[2] - bl->pos[2]) < 1e-3f && fabsf(fl->pos[1] - (bl->pos[1] + 10)) < 1e-3f);
    CHECK(fabsf(sqrtf(br->vel[0] * br->vel[0] + br->vel[1] * br->vel[1] + br->vel[2] * br->vel[2]) - 6) < 1e-3f);
    int last4 = rolls_between(before, g->rng) - 3;   /* the casing's 4 rolls come last in the tick */
    CHECK(last4 >= 1 && br->vel[1] > 0 && fabsf(br->vel[1] / sqrtf(br->vel[0] * br->vel[0] + br->vel[2] * br->vel[2]) - roll_n(before, last4) / 16384.0f) < 1e-3f);
    for (int i = 0; i < 3; i++) CHECK(br->aux[i] == (float)((roll_n(before, last4 + 1 + i) - 0x4000) >> 10));
    /* VIS-06: pistol brass spin shifts by >> 9 (-32..31 deg/tick) */
    g->weapon = 2; g->gun_phase = 0; g->pistol_held = 0; g->clip = 5;
    before = g->rng; game_step(g, &in);
    e = game_events(g, &n); br = NULL;
    for (int i = 0; i < n; i++) if (e[i].type == EV_FX_BRASS) br = &e[i];
    CHECK(br && br->arg == 1);
    last4 = rolls_between(before, g->rng) - 3;
    for (int i = 0; i < 3; i++) CHECK(br->aux[i] == (float)((roll_n(before, last4 + 1 + i) - 0x4000) >> 9));
    free(g);
}

static void test_soldier_rifle(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    GameEnt *s = spawn_soldier(g, 1000, 0, 0, SO_IDLE, -1); s->i[1] = 1; s->i[0] = 2; s->timer = 1;   /* settled crouch rifleman */
    g->cheat_shield = 1;
    GameInput in = { 0 };
    int shots = 0, armour = 0, bullets = 0, bad = 0;
    for (int t = 0; t < 60000; t++) {
        game_step(g, &in);
        int n; const GameEvent *e = game_events(g, &n);
        for (int i = 0; i < n; i++) {
            shots += e[i].type == EV_SND_RIFLE;
            if (e[i].type == EV_SND_ARMOUR) { armour++; bad += e[i].arg < 0 || e[i].arg > 7; }
        }
        for (int i = 0; i < GAME_MAX_ENTS; i++) bullets += g->ents[i].kind == GK_EBULLET;
        if (s->kind != GK_SOLDIER) break;
    }
    CHECK(shots > 100 && bullets == 0 && !bad);
    CHECK(armour * 100 > shots * 15 && armour * 100 < shots * 40);   /* 26.75% +- noise */
    free(g);
}

static void test_sounds_and_grenade(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 5);
    GameInput in = { 0 };
    player_hurt(g, 1); CHECK(count_ev(g, EV_SND_ARMOUR) == 1 && count_ev(g, EV_SND_HITPLAYER) == 0);
    g->n_events = 0; player_hurt(g, 5); CHECK(count_ev(g, EV_SND_HITPLAYER) == 1 && count_ev(g, EV_SND_ARMOUR) == 0);
    int voiced = 0, N = 800;                                 /* kills: Soldead 1..4 each 1/8, odd rand>>12 silent */
    for (int i = 0; i < N; i++) {
        g->soldier_ring = 0;
        GameEnt *s = spawn_soldier(g, 3000, 0, 0, SO_IDLE, -1); g->n_events = 0;
        apply_hit(g, s, 0);
        int n; const GameEvent *e = game_events(g, &n);
        for (int k = 0; k < n; k++) if (e[k].type == EV_SND_SOLDEAD) { voiced++; CHECK(e[k].arg >= 0 && e[k].arg < 4); }
        s->kind = GK_NONE; s->active = 0;
    }
    CHECK(voiced > N * 40 / 100 && voiced < N * 60 / 100);
    g->shield = 100; g->n_events = 0;                       /* grenade hurts when it passes within 200, not only on landing */
    GameEnt *gr = ent_alloc(g, GK_GRENADE);
    gr->pos[0] = 100; gr->pos[1] = 800; gr->pos[2] = 0; gr->hp = 5; gr->f[0] = 200; gr->active = 1;
    game_step(g, &in); CHECK(g->shield == 95 && gr->kind == GK_NONE);
    free(g);
}

static void test_tank_cannon_sound(void) {
    Game *g = mk("Ammo 400 5 10 0\nAggression 50 3 3 3\nDaytime\nObject TANK\nEnd\n", NULL, 9);
    GameInput in = { 0 }; int far = 0;
    g->cheat_shield = 1;
    for (int t = 0; t < 60000 && !far; t++) { game_step(g, &in); far += count_ev(g, EV_SND_CANNONFAR); }
    CHECK(far > 0);
    free(g);
}

/* ---- bot ---- */
typedef struct { float prev[GAME_MAX_ENTS][3]; } Bot;
static float aim_off(int k) {
    switch (k) { case GK_TANK: case GK_APC1: case GK_APC2: case GK_APC3: return 80; case GK_JET: return 70;
    case GK_COBRA: return -110; case GK_CH53: return -150; case GK_C130: return 180; case GK_SOLDIER: return 50; }
    return 0;
}
static GameInput bot_think(Game *g, Bot *b) {
    GameInput in = { 0 };
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        const GameEnt *e = &g->ents[i];
        int ok = e->active && ((e->kind >= GK_TANK && e->kind <= GK_C130 && e->state != GU_SPAWN && e->state != GU_DEAD_FALL) ||
                              (e->kind == GK_SOLDIER && e->state != SO_DEAD && e->state != SO_DYING && e->state != SO_BLAST && e->state != SO_BURN) || e->kind == GK_CRATE);
        if (!ok) continue;
        float d = hypotf(e->pos[0], e->pos[2]) + (e->kind == GK_CRATE && g->shield < 50 ? -5000 : 0);
        if (e->kind == GK_COBRA || e->kind == GK_JET) d -= 3000;   /* shooters first */
        if (d < bd && hypotf(e->pos[0], e->pos[2]) < 22000) { bd = d; best = i; }
    }
    if (best >= 0) {
        const GameEnt *e = &g->ents[best];
        float h = hypotf(e->pos[0], e->pos[2]), t = h / 500 + 1;
        float p[3];
        for (int c = 0; c < 3; c++) p[c] = e->pos[c] + (e->pos[c] - b->prev[best][c]) * t;
        p[1] += aim_off(e->kind) + 0.08f * t * t;
        float wy = (float)(atan2(-p[0], -p[2]) * 57.29578), wp = (float)(atan2(p[1] - 820, hypot(p[0], p[2])) * 57.29578);
        float ey = wy - g->yaw; while (ey > 180) ey -= 360; while (ey < -180) ey += 360;
        float ep = wp - g->pitch;
        in.mouse_x = fmaxf(-320, fminf(319, -ey / 0.02f)); in.mouse_dy = -ep / 0.2f;
        in.fire = fabsf(ey) < 3 && fabsf(ep) < 3;
        if (g->bullets == 0 && g->weapon == 0) in.next_weapon = 1;
    }
    for (int i = 0; i < GAME_MAX_ENTS; i++) memcpy(b->prev[i], g->ents[i].pos, sizeof b->prev[i]);
    return in;
}
static int run_bot(Game *g, int max_ticks) {
    Bot *b = calloc(1, sizeof *b);
    int t;
    for (t = 0; t < max_ticks && g->state != GS_WON_COUNT && g->state < GS_LOST_COUNT; t++) { GameInput in = bot_think(g, b); game_step(g, &in); }
    free(b);
    return t;
}

static void test_bot_synthetic(void) {
    const char *lv = "Ammo 500 5 10 0\nAggression 3 4 3 3\nDaytime\nCrosshair\nObject APC1\nObjectInc\nDelay 50\nObject COBRA\nObject C130\ntroops1 2\npasses 2\nadrop 1\nEnd\n";
    Game *a = mk(lv, NULL, 7), *b = mk(lv, NULL, 7);
    int ta = run_bot(a, 40000), tb = run_bot(b, 40000);
    printf("synthetic bot: state=%d ticks=%d enemy=%d/%d shield=%d bullets=%d\n", a->state, ta, a->enemy, a->enemy_total, a->shield, a->bullets);
    CHECK(a->state == GS_WON_COUNT || a->state >= GS_LOST_COUNT);   /* terminates */
    CHECK(ta == tb && a->enemy == b->enemy && a->shield == b->shield && a->bullets == b->bullets);  /* deterministic */
    free(a); free(b);
}

static void test_bot_level1(void) {
    GameWorld w; game_world_load(&w);
    Game *g = malloc(sizeof *g);
    if (game_init(g, &w, 1, 12345) != 0) { printf("level 1 not available: skipping real-asset bot\n"); free(g); game_world_free(&w); return; }
    int wins = 0, N = 20;   /* APCs no longer home on the player (wave 2b D6, L31); widened from 5 to 20 seeds after A10 endpoint gate & WPN-06 0-HP part>=3 */
    for (unsigned s = 0; s < (unsigned)N; s++) {
        game_init(g, &w, 1, 12345 + s);
        int t = run_bot(g, 60000);
        printf("level 1 bot seed %u: state=%d ticks=%d enemy=%d/%d shield=%d\n", s, g->state, t, g->enemy, g->enemy_total, g->shield);
        CHECK(g->state == GS_WON_COUNT || g->state >= GS_LOST_COUNT);
        wins += g->state == GS_WON_COUNT;
    }
    CHECK(wins >= 1);
    free(g); game_world_free(&w);
}

/* every real level: bot run + random-input run must terminate cleanly (ASAN/UBSAN catch the rest) */
static void test_all_levels(void) {
    GameWorld w; game_world_load(&w);
    Game *g = malloc(sizeof *g);
    int ran = 0, wins = 0;
    for (int l = 1; l <= 99; l++) {
        if (game_init(g, &w, l, 777 + l) != 0) continue;
        ran++;
        run_bot(g, 40000); wins += g->state == GS_WON_COUNT;
        game_init(g, &w, l, 4242 + l);
        unsigned r = 12345u + l;
        for (int t = 0; t < 6000 && g->state == GS_PLAY; t++) {
            GameInput in = { 0 };
            r = r * 1103515245u + 12345u; unsigned x = r >> 8;
            in.mouse_x = (float)(x % 640) - 320; in.mouse_dy = (float)((x >> 10) % 200) - 100; in.fire = x & 1;
            in.next_weapon = !(x % 97); in.missile = !(x % 53); in.flare = !(x % 59); in.bomber = !(x % 211); in.pistol = !(x % 89);
            game_step(g, &in);
        }
    }
    printf("levels run=%d bot wins=%d\n", ran, wins);
    free(g); game_world_free(&w);
}

/* garbage level scripts (huge/negative numbers, overrun slots) must load and simulate without UB */
static void test_fuzz_levels(void) {
    const char *seed = "Ammo 900 5 10 0\nAggression 3 4 5 6\nBombers\nObject TANK Delay 5 ObjectInc ObjectInc\nObject JET ObjectInc\n"
                       "Object COBRA ObjectInc\nObject CH53\nObject APC2 ObjectInc\nObject C130 passes 3 troops1 5 adrop 2 ObjectInc\nEnd\n";
    size_t n = strlen(seed);
    Game *g = malloc(sizeof *g);
    for (int i = 0; i < 300; i++) {
        unsigned char *b = fz_dup((const unsigned char *)seed, n); fz_mutate(b, n);
        ObhLevel lv; obh_level_parse((char *)b, n, &lv);
        if (game_init_level(g, NULL, &lv, 1, (unsigned)i) == 0) {
            GameInput in = { 0 };
            for (int t = 0; t < 400; t++) { in.fire = t & 1; in.mouse_x = (float)(t % 640) - 320; in.bomber = t == 50; in.missile = t % 40 == 0; game_step(g, &in); }
        }
        free(b);
    }
    free(g);
}

/* WPN-14 item 3: a missile launched with no target lives 90 records (launch record + 89 moves, orig lock-wpn-missile-s1 t=100..189). */
static void test_missile_flight_length(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nDelay 9000\nEnd\n", NULL, 3);
    GameInput in = { 0 };
    in.missile = 1; game_step(g, &in); in.missile = 0;
    for (int i = 0; i < g->n_events; i++) CHECK(g->events[i].type != EV_FX_SMOKE);   /* WPN-14: no smoke on launch tick */
    int live = 0, smoke = 0;
    for (int t = 0; t < 200; t++) {
        int n = 0;
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_MISSILE) n++;
        if (!n) break;
        live++; game_step(g, &in);
        for (int i = 0; i < g->n_events; i++) if (g->events[i].type == EV_FX_SMOKE && !smoke++) CHECK(g->events[i].pos[1] == 800 && hypotf(g->events[i].pos[0], g->events[i].pos[2]) < 101);   /* the first puff stays at the launcher (SPEC-GAME-144) */
    }
    CHECK(live == 90 && smoke == 90);
    free(g);
}

/* SPEC-GAME-145: with 2 missiles left the fired left rail stays empty and the next one leaves from the right; stock reloads a rail only when its own missile is gone */
static void test_missile_rails(void) {
    Game *g = mk("Ammo 400 5 2 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 3);
    GameInput in = { 0 };
    in.missile = 1; game_step(g, &in);
    CHECK(g->missiles == 1 && g->rail_loaded[0] == 0 && g->rail_loaded[1] == 1);
    in.missile = 0; steps(g, &in, 3); CHECK(g->rail_loaded[0] == 0 && g->rail_loaded[1] == 1);
    in.missile = 1; game_step(g, &in);
    int right = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) right += g->ents[i].kind == GK_MISSILE && g->ents[i].sub == 1;
    CHECK(right == 1 && g->missiles == 0 && !g->rail_loaded[0] && !g->rail_loaded[1]);
    in.missile = 0; g->missiles = 3; game_step(g, &in); CHECK(!g->rail_loaded[0] && !g->rail_loaded[1]);   /* both still in flight */
    steps(g, &in, 100); CHECK(g->rail_loaded[0] && g->rail_loaded[1] && g->missiles == 3);
    free(g);
}

/* SPEC-GAME-146: yaw error from acos(-z) of the 3D direction, wrapped at 40 degrees */
float game_missile_turn(const float to[3], const float dir[3]);
static void test_missile_turn(void) {
    #define DIR(y, p) (float[3]){ -sinf((y) * 0.0174533f) * cosf((p) * 0.0174533f), sinf((p) * 0.0174533f), -cosf((y) * 0.0174533f) * cosf((p) * 0.0174533f) }
    CHECK(fabsf(game_missile_turn(DIR(3, 0), DIR(0, 0)) - 3) < 0.05f && game_missile_turn(DIR(39, 0), DIR(0, 0)) == 5);
    CHECK(game_missile_turn(DIR(42, 0), DIR(0, 0)) == -5 && game_missile_turn(DIR(-42, 0), DIR(0, 0)) == 5);   /* past 40: the other way */
    CHECK(game_missile_turn(DIR(10, 30), DIR(10, 0)) == 5);                                                    /* same bearing, climbing target: still turns */
    #undef DIR
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject JET\nDelay 9000\nEnd\n", NULL, 3); GameInput in = { 0 };   /* straight down the axis: the sign of a heading x of -2.4e-8 picks the side (trace: Level_01, launch tick 10, first turn +24.4) */
    GameEnt *j = &g->ents[0x75]; g->yaw = 180; g->pitch = 6; g->missiles = 5; in.missile = 1;
    for (int t = 0; t < 13; t++) { j->active = 1; j->state = 4; j->hp = 4; j->speed = 0; j->pos[0] = 1041; j->pos[1] = 1501; j->pos[2] = 32249; game_step(g, &in); in.missile = 0; }
    GameEnt *m = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_MISSILE) m = &g->ents[i];
    CHECK(m && fabsf(m->vel[0] - 24.4f) < 0.1f); free(g);
}
/* RE values (SPEC-GAME-031/032): missile 280/tick, 5 deg guidance after 10 ticks above Y=800, aircraft killed within 300;
   flares are lights (no decoy); enemy bullet jitter is the integer -amp..amp-1 of the original. */
static void test_missile_flare_jitter(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject JET\nDelay 9000\nEnd\n", NULL, 3);
    GameInput in = { 0 };
    GameEnt *j = &g->ents[0x75]; j->active = 1; j->state = 4; j->hp = 4;
    float jp[3] = { 700, 2500, 6000 };                    /* 6.7 deg off the launch axis, farther than the 10 tick guidance delay */
    for (int i = 0; i < 3; i++) j->pos[i] = jp[i];
    g->pitch = atanf((2500 - 820) / 6000.0f) * 57.29578f; g->missiles = 5;
    float yaw0 = g->yaw; (void)yaw0;
    in.missile = 1; in.mouse_x = 0; game_step(g, &in); in.missile = 0;
    GameEnt *m = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_MISSILE) m = &g->ents[i];
    CHECK(m && fabsf(sqrtf(m->vel[0] * m->vel[0] + m->vel[1] * m->vel[1] + m->vel[2] * m->vel[2]) - 280) < 1);
    CHECK(m && m->i[0] == 130);                            /* SPEC-GAME-146: the original's counter after the launch tick */
    float yv = m->vel[0] / m->vel[2]; for (int t = 0; t < 11; t++) { for (int i = 0; i < 3; i++) j->pos[i] = jp[i]; j->speed = 0; game_step(g, &in); CHECK(m->vel[0] / m->vel[2] == yv); }
    for (int i = 0; i < 3; i++) j->pos[i] = jp[i];
    game_step(g, &in); CHECK(m->vel[0] / m->vel[2] != yv);  /* first turn on the 12th tick after the launch tick */
    int killed = 0;
    for (int t = 0; t < 40 && !killed; t++) {
        for (int i = 0; i < 3; i++) j->pos[i] = jp[i];
        j->speed = 0; game_step(g, &in);
        killed = g->enemy < 10;
    }
    CHECK(killed && g->enemy == 0);                       /* guided hit: the straight shot would pass 700 wide of the jet */
    free(g);
    g = mk("Ammo 400 5 10 3\nObject TANK\nDelay 9000\nEnd\n", NULL, 3);   /* night: flares */
    in.flare = 1; g->pitch = 0; game_step(g, &in); in.flare = 0;
    CHECK(g->flares == 2);
    GameEnt *f = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_FLARE) f = &g->ents[i];
    CHECK(f && f->active && !f->i[1] && fabsf(f->vel[2]) > 190);   /* launched forward at 200 per tick */
    CHECK(f->pos[2] == 0 && f->vel[1] == 0 && f->i[0] == 0);       /* SPEC-GAME-125: not moved, not aged, no gravity on the launch tick */
    steps(g, &in, 25);
    CHECK(f->kind == GK_FLARE && f->i[1] == 1 && f->vel[0] == 0 && f->vel[2] == 0 && fabsf(f->vel[1] + 7.5f) < 1e-3f);
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 5);
    float from[3] = { 0, 800, 3000 }, lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 400; i++) {
        GameEnt *b = fire_at_player(g, GK_EBULLET, from, 500, 32, 1, 300);
        float dev = b->vel[0] / 500 * 3000;                 /* lateral miss at the player, approx */
        if (dev < lo) lo = dev; if (dev > hi) hi = dev;
        b->kind = GK_NONE;
    }
    CHECK(lo >= -33 && lo < -25 && hi <= 33 && hi > 25);
    free(g);
}

static void test_cobra_volley(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nDelay 9000\nEnd\n", NULL, 3);
    GameInput in = { 0 };
    GameEnt *c = &g->ents[0x8e]; c->active = 1; c->state = 10; c->timer = 34; c->hp = 8; c->speed = 140;
    c->pos[0] = 0; c->pos[1] = 2000; c->pos[2] = 12000; c->yaw = 0;
    int seen = 0, n = 0;
    for (int t = 0; t < 40; t++) {
        game_step(g, &in);
        n = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) n += g->ents[i].kind == GK_EROCKET;
        if (n > seen) seen = n;
    }
    CHECK(seen == 4 && c->state == 2);                    /* rockets at T = 32, 24, 16, 8 (SPEC-GAME-055) */
    free(g);
}
static void test_ordnance_and_states(void) {
    /* Bomber: inside 18000 -> delay -> exactly 4 bombs, 8 ticks apart, ballistic (SPEC-GAME-054). */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nBombers\nObject TANK\nDelay 9000\nEnd\n", NULL, 7);
    GameInput in = { 0 };
    in.bomber = 1; game_step(g, &in); in.bomber = 0;
    GameEnt *b = NULL; for (int i = 0; i < GAME_LEVEL_ENTS; i++) if (g->ents[i].kind == GK_BOMBER) b = &g->ents[i];
    CHECK(b != NULL);
    int bombs = 0, first = -1, last = -1, max_state = 0;
    for (int t = 0; t < 1500; t++) {
        int before = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) before += g->ents[i].kind == GK_BOMB;
        if (b->kind == GK_BOMBER && b->state == 4 && !(b->timer & 7)) { bombs++; if (first < 0) first = t; last = t; }
        if (b->kind == GK_BOMBER && b->state > max_state) max_state = b->state;
        game_step(g, &in); (void)before;
    }
    CHECK(bombs == 4 && last - first == 24 && max_state == 5);
    /* Bomb physics: horizontal push fades 1/tick, fall accelerates 1.5/tick. */
    GameEnt *bo = ent_alloc(g, GK_BOMB);
    bo->pos[0] = 0; bo->pos[1] = 3000; bo->pos[2] = 10000; bo->vel[0] = 1; bo->vel[1] = 0; bo->vel[2] = 0; bo->f[1] = 3; bo->active = 1;
    steps(g, &in, 1); CHECK(fabsf(bo->pos[0] - 3) < 1e-3f && fabsf(bo->vel[1] + 1.5f) < 1e-3f);
    steps(g, &in, 2); CHECK(fabsf(bo->pos[0] - 6) < 1e-3f);        /* 3 + 2 + 1 */
    steps(g, &in, 3); CHECK(fabsf(bo->pos[0] - 6) < 1e-3f);        /* push spent */
    bo->kind = GK_NONE; bo->active = 0; g->shield = 100;
    bo = ent_alloc(g, GK_BOMB); bo->pos[0] = 0; bo->pos[1] = 5; bo->pos[2] = 200; bo->vel[1] = -50; bo->f[1] = 0; bo->active = 1;
    game_step(g, &in); CHECK(g->shield == 95 && g->shake != 0);    /* impact within 300 hurts the player (SPEC-GAME-027) */
    free(g);
}

/* SPEC-GAME-113 / 114: bomber spawn arithmetic (float angle in frame_tmp) and bomb creation after the flight pass, global 24-slot ring */
static void test_bomber_spawn_drop(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nBombers\nObject TANK\nDelay 9000\nEnd\n", NULL, 5);
    GameInput in = { 0 }; in.bomber = 1; game_step(g, &in); in.bomber = 0;
    for (int side = 0; side < 2; side++) {                    /* heading 90 (x = sin * radial, positive) and 270 */
        GameEnt *b = &g->ents[0x85]; b->state = GU_SPAWN; b->yaw = side ? 270.0f : 90.0f; g->frame_tmp = 0;
        ai_unit(g, b);
        float a = (float)((double)b->yaw * 0.0174532925);
        CHECK(g->frame_tmp == a);                              /* the float local, not the double */
        CHECK(fabsf(b->pos[0]) > 64000 && (b->pos[0] > 0) == !side && fabsf(b->pos[2]) < 4400);
    }
    for (int s = 0x86; s < 0x8e; s++) { g->ents[s].kind = GK_NONE; g->ents[s].active = 0; }
    GameEnt *o = ent_alloc(g, GK_BOMB); o->i[1] = 0; o->f[1] = 77; o->pos[1] = 9000; o->active = 1;   /* ring slot 0 holds an old bomb */
    GameEnt *b = &g->ents[0x85]; b->state = 4; b->timer = 32; b->pos[0] = 50000; b->pos[2] = 0; b->pos[1] = 3000; b->yaw = 90; g->bomb_ring = 0;
    game_step(g, &in);
    int n = 0, old = 0; GameEnt *nb = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_BOMB) { n++; if (g->ents[i].f[1] == 77) old++; else nb = &g->ents[i]; }
    CHECK(n == 1 && old == 0 && nb && g->bomb_ring == 1);      /* the old bomb was overwritten */
    CHECK(nb->f[1] == 200 && nb->vel[1] == 0 && fabsf(nb->pos[1] - b->pos[1]) < 1e-3f);   /* created after the flight pass: not moved yet */
    CHECK(fabsf(nb->pos[0] - b->pos[0]) < 41 && fabsf(fabsf(nb->pos[2] - b->pos[2]) - 40) < 1e-2f);   /* ring 0: +40 along the side axis */
    free(g);
}

/* SPEC-GAME-086: bullet versus soldier is a box in the bullet frame, state >= 2, first match only */
static GameEnt *idle_soldier(Game *g, float x, float z) { GameEnt *s = spawn_soldier(g, x, z, 100, SO_IDLE, -1); s->speed = 0; s->anim = 79; return s; }   /* settled and still: no roll for 9 ticks */
static void shoot(Game *g, float x, float y, float zend, float vy) {   /* one bullet, level along -Z, ends this tick at (x, y, zend) */
    GameEnt *b = ent_alloc(g, GK_PBULLET); b->active = 1; b->pos[0] = x; b->pos[1] = y - vy; b->pos[2] = zend + 500; b->vel[1] = vy; b->vel[2] = -500; b->i[0] = 100;
    GameInput in = { 0 }; game_step(g, &in);
}
static void test_soldier_hit_box(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 5);
    GameEnt *a = idle_soldier(g, -100, -800), *b = idle_soldier(g, 0, -800), *c = idle_soldier(g, 100, -800);
    shoot(g, 0, 180, -1000, 0);                                       /* 80 above their feet, passes the middle one */
    CHECK(a->state == SO_IDLE && b->state == SO_DYING && c->state == SO_IDLE);
    GameEnt *n31 = idle_soldier(g, 531, -800), *n29 = idle_soldier(g, 629, -800);
    shoot(g, 500, 180, -1000, 0); CHECK(n31->state == SO_IDLE);        /* 31 off the line */
    shoot(g, 600, 180, -1000, 0); CHECK(n29->state == SO_DYING);       /* 29 off */
    GameEnt *far = idle_soldier(g, 1000, -800);
    shoot(g, 1000, 180, -1301, 0); CHECK(far->state == SO_IDLE);       /* 501 behind the end point */
    shoot(g, 1000, 180, -1299, 0); CHECK(far->state == SO_DYING);      /* 499 */
    GameEnt *hi = idle_soldier(g, 1500, -800);
    shoot(g, 1500, 760, -1000, 0); CHECK(hi->state == SO_IDLE);        /* bullets from Y 750 up hit no ground unit */
    GameEnt *pile[5]; for (int i = 0; i < 5; i++) pile[i] = idle_soldier(g, 2000 + 8 * i, -800);
    for (int k = 1; k <= 5; k++) { shoot(g, 2016, 180, -1000, 0); int dead = 0; for (int i = 0; i < 5; i++) dead += pile[i]->state == SO_DYING; CHECK(dead == 1); }   /* F7-h: the first (dying) soldier in slot order keeps catching the bullets (0x4249e9, 0x41652f): nobody else dies */
    /* hanging paratroopers (SO_FALL) are not box targets: FX-24 owns that test */
    free(g);
}

/* F7-h / SPEC-GAME-086: a dying or blasted soldier (state >= 2) stops the bullet, is not killed again, and hides the soldier behind it */
static void test_f7h_dying_stops_bullet(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 5);
    int states[2] = { SO_DYING, SO_BLAST };
    for (int k = 0; k < 2; k++) {
        float x = 3000 + 100 * k;
        GameEnt *front = idle_soldier(g, x, -800), *behind = idle_soldier(g, x, -800);   /* front has the lower slot */
        front->state = states[k]; front->timer = 14; front->speed = 0; front->vel[0] = front->vel[1] = front->vel[2] = 0;
        shoot(g, x, 180, -1000, 0);
        CHECK(front->state == states[k] && behind->state == SO_IDLE);
    }
    free(g);
}

/* SPEC-GAME-080/081: soldiers queue out of the rear door and land one by one in the same spot */
static void queue_check(Game *g, const GameEnt *h, int first, int gap, float behind, int cap_ticks) {
    GameInput in = { 0 }; int land[6] = { 0 }, nl = 0; float lx[6], lz[6];
    int seen[6]; for (int i = 0; i < 6; i++) seen[i] = -1;
    int ids[6], n = 0;
    for (int t = 1; t <= cap_ticks; t++) {
        game_step(g, &in);
        if (t == 1) for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS && n < 6; i++) if (g->ents[i].kind == GK_SOLDIER) { ids[n++] = i; CHECK(g->ents[i].state == SO_EXIT); }
        for (int k = 0; k < n; k++) if (!land[k] && g->ents[ids[k]].state != SO_EXIT) { land[k] = t; lx[k] = g->ents[ids[k]].pos[0]; lz[k] = g->ents[ids[k]].pos[2]; nl++; }
    }
    CHECK(n == 6 && nl == 6);
    for (int k = 0; k < 6; k++) {
        CHECK(abs(land[k] - (first + gap * k)) <= 1 + (gap > 10 && k > 2));            /* CH53 spacing is 13/14 ticks */
        float dx = lx[k] - lx[0], dz = lz[k] - lz[0]; CHECK(dx * dx + dz * dz < 16 * 16);
        CHECK(fabsf(hypotf(lx[k] - h->pos[0], lz[k] - h->pos[2]) - behind) < 12);
    }
}
static void test_apc_exit_queue(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject APC1\nEnd\n", NULL, 3); GameInput in = { 0 };
    game_step(g, &in);
    GameEnt *e = &g->ents[0x49];
    e->pos[0] = 0; e->pos[2] = 3000; e->yaw = 0; e->speed = 0; e->state = 9; e->ramp = 118; e->i[2] = 0; g->cheat_shield = 1;   /* orig 9: next tick ramp 120, deploy */
    GameEnt hull = *e;
    queue_check(g, &hull, 22, 10, 242, 90);
    free(g);
}
static void test_ch53_exit_queue(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nEnd\n", NULL, 4); GameInput in = { 0 };
    game_step(g, &in);
    GameEnt *h = &g->ents[0xb2]; h->state = 7; h->speed = 0; h->ramp = 34; h->pos[0] = 3000; h->pos[2] = 3000; h->pos[1] = 100 + 338; h->yaw = 0; h->i[0] = 0;
    GameEnt hull = *h;
    queue_check(g, &hull, 32, 13, 480, 110);
    free(g);
}

/* SPEC-GAME-082: the paratrooper falls 10 per tick with its carrier, lands on the terrain, shows the touch-down for 10 ticks (231..239), then chooses */
static void test_paratrooper_fall(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\ntroops1 1\nEnd\n", NULL, 3); GameInput in = { 0 }; game_step(g, &in);
    g->c130_left[0][0] = g->c130_left[0][1] = g->c130_left[0][2] = g->c130_left[0][3] = 0;
    GameEnt *c = &g->ents[0xd2]; c->pos[0] = 1000; c->pos[1] = 4000; c->pos[2] = 3000; c->speed = 0; c->timer = 0; c->i[0] = 1;
    GameEnt *s = NULL;
    for (int t = 0; t < 20 && !s; t++) { game_step(g, &in); for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_SOLDIER) s = &g->ents[i]; }
    CHECK(s && s->state == SO_FALL && fabsf(s->pos[1] - (4000 - 300 - 10)) < 1e-3f);    /* hangs 300 below the plane, one fall step taken */
    float h = game_ground(g, s->pos[0], s->pos[2]), y0 = s->pos[1]; int t = 0;
    while (s->state == SO_FALL && t < 1000) { game_step(g, &in); t++; }
    CHECK(abs(t - (int)ceilf((y0 - h) / 10)) <= 1 && s->state == SO_LAND && s->pos[1] == h);
    int land = 0; while (s->state == SO_LAND && land < 20) { game_step(g, &in); land++; }
    CHECK(land == 10 && s->state == SO_CHOOSE && s->anim == 87);
    free(g);
}

/* SPEC-GAME-083 */
static float hdist_xz(const GameEnt *s) { return hypotf(s->pos[0], s->pos[2]); }
static Game *so_game(void) { Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 5); g->cheat_shield = 1; return g; }
static void test_soldier_choose(void) {
    Game *g = so_game(); GameInput in = { 0 }; float gx[20]; int distinct = 0;
    for (int k = 0; k < 20; k++) {
        g->rng = 1000u + 77u * k;
        GameEnt *s = spawn_soldier(g, 0, 3000, 100, SO_CHOOSE, -1); game_step(g, &in);
        CHECK(s->f[0] >= -2048 && s->f[0] <= 2047 && s->f[1] >= -2048 && s->f[1] <= 2047 && s->state == SO_FAR);
        gx[k] = s->f[0]; distinct += k == 0 || gx[k] != gx[k - 1]; s->kind = GK_NONE; s->active = 0;
    }
    CHECK(distinct >= 18);
    GameEnt *s = spawn_soldier(g, 0, 2000, 100, SO_CHOOSE, -1); game_step(g, &in);
    CHECK(s->f[0] == 0 && s->f[1] == 0 && s->speed == 4.0f && s->state == SO_WALK);
    float fx = -sinf(s->yaw * 0.017453293f), fz = -cosf(s->yaw * 0.017453293f); CHECK(fabsf(fx) < 1e-4f && fabsf(fz + 1) < 1e-4f);
    GameEnt *f = spawn_soldier(g, 2600, 0, 100, SO_CHOOSE, -1); game_step(g, &in); CHECK(f->state == SO_FAR);
    GameEnt *n = spawn_soldier(g, 1000, 1000, 100, SO_CHOOSE, -1); game_step(g, &in); CHECK(n->state == SO_NEAR);
    free(g);
}
/* a soldier in walk rolls on every tick (0x411398, D19) while it is outside the 1200 box (held at (0, 2000); a roll that raised the rifle is undone,
   the tick count stays); inside the box it makes no roll (test_s3_soldier) */
static void test_soldier_roll_rate(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *s = spawn_soldier(g, 0, 2000, 100, SO_CHOOSE, -1); game_step(g, &in); int rolls = 0;
    for (int t = 0; t < 1400; t++) {
        s->state = SO_WALK; s->pos[0] = 0; s->pos[2] = 2000;          /* held in walk, away from every box edge */
        int a = s->anim; unsigned r0 = g->rng; game_step(g, &in); rolls += g->rng != r0;
        if (s->state != SO_WALK) { s->state = SO_WALK; s->anim = a + 1 > 92 ? 79 : a + 1; }   /* a roll that raised the rifle: undo, keep the phase */
    }
    CHECK(rolls == 1400);
    free(g);
}
/* walking on to radial 700 takes 76 +-1 ticks from (0,0,1000) and ends settled with speed 0 */
static void test_soldier_settle(void) {
    int tested = 0;
    for (unsigned seed = 1; seed <= 60 && !tested; seed++) {
        Game *g = so_game(); GameInput in = { 0 }; g->rng = seed * 7919u;
        GameEnt *s = spawn_soldier(g, 0, 1000, 100, SO_CHOOSE, -1); game_step(g, &in);
        CHECK(s->state == SO_NEAR);
        int t = 0, acted = 0; while (s->state != SO_IDLE && t < 200) { game_step(g, &in); t++; acted |= s->state != SO_NEAR && s->state != SO_IDLE; }
        if (!acted) { CHECK(abs(t - 76) <= 1 && s->speed == 0 && hdist_xz(s) < 700); tested = 1; }
        free(g);
    }
    CHECK(tested);
}
/* the six soldiers of one APC walk with distinct counters (landings 10 ticks apart, loop 14) */
static void test_squad_phases(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject APC1\nEnd\n", NULL, 3); GameInput in = { 0 };
    game_step(g, &in); GameEnt *e = &g->ents[0x49];
    e->pos[0] = 0; e->pos[2] = 3000; e->yaw = 0; e->speed = 0; e->state = 7; e->ramp = 118; e->i[2] = 0; g->cheat_shield = 1;
    steps(g, &in, 80);                                              /* the last lands at tick 72 */
    int same = 0, pairs = 0;
    for (int t = 0; t < 100; t++) {
        game_step(g, &in); int c[6], n = 0;
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) { const GameEnt *s = &g->ents[i]; if (s->kind == GK_SOLDIER && (s->state == SO_WALK || s->state == SO_FAR || s->state == SO_NEAR) && n < 6) c[n++] = s->anim; }
        for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) { pairs++; same += c[a] == c[b]; }
    }
    CHECK(pairs > 0 && same * 5 <= pairs);                         /* equal counters on no more than 20 % of the pairs */
    free(g);
}

/* SPEC-GAME-084: strafe and run move along the tangent around the gun, B the other way round; run is twice the walk */
static void test_soldier_strafe_run(void) {
    for (int mode = 0; mode < 4; mode++) {                    /* strafe A, strafe B, run A, run B */
        Game *g = so_game(); GameInput in = { 0 };
        GameEnt *s = spawn_soldier(g, 0, 2000, 100, mode & 2 ? SO_RUN : SO_STRAFE, -1);
        s->i[3] = mode & 1; s->speed = mode & 2 ? 8 : 4; s->anim = (mode & 2 ? (mode & 1 ? 39 : 27) : (mode & 1 ? 65 : 51)) - 1;
        float r0 = hdist_xz(s); int ok = 1; float side = 0;
        for (int t = 0; t < 20 && s->state == (mode & 2 ? SO_RUN : SO_STRAFE); t++) {
            float x0 = s->pos[0], z0 = s->pos[2];
            game_step(g, &in);
            float dx = s->pos[0] - x0, dz = s->pos[2] - z0, l = hypotf(dx, dz), n = hypotf(x0, z0);
            if (s->state != (mode & 2 ? SO_RUN : SO_STRAFE)) break;      /* the end roll succeeded */
            ok &= fabsf(l - (mode & 2 ? 8 : 4)) < 1e-3f && fabsf((dx * x0 + dz * z0) / (l * n)) < 1e-4f && hdist_xz(s) >= r0 - 1e-3f;
            r0 = hdist_xz(s);
            float cross = (x0 * dz - z0 * dx) / (l * n); side += cross;     /* sign = sense of rotation */
        }
        CHECK(ok);
        CHECK(mode & 1 ? side < 0 : side > 0);                    /* A and B turn in opposite senses */
        free(g);
    }
}
/* forced raises: strafe/run split and mean loop lengths (measured from loop entry to the end-roll success tick) */
static void test_soldier_run_stats(void) {
    Game *g = so_game(); GameInput in = { 0 }; g->rng = 12345;
    GameEnt *s = spawn_soldier(g, 0, 2000, 100, SO_CHOOSE, -1);
    long len[2][2] = { { 0 } }, cnt[2][2] = { { 0 } }; int N = 10000;
    for (int i = 0; i < N; i++) {
        int b = i & 1; s->pos[0] = 0; s->pos[2] = 2000; s->state = SO_AIM; s->i[3] = b; s->speed = 0; s->anim = b ? 0 : 13;
        while (s->state == SO_AIM) game_step(g, &in);
        int run = s->state == SO_RUN, n = 0;
        while (s->state == SO_RUN || s->state == SO_STRAFE) { game_step(g, &in); n++; s->pos[0] = 0; s->pos[2] = 2000; }
        len[run][b] += n; cnt[run][b]++;
    }
    float share = (float)(cnt[1][0] + cnt[1][1]) / N;
    CHECK(fabsf(share - 0.695f) < 0.015f);
    CHECK(fabsf((float)len[1][0] / cnt[1][0] - 74.5f) < 4 && fabsf((float)len[1][1] / cnt[1][1] - 79.5f) < 4);
    CHECK(fabsf((float)(len[0][0] + len[0][1]) / (cnt[0][0] + cnt[0][1]) - 96) < 5);
    printf("run stats: share %.3f run A %.1f run B %.1f strafe %.1f\n", share, (float)len[1][0] / cnt[1][0], (float)len[1][1] / cnt[1][1], (float)(len[0][0] + len[0][1]) / (cnt[0][0] + cnt[0][1]));
    /* SoldierSpeed scales walk, strafe and run alike; run stays twice walk */
    g->soldier_pct = 50; s->pos[0] = 0; s->pos[2] = 2000; s->state = SO_RUN; s->speed = 8; s->i[3] = 0; s->anim = 27; float x0 = s->pos[0], z0 = s->pos[2];
    game_step(g, &in); CHECK(fabsf(hypotf(s->pos[0] - x0, s->pos[2] - z0) - 4) < 1e-3f);
    free(g);
}

/* SPEC-GAME-085 */
static void test_grenadier_cycle(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *s = spawn_soldier(g, 0, 600, 100, SO_IDLE, -1); s->state = SO_GRENADE; s->i[1] = 1; s->i[0] = 4; s->timer = 90; s->speed = 0; s->anim = 93;   /* as the role pick leaves it (orig 0x29) */
    unsigned seen = g->grenade_serial; int launch[3], n = 0;
    for (int t = 1; t <= 340 && n < 3; t++) {
        game_step(g, &in);
        if (g->grenade_serial != seen) { seen = g->grenade_serial; launch[n++] = t; }
        CHECK(s->i[0] == 4 && s->kind == GK_SOLDIER);
    }
    CHECK(n == 3 && launch[0] == 103 && launch[1] == 217 && launch[2] == 331);
    free(g);
}
static void test_settled_roles(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *s = spawn_soldier(g, 0, 600, 100, SO_IDLE, -1); s->i[1] = 1; s->speed = 0;
    int share[5] = { 0 }, N = 4000;
    for (int i = 0; i < N; i++) { s->state = SO_IDLE; s->i[0] = 0; s->anim = 88; game_step(g, &in); share[s->i[0]]++;   /* the roll sees counter 88 before the increment */ }
    CHECK(share[0] == 0 && fabsf(share[1] / (float)N - 0.25f) < 0.02f && fabsf((share[2] + share[3]) / (float)N - 0.5f) < 0.02f && fabsf(share[4] / (float)N - 0.25f) < 0.02f);
    free(g);
}
/* the flight integrator: gravity -1, then the move; the 200 test is on the position (0,800,0) */
static void test_grenade_flight(void) {
    Game *g = so_game(); GameInput in = { 0 };
    float from[3] = { 0, 300, 1000 }, tg[3] = { 0, 1500, 0 };
    GameEnt *b = soldier_grenade(g, from, tg, 40);
    float l = hypotf(1200, 1000), p[3] = { 0, 300, 1000 }, v[3] = { 0, 1200 / l * 40, -1000 / l * 40 };
    int hit = -1, shield = g->shield; g->cheat_shield = 0;
    for (int t = 1; t <= 100 && b->kind == GK_GRENADE; t++) {
        v[1] -= 1; for (int c = 0; c < 3; c++) p[c] += v[c];
        game_step(g, &in);
        if (b->kind != GK_GRENADE) { hit = t; break; }
        for (int c = 0; c < 3; c++) CHECK(fabsf(b->pos[c] - p[c]) < 1e-3f);
        CHECK(sqrtf(p[0] * p[0] + (p[1] - 800) * (p[1] - 800) + p[2] * p[2]) >= 200);   /* still alive: not inside 200 yet */
    }
    float d = sqrtf(p[0] * p[0] + (p[1] - 800) * (p[1] - 800) + p[2] * p[2]);
    CHECK(hit > 0 && d < 200 && g->shield == shield - 5);                               /* the tick that died is the first inside 200 */
    free(g);
}

#define FX_R2D(r) ((r) * 57.295779513f)
static GameEnt *spawn_unit(Game *g, int kind, int slot, float x, float y, float z, int state) {
    GameEnt *e = &g->ents[slot]; memset(e, 0, sizeof *e);
    e->kind = (unsigned char)kind; e->slot = (short)slot; e->parent = -1; e->active = 1;
    e->pos[0] = x; e->pos[1] = y; e->pos[2] = z; e->state = state;
    return e;
}


/* One big triangle in the local Z = 0 plane for every unit shape (0..6), all polygons tagged `part` (VF-05/VF-12 hit tests). */
static float BIGV[9] = { -6000, -6000, 0,  6000, -6000, 0,  0, 6000, 0 }, SMALLV[9] = { 260, 110, 0,  340, 110, 0,  300, 190, 0 };
static ObhShapePoly BIGP[1]; static ObhShape BIGS[7]; static GameWorld BIGW;
static GameWorld *shape_world(float *verts, int part) {
    BIGP[0] = (ObhShapePoly){ 0, 3, part };
    for (int i = 0; i < 7; i++) BIGS[i] = (ObhShape){ 0, 1, part + 1 };
    BIGW = (GameWorld){ 0 }; BIGW.have_shapes = 1; BIGW.shapes.n_shapes = 7; BIGW.shapes.shapes = BIGS; BIGW.shapes.polys = BIGP; BIGW.shapes.n_polys = 1; BIGW.shapes.verts = verts;
    return &BIGW;
}
/* A real projectile of kind k flying a -> b in one game_step (L5: no direct apply_hit / projectile_hit calls). */
static void fly(Game *g, int k, const float a[3], const float b[3]) {
    GameEnt *p = ent_alloc(g, k); p->active = 1; p->i[0] = 100;
    for (int c = 0; c < 3; c++) { p->pos[c] = a[c]; p->vel[c] = b[c] - a[c]; }
    GameInput in = { 0 }; game_step(g, &in);
}

static unsigned seed_for_r6(int r6) {
    for (unsigned s = 0; ; s++) if (((((s * 214013u + 2531011u) >> 16) & 0x7fff) >> 6) == r6) return s;
}
/* seed whose first two draws are (a, b) after >>6: APC1/2/3 roll wander and aim separately (BH2.exe @ 0x406B76, 0x406E9B, 0x406F05) */
static unsigned seed_for_r6_r6(int a, int b) {
    for (unsigned s = 0; ; s++) {
        unsigned s1 = s * 214013u + 2531011u, s2 = s1 * 214013u + 2531011u;
        if (((((s1 >> 16) & 0x7fff) >> 6) == a) && ((((s2 >> 16) & 0x7fff) >> 6) == b)) return s;
    }
}
/* FX-31: Tank/APC2 aim Y=860 vs APC3 aim Y=840, APC3 pod offsets (+-48, -65*fwd) */
static void test_fx31_aim_dice_apc3(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 1000, 0);
    tk->state = 8; tk->speed = 0; tk->i[1] = 200; tk->yaw = 0; tk->turret_yaw = 0; tk->f[0] = tk->f[1] = 0; tk->timer = 0;   /* orig 8: turret aim at the goal (0, 860, 0) */
    for (int t = 0; t < 200 && tk->state != 10; t++) game_step(g, &in);
    CHECK(tk->state == 10 && tk->timer == 75);                   /* orig 10: fire wait */
    float want_tk = FX_R2D(atan2f(860.0f - (tk->pos[1] + 119), 1000.0f - 110));   /* gun child offset (0, 119, -110), derived-2026-11-28 D14.2 */
    CHECK(fabsf(tk->gun_pitch - want_tk) < 2.2f);

    GameEnt *a3 = spawn_unit(g, GK_APC3, 0x51, 0, 100, 1000, 0);
    a3->state = 13; a3->speed = 0; a3->i[1] = 200; a3->i[2] = 1; a3->i[3] = 2; a3->yaw = 0; a3->turret_yaw = 0; a3->f[0] = a3->f[1] = 0; a3->timer = 0;   /* orig 0xD */
    for (int t = 0; t < 200 && a3->state != 18; t++) game_step(g, &in);
    CHECK(a3->state == 18 && a3->timer == 60);                   /* orig 0x12: APC3 volley */
    float want_a3 = FX_R2D(atan2f(840.0f - (a3->pos[1] + 192), 1000.0f));
    CHECK(fabsf(a3->gun_pitch - want_a3) < 2.2f && tk->gun_pitch > a3->gun_pitch);

    /* APC3 pod volley 1 (-48*Col0) & volley 2 (+48*Col0) by per-unit ammo i[3] (0x420aeb..0x420e0c) with +65*Col2 (-65*fwd) */
    float p1[3] = { 0 }, p2[3] = { 0 }; int n = 0;
    for (int t = 0; t < 80 && n < 1; t++) {
        game_step(g, &in);
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
            if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) { memcpy(p1, g->ents[i].pos, sizeof p1); g->ents[i].active = 0; g->ents[i].kind = GK_NONE; n++; break; }
    }
    CHECK(n == 1 && fabsf(p1[0] - (-48.0f)) < 2.0f && p1[2] > 1040.0f && p1[2] < 1070.0f);
    a3->state = 18; a3->timer = 21; a3->gun_pitch = want_a3;
    for (int t = 0; t < 5 && n < 2; t++) {
        game_step(g, &in);
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
            if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) { memcpy(p2, g->ents[i].pos, sizeof p2); n++; break; }
    }
    CHECK(n == 2 && fabsf(p2[0] - 48.0f) < 2.0f && p2[2] > 1040.0f && p2[2] < 1070.0f);
    GameEnt *a2 = spawn_unit(g, GK_APC2, 0x5F, 0, 100, 1000, 0);
    a2->state = 13; a2->speed = 0; a2->i[1] = 200; a2->yaw = 0; a2->turret_yaw = 0; a2->f[0] = a2->f[1] = 0; a2->timer = 0;
    for (int t = 0; t < 200 && a2->state != 15; t++) game_step(g, &in);
    CHECK(a2->state == 15 && fabsf(a2->gun_pitch - FX_R2D(atan2f(860.0f - (a2->pos[1] + 175.5f), 1000.0f - 47))) < 2.2f);   /* orig 0xF: APC2 fire */

    /* Discriminating wander & aim dice: Tank 310|311, APC2 320|321, APC3 160..163 (all in orig 3) */
    tk->active = 1; a2->active = 0; a3->active = 0;
    tk->state = 3; tk->speed = 20; tk->pos[0] = 0; tk->pos[2] = 5000;
    g->rng = seed_for_r6(310); game_step(g, &in);
    CHECK(tk->timer >= 30 && tk->state == 6);
    tk->state = 3; g->rng = seed_for_r6(321); game_step(g, &in);
    CHECK(tk->state == 3);

    tk->active = 0; a2->active = 1;
    a2->state = 3; a2->speed = 20; a2->pos[0] = 0; a2->pos[2] = 5000; a2->i[2] = 1;
    g->rng = seed_for_r6(310); game_step(g, &in);
    CHECK(a2->state == 3);
    g->rng = seed_for_r6(321); game_step(g, &in);
    CHECK(a2->state == 6 && a2->timer >= 30);

    a2->active = 0; a3->active = 1;
    a3->state = 3; a3->timer = 0; a3->speed = 20; a3->pos[0] = 0; a3->pos[2] = 5000; a3->i[2] = 1; a3->i[3] = 2;
    g->rng = seed_for_r6_r6(310, 321); game_step(g, &in);
    CHECK(a3->state == 3);                                   /* second (aim) roll 321 is outside 160..163 */
    g->rng = seed_for_r6_r6(310, 163); game_step(g, &in);
    CHECK(a3->state == 12);                                  /* APC3 aims on its own second roll (orig 0xC) */
    a3->state = 3; g->rng = seed_for_r6_r6(163, 310); game_step(g, &in);
    CHECK(a3->state == 3);                                   /* a first roll of 163 is not an aim roll for APC3 */

    /* A5 (AUD-04): player/enemy tank shells & player missiles emit ExMuffle unconditionally; enemy rockets bin by |Z|; enemy bullet ground hit is silent */
    a3->active = 0;
    const int shell_z[3] = { 500, 2000, 5000 };
    for (int i = 0; i < 3; i++) {
        GameEnt *gs = ent_alloc(g, GK_PSHELL); gs->active = 1; gs->pos[0] = 0; gs->pos[1] = 105; gs->pos[2] = (float)shell_z[i]; gs->vel[1] = -20;
        game_step(g, &in);
        { float y[2] = { -1, -2 }; for (int k = 0; k < g->n_events; k++) if (g->events[k].type == EV_FX_DUST || g->events[k].type == EV_FX_EXPLOSION) y[g->events[k].type == EV_FX_DUST] = g->events[k].pos[1]; CHECK(y[0] == y[1]); }   /* the blast stands on the ground cell, like the dust (SPEC-GAME-144) */
        CHECK(count_ev(g, EV_FX_DUST) && count_ev(g, EV_SND_EXMUFFLE) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR));
    }
    GameEnt *es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 105; es->pos[2] = 500; es->vel[1] = -20;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && count_ev(g, EV_SND_EXMUFFLE) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR));
    GameEnt *pm = ent_alloc(g, GK_MISSILE); pm->active = 1; pm->i[0] = 125; pm->pos[0] = 0; pm->pos[1] = 105; pm->pos[2] = 500; pm->vel[1] = -20;
    game_step(g, &in);
    CHECK(count_ev(g, EV_SND_EXMUFFLE) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR));
    GameEnt *rk1 = ent_alloc(g, GK_EROCKET); rk1->active = 1; rk1->i[0] = 50; rk1->pos[0] = 0; rk1->pos[1] = 105; rk1->pos[2] = 500; rk1->vel[1] = -20;
    game_step(g, &in); CHECK(count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR) && !count_ev(g, EV_SND_EXMUFFLE));
    GameEnt *rk2 = ent_alloc(g, GK_EROCKET); rk2->active = 1; rk2->i[0] = 50; rk2->pos[0] = 0; rk2->pos[1] = 105; rk2->pos[2] = 2000; rk2->vel[1] = -20;
    game_step(g, &in); CHECK(count_ev(g, EV_SND_EXFAR) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXMUFFLE));
    GameEnt *rk3 = ent_alloc(g, GK_EROCKET); rk3->active = 1; rk3->i[0] = 50; rk3->pos[0] = 0; rk3->pos[1] = 105; rk3->pos[2] = 5000; rk3->vel[1] = -20;
    game_step(g, &in); CHECK(count_ev(g, EV_SND_EXMUFFLE) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR));
    GameEnt *gb = ent_alloc(g, GK_EBULLET); gb->active = 1; gb->pos[0] = 0; gb->pos[1] = 105; gb->pos[2] = 5000; gb->vel[1] = -20;
    g->tick = 8; /* update_projectiles runs before g->tick++ -> (g->tick & 7) == 0 */
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR) && !count_ev(g, EV_SND_EXMUFFLE) && !count_ev(g, EV_FX_EXPLOSION));
    free(g);
}

/* ground_tail chain (SPEC-GAME-135): rate = 0.9*rate + 0.1*target and yaw += rate*speed*0.0035 in double, one float store each.
   f2 = 0.404599994f, target 12 gives a float-only rate 1.56414008 vs the double-chain 1.56413996 (last bit). */
static void test_ground_rate_double_chain(void) {
    Game *g = so_game();
    GameEnt *t = spawn_unit(g, GK_TANK, 0x30, 0, 100, 3000, 6);   /* G_WANDER with a long timer: the body leaves f[3] and the state alone */
    t->timer = 1000; t->f[2] = 0.404599994f; t->f[3] = 12.0f; t->yaw = 33.1f; t->speed = 20; t->accel = 0;
    float ff = 0.1f * t->f[3] + 0.9f * t->f[2];
    double rate = 0.9 * (double)t->f[2] + 0.1 * (double)t->f[3];
    float yw = (float)((double)t->yaw + rate * t->speed * 0.0035);
    ai_unit(g, t);
    CHECK(ff != (float)rate && t->f[2] == (float)rate && t->yaw == yw);
    free(g);
}

/* FX-32: Tank inward spawn (0,0) straight line, 0xC avoidance away from obstacle + (+-200,+-200), GU_WRECK missile spark + ExFar */
static void test_fx32_avoid_wreck(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 3000, 0);
    tk->state = 3; tk->speed = 20; tk->yaw = 0; tk->f[0] = 0; tk->f[1] = 0;
    game_step(g, &in);
    CHECK(fabsf(tk->yaw) < 1e-3f);   /* straight inward without diagonal steering toward (0,0) */
    /* Place an obstacle Tank slightly to the right (+X=20) at Z=2500 (500 ahead): the pass (SPEC-GAME-099) puts the tank into orig 0xC with a held +-12 */
    GameEnt *obs = spawn_unit(g, GK_TANK, 0x26, 20, 100, 2500, 0);
    obs->state = 3; obs->speed = 0;
    float y0 = tk->yaw;
    for (int t = 0; t < 5; t++) game_step(g, &in);
    CHECK(tk->state == 12 && fabsf(tk->f[3]) == 12.0f && fabsf(tk->yaw - y0) > 0.1f);

    /* GU_WRECK hit by GK_MISSILE via game_step(): spark + ExFar, no debris, no second enemy decrement */
    obs->state = GU_WRECK; obs->pos[0] = 0; obs->pos[1] = 100; obs->pos[2] = 1000;
    int en0 = g->enemy;
    GameEnt *m = ent_alloc(g, GK_MISSILE); m->active = 1; m->i[0] = 125; m->pos[0] = 0; m->pos[1] = 150; m->pos[2] = 750; m->vel[2] = 280;
    game_step(g, &in);
    CHECK(g->enemy == en0 && count_ev(g, EV_FX_SPARK) && count_ev(g, EV_SND_EXFAR) && !count_ev(g, EV_FX_DEBRIS));
    free(g);
}

/* FX-33/34/40: EV_FX_SPARK on MG bullet, Tank gun_pitch=-20, ExFar once on shell kill, CH53 instant vs crash, Bomber targetable */
static void test_fx33_34_40_destroy_events(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 1000, 0); tk->state = 10; tk->timer = 50;   /* orig 10: waits, rolls nothing */
    GameEnt *b = ent_alloc(g, GK_PBULLET); b->active = 1; b->pos[0] = 0; b->pos[1] = 150; b->pos[2] = 600; b->vel[2] = 500;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_SPARK) && !count_ev(g, EV_FX_DUST) && tk->state == 10);
    /* SPEC-GAME-144: the flash sits where the bullet was before this tick's move; 200 on a tank, 800 for a shell */
    #define SPARK_IS(sz, zz) do { const GameEvent *q = NULL; for (int i = 0; i < g->n_events; i++) if (g->events[i].type == EV_FX_SPARK) q = &g->events[i]; CHECK(q && q->arg == (sz) && q->pos[2] == (zz)); } while (0)
    SPARK_IS(200, 600);

    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = 0; sh->pos[1] = 150; sh->pos[2] = 600; sh->vel[2] = 400;
    tk->turret_yaw = 30;
    game_step(g, &in);
    CHECK(tk->state == GU_WRECK && tk->gun_pitch == -20 && count_ev(g, EV_SND_EXFAR) == 1 && count_ev(g, EV_FX_DEBRIS));
    for (int i = 0; i < g->n_events; i++) if (g->events[i].type == EV_FX_DEBRIS) CHECK(g->events[i].yaw == tk->turret_yaw && tk->yaw != tk->turret_yaw);   /* SPEC-GAME-147 */
    SPARK_IS(800, 600);

    /* CH53 instant kill (shell) emits EV_FX_EXPLOSION + EV_SND_EXFAR; HP<=0 crash emits neither in mid-air */
    GameEnt *ch1 = spawn_unit(g, GK_CH53, 0xB2, 0, 1500, 2000, 0); ch1->state = 2; ch1->hp = 8;
    GameEnt *sh2 = ent_alloc(g, GK_PSHELL); sh2->active = 1; sh2->pos[0] = 0; sh2->pos[1] = 1500; sh2->pos[2] = 1800; sh2->vel[2] = 400;
    game_step(g, &in);
    CHECK(ch1->kind == GK_NONE && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_EXFAR) && !count_ev(g, EV_FX_SPARK));   /* a shell on an aircraft shows no flash */

    GameEnt *ch2 = spawn_unit(g, GK_CH53, 0xB3, 0, 1500, 2000, 0); ch2->state = 2; ch2->hp = 1;
    g->world = shape_world(BIGV, 2); ch2->hold = 1;   /* VF-12: a stepped bullet that hits part 2 takes 1 HP */
    { float a[3] = { 0, 1500, 1700 }, b[3] = { 0, 1500, 2300 }; fly(g, GK_PBULLET, a, b); }
    g->world = NULL;
    CHECK(ch2->state == GU_DEAD_FALL && !count_ev(g, EV_FX_EXPLOSION) && !count_ev(g, EV_SND_EXFAR));

    GameEnt *ch3 = spawn_unit(g, GK_CH53, 0xB4, 0, 1500, 2000, 0); ch3->state = 2; ch3->hp = 8;
    GameEnt *pb_ch = ent_alloc(g, GK_PBULLET); pb_ch->active = 1; pb_ch->pos[0] = 0; pb_ch->pos[1] = 1500; pb_ch->pos[2] = 1800; pb_ch->vel[2] = 500;
    game_step(g, &in);
    CHECK(ch3->kind == GK_NONE && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_EXFAR));

    /* SPEC-GAME-143: a falling hull (hp <= 0) ignores part 1/2 hits; a part 0 hit shatters it in the air, CH53 pays no second -6, cobra pays its 10 */
    { g->enemy = 50;
      GameEnt *f = spawn_unit(g, GK_CH53, 0xB5, 0, 1500, 2000, 0); f->state = GU_DEAD_FALL; f->hp = 0;
      apply_hit(g, f, 1); apply_hit(g, f, 2);
      CHECK(f->state == GU_DEAD_FALL && f->hp == 0 && f->i[3] == 0 && g->enemy == 50);
      GameEnt *fb = ent_alloc(g, GK_PBULLET); fb->active = 1; fb->pos[1] = 1500; fb->pos[2] = 1800; fb->vel[2] = 500;
      game_step(g, &in);
      CHECK(f->kind == GK_NONE && g->enemy == 50 && count_ev(g, EV_SND_EXFAR) == 1);
      GameEnt *fc = spawn_unit(g, GK_COBRA, 0x8E, 0, 1500, 2000, 0); fc->state = GU_DEAD_FALL; fc->hp = 0;
      apply_hit(g, fc, 0);
      CHECK(fc->kind == GK_NONE && g->enemy == 40); }

    /* GK_BOMBER is targetable in game_step() */
    GameEnt *bm = spawn_unit(g, GK_BOMBER, 0x85, 0, 2000, 2000, 0); bm->state = 2;
    GameEnt *bb = ent_alloc(g, GK_PBULLET); bb->active = 1; bb->pos[0] = 0; bb->pos[1] = 2000; bb->pos[2] = 1600; bb->vel[2] = 500;
    game_step(g, &in);
    CHECK(bm->kind == GK_NONE);
    free(g);
}

/* FX-36 / S3: SO_FALL hangs at the carrier's fixed x, z (trace slot 0x126; the 0.992 sideways slide was ours), bullet hits at Y>=750 */
static void test_fx36_paratrooper_fall(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 2000, 0);
    c->state = 3; c->speed = 140; c->yaw = 90; c->timer = 1; c->i[0] = 1;   /* armed: the drop is due on this tick */
    g->c130_left[0][4] = 1; g->enemy = 1;
    game_step(g, &in);
    GameEnt *s = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_SOLDIER) s = &g->ents[i];
    CHECK(s && s->state == SO_FALL && fabsf(s->pos[0]) < 1e-3f);   /* the plane dropped it at x 0 (before its move) */
    float x0 = s->pos[0], z0 = s->pos[2];
    game_step(g, &in);
    CHECK(s->pos[0] == x0 && s->pos[2] == z0);

    /* Bullet at Y >= 750 hits parachute carrier (+300 above hanging soldier, fixed x, z) */
    c->active = 0;
    GameEnt *pb = ent_alloc(g, GK_PBULLET); pb->active = 1;
    pb->pos[0] = s->pos[0]; pb->pos[1] = s->pos[1] + 290; pb->pos[2] = s->pos[2] - 200; pb->vel[2] = 500;
    game_step(g, &in);
    CHECK(s->kind == GK_NONE && g->enemy == 0 && count_ev(g, EV_FX_BLOOD));
    free(g);
}

/* SPEC-GAME-136 (a, d, e): a crate drop overwrites carrier 0 under a hanging trooper; the trooper follows the NEW carrier (x, z), lands under it and releases it. */
static void test_s12b_carrier_reparent(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 2000, 0);   /* 800+ from the centre: the drop is due */
    c->state = 3; c->speed = 0; c->yaw = 0; c->timer = 1; c->i[0] = 1;
    g->c130_left[0][4] = 1; g->enemy = 1;
    game_step(g, &in);
    GameEnt *s = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_SOLDIER) s = &g->ents[i];
    CHECK(s && s->state == SO_FALL && s->parent == 0 && g->carrier[0].active && g->carrier_ring == 1);
    /* the next drop is a crate at (2000, 3000); the ring is wound back so it takes carrier 0 */
    c->pos[0] = 2000; c->pos[2] = 3000; c->timer = 1; g->carrier_ring = 0;
    g->c130_left[0][4] = 0; g->c130_left[0][0] = 1;
    game_step(g, &in);
    CHECK(g->carrier[0].active && g->carrier[0].pos[0] == 2000 && g->carrier[0].pos[2] == 3000 && s->parent == 0);
    CHECK(fabsf(s->pos[0] - 2000) < 1e-3f && fabsf(s->pos[2] - 3000) < 1e-3f);
    for (int t = 0; t < 2000 && s->state == SO_FALL; t++) {
        game_step(g, &in);
        if (s->state == SO_FALL) CHECK(fabsf(s->pos[0] - 2000) < 1e-3f && fabsf(s->pos[2] - 3000) < 1e-3f);
    }
    CHECK(s->state == SO_LAND && fabsf(s->pos[0] - 2000) < 1e-3f && fabsf(s->pos[2] - 3000) < 1e-3f);
    CHECK(!g->carrier[0].active && s->parent == -1);
    free(g);
}

/* S12d: a shell at a hanging trooper's canopy (shape 7) is tested in the CARRIER's pose (pitch -5.6, yaw 0, roll 0), not the trooper's heading 127.87.
   Canopy: a vertical strip 80 wide centred on the carrier; the shell passes 30 right of the centre, inside only for the carrier yaw. */
static void test_s12d_canopy_carrier_pose(void) {
    static float verts[12] = { -40, -200, 0,  40, -200, 0,  40, 200, 0,  -40, 200, 0 };
    static ObhShapePoly polys[1] = { { 0, 4, 1 } };
    static ObhShape shapes[8] = { [7] = { 0, 1, 1 } };
    GameWorld w = { 0 }; w.have_shapes = 1; w.shapes.n_shapes = 8; w.shapes.shapes = shapes; w.shapes.polys = polys; w.shapes.verts = verts;
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", &w, 1); GameInput in = { 0 };
    g->carrier[0].active = 1; g->carrier[0].pos[0] = 0; g->carrier[0].pos[1] = 1000; g->carrier[0].pos[2] = 3000;
    g->carrier[0].yaw = 0; g->carrier[0].pitch = -5.6f; g->carrier[0].prate = 0;
    GameEnt *s = ent_alloc(g, GK_SOLDIER); s->active = 1; s->state = SO_FALL; s->parent = 0; g->carrier[0].child = (int)(s - g->ents); s->yaw = 127.87f; s->pos[0] = 0; s->pos[1] = 700; s->pos[2] = 3000;
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = 30; sh->pos[1] = 1000; sh->pos[2] = 2800; sh->vel[2] = 400;
    game_step(g, &in);
    CHECK(s->kind == GK_NONE);   /* shell hit the canopy */
    CHECK(!count_ev(g, EV_FX_BLOOD) && count_ev(g, EV_FX_SPARK));   /* a shell flashes there, only a bullet draws blood (0x418873) */
    free(g);
}

/* SPEC-GAME-136 (W2-C5): a shell at a prize crate's canopy (shape 7) is tested in the CARRIER's pose (pitch 45, yaw 90, roll 0), not the crate's (yaw 0, pitch 0). */
static void test_crate_canopy_carrier_pose(void) {
    static float verts[12] = { -40, -200, 0,  40, -200, 0,  40, 200, 0,  -40, 200, 0 };
    static ObhShapePoly polys[1] = { { 0, 4, 1 } };
    static ObhShape shapes[8] = { [7] = { 0, 1, 1 } };
    GameWorld w = { 0 }; w.have_shapes = 1; w.shapes.n_shapes = 8; w.shapes.shapes = shapes; w.shapes.polys = polys; w.shapes.verts = verts;
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", &w, 1); GameInput in = { 0 };
    g->carrier[0].active = 1; g->carrier[0].pos[0] = 0; g->carrier[0].pos[1] = 1000; g->carrier[0].pos[2] = 3000;
    g->carrier[0].yaw = 90; g->carrier[0].pitch = 45; g->carrier[0].prate = 0;
    GameEnt *c = ent_alloc(g, GK_CRATE); c->active = 1; c->sub = PRIZE_SHELLS; c->parent = 0; g->carrier[0].child = (int)(c - g->ents); c->pos[0] = 0; c->pos[1] = 750; c->pos[2] = 3000;
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = 20; sh->pos[1] = 1060; sh->pos[2] = 3020; sh->vel[0] = 200;
    game_step(g, &in);
    CHECK(c->kind == GK_NONE && g->shells == 9);   /* hits only when carrier yaw=90, pitch=45 are applied */
    free(g);
}

/* SPEC-GAME-148: a second crate of the same kind and ring slot leaves the first parachute up, empty; shooting that one takes the slot's crate and prize, and the other parachute stays. */
static void test_empty_canopy(void) {
    static float verts[12] = { -40, -200, 0,  40, -200, 0,  40, 200, 0,  -40, 200, 0 };
    static ObhShapePoly polys[1] = { { 0, 4, 1 } };
    static ObhShape shapes[8] = { [7] = { 0, 1, 1 } };
    GameWorld w = { 0 }; w.have_shapes = 1; w.shapes.n_shapes = 8; w.shapes.shapes = shapes; w.shapes.polys = polys; w.shapes.verts = verts;
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", &w, 1); GameInput in = { 0 };
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 2000, 0); c->state = 3; c->speed = 0; c->timer = 1; c->i[0] = 1; c->yaw = 0;
    g->c130_left[0][2] = 2; game_step(g, &in);
    g->crate_ring[2] = 0; c->pos[0] = 3000; c->timer = 1; game_step(g, &in);      /* same slot 0x1CE again, 3000 to the side */
    GameEnt *cr = &g->ents[0x1ce];
    CHECK(g->carrier[0].active && g->carrier[1].active && g->carrier[0].child == 0x1ce && cr->active && cr->parent == 1);
    g->carrier[0].pitch = g->carrier[0].prate = 0; g->shells = 5;
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = g->carrier[0].pos[0]; sh->pos[1] = g->carrier[0].pos[1] - 10; sh->pos[2] = g->carrier[0].pos[2] - 200; sh->vel[2] = 400;
    game_step(g, &in);
    CHECK(!g->carrier[0].active && g->carrier[1].active && !cr->active && g->shells == 9);
    /* the parachute left over still pays for its slot, though the crate is gone */
    g->carrier[1].pitch = g->carrier[1].prate = 0;
    sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = g->carrier[1].pos[0]; sh->pos[1] = g->carrier[1].pos[1] - 10; sh->pos[2] = g->carrier[1].pos[2] - 200; sh->vel[2] = 400;
    game_step(g, &in);
    CHECK(!g->carrier[1].active && !cr->active && g->shells == 13);
    free(g);
}

/* FX-37/39: Jet/Cobra 0.08/0.92 & 0.05/0.95 smoothing, Cobra <30 4-axis wobble, Jet J_AIM->J_FIRE, 3D Col0/Col1/Col2 */
static void test_fx37_39_air_smoothing_geometry(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 4000, 16000, 0);
    j->state = 5; j->tturn = 2.0f; j->i[0] = 30; j->speed = 180;
    game_step(g, &in);
    float r1 = j->f[3];
    game_step(g, &in);
    CHECK(j->f[3] > r1 * 1.5f);   /* 0.08/0.92 accumulates toward 2.0 rather than freezing at 0.16 */

    /* Steep Jet in J_AIM converges pitch and transitions to J_FIRE */
    j->pos[0] = 0; j->pos[1] = 4000; j->pos[2] = 16000; j->yaw = 0; j->pitch = -11.3f; j->f[3] = 0; j->state = 12; j->i[0] = 100;   /* asin(-3200 / 16319) = -11.31 deg: inside 0.5 */
    game_step(g, &in);
    CHECK(j->state == 13 && j->prate == 0 && j->tprate == 0);   /* D8.3: pitch error < 0.5 freezes the pitch rates */

    /* VF-07: J_PULL (14) above Y 2200 -> J_CLIMB (7), below stays; J_CRUISE beyond +-25000 turns back (J_FACE 3), inside does not */
    GameEnt *jp = spawn_unit(g, GK_JET, 0x76, 0, 2300, 16000, 0); jp->state = 14; jp->speed = 0; jp->f[2] = 2400;
    game_step(g, &in); CHECK(jp->state == 7);
    jp->state = 14; jp->pos[1] = 2190; game_step(g, &in); CHECK(jp->state == 14);
    jp->state = 2; jp->pos[1] = 4000; jp->pos[0] = 25001; jp->pos[2] = 0; jp->f[2] = 4000; game_step(g, &in); CHECK(jp->state == 3);
    jp->state = 2; jp->pos[0] = 24999; game_step(g, &in); CHECK(jp->state != 3);
    jp->state = 2; jp->pos[0] = 0; jp->pos[2] = -25001; game_step(g, &in); CHECK(jp->state == 3);
    jp->kind = GK_NONE; jp->active = 0;
    /* the cobra sits at z = 8192: 1/8192 is exact, so the acos argument is exactly 1 (0x4306D1 accepts 1; 8000 would give 1.0000000x = NaN as in the original) */

    /* Cobra 0xB 0.0625*err & <30 4-axis hover wobble */
    GameEnt *cb = spawn_unit(g, GK_COBRA, 0x8E, 0, 1500, 8192, 0);
    cb->state = 11; cb->yaw = 10; cb->f[3] = 0; cb->speed = 140;
    game_step(g, &in);
    CHECK(fabsf(cb->f[3] - 0.95f * (0.0625f * -10.0f)) < 1e-3f);   /* the current rate is written err/16, then the tail smooths it (0.95) */
    cb->state = 13; cb->speed = 10; cb->timer = 10; cb->pitch = 20; cb->roll = 0; cb->yaw = 0; cb->f[3] = 0; g->tick = 5;
    float py0 = cb->pos[1], yw0 = cb->yaw;
    game_step(g, &in);
    CHECK(cb->roll != 0 && cb->yaw == yw0 && cb->pos[1] != py0);   /* D3: the wobble never touches yaw */

    /* Cobra case 10 (rocket -165*Col1) & case 13 (gun +600*Col2 - 190*Col1) use 3D pitch+roll axes */
    GameEnt *cb2 = spawn_unit(g, GK_COBRA, 0x8F, 0, 1500, 8000, 0);
    cb2->state = 10; cb2->pitch = 20; cb2->roll = 30; cb2->yaw = 0; cb2->speed = 0; cb2->timer = 32; cb2->i[1] = 0;
    cb2->cmd = 2; enemy_fire(g);   /* shots are made by enemy_fire from the final pose (the body only sets cmd) */
    GameEnt *er = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) er = &g->ents[i];
    CHECK(er && fabsf(er->pos[0] - (-105.0f)) > 50.0f && er->pos[1] < 1500.0f);
    cb2->state = 13; cb2->pitch = 20; cb2->roll = 30; cb2->yaw = 0; cb2->speed = 0; cb2->timer = 16;
    cb2->vel[0] = 0; cb2->vel[1] = 800; cb2->vel[2] = 0;
    cb2->cmd = 1; enemy_fire(g);
    GameEnt *eb = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_EBULLET) eb = &g->ents[i];
    CHECK(eb && fabsf(eb->pos[0]) > 50.0f);
    free(g);
}

/* FX-38: Air crash heights (200/300/100), -5 shield <300, -10 enemy on crash, C130 <300 missile instant shatter */
static void test_fx38_air_crash(void) {
    Game *g = so_game(); GameInput in = { 0 };
    g->cheat_shield = 0; g->shield = 100; g->enemy = 20;
    GameEnt *cb = spawn_unit(g, GK_COBRA, 0x8E, 0, 299, 0, 0);
    cb->state = GU_DEAD_FALL; cb->vel[1] = 0; cb->speed = 0;
    game_step(g, &in);
    CHECK(cb->kind == GK_NONE && g->shield == 95 && g->enemy == 10 && count_ev(g, EV_SND_CRASH));

    GameEnt *ch = spawn_unit(g, GK_CH53, 0xB2, 0, 399, 0, 0);
    ch->state = GU_DEAD_FALL; ch->vel[1] = 0; ch->speed = 0;
    game_step(g, &in);
    CHECK(ch->kind == GK_NONE && count_ev(g, EV_SND_CRASH));

    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 2000, 2000, 0); c->state = 2; c->hp = 8;
    GameEnt *m = ent_alloc(g, GK_MISSILE); m->active = 1; m->i[0] = 125; m->pos[0] = 0; m->pos[1] = 2000; m->pos[2] = 1800; m->vel[2] = 280;
    game_step(g, &in);
    CHECK(c->kind == GK_NONE && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_EXFAR));
    free(g);
}

/* FX-41: C130 3-crate mdrop cap vs 4 for hdrop */
static void test_fx41_c130_mdrop_cap(void) {   /* BH2.exe 0x40A059: ring of 4 per prize kind, oldest overwritten, no cap; the 4th mdrop gives no missiles */
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 2000, 0); c->state = 3; c->speed = 0; c->i[0] = 1;   /* already armed: the arming refill (V3) would zero the test stock */
    g->c130_left[0][3] = 9;
    for (int t = 0; t < 9; t++) { c->timer = 1; game_step(g, &in); }
    int mcnt = 0, norew = 0;
    GameEnt *m4 = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_CRATE && g->ents[i].sub == 3) {
        mcnt++; if (g->ents[i].i[1]) { norew++; m4 = &g->ents[i]; }
    }
    CHECK(g->crate_ring[3] >= 5);   /* more drops than slots: the ring wrapped */
    CHECK(mcnt == 4);               /* 4 slots alive, none refused */
    CHECK(norew == 1 && m4 && m4->parent >= 0);   /* 4th ring slot 0x1D5 is reward-free */
    /* hitting 0x1D5 clears crate, carrier, and projectile, but leaves missiles, countdown, msg_prize, and EV_SND_PRIZE untouched */
    int ci = m4->parent;
    g->carrier[ci].pos[0] = 8000; g->carrier[ci].pos[2] = 2000;
    g->missiles = 5; g->countdown = 42; g->msg_prize = 1; g->n_events = 0;
    { float y = g->carrier[ci].pos[1] - 10.0f, a[3] = { 8000, y, 1700 }, b[3] = { 8000, y, 2000 }; fly(g, GK_PBULLET, a, b); }
    int bullets_alive = 0;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_PBULLET) bullets_alive++;
    CHECK(m4->kind == GK_NONE && !m4->active && !g->carrier[ci].active && m4->parent == -1 && !bullets_alive);
    CHECK(g->missiles == 5 && g->countdown == 42 && g->msg_prize == 1 && !count_ev(g, EV_SND_PRIZE));
    g->c130_left[0][0] = 9;
    for (int t = 0; t < 9; t++) { c->timer = 1; game_step(g, &in); }
    int hcnt = 0;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_CRATE && g->ents[i].sub == 0) hcnt++;
    CHECK(hcnt == 4);
    c->hp = 1; c->hold = 1; g->world = shape_world(BIGV, 1);   /* VF-12: part 1 takes 2 HP, HP <= 0 crashes instead of shattering */
    { float a[3] = { 0, 4000, 1700 }, b[3] = { 0, 4000, 2300 }; g->n_events = 0; fly(g, GK_PBULLET, a, b); }
    g->world = NULL;
    CHECK(c->state == GU_DEAD_FALL && c->kind == GK_C130 && !count_ev(g, EV_FX_EXPLOSION) && !count_ev(g, EV_SND_EXFAR));
    /* VF-13: part 0 (no shape world) shatters the C130 at once: entity gone, explosion + ExFar */
    GameEnt *c2 = spawn_unit(g, GK_C130, 0xD3, 0, 2000, 6000, 0); c2->state = 2; c2->hp = 8; c2->hold = 1;
    { float a[3] = { 0, 2000, 5700 }, b[3] = { 0, 2000, 6300 }; fly(g, GK_PBULLET, a, b); }
    CHECK(c2->kind == GK_NONE && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_EXFAR));
    free(g);
}

/* FX-42: Bomber 1100 bullet vs 640 shell gate and 3D inverse Z->X->Y ent_hit */
static void test_fx42_ent_hit_bounds(void) {
    static float verts[9] = { -100, -100, 0,  100, -100, 0,  0, 100, 0 };
    static ObhShapePoly polys[1] = { { 0, 3, 1 } };
    static ObhShape shapes[1] = { { 0, 1 } };
    GameWorld w = { 0 }; w.have_shapes = 1; w.shapes.n_shapes = 1; w.shapes.shapes = shapes; w.shapes.polys = polys; w.shapes.verts = verts;
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", &w, 1); GameInput in = { 0 };
    /* SPEC-GAME-109: a tank is tested un-rotated, so yaw=90 changes nothing: the triangle stays in the world XY plane, a shell along Z hits and one along X (in the plane) misses */
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 1000, 0); tk->state = 2; tk->yaw = 90; tk->hold = 1;
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = -200; sh->pos[1] = 100; sh->pos[2] = 1000; sh->vel[0] = 400;
    game_step(g, &in);
    CHECK(tk->state == 2);
    GameEnt *sz = ent_alloc(g, GK_PSHELL); sz->active = 1; sz->pos[0] = 0; sz->pos[1] = 100; sz->pos[2] = 700; sz->vel[2] = 400;
    game_step(g, &in);
    CHECK(tk->state == GU_WRECK);

    /* Bomber at (0,2000,2000): shell at X=800 (>640 gate) misses; bullet at X=800 (<1100 gate) hits */
    GameEnt *bm = spawn_unit(g, GK_BOMBER, 0x85, 0, 2000, 2000, 0); bm->state = 2;
    GameEnt *sh2 = ent_alloc(g, GK_PSHELL); sh2->active = 1; sh2->pos[0] = 800; sh2->pos[1] = 2000; sh2->pos[2] = 1700; sh2->vel[2] = 400;
    game_step(g, &in);
    CHECK(bm->kind == GK_BOMBER);
    GameEnt *pb = ent_alloc(g, GK_PBULLET); pb->active = 1; pb->pos[0] = 800; pb->pos[1] = 2000; pb->pos[2] = 1700; pb->vel[2] = 500;
    game_step(g, &in);
    CHECK(bm->kind == GK_NONE);
    free(g);
}


/* VF-05 FX-42 / WPN-07: post-move endpoint gate radii against target->pos directly (no +100 Y offset): Tank/APC 500, Jet 670, Cobra 590, CH53 900, C130 1270, Bomber 1100 bullet / 640 shell, Crate 700 */
static void test_fx42_gate_radii(void) {
    static const struct { int kind, slot; float rad; } T[] = { { GK_TANK, 0x25, 500 }, { GK_APC1, 0x3D, 500 }, { GK_APC2, 0x4D, 500 }, { GK_APC3, 0x5D, 500 },
        { GK_JET, 0x75, 670 }, { GK_BOMBER, 0x85, 1100 }, { GK_COBRA, 0x8E, 590 }, { GK_CH53, 0xB2, 900 }, { GK_C130, 0xD2, 1270 } };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", shape_world(BIGV, 0), 1);
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        int ground = T[i].kind <= GK_APC3;
        for (int in_side = 1; in_side >= 0; in_side--) {
            GameEnt *e = spawn_unit(g, T[i].kind, T[i].slot, 0, ground ? 100 : 2000, 1000, 2); e->hp = 8; e->hold = 1;
            float cy = e->pos[1], x = T[i].rad + (in_side ? -5 : 5);
            float a[3] = { x, cy, 700 }, b[3] = { x, cy, 1000 };   /* the ray test is strict at its far end (SPEC-GAME-107): start 300 before the plane */
            fly(g, ground ? GK_PSHELL : GK_PBULLET, a, b);
            int killed = e->kind == GK_NONE || e->state == GU_WRECK;
            CHECK(killed == in_side);
            e->kind = GK_NONE; e->active = 0;
        }
        /* segment crosses e->pos, but post-move endpoint is 5 outside rad -> endpoint gate rejects */
        GameEnt *e = spawn_unit(g, T[i].kind, T[i].slot, 0, ground ? 100 : 2000, 1000, 2); e->hp = 8; e->hold = 1;
        float a[3] = { 0, e->pos[1], 1000 + T[i].rad - 495 }, b[3] = { 0, e->pos[1], 1000 + T[i].rad + 5 };
        fly(g, ground ? GK_PSHELL : GK_PBULLET, a, b);
        CHECK(e->kind != GK_NONE && e->state != GU_WRECK);
        e->kind = GK_NONE; e->active = 0;
    }
    /* Crate / Carrier gate = 700 (0x43a33c) around the parachute, 250 above the crate */
    for (int in_side = 1; in_side >= 0; in_side--) {
        GameEnt *cr = ent_alloc(g, GK_CRATE); cr->active = 1; cr->sub = PRIZE_SHELLS; cr->pos[0] = 0; cr->pos[1] = 2000; cr->pos[2] = 1000;
        float x = in_side ? 695.0f : 705.0f;
        float a[3] = { x, 2250, 500 }, b[3] = { x, 2250, 1000 };
        fly(g, GK_PBULLET, a, b);
        CHECK((cr->kind == GK_NONE) == in_side);
        cr->kind = GK_NONE; cr->active = 0;
    }
    free(g);
}

/* VF-05 FX-42: the hit test inverts the hull pose as Z -> X -> Y (world = Ry Rx Rz local): a tiny plate is hit only along the correctly rotated line */
static void rz(float v[3], float a) { float c = cosf(a * 0.0174532925f), s = sinf(a * 0.0174532925f), x = v[0] * c - v[1] * s, y = v[0] * s + v[1] * c; v[0] = x; v[1] = y; }
static void rx(float v[3], float a) { float c = cosf(a * 0.0174532925f), s = sinf(a * 0.0174532925f), y = v[1] * c - v[2] * s, z = v[1] * s + v[2] * c; v[1] = y; v[2] = z; }
static void ry(float v[3], float a) { float c = cosf(a * 0.0174532925f), s = sinf(a * 0.0174532925f), x = v[0] * c + v[2] * s, z = -v[0] * s + v[2] * c; v[0] = x; v[2] = z; }
/* mode 0 = Ry Rx Rz (the original), 1 = reversed order, 2 = yaw only */
static void pose(int mode, float yaw, float pitch, float roll, float v[3]) {
    if (mode == 0) { rz(v, roll); rx(v, pitch); ry(v, yaw); }
    else if (mode == 1) { ry(v, yaw); rx(v, pitch); rz(v, roll); }
    else ry(v, yaw);
}
static int plate_hit(float yaw, float pitch, float roll, int mode) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", shape_world(SMALLV, 0), 1);
    GameEnt *t = spawn_unit(g, GK_JET, 0x75, 0, 1500, 1000, 2); t->hold = 1; t->hp = 8; t->yaw = yaw; t->pitch = pitch; t->roll = roll;
    float L[3] = { 300, 140, 0 }, n[3] = { 0, 0, 1 }; pose(mode, yaw, pitch, roll, L); pose(mode, yaw, pitch, roll, n);
    float a[3] = { L[0] - 300 * n[0], 1500 + L[1] - 300 * n[1], 1000 + L[2] - 300 * n[2] }, b[3] = { L[0] + 200 * n[0], 1500 + L[1] + 200 * n[1], 1000 + L[2] + 200 * n[2] };   /* 500 per tick keeps the ray direction unit (K 0.002, SPEC-GAME-108) */
    fly(g, GK_PBULLET, a, b);
    int hit = t->hp < 8 || t->kind == GK_NONE; free(g); return hit;
}
static void test_fx42_ent_hit_3d(void) {
    static const float A[][3] = { { 0, 0, 0 }, { 90, 0, 0 }, { 0, 30, 0 }, { 0, 0, 40 }, { 25, 30, 40 }, { -60, 20, -35 } };
    for (unsigned i = 0; i < sizeof A / sizeof *A; i++) CHECK(plate_hit(A[i][0], A[i][1], A[i][2], 0));
    CHECK(plate_hit(25, 30, 40, 0) && !plate_hit(25, 30, 40, 1));    /* swapped order would aim elsewhere */
    CHECK(!plate_hit(25, 30, 40, 2) && !plate_hit(0, 30, 40, 2));     /* a yaw-only inverse (the old shortcut) misses */
    CHECK(!plate_hit(-60, 20, -35, 2));
}

/* FX-43: Cannon no-shake, missile rail 0-first scan under cheat_ammo, pistol brass arg=1 & cheat_ammo clip dec, flare sound & clamps */
static void test_fx43_weapons_clamps(void) {
    Game *g = so_game(); GameInput in = { 0 };
    g->weapon = 1; g->gun_phase = 0; g->shells = 5; in.fire = 1; g->shake = 0;
    game_step(g, &in);
    CHECK(g->cannon_cd == 30 && g->shake == 0.0f && count_ev(g, EV_SND_CANNON));

    in.fire = 0; g->cheat_ammo = 1; g->missiles = 10; in.missile = 1;
    game_step(g, &in);
    GameEnt *m0 = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_MISSILE) m0 = &g->ents[i];
    CHECK(m0 && m0->sub == 0);   /* WPN-17: rail 0 (0x1d6) picked when free */
    game_step(g, &in);
    GameEnt *m1 = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_MISSILE && &g->ents[i] != m0) m1 = &g->ents[i];
    CHECK(m1 && m1->sub == 1);   /* WPN-17: rail 1 (0x1d7) picked while rail 0 is in flight */
    m0->active = 0; m0->kind = GK_NONE;
    game_step(g, &in);
    GameEnt *m2 = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_MISSILE && &g->ents[i] != m1) m2 = &g->ents[i];
    CHECK(m2 && m2->sub == 0);   /* WPN-17: rail 0 picked again even while rail 1 is in flight */

    in.missile = 0; g->lv.daytime = 0; g->flares = 5; in.flare = 1;
    game_step(g, &in);
    CHECK(count_ev(g, EV_SND_FLARE) && g->flares == 5);   /* cheat_ammo preserves flares */

    in.flare = 0; g->weapon = 2; g->gun_phase = 0; g->clip = 5; in.fire = 1;
    game_step(g, &in);
    int pb_arg = -1; for (int i = 0; i < g->n_events; i++) if (g->events[i].type == EV_FX_BRASS) pb_arg = g->events[i].arg;
    CHECK(g->clip == 4 && pb_arg == 1);

    in.fire = 0; g->shield = 150; g->bullets = 999; g->shells = 50; g->missiles = 50; g->flares = 50;
    game_step(g, &in);
    CHECK(g->shield == 100 && g->bullets == 500 && g->shells == 20 && g->missiles == 20 && g->flares == 20);
    free(g);
}

/* FT-32 (FX-44): Delay 1 activates and runs GU_SPAWN on the same 1st tick; tick 2 is the silent state-2 tick (BH2.exe @ 0x405504 / 0x406B38):
   the Tank rolls nothing, the APC rolls only its 400..527 lifetime, and neither rolls a goal at spawn. */
static void test_fx44_delay_same_tick_spawn(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 1\nObject APC2\nDelay 1\nEnd\n", NULL, 1); GameInput in = { 0 };
    CHECK(!g->ents[0x25].active);
    game_step(g, &in);
    CHECK(g->ents[0x25].active && g->ents[0x25].state == 2 && g->ents[0x4D].state == 2);   /* orig 2: the start tick comes next */
    CHECK(g->ents[0x25].f[0] == 0 && g->ents[0x25].f[1] == 0 && g->ents[0x4D].f[0] == 0 && g->ents[0x4D].f[1] == 0 && g->ents[0x4D].i[1] == 0);
    unsigned r0 = g->rng; game_step(g, &in);
    CHECK(g->ents[0x25].state == 3 && g->ents[0x4D].state == 3);   /* orig 2 ran: both drive from the next tick */
    CHECK(g->ents[0x4D].i[1] >= 400 - 1 && g->ents[0x4D].i[1] < 528);   /* lifetime rolled once, then counting down inside the box */
    CHECK(g->rng != r0);
    free(g);
}

/* D2/D3/D7 (spec/re/derived-2026-11-26.md): air spawn order, hover wobble, jet turn-back */
static Game *jet_level(unsigned seed) { return mk("Ammo 400 5 10 0\nDaytime\nObject JET\nDelay 1\nEnd\n", NULL, seed); }
static void test_wave2a_air(void) {
    GameInput in = { 0 };
    /* D2: lockstep jet scenario, tick 1: position, then turn-back state 3 with the rolled sign (trace lock-jet-s1/s2) */
    Game *g = jet_level(1); game_step(g, &in); GameEnt *j = &g->ents[0x75];
    CHECK(fabsf(j->pos[0] - 45072) < 0.5f && j->pos[1] == 2005 && fabsf(j->pos[2] - 5025) < 0.5f && j->speed == 178 && j->state == 3 && j->i[0] == -2);
    free(g);
    g = jet_level(2); game_step(g, &in); j = &g->ents[0x75];
    CHECK(fabsf(j->pos[0] + 40709) < 0.5f && j->pos[1] == 2005 && fabsf(j->pos[2] - 3907) < 0.5f && j->speed == 188 && j->state == 3 && j->i[0] == 2);
    /* D7: leaving state 3 zeroes only the target rate, the current rate is still turning; state 4 needs strictly < 25000 on both axes */
    free(g); g = jet_level(4); game_step(g, &in); j = &g->ents[0x75];
    for (int t = 0; t < 300 && j->state == 3; t++) game_step(g, &in);
    CHECK(j->state == 4 && fabsf(j->f[3]) > 0.05f);
    j->speed = 0; j->pos[0] = 25000; j->pos[2] = 0; game_step(g, &in); CHECK(j->state == 4);
    j->pos[0] = 24999; game_step(g, &in); CHECK(j->state == 2);
    /* D7: the check runs after the move: from inside heading out it fires, from outside heading in it does not */
    j->state = 2; j->speed = 188; j->f[3] = 0; j->pos[0] = 24900; j->pos[2] = 0; j->yaw = 270; j->pos[1] = 4000; j->f[2] = 4000; game_step(g, &in); CHECK(j->state == 3);
    j->state = 2; j->f[3] = 0; j->pos[0] = 25100; j->yaw = 90; game_step(g, &in); CHECK(j->state == 2);
    free(g);

    /* D3: phases start at 0, +4.1/6.0/9.5/12.2 per tick, wrap above 360 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 5);
    for (int t = 0; t < 100; t++) game_step(g, &in);
    CHECK(fabsf(g->wob[0] - 50) < 0.1f && fabsf(g->wob[1] - 240) < 0.1f && fabsf(g->wob[2] - 230) < 0.1f && fabsf(g->wob[3] - 140) < 0.1f);
    /* D3: speed 0 -> k = 1; cobra pitch factor 1.5, CH53 factor 1.0, CH53 skips the ramp states; yaw untouched */
    g->wob[0] = 10; g->wob[1] = 100; g->wob[2] = 200; g->wob[3] = 300;
    float s0 = sinf(10 * 0.0174532925f), s1 = sinf(100 * 0.0174532925f), s2 = sinf(200 * 0.0174532925f), s3 = sinf(300 * 0.0174532925f);
    GameEnt *cb = spawn_unit(g, GK_COBRA, 0x8E, 0, 3000, 8000, 2);
    cb->hp = 8; cb->f[2] = 3000; cb->speed = 0; cb->yaw = 33; g->rng = 7;
    ai_unit(g, cb);
    CHECK(cb->state == 2 && fabsf(cb->pos[0] - (s0 + s2) * 2) < 1e-3f && fabsf(cb->pos[2] - 8000 - (s1 + s2) * 2) < 1e-3f && fabsf(cb->pos[1] - 3000 - (s0 + s1) * 2) < 1e-3f);
    CHECK(fabsf(cb->roll - (s2 + s3) * 2) < 1e-3f && fabsf(cb->pitch - (s0 + s1 + s2) * 1.5f) < 1e-3f && cb->yaw == 33);
    GameEnt *ch = spawn_unit(g, GK_CH53, 0xB2, 0, 3000, 0, 2);
    ch->hp = 8; ch->f[0] = 0; ch->f[1] = -50000; ch->speed = 0;
    ai_unit(g, ch);
    CHECK(fabsf(ch->pos[0] - (s0 + s2) * 2) < 1e-3f && fabsf(ch->pos[1] - 3000 - (s0 + s1) * 2) < 1e-3f && fabsf(ch->pitch - (s0 + s1 + s2)) < 1e-3f && ch->yaw == 0);
    ch->state = 8; ch->timer = 90; ch->pos[0] = 0; ch->pos[1] = 3000; ch->pitch = 0; ai_unit(g, ch);
    CHECK(ch->pos[0] == 0 && ch->pos[1] == 3000 && ch->pitch == 0);
    free(g);

    /* D2: cobra and CH53 spawn with the same roll order and rotation (side 2: yaw 0, x = lateral, z = distance; the CH53 has already turned up to 3 degrees toward its landing goal) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nDelay 1\nObject CH53\nDelay 1\nEnd\n", NULL, 1); g->lv.side[4] = 2; g->lv.side[5] = 2;
    game_step(g, &in);
    GameEnt *c = &g->ents[0x8e], *h = &g->ents[0xb2];
    CHECK(c->yaw == 0 && c->pos[2] > 31000 && fabsf(c->pos[0]) <= 8192 && (h->yaw > 356.9f || h->yaw < 3.1f) && h->pos[2] > 31000 && h->pos[1] >= 2500 && h->pos[1] < 2500 + 512 && h->speed <= 140);
    free(g);

    /* D2: bomber rolls lateral before distance (yaw 0: x = lateral, z = distance before the 200 move) */
    g = mk("Ammo 400 5 10 0\nDaytime\nBombers\nEnd\n", NULL, 5);
    GameEnt *bm = spawn_unit(g, GK_BOMBER, 0x85, 0, 0, 0, 0); bm->state = GU_SPAWN; bm->hp = 4; g->rng = 99;
    unsigned q = 99; q = q * 214013u + 2531011u; q = q * 214013u + 2531011u; int r2 = (q >> 16) & 0x7fff;   /* 1st roll is the altitude */
    q = q * 214013u + 2531011u; int r3 = (q >> 16) & 0x7fff;
    ai_unit(g, bm);
    CHECK(fabsf(bm->pos[0] - ((r2 >> 2) - 4096)) < 0.5f && fabsf(bm->pos[2] - (65000 + 4.0f * r3 - 200)) < 0.5f);
    free(g);
}

/* wave 2a fixes (verify V1..V6, N1, N2): everything through game_step */
static unsigned adv(unsigned r, int n) { while (n--) r = r * 214013u + 2531011u; return r; }
static int roll_n(unsigned seed, int n) { return (int)((adv(seed, n) >> 16) & 0x7fff); }
static int rolls_between(unsigned from, unsigned to) { for (int m = 0; m < 400; m++) if (adv(from, m) == to) return m; return -1; }
static GameWorld *band_world(int cell) {   /* flat 0 map with a wall of `cell` over columns 1200..1299 (x about 9000..11000) */
    static GameWorld w; static ObhMap h, m; free(h.v); free(m.v);
    h.w = h.h = m.w = m.h = 1501; h.v = calloc(1501 * 1501, 1); m.v = calloc(1501 * 1501, 1);
    for (int r = 0; r < 1501; r++) for (int c = 1200; c < 1300; c++) h.v[r * 1501 + c] = (unsigned char)cell;
    w.hmap = h; w.mmap = m; w.have_maps = 1; return &w;
}
static int jet_probe_state(GameWorld *w, float x, float y, float yaw) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", w, 3); GameInput in = { 0 };
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, x, y, 0, 2); j->hp = 4; j->yaw = yaw; j->speed = 160; j->f[2] = y;
    game_step(g, &in); int st = j->state; free(g); return st;
}
static void test_wave2a_fix(void) {
    GameInput in = { 0 };
    /* V1 (derived-2026-11-27 D9/D10): the CH53 spawn tick runs the tail only (3 rolls, no turn-back); the cobra's tail also turns back on the spawn tick (it starts 32000+ out):
       state 3 with three more rolls (sign, goal x, goal z), so it ends the tick in orig 3 and rolls no cruise dice on tick 2 */
    {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nDelay 1\nEnd\n", NULL, 1);
        g->lv.side[4] = 2; GameEnt *e = &g->ents[0x8e];
        game_step(g, &in); unsigned r1 = g->rng;
        CHECK(r1 == adv(1, 3 + 3) && e->state == 3 && e->yaw == 0 && e->tturn == (roll_n(1, 4) > 0x4000 ? 2.0f : -2.0f));
        CHECK(e->vel[0] == (float)(roll_n(1, 5) >> 4) - 1024 && e->vel[2] == (float)(roll_n(1, 6) >> 4) - 1024);
        game_step(g, &in); CHECK(g->rng == r1);   /* state 3 rolls nothing */
        free(g);
        g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nDelay 1\nEnd\n", NULL, 1);
        g->lv.side[5] = 2; e = &g->ents[0xb2];
        game_step(g, &in); r1 = g->rng;
        CHECK(r1 == adv(1, 3) && e->state == 2 && e->yaw == 0 && fabsf(e->pitch + 7) < 1e-4f);   /* pitch = speed * -0.05 on the spawn tick */
        game_step(g, &in);   /* V5: the goal loop is the first state-2 tick: whole tries of 2 rolls, then orig 3 */
        int m = rolls_between(r1, g->rng);
        CHECK(m > 0 && m % 2 == 0 && fabsf(e->f[0]) >= 2500 && fabsf(e->f[1]) >= 2500 && e->state == 3 && e->yaw == 0);
        float gx = (float)((roll_n(1, 4) >> 6) * 40 - 10240); gx += gx > 0 ? 2500 : -2500;
        CHECK(e->f[0] == gx || m > 2);   /* the first try is accepted on flat land: x then z, value set of the original */
        unsigned r2 = g->rng; game_step(g, &in); CHECK(g->rng == r2 && e->yaw == 0);
        free(g);
    }
    /* V2: x lateral sign on sides 1 and 3 (x = sin*dist + cos*lat, z = cos*dist - sin*lat) for jet, cobra and CH53 */
    static const struct { const char *obj; int slot, group, pre; } AU[3] = { { "JET", 0x75, 2, 2 }, { "COBRA", 0x8e, 4, 1 }, { "CH53", 0xb2, 5, 1 } };
    for (int a = 0; a < 3; a++) for (int side = 1; side <= 3; side += 2) {
        unsigned seed = 1; float lat = 0;
        for (; seed < 60; seed++) { lat = (float)(roll_n(seed, AU[a].pre + 1) >> 1) - 8192; if (fabsf(lat) > 2000) break; }
        char txt[96]; snprintf(txt, sizeof txt, "Ammo 400 5 10 0\nDaytime\nObject %s\nDelay 1\nEnd\n", AU[a].obj);
        Game *g = mk(txt, NULL, seed); g->lv.side[AU[a].group] = side; game_step(g, &in);
        const GameEnt *e = &g->ents[AU[a].slot];
        CHECK(fabsf(lat) > 2000 && fabsf((side == 1 ? e->pos[0] : e->pos[2]) + lat) < 1.0f);
        free(g);
    }
    /* V6: turn-back goals are (r>>2) - 4096 on both axes, sign from rand > 0x4000 (rolls 5..7 of the spawn tick with the side set) */
    for (unsigned seed = 1; seed <= 4; seed++) {
        Game *g = jet_level(seed); g->lv.side[2] = 2; game_step(g, &in); const GameEnt *j = &g->ents[0x75];
        int gx = (roll_n(seed, 6) >> 2) - 4096, gz = (roll_n(seed, 7) >> 2) - 4096;
        CHECK(j->state == 3 && j->f[0] == gx && j->f[1] == gz && gx != gz && j->i[0] == (roll_n(seed, 5) > 0x4000 ? 2 : -2));
        free(g);
    }
    /* V3/V4: below speed 30 the cobra wobbles with the phases already advanced this tick (phase 0 would give sin 0); 30 and above: no wobble */
    static const double WD[4] = { 4.1, 6.0, 9.5, 12.2 };
    double sn[4]; for (int i = 0; i < 4; i++) sn[i] = sin(WD[i] * 0.0174532925);
    static const float SPD[4] = { 0, 29.5f, 30, 100 };
    for (int c = 0; c < 4; c++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 7);
        GameEnt *cb = spawn_unit(g, GK_COBRA, 0x8E, 0, 3000, 8000, 2); cb->hp = 8; cb->f[2] = 3000; cb->speed = SPD[c];
        game_step(g, &in);
        float want = c < 2 ? (float)((sn[0] + sn[2]) * 2 / (SPD[c] + 1)) : 0;
        CHECK(cb->state == 2 && fabsf(cb->pos[0] - want) < 1e-4f && (c >= 2 || fabsf(cb->pos[0]) > 0.01f));
        free(g);
    }
    /* N1: without an Aggression line the dice windows stay shut (raw defaults 1/3/3/3), with it they open (tank 320..320+a, jet 500..500+b) */
    for (int line = 0; line < 2; line++) {
        Game *g = mk(line ? "Ammo 400 5 10 0\nAggression 300 300 300 3\nDaytime\nObject TANK\nDelay 90000\nEnd\n" : "Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 11);
        CHECK(g->lv.has_aggression == line);
        GameEnt *t = spawn_unit(g, GK_TANK, 0x25, 0, 0, 5000, 3); t->hp = 5; t->i[3] = 2; t->timer = 0; t->f[0] = 3000; t->f[1] = 3000;
        GameEnt *j = spawn_unit(g, GK_JET, 0x75, 17000, 3000, 0, 2); j->hp = 4; j->speed = 0; j->yaw = 90;
        int tank_aims = 0, jet_returns = 0;
        for (int n = 0; n < 600; n++) {
            if (t->state == 3) { t->speed = 0; }
            if (j->state != 9) { j->state = 2; j->pos[0] = 17000; j->pos[1] = 3000; }
            game_step(g, &in); tank_aims += t->state == 7; jet_returns += j->state == 9;
            if (t->state != 3) t->state = 3;
        }
        CHECK(line ? (tank_aims > 0 && jet_returns > 0) : (tank_aims == 0 && jet_returns == 0));
        free(g);
    }
    /* N2: low-altitude probe (0x40C595): 4000 ahead, nearest cell, pull up (state 14) only when 8*cell + 200 > Y, strictly; Y >= 2240 never probes; off the map the ground is 800 */
    CHECK(jet_probe_state(band_world(225), 14000, 2005, 90) == 2);    /* 8*225 + 200 = 2000 < 2005 */
    CHECK(jet_probe_state(band_world(226), 14000, 2005, 90) == 14);   /* 2008 > 2005 */
    CHECK(jet_probe_state(band_world(255), 14000, 2300, 90) == 2);    /* above 2240: no probe (equivalent for in-map cells: 8*255 + 200 = 2240) */
    CHECK(jet_probe_state(band_world(255), 14000, 2005, 270) == 2);   /* heading away from the wall */
    CHECK(jet_probe_state(band_world(0), 20000, 900, 270) == 14);     /* probe lands off the map: ground 800, 1000 > 900 */
    CHECK(jet_probe_state(band_world(0), 20000, 1100, 270) == 2);
    CHECK(jet_probe_state(band_world(0), 11500, 900, 270) == 14);     /* probe point 15660: just off the map (|x| >= 15000) */
    CHECK(jet_probe_state(band_world(226), 15000, 2005, 90) == 14);   /* the wall is only reached with the full 4000 look-ahead */
    {   /* state 14 pitch-rate model: rate = 0.92 rate + 0.08 target(1), pitch += rate, y += speed * sin(pitch); pitch > 15 or Y > 2200 stops the target; Y > 2200 hands over to state 7 */
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", band_world(226), 3);
        GameEnt *j = spawn_unit(g, GK_JET, 0x75, 14000, 2005, 0, 2); j->hp = 4; j->yaw = 90; j->speed = 160; j->f[2] = 2005;
        game_step(g, &in); CHECK(j->state == 14 && j->pitch == 0);
        float y0 = j->pos[1]; game_step(g, &in); game_step(g, &in);
        CHECK(fabsf(j->pitch - (0.08f + 0.1536f)) < 1e-3f && fabsf(j->pos[1] - y0 - 160 * (sinf(0.08f * 0.0174532925f) + sinf(0.2336f * 0.0174532925f))) < 5e-3f);
        int n = 0; float top = 0; while (j->state == 14 && n++ < 400) { game_step(g, &in); if (j->pitch > top) top = j->pitch; }
        CHECK(j->state == 7 && j->pos[1] > 2200 && j->pos[1] < 2400 && j->tprate == 0 && top > 1);
        j->state = 14; j->pitch = 16; j->prate = 0; j->tprate = 1; j->pos[1] = 2005; float x0 = j->pos[0]; game_step(g, &in);
        CHECK(j->tprate == 0 && j->state == 14 && fabsf(j->pos[0] - x0 + 160 * cosf(16 * 0.0174532925f)) < 0.05f);   /* horizontal step scaled by cos(pitch) */   /* pitch > 15 stops the target rate */
        free(g);
    }
    {   /* states 6, 7, 8 (0x40B34D, 0x40B40D, 0x40B52A) as pure pitch-rate logic */
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
        GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 0, 6); j->hp = 4; j->speed = 100; j->f[2] = 3000;
        j->pitch = 0.3f; game_step(g, &in); CHECK(j->state == 2 && j->pitch == 0);                                  /* inside 0.5: flat, back to cruise */
        j->state = 6; j->pitch = 3; game_step(g, &in); CHECK(j->state == 6 && fabsf(j->pitch - 2.25f) < 1e-4f && j->prate == 0);   /* inside 5: damped, stays */
        j->state = 6; j->pitch = 5.5f; j->prate = 0.4f; j->tprate = -1; game_step(g, &in); CHECK(j->state == 6 && j->pitch > 5.5f);   /* above 5: untouched until the rate brings it in */
        j->state = 7; j->i[0] = 2; j->pos[1] = 3000; j->pitch = 0; j->prate = j->tprate = 0; game_step(g, &in); CHECK(j->state == 7 && j->i[0] == 1);
        j->pos[1] = 2000; j->pitch = 3; game_step(g, &in); CHECK(j->state == 6 && j->tprate == -1);                 /* Y < 2500 ends it next tick; nose up -> rate -1 */
        j->state = 7; j->pos[1] = 2000; j->pitch = -3; j->tprate = 0; game_step(g, &in); CHECK(j->state == 6 && j->tprate == 1);
        j->state = 7; j->pos[1] = 2450; j->i[0] = 9; j->pitch = 1.5f; j->prate = j->tprate = 0; game_step(g, &in); CHECK(j->state == 6 && j->tprate == -1);   /* Y 2450 < 2500; the level-out test is > 1, not > 2 */
        j->state = 7; j->pos[1] = 2450; j->i[0] = 9; j->pitch = -1.5f; j->tprate = 0; game_step(g, &in); CHECK(j->state == 6 && j->tprate == 1);
        j->state = 6; j->pitch = 0.45f; j->prate = j->tprate = 0; game_step(g, &in); CHECK(j->state == 2);
        j->state = 7; j->pitch = 25; j->prate = 0.5f; j->tprate = 1; j->pos[1] = 3000; j->i[0] = 9; game_step(g, &in); CHECK(j->state == 7 && j->prate == 0 && j->tprate == 0);   /* |pitch| > 20 stops the rates */
        j->state = 8; j->f[2] = 2100; j->pos[1] = 2005; j->pitch = 0; j->prate = j->tprate = 0; game_step(g, &in); CHECK(j->state == 6 && j->tprate == 1);   /* pitch <= 0, Y <= goal */
        j->state = 8; j->f[2] = 2000; j->pitch = 0.1f; j->tprate = 0; game_step(g, &in); CHECK(j->state == 6 && j->tprate == -1);   /* pitch > 0, Y >= goal */
        j->state = 8; j->f[2] = 4000; j->pitch = 0.1f; j->tprate = 1; game_step(g, &in); CHECK(j->state == 8 && j->tprate == 1);     /* still climbing to the goal */
        j->state = 8; j->pitch = 11; j->prate = 0.5f; game_step(g, &in); CHECK(j->prate == 0 && j->tprate == 0);                    /* |pitch| > 10 stops the rates */
        free(g);
    }
}

/* wave S1 guards (derived-2026-11-27 D8..D10, SPEC-GAME-053/055/056/088): one assertion per guard the lockstep scenarios do not reach (L32) */
static void test_s1_air(void) {
    /* jets sit at z = 16384 below: 1/16384 is exact in float, so the bearing acos argument is exactly 1 (0x4306D1: |x| = 1 is fine, 1.0000000475 would be NaN as in the original) */
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 16384, 9); j->hp = 4; j->speed = 100;
    /* orig 9: aligning tick makes exactly one discarded roll and hands over to 12 with both rates 0 (0x40B7D9) */
    j->yaw = 0.2f; j->i[0] = 50; j->tturn = 2; g->rng = 77; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16384 : j->pos[2]; ai_unit(g, j);
    CHECK(g->rng == adv(77, 1) && j->state == 12 && j->tturn == 0 && j->prate == 0);
    /* the +-2 target is held from entry: a large error of the other sign does not flip it; inside 32 degrees the current rate is err / 16 */
    j->state = 9; j->yaw = 100; j->tturn = 2; j->f[3] = 0; j->i[0] = 50; g->rng = 77; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16384 : j->pos[2]; ai_unit(g, j);
    CHECK(j->tturn == 2 && fabsf(j->f[3] - 0.08f * 2) < 1e-5f && g->rng == 77);
    j->state = 9; j->yaw = 10; j->f[3] = 0; j->i[0] = 50; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16384 : j->pos[2]; ai_unit(g, j);
    CHECK(fabsf(j->f[3] - (0.92f * (-10 * 0.0625f) + 0.08f * 2)) < 1e-5f);
    j->state = 9; j->yaw = 31.9f; j->i[0] = 50; j->f[3] = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16384 : j->pos[2]; ai_unit(g, j); CHECK(fabsf(j->f[3] - (0.92f * (-31.9f * 0.0625f) + 0.16f)) < 1e-4f);
    j->state = 9; j->yaw = 33; j->i[0] = 50; j->f[3] = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16384 : j->pos[2]; ai_unit(g, j); CHECK(fabsf(j->f[3] - 0.16f) < 1e-5f);   /* outside 32: only the tail pulls toward the target */
    j->state = 9; j->yaw = 100; j->i[0] = 1; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16384 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 2 && j->tturn == 0);          /* timer 0: back to cruise, target 0 */
    /* orig 12: target rate = -|asin(dy/len)| - 0.05; exits: pitch error < 0.5 (strict), len < 6000, y < 1800; the two together give prate 0, target 1.5 */
    j->state = 12; j->pos[0] = 0; j->pos[1] = 4000; j->pos[2] = 16000; j->pitch = 0; j->prate = j->tprate = 0; j->f[3] = 0; j->yaw = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j);
    CHECK(j->state == 12 && fabsf(j->tprate + (0.19606f + 0.05f)) < 2e-3f);   /* asin(3200 / 16319) = 0.19735? */
    j->state = 12; j->pos[1] = 4000; j->pitch = -11.31f + 0.49f; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 13);
    j->state = 12; j->pos[1] = 4000; j->pitch = -11.31f + 0.51f; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 12);
    j->state = 12; j->pos[2] = 4000; j->pitch = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14 && j->tprate == 1.5f);
    j->state = 12; j->pos[2] = 6100; j->pos[1] = 1790; j->pitch = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14 && j->tprate == 1.5f);
    j->state = 12; j->pos[2] = 4000; j->pos[1] = 4000; j->pitch = -3.0f; j->prate = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14);
    { float want = (float)(-asin((double)(800 - 4000) / sqrt(3200.0 * 3200 + 4000.0 * 4000)) * 57.2957795);   /* pitch error inside 0.5 and len < 6000 together */
      j->state = 12; j->pos[2] = 4000; j->pos[1] = 4000; j->pitch = -fabsf(want); j->prate = 0.3f; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14 && j->tprate == 1.5f && fabsf(j->prate - 0.92f * 0) < 0.2f); }
    /* orig 13: fires on an even timer (before the decrement); timeout 1.0; y < 1800 and (pitch < -25 and y < 5000) give 1.5, each half of the pitch gate alone does not */
    j->state = 13; j->pos[1] = 3000; j->pos[2] = 12000; j->pitch = -5; j->prate = j->tprate = 0; j->i[0] = 10; j->cmd = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->cmd == 1 && j->i[0] == 9 && j->state == 13);
    j->cmd = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->cmd == 0 && j->i[0] == 8 && j->state == 13);
    j->i[0] = 1; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14 && j->tprate == 1.0f);
    j->state = 13; j->i[0] = 50; j->pos[1] = 1790; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14 && j->tprate == 1.5f);
    j->state = 13; j->i[0] = 50; j->pos[1] = 3000; j->pitch = -26; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 14 && j->tprate == 1.5f);
    j->state = 13; j->i[0] = 50; j->pos[1] = 6000; j->pitch = -26; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 13);
    j->state = 13; j->i[0] = 50; j->pos[1] = 3000; j->pitch = -24; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 13);
    j->state = 13; j->i[0] = 1; j->pos[1] = 1790; j->pitch = -5; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->tprate == 1.5f);   /* last write wins over the timeout's 1.0 */
    /* orig 14 -> 7 keeps the stale timer; orig 7 on a timer of 0 (after a 13 timeout) lasts one tick whatever Y is */
    j->state = 14; j->pos[1] = 2300; j->i[0] = 5; j->pitch = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 7 && j->i[0] == 5);
    j->state = 7; j->i[0] = 0; j->pos[1] = 3000; j->tturn = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 6);
    j->state = 7; j->i[0] = 5; j->pos[1] = 3000; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 7 && j->i[0] == 4);
    {   /* enemy shots are made after the flight pass: the new bullet is where the post-move pose puts it (about 800 ahead of the jet) and has not flown yet */
        Game *g2 = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
        GameEnt *k = spawn_unit(g2, GK_JET, 0x75, 0, 3000, 12000, 13); k->hp = 4; k->speed = 100; k->i[0] = 10; k->pitch = -5; k->state = 13;
        game_step(g2, &in);
        GameEnt *b = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g2->ents[i].active && g2->ents[i].kind == GK_EBULLET) b = &g2->ents[i];
        CHECK(b && fabsf(hypotf(hypotf(b->pos[0] - k->pos[0], b->pos[1] - k->pos[1]), b->pos[2] - k->pos[2]) - 801.6f) < 3.0f);
        /* a rocket that reaches the ground farther than 400 from the player throws 6 debris particles of 5 rolls each; nearer it makes no roll */
        for (int near = 0; near < 2; near++) {
            GameEnt *r = ent_alloc(g2, GK_EROCKET); r->active = 1; r->pos[0] = near ? 399 : 401; r->pos[1] = 50; r->pos[2] = 0; r->i[0] = 100; r->f[0] = 300;
            k->hold = 1; unsigned before = g2->rng; game_step(g2, &in);
            CHECK(rolls_between(before, g2->rng) == (near ? 0 : 30));
        }
        {   /* the 30 particle rolls come before the soldier loop of the blast (0x41BEA4 then 0x41C01C): a soldier in range gets the 31st roll */
            GameEnt *sd = spawn_soldier(g2, 700, 0, 0, SO_IDLE, -1); sd->hold = 1;
            GameEnt *r = ent_alloc(g2, GK_EROCKET); r->active = 1; r->pos[0] = 600; r->pos[1] = 50; r->pos[2] = 0; r->i[0] = 100; r->f[0] = 300;
            unsigned before = g2->rng; game_step(g2, &in);
            CHECK(sd->state == SO_BLAST && fabsf(sd->vel[1] - (20 + roll_n(before, 31) * 0.0005f)) < 1e-4f);
        }
        free(g2);
        g2 = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", band_world(7), 3);
        CHECK(game_ground_cell(g2, 40000, 40000) == 0 && game_ground_cell(g2, -40000, -40000) == 0 && game_ground_cell(g2, 10000, 0) == 56);   /* clamped to the edge cell; the wall columns read 8 * 7 */
        free(g2);
    }
    /* entry to 9: the sign is taken once from the heading error to the origin (0 counts as positive) and the probe zeroes the turn target */
    for (int side = 0; side < 2; side++) {
        Game *g2 = mk("Ammo 400 5 10 0\nAggression 1 300 3 3\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 11);
        GameEnt *k = spawn_unit(g2, GK_JET, 0x75, 17000, 3000, 0, 2); k->hp = 4; k->speed = 0;
        for (int n = 0; n < 4000 && k->state != 9; n++) { k->state = 2; k->pos[0] = 17000; k->pos[2] = 0; k->yaw = side ? 100.0f : 80.0f; k->tturn = 0; ai_unit(g2, k); }
        CHECK(k->state == 9 && k->tturn == (side ? -2.0f : 2.0f));   /* bearing to the origin is 90: error -10 / +10 */
        free(g2);
    }
    {
        Game *g2 = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", band_world(226), 3);
        GameEnt *k = spawn_unit(g2, GK_JET, 0x75, 14000, 2005, 0, 2); k->hp = 4; k->yaw = 90; k->speed = 160; k->f[2] = 2005; k->tturn = 2;
        ai_unit(g2, k); CHECK(k->state == 14 && k->tturn == 0 && k->tprate == 1.0f);
        free(g2);
    }
    free(g);

    /* cobra: turn-back is a tail check after the move, only in orig 2, strict > 20000 on x then z; orig 3 -> 4 at dot > 0.98; orig 4 -> 2 needs both axes < 20000 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    GameEnt *c = spawn_unit(g, GK_COBRA, 0x8E, 20000, 1500, 0, 2); c->hp = 8; c->speed = 0; c->f[2] = 1500;
    c->timer = 0; g->rng = 5; ai_unit(g, c); CHECK(c->state == 2 || c->state == 5 || c->state == 6 || c->state == 9 || c->state == 11);   /* x == 20000 is not outside */
    c->state = 2; c->pos[0] = 20000.5f; c->pos[2] = 0; g->rng = 5; ai_unit(g, c); CHECK(c->state == 3);
    c->state = 2; c->pos[0] = 0; c->pos[2] = -20000.5f; ai_unit(g, c); CHECK(c->state == 3);
    c->state = 2; c->pos[0] = -20000.5f; c->pos[2] = 0; ai_unit(g, c); CHECK(c->state == 3);
    c->state = 3; c->pos[0] = 25000; c->pos[2] = 0; c->vel[0] = 0; c->vel[2] = 0; c->yaw = 270; c->tturn = 2; ai_unit(g, c); CHECK(c->state == 3);   /* heading away: dot -1 */
    c->state = 3; c->pos[0] = 25000; c->pos[2] = 0; c->yaw = 90; c->tturn = 2; ai_unit(g, c); CHECK(c->state == 4 && c->tturn == 0);                       /* nose at the goal: dot 1 */
    c->state = 3; c->pos[0] = 25000; c->pos[2] = 0; c->yaw = 90 - 11.5f; c->tturn = 2; ai_unit(g, c); CHECK(c->state == 3);   /* cos(11.5) = 0.97992 < 0.98 */
    c->state = 3; c->pos[0] = 25000; c->pos[2] = 0; c->yaw = 90 - 11.4f; c->tturn = 2; ai_unit(g, c); CHECK(c->state == 4);   /* cos(11.4) = 0.98026 */
    c->state = 4; c->pos[0] = 20000; c->pos[2] = 0; c->speed = 0; ai_unit(g, c); CHECK(c->state == 4);
    c->state = 4; c->pos[0] = 19999; c->pos[2] = 20000; ai_unit(g, c); CHECK(c->state == 4);
    c->state = 4; c->pos[0] = 19999; c->pos[2] = 19999; ai_unit(g, c); CHECK(c->state == 2);
    /* roll = (yaw - old yaw) * speed * 0.215; height moves only through vy along the nose; orig 6 lasts one tick and zeroes the target */
    c->state = 2; c->pos[0] = 0; c->pos[2] = 0; c->yaw = 0; c->speed = 100; c->f[3] = 0; c->tturn = 2; c->timer = 0; c->vy = 0; c->vyt = 0; c->prate = c->tprate = 0; c->accel = 0;
    { unsigned sv = g->rng; int r = roll_n(sv, 1) >> 7; if (r == 20 || r == 30 || (r >= 40 && r <= 53)) g->rng++; }   /* keep the cruise dice quiet for the first check */
    c->state = 5; c->timer = 99; ai_unit(g, c);
    CHECK(fabsf(c->roll - 0.1f * 100 * 0.215f) < 1e-3f && fabsf(c->pitch + 5) < 1e-3f);
    c->state = 5; c->vy = 0; c->vyt = 10; c->tturn = 0; c->timer = 99; c->pos[1] = 1500; ai_unit(g, c); CHECK(fabsf(c->vy - 1) < 1e-4f);   /* vy = 0.9 vy + 0.1 vyt */
    c->state = 6; c->vyt = 1; c->vy = 0; c->pos[1] = 1500; ai_unit(g, c); CHECK(c->state == 2 && c->vyt == 0 && fabsf(c->vy) < 1e-6f);
    c->state = 5; c->vy = 10; c->vyt = 0; c->tturn = 0; c->timer = 99; c->pos[1] = 1500; ai_unit(g, c);
    CHECK(fabsf(c->vy - 9) < 1e-4f && fabsf(c->pos[1] - (1500 + sinf(c->pitch * 0.0174532925f) * 9)) < 1e-2f);
    free(g);

    /* CH53 orig 3: strict box on both axes; orig 4: either axis within 4800 (strict) fires, turn target -2 (local 0 -> NaN bearing), timer 1 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    GameEnt *h = spawn_unit(g, GK_CH53, 0xB2, 20000, 2500, 0, 3); h->hp = 8; h->speed = 140; h->f[0] = 5000; h->f[1] = 5000;
    ai_unit(g, h); CHECK(h->state == 3);
    h->pos[0] = 19999; h->pos[2] = 20000; ai_unit(g, h); CHECK(h->state == 3);
    h->pos[0] = 19999; h->pos[2] = 19999; ai_unit(g, h); CHECK(h->state == 4);
    h->pos[0] = -9800; h->pos[2] = -20000; h->f[0] = -5000; h->f[1] = 10000; ai_unit(g, h); CHECK(h->state == 4);   /* |gx - x| = 4800: not strictly inside */
    h->pos[0] = -9799; ai_unit(g, h); CHECK(h->state == 5 && h->tturn == -2 && h->timer == 1);
    h->state = 4; h->pos[0] = -15000; h->pos[2] = 5300; h->f[0] = 5000; h->f[1] = 9000; ai_unit(g, h); CHECK(h->state == 5);   /* z alone fires */
    h->state = 4; h->pos[0] = 15000; h->pos[2] = 5300; h->f[0] = -5000; h->f[1] = 9000; h->yaw = 0; h->tturn = 0; ai_unit(g, h); CHECK(h->state == 5 && h->tturn == -2);   /* error +100 degrees, still -2 (local 0) */
    /* wobble gate: speed < 30 and not orig 7..9; orig 10 wobbles (speed 0), orig 8 does not; the vertical speed law vy = 0.9 vy + vyt */
    for (int st = 7; st <= 10; st++) {
        h->state = st; h->speed = 0; h->pos[0] = 0; h->pos[1] = 1000; h->pos[2] = 0; h->pitch = 0; h->vy = 0; h->vyt = 0; h->accel = 0; h->timer = 50; h->ramp = 10; h->tturn = 0; h->f[3] = 0; h->prate = h->tprate = 0;
        g->wob[0] = 10; g->wob[1] = 100; g->wob[2] = 200; g->wob[3] = 300;
        ai_unit(g, h);
        CHECK((st >= 7 && st <= 9) ? (h->pos[0] == 0 && h->pitch == 0) : (h->pos[0] != 0 && h->pitch != 0));
    }
    h->state = 10; h->pos[1] = 1000; h->vy = 0; h->vyt = 1; h->speed = 100; h->pitch = 0; ai_unit(g, h); float y1 = h->pos[1]; CHECK(fabsf(y1 - 1001) < 1e-3f && fabsf(h->vy - 1) < 1e-4f);
    ai_unit(g, h); CHECK(fabsf(h->vy - 1.9f) < 1e-4f && fabsf(h->pos[1] - y1 - 1.9f) < 1e-3f);
    /* a shot-down CH53 below speed 30 keeps wobbling (orig 13/14 run the tail) */
    for (int k = 0; k < 2; k++) {
        GameEnt *d = spawn_unit(g, GK_CH53, 0xB3, 0, 3000, 0, GU_DEAD_FALL); d->hp = 1; d->speed = k ? 100 : 5; d->pitch = 0; g->wob[0] = 10; g->wob[1] = 100; g->wob[2] = 200; g->wob[3] = 300;
        g->rng = 9; ai_unit(g, d); h->vel[0] = d->pitch; if (k == 0) h->vel[1] = d->pitch; else h->vel[2] = d->pitch;
    }
    CHECK(h->vel[1] != h->vel[2]);
    free(g);

    /* comfort: an APC in its goal turn (timer 1) is not sent to the aim cycle by ground_min, which would overwrite the timer */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3); g->ground_min = 3000;
    GameEnt *a = spawn_unit(g, GK_APC2, 0x4D, 0, 0, 2000, 4); a->hp = 5; a->f[3] = 24; a->f[0] = 5000; a->f[1] = 5000; a->i[3] = 2; a->i[1] = 500; a->speed = 10;
    ai_unit(g, a); CHECK(a->state == 4 || a->state == 5);   /* orig 4 / 5 (goal turn, wait for the box) finish first */
    a->state = 3; ai_unit(g, a); CHECK(a->state == 7);   /* orig 3, carrying: the comfort stop applies (orig 7, halt) */
    free(g);
}

/* wave S1 verifier round (V2/V3): the remaining numeric guards of the jet, cobra and CH53 bodies, each pinned on both sides of its value */
static Game *flat_game(void) { return mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3); }
static void test_s1_air2(void) {
    Game *g = flat_game();
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 16384, 9); j->hp = 4; j->speed = 100;
    j->yaw = 32.5f; j->tturn = 2; j->i[0] = 50; j->f[3] = 0; ai_unit(g, j); CHECK(fabsf(j->f[3] - 0.16f) < 1e-5f);   /* |err| 32.5: outside 32, no err/16 step */
    j->state = 13; j->i[0] = 50; j->pos[1] = 5500; j->pitch = -26; ai_unit(g, j); CHECK(j->state == 13);            /* y < 5000 is the bound, not 6000 */
    j->state = 13; j->i[0] = 50; j->pos[1] = 4990; j->pitch = -26; ai_unit(g, j); CHECK(j->state == 14);
    j->state = 7; j->i[0] = 9; j->pos[0] = 0; j->pos[1] = 3000; j->pos[2] = 16000; j->yaw = 179.95f; j->f[3] = 0.5f; j->tturn = 0; j->pitch = 0; j->prate = j->tprate = 0;
    ai_unit(g, j); CHECK(j->yaw < -179 && j->yaw > -180);                                                          /* wrap just above 180 */
    free(g);

    g = flat_game();
    GameEnt *c = spawn_unit(g, GK_COBRA, 0x8E, 0, 1500, 5000, 5); c->hp = 8; c->speed = 100; c->timer = 99;
    c->prate = 22.37f; c->tprate = 25; ai_unit(g, c); CHECK(c->tprate == 0);                                      /* smoothed 22.5 > 22 (a 23 bound would keep 25) */
    c->state = 5; c->timer = 99; c->prate = 21.0f; c->tprate = 25; ai_unit(g, c); CHECK(c->tprate == 25);        /* 21.2 stays */
    c->state = 9; c->yaw = 90; c->timer = 99; c->prate = 22.37f; c->tprate = 25; ai_unit(g, c); CHECK(c->state == 9 && c->tprate == 25); c->state = 10; c->timer = 99; c->prate = 22.37f; c->tprate = 25; ai_unit(g, c); CHECK(c->tprate == 25); c->yaw = 0;   /* no zeroing in 9 and 0xA */
    c->state = 5; c->timer = 99; c->speed = 139; c->accel = 2; ai_unit(g, c); CHECK(c->speed == 140 && c->accel == 0);   /* clamp zeroes the change */
    c->speed = 100; c->accel = 0;
    for (int yy = 0; yy < 3; yy++) {   /* R == 30: vertical target is +1 when the new goal height is above the unit, else -1 */
        static const float Y[3] = { 1000, 3000, 1500 };
        int got = 0;
        for (unsigned sd = 1; sd < 20000 && !got; sd++) {
            c->state = 2; c->pos[0] = 0; c->pos[1] = Y[yy]; c->pos[2] = 5000; c->speed = 100; c->vyt = 0; c->timer = 0; g->rng = sd; ai_unit(g, c);
            if (c->state == 6) { got = 1; CHECK(c->vyt == (c->f[2] > Y[yy] ? 1.0f : -1.0f) && c->f[2] >= 1000 && c->f[2] < 2024); if (yy == 0) CHECK(c->vyt == 1); if (yy == 1) CHECK(c->vyt == -1); }
        }
        CHECK(got);
    }
    /* gun run entry (R in 40..window, zone, speed >= 130): goal = origin, turn target +-2, pitch-rate target 25, change -2; aligned -> hold with timer (rand>>9) + 60 */
    free(g); g = mk("Ammo 400 5 10 0\nAggression 1 3 300 3\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    c = spawn_unit(g, GK_COBRA, 0x8E, 8000, 1500, -6000, 2); c->hp = 8; c->speed = 140;
    { int got = 0; for (unsigned sd = 1; sd < 20000 && !got; sd++) { c->state = 2; c->pos[0] = 8000; c->pos[2] = -6000; c->speed = 140; c->tturn = 0; c->accel = 0; c->tprate = 0; c->timer = 0; g->rng = sd; ai_unit(g, c);
        if (c->state == 11) { got = 1; CHECK(c->accel == -2 && c->tprate > 24 && fabsf(c->tturn) == 2 && c->vel[0] == 0 && c->vel[2] == 0); } } CHECK(got); }
    c->state = 11; c->pos[0] = 0; c->pos[1] = 1500; c->pos[2] = 5000; c->yaw = 0.2f; c->vel[0] = c->vel[2] = 0; g->rng = 1234; ai_unit(g, c);
    CHECK(c->state == 12 && c->timer == (roll_n(1234, 1) >> 9) + 60);
    /* end of the burst: change +2, pitch-rate target -25 held, timer 60, state 8 */
    c->state = 13; c->timer = 1; c->accel = 0; c->tprate = 0; ai_unit(g, c); CHECK(c->state == 8 && c->timer == 60 && c->accel == 2 && c->tprate == -25);
    /* the first rocket of a volley is on +105 * our c0 (orig -105 * Col 0), the second on -105 */
    c->yaw = 0; c->pitch = 0; c->roll = 0; c->i[1] = 0; c->cmd = 2; c->pos[0] = 0; c->pos[1] = 1500; c->pos[2] = 0;
    for (int k = 0; k < 2; k++) {
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_EROCKET) g->ents[i].kind = GK_NONE;
        c->cmd = 2; enemy_fire(g);
        GameEnt *r = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) r = &g->ents[i];
        CHECK(r && fabsf(r->pos[0] - (k ? -105.0f : 105.0f)) < 0.01f);
    }
    free(g);

    /* CH53: descent block inside 4830 of the goal, heights above the nearest cell (100 on flat land), chase 0.125, roll, ramp close, climb out */
    g = flat_game();
    GameEnt *h = spawn_unit(g, GK_CH53, 0xB2, 0, 3000, 0, 5); h->hp = 8; h->f[0] = 4829; h->f[1] = 0; h->speed = 140; h->timer = 1;
    ai_unit(g, h); CHECK(h->accel == -2 || h->speed == 138);   /* d = 4829 < 4830: brake, nose up, sink once */
    CHECK(h->timer == 0 && h->tprate > 24 && fabsf(h->vyt + 2.3f) < 1e-5f);
    h->state = 5; h->timer = 1; h->pos[0] = 0; h->pos[1] = 3000; h->f[0] = 4831; h->accel = 0; h->tprate = 0; h->vyt = 0; ai_unit(g, h); CHECK(h->timer == 1 && h->vyt == 0);   /* 4831: nothing */
    h->state = 5; h->timer = 0; h->pos[0] = 0; h->pos[1] = 799; h->f[0] = 4000; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 6 && h->vyt == -0.25f && h->tturn == 0);   /* h = 699 < 700 */
    h->state = 5; h->pos[0] = 0; h->pos[1] = 800; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 5);                                              /* h = 700: not */
    h->state = 6; h->pos[0] = 0; h->pos[1] = 437; h->f[0] = 4000; h->speed = 100; ai_unit(g, h); CHECK(h->state == 7 && h->timer == 90 && h->speed == 0 && h->pos[1] == 438 && h->vy == 0);   /* h = 337 < 338 */
    h->state = 6; h->pos[0] = 0; h->pos[1] = 438; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 6 && h->vyt == -0.25f);                         /* 338 .. 700: only the slow sink */
    h->state = 6; h->pos[0] = 0; h->pos[1] = 900; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 6 && h->vyt == 0);
    /* outside the 15000 box the ground is 0 and the height test still runs: y 750 is not below 700 (a cell height of 100 would say it is) */
    h->state = 5; h->pos[0] = 16000; h->pos[1] = 750; h->pos[2] = 0; h->f[0] = 17000; h->f[1] = 0; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 5);
    h->state = 5; h->pos[0] = 16000; h->pos[1] = 690; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 6);
    /* turn rate chases err/16 by at most 0.125 per tick, written straight when within 0.125 */
    h->state = 5; h->pos[0] = 0; h->pos[1] = 3000; h->pos[2] = 10000; h->f[0] = h->f[1] = 0; h->yaw = 20; h->f[3] = 0; h->tturn = 0; h->speed = 140; h->prate = h->tprate = 0; ai_unit(g, h);
    CHECK(fabsf(h->f[3] - 0.95f * -0.125f) < 1e-5f && fabsf(h->roll - h->f[3] * 30) < 1e-4f);                                                  /* err -20: want -1.25, step -0.125; roll = dyaw * 30 */
    h->state = 5; h->pos[0] = 0; h->pos[2] = 10000; h->yaw = 20; h->f[3] = -1.2f; ai_unit(g, h); CHECK(fabsf(h->f[3] - 0.95f * -1.25f) < 1e-5f);
    h->state = 5; h->pos[0] = 0; h->pos[2] = 10000; h->yaw = 33; h->f[3] = 0; ai_unit(g, h); CHECK(fabsf(h->f[3]) < 1e-6f);                  /* |err| 33: untouched */
    /* orig 9: ramp closes (-2 per tick), at 0 the vertical target is +1 */
    h->state = 9; h->ramp = 2; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 10 && h->vyt == 1);
    h->state = 9; h->ramp = 4; h->vyt = 0; ai_unit(g, h); CHECK(h->state == 9 && h->ramp == 2);
    /* orig 10: above 1500 turn target +-1 by the sign of yaw (> 0 gives -1), change +2, pitch-rate target -25 */
    for (int k = 0; k < 4; k++) {
        static const float YW[3] = { 10, -10, 0 };
        h->state = 10; h->pos[1] = k == 3 ? 1500 : 1501; h->yaw = k == 3 ? 10 : YW[k]; h->tturn = 0; h->accel = 0; h->tprate = 0; h->speed = 0; h->f[3] = 0; ai_unit(g, h);
        if (k == 3) CHECK(h->state == 10 && h->accel == 0);
        else CHECK(h->state == 11 && h->tturn == (k == 0 ? -1.0f : 1.0f) && h->accel == 2 && h->tprate == -25);
    }
    h->state = 11; h->pos[1] = 4000; h->tturn = 1; h->vyt = 1; ai_unit(g, h); CHECK(h->state == 11);
    h->state = 11; h->pos[1] = 4001; h->tturn = 1; h->vyt = 1; ai_unit(g, h); CHECK(h->state == 12 && h->tturn == 0 && h->vyt == 0);
    free(g);
}

/* wave 2b D1: vehicle placement = mean of four corner samples (+-100 side, +-150 ahead), pitch/roll from the corner pairs (0x414344).
   Predictions from the dossier (real heightmap; skipped without assets). A wreck keeps the align call and has speed 0, so the pose is the placement alone. */
static GameEnt *wave2b_unit(Game *g, int kind, int slot, float x, float z, float yaw) {
    GameEnt *e = spawn_unit(g, kind, slot, x, 0, z, 3); e->hp = 5; e->yaw = yaw; e->i[1] = 500; e->i[3] = 2; e->accel = 0.5f; return e;   /* orig 3: drive */
}
static Game *wave2b_game(unsigned seed) { return mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, seed); }
static unsigned wave2b_seed(int lo, int n) {   /* first seed whose first roll (>>6) is one of lo..lo+n-1 */
    unsigned s = 1; while (s < 100000) { int r = roll_n(s, 1) >> 6; if (r >= lo && r < lo + n) return s; s++; } return 0;
}
static unsigned wave2b_quiet(int lo) {      /* first seed whose first roll is no wander value (lo, lo+1) and no aim value (>= 320) */
    unsigned s = 1; while (roll_n(s, 1) >> 6 >= 300) s++; (void)lo; return s;
}
static float heading_deg(float dx, float dz) { return (float)(atan2(-dx, -dz) * 57.29577951308232); }
static float wrap_deg(float a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static int c130_stock(const Game *g) { const int *st = g->c130_left[0]; return st[0] + st[1] + st[2] + st[3] + st[4]; }

static void test_wave2b(void) {
    GameInput in = { 0 };
    {   /* D1: vehicle placement = mean of four corner samples (+-100 side, +-150 ahead), pitch/roll from the corner pairs (0x414344).
           Rows 1-2 are TRACE values (derived-2026-11-26 table rows 1-2, measured in the original); rows 3-5 are the dossier's own model output (not measured).
           Real heightmap, skipped without assets. A wreck keeps the align call and has speed 0, so the pose is the placement alone. */
        GameWorld w; game_world_load(&w);
        if (w.have_maps) {
            static const struct { float x, z, yaw, y, pitch, roll; } P[5] = {
                { 6416, -9012, 180, 230.32f, -0.611f, -7.790f }, { -4594, -8080, 180, 175.20f, -6.466f, 9.982f }, { 0, 0, 0, 604.00f, 0.000f, 2.291f },
                { 3000, -6000, 90, 106.00f, -0.764f, 1.146f }, { 12000, 12000, 270, 1204.00f, 10.574f, 2.291f } };
            for (int i = 0; i < 5; i++) for (int k = 0; k < 2; k++) {
                Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", &w, 3);
                GameEnt *t = spawn_unit(g, k ? GK_APC1 : GK_TANK, k ? 0x49 : 0x25, P[i].x, 0, P[i].z, GU_WRECK); t->hp = 5; t->yaw = P[i].yaw; t->speed = 0;
                game_step(g, &in);
                CHECK(fabsf(t->pos[1] - P[i].y) < 0.02f && fabsf(t->pitch - P[i].pitch) < 0.01f && fabsf(t->roll - P[i].roll) < 0.01f);
                free(g);
            }
        } else printf("wave 2b: no heightmap, skipping the placement predictions\n");
        game_world_free(&w);
    }
    /* D6: a wander roll draws the rate (r>>11) - 7.5 BEFORE the timer 30 + (r>>9) (tank 0x40554E, APC 0x406B9B), the new rate already drives that tick's
       tail, the timer counts T ticks of target and the tick whose timer reaches 0 sets the target back to 0 (0x407122) */
    for (int k = 0; k < 2; k++) {
        unsigned seed = wave2b_seed(k ? 320 : 310, 2); CHECK(seed > 0);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, k ? GK_APC1 : GK_TANK, k ? 0x49 : 0x25, 0, 5000, 180); e->speed = 10;
        game_step(g, &in);
        float tgt = (float)(roll_n(seed, 2) >> 11) - 7.5f; int T = 30 + (roll_n(seed, 3) >> 9);
        CHECK(e->f[3] == tgt && e->state == 6 && e->timer == T && g->rng == adv(seed, 3) && fabsf(e->f[2] - 0.1f * tgt) < 1e-5f);
        CHECK(fabsf(wrap_deg(e->yaw - 180 - e->f[2] * 10 * 0.0035f)) < 1e-4f);   /* the tail turns by the speed from before this tick's acceleration (10, not 10.5) */
        float r = e->f[2]; for (int n = 1; n <= T; n++) { game_step(g, &in); r = 0.9f * r + (n < T ? 0.1f * tgt : 0); }
        CHECK(e->state == 3 && e->f[3] == 0 && fabsf(e->f[2] - r) < 1e-3f && g->rng == adv(seed, 3));   /* no dice while it turns, target back to 0 on the last tick */
        free(g);
    }
    {   /* D6 / S2: neither APC nor tank steers toward the player or a goal while driving: with no wander roll the heading stays put (SPEC-GAME-097 b; the port used to steer
           the tank proportionally toward its goal) */
        for (int k = 0; k < 2; k++) {
            unsigned seed = 1; Game *g = NULL; GameEnt *e = NULL;
            for (; seed < 60; seed++) {
                free(g); g = wave2b_game(seed); e = wave2b_unit(g, k ? GK_TANK : GK_APC2, k ? 0x25 : 0x4D, 0, 5000, 150); e->f[0] = 3000; e->f[1] = 3000;
                for (int t = 0; t < 12; t++) game_step(g, &in);
                if (e->state == 3) break;
            }
            CHECK(seed < 60 && fabsf(e->yaw - 150) < 1e-3f && e->f[2] == 0 && e->f[3] == 0 && e->f[0] == 3000);
            free(g);
        }
    }
    {   /* D6: an APC outside +-10000 (position at the start of the tick) rolls one dice value, a new goal (two rolls) and turns at full rate (+-24, the sign of the
           heading error) that same tick; it makes no other roll until heading . goal > 0.99, then waits (original state 5) until |x| < 10000 and z < 10000 */
        unsigned seed = wave2b_quiet(320);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_APC1, 0x49, 10500, 0, 270);
        game_step(g, &in);
        float gx = (float)(roll_n(seed, 2) >> 3) - 2048, gz = (float)(roll_n(seed, 3) >> 3) - 2048;
        float sg = wrap_deg(heading_deg(gx - 10500, gz) - 270) < 0 ? -24.0f : 24.0f;
        CHECK(e->f[0] == gx && e->f[1] == gz && e->f[3] == sg && e->state == 4 && g->rng == adv(seed, 3) && fabsf(e->f[2] - 0.1f * sg) < 1e-5f && e->i[1] == 500);
        int turned = 0, waited = 0, back = 0;
        for (int t = 0; t < 900 && !back; t++) {
            int ph = e->state; unsigned r0 = g->rng; float f2 = e->f[2], tg = e->f[3];
            float cs = cosf(wrap_deg(heading_deg(e->f[0] - e->pos[0], e->f[1] - e->pos[2]) - e->yaw) * 0.0174532925f);   /* heading . goal at the start of the tick */
            game_step(g, &in);
            if (ph == 4 || ph == 5) CHECK(g->rng == r0 && e->i[1] == 500);   /* the goal turn and the wait roll nothing and spend no lifetime */
            if (ph == 4) CHECK((e->state == 5) == (cs > 0.99f));            /* the turn ends on the first tick whose heading . goal > 0.99 */
            if (ph == 4) CHECK(fabsf(e->f[2] - (0.9f * f2 + (cs > 0.99f ? 0 : 0.1f * tg))) < 1e-4f);   /* the tick that ends the turn already uses target 0 */
            turned += ph == 4; waited += ph == 5; back = e->state == 3;
        }
        CHECK(turned > 0 && waited > 0 && back);
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 10015, 0, 90); e->speed = 20; game_step(g, &in);
        CHECK(e->state == 4 && e->pos[0] < 10000);                                  /* out at the start of the tick although the move brings it inside */
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 9995, 0, 270); e->speed = 20; game_step(g, &in);
        CHECK(e->state == 3 && e->pos[0] > 10000);                                  /* inside at the start: no exit although the move leaves the box */
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 0, 0, 0);
        e->state = 5; e->pos[0] = 0; e->pos[2] = -10500; game_step(g, &in); CHECK(e->state == 3);   /* the original tests z without fabs: z = -10500 ends the wait */
        e->state = 5; e->pos[0] = 10500; e->pos[2] = 0; game_step(g, &in); CHECK(e->state == 5);
        free(g);
    }
    {   /* D6: a carrying APC rolls its dice before the halt test (the halting tick still makes the roll) and tests the position from the START of the tick:
           2810 from the origin at speed 20 is not yet inside 2800, the next tick halts */
        unsigned seed = wave2b_quiet(320);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_APC1, 0x49, 0, 2810, 0); e->speed = 20;
        game_step(g, &in); CHECK(e->state == 3 && g->rng == adv(seed, 1));
        game_step(g, &in); CHECK(e->state == 7 && g->rng == adv(seed, 2) && e->i[1] == 498);   /* orig 7: halt */
        free(g);
    }
    {   /* D5: C130 drops (0x409809, 0x4099F3). Flying -x from 5140 at 140: the box test is strict and on the position BEFORE the move (5000.0 does not arm), the
           drop comes the tick after arming, one roll per drop, then every 8 ticks; the soldier hangs at (x, y - 300, z) of the pre-move plane with no roll */
        for (int far = 0; far < 2; far++) {
            Game *g = wave2b_game(9); g->lv.c130[0].far_flag = far;
            GameEnt *c = spawn_unit(g, GK_C130, 0xD2, far ? 9140.0f : 5140.0f, 4000, 0, 2); c->hp = 8; c->speed = 140; c->yaw = 90; c->i[1] = 1;
            g->c130_left[0][4] = 20; g->c130_left[0][0] = g->c130_left[0][1] = g->c130_left[0][2] = g->c130_left[0][3] = 0;
            int drops[3] = { 0, 0, 0 }, nd = 0, armed = 0;
            for (int t = 1; t <= 14; t++) {
                float px = c->pos[0], py = c->pos[1], pz = c->pos[2]; unsigned r0 = g->rng; int before = c130_stock(g);
                game_step(g, &in);
                if (c->i[0] && !armed) armed = t;
                int dropped = before - c130_stock(g);
                CHECK(dropped == 0 || (dropped == 1 && rolls_between(r0, g->rng) == 1));
                CHECK(dropped || g->rng == r0);
                if (dropped && nd < 3) {
                    drops[nd++] = t;
                    const GameEnt *so = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_SOLDIER) so = &g->ents[i];
                    CHECK(so && fabsf(so->pos[2] - pz) < 1e-3f && fabsf(so->pos[1] - (py - 300)) < 11.0f && fabsf(so->pos[0] - px) < 150);
                }
            }
            CHECK(armed == 3 && drops[0] == 4 && drops[1] == 12);   /* tick 2 sees x = 5000 (not < box), armed on tick 3, first drop on tick 4, next 8 ticks later */
            free(g);
        }
        /* a plane inside 800 of the player arms but waits: the unclamped timer lets the first tick with d > 800 drop at once */
        Game *g = wave2b_game(9); GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 700, 4000, 0, 2); c->hp = 8; c->speed = 140; c->yaw = 90; c->i[1] = 1;
        g->c130_left[0][4] = 20; int first = 0;
        for (int t = 1; t <= 20 && !first; t++) { float px = c->pos[0]; game_step(g, &in); if (c130_stock(g) < 20) { first = t; CHECK(fabsf(px) > 800); } }
        CHECK(first == 12);   /* pre-move x = 700 - 140 (t - 1): -840 on tick 12 is the first beyond 800 */
        free(g);
        /* an empty rolled stock falls back troops, h, a, p, m; nothing left: no drop, troops2 becomes troops1 and the plane stops dropping (state 4) */
        for (int c2 = 0; c2 < 4; c2++) {
            unsigned seed = 1; int want = 2;   /* roll k = 2 (pdrop), which is empty in every case */
            while (c2 == 3 ? (roll_n(seed, 1) >> 12) < 5 : (roll_n(seed, 1) >> 12) != want) seed++;   /* case 3: a roll of 5..7 is capped at 4 (troops) */
            g = wave2b_game(seed); c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 3000, 2); c->hp = 8; c->speed = 0; c->yaw = 90; c->i[0] = 1; c->timer = 1; c->i[1] = 1;
            int *st = g->c130_left[0]; for (int i = 0; i < 6; i++) st[i] = 0;
            if (c2 == 0) { st[4] = 1; st[0] = 1; st[1] = 1; st[3] = 1; }            /* troops first */
            if (c2 == 1) { st[1] = 1; st[3] = 1; }                                  /* then a (index 1) before m */
            if (c2 == 2) { st[5] = 3; }                                             /* all empty: wave 2 moves up */
            if (c2 == 3) { for (int i = 0; i < 5; i++) st[i] = 1; }
            game_step(g, &in);
            CHECK(g->rng == adv(seed, 1));
            if (c2 == 0) CHECK(st[4] == 0 && st[0] == 1 && st[1] == 1 && st[3] == 1);
            if (c2 == 1) CHECK(st[1] == 0 && st[3] == 1);
            if (c2 == 3) CHECK(st[4] == 0 && st[0] == 1 && st[1] == 1 && st[2] == 1 && st[3] == 1);
            if (c2 == 2) CHECK(st[4] == 3 && st[5] == 0 && c->i[0] == 2 && c130_stock(g) == 3);
            if (c2 == 2) { for (int t = 0; t < 12; t++) game_step(g, &in); CHECK(st[4] == 3);   /* state 4: no more drops this pass */ }
            free(g);
        }
    }
    {   /* SPEC-ENGINE-100: twin barrels 30, 60, 45, 30, 15, 0 from the shot, left first, right 3 ticks later; pistol pitch / bolt start one tick after the shot */
        static const float B[8] = { 30, 60, 45, 30, 15, 0, 0, 0 }, P[6] = { 0, 2, 3, 2, 0, 0 }, Z[6] = { 0, 8, 12, 8, 0, 0 };
        Game *g = wave2b_game(5); g->weapon = 0; g->lv.altgun = 0; g->gun_phase = 0; g->bullets = 50; GameInput fire = { 0 }; fire.fire = 1; float k[4];
        for (int t = 0; t < 8; t++) { game_step(g, t < 4 ? &fire : &in); game_gun_kick(g, k); CHECK(k[0] == B[t] && k[1] == (t < 3 ? 0 : B[t - 3])); }
        g->weapon = 2; g->gun_phase = 0; g->clip = 5; g->pistol_held = 0;
        for (int t = 0; t < 6; t++) { game_step(g, &fire); game_gun_kick(g, k); CHECK(k[2] == P[t] && k[3] == Z[t]);
            if (!t) { const GameEvent *m = NULL; for (int i = 0; i < g->n_events; i++) if (g->events[i].type == EV_FX_MUZZLE) m = &g->events[i];
                      float a = g->yaw * 3.14159265f / 180; CHECK(m && fabsf(m->pos[0] * cosf(a) - m->pos[2] * sinf(a) - 5) < .01f); } }   /* SPEC-GAME-117: 5 to the right */
        free(g);
    }
    {   /* D4: cannon barrel recoil along the model's +Z: 36, 72, 60, 48, 36, 24, 12, 0 on the ticks from the firing tick, nothing before or after (0x4155A0) */
        static const float RC[9] = { 36, 72, 60, 48, 36, 24, 12, 0, 0 };
        Game *g = wave2b_game(5); g->weapon = 1; g->gun_phase = 0; g->shells = 5; GameInput fire = { 0 }; fire.fire = 1;
        CHECK(game_cannon_recoil(g) == 0);
        game_step(g, &fire); CHECK(g->shells == 4 && game_cannon_recoil(g) == RC[0]);
        for (int k = 1; k < 9; k++) { game_step(g, &in); CHECK(game_cannon_recoil(g) == RC[k]); }
        for (int k = 9; k < 40; k++) { game_step(g, &in); CHECK(game_cannon_recoil(g) == 0); }
        free(g);
    }
}

/* wave 2b verifier fixes V1..V8: guards the lockstep scenarios never reach */
static void test_wave2b_guards(void) {
    GameInput in = { 0 };
    {   /* V1: a tick that rolled a wander turn skips the aim roll (0x406E86, 0x406EE1): 3 rolls, not 4, for a deployed APC2 and APC3 */
        unsigned seed = wave2b_seed(320, 2); CHECK(seed > 0);
        for (int k = 0; k < 2; k++) {
            Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, k ? GK_APC3 : GK_APC2, k ? 0x51 : 0x4D, 0, 5000, 180); e->i[2] = 1;
            game_step(g, &in); CHECK(e->state == 6 && g->rng == adv(seed, 3));
            free(g);
        }
    }
    {   /* V2: the aim roll covers every slot below 0x51: a deployed APC1 rolls too (it never drives deployed in play: it parks, 0x407425); a carrying one does not */
        unsigned seed = wave2b_quiet(320);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_APC1, 0x49, 0, 5000, 180); e->i[2] = 1;
        game_step(g, &in); CHECK(g->rng == adv(seed, 2));
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 0, 5000, 180); game_step(g, &in); CHECK(g->rng == adv(seed, 1));
        free(g);
    }
    {   /* V5: a carrying APC halts when its lifetime goes below 0 (0 -> -1), not at 0 */
        unsigned seed = wave2b_quiet(320);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_APC1, 0x49, 0, 5000, 180); e->i[1] = 0;
        game_step(g, &in); CHECK(e->state == 7);
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 0, 5000, 180); e->i[1] = 1;
        game_step(g, &in); CHECK(e->state == 3 && e->i[1] == 0);
        free(g);
    }
    {   /* V3: every arming copies the level h/a/p/m into the working stock (0x4098A7, 0x40999A); troops are not refilled; a passes-spent plane with an empty stock still
           flies its passes (0x40A2F6) */
        for (int far = 0; far < 2; far++) {
            Game *g = wave2b_game(9); g->lv.c130[0].far_flag = far; g->lv.c130[0].hdrop = 3; g->lv.c130[0].adrop = 2; g->lv.c130[0].pdrop = 1; g->lv.c130[0].mdrop = 4;
            GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 3000, 4000, 0, 2); c->hp = 8; c->speed = 0; c->yaw = 90; c->i[1] = 2;
            int *st = g->c130_left[0]; for (int i = 0; i < 4; i++) st[i] = 0; st[4] = 5;
            game_step(g, &in); CHECK(st[0] == 3 && st[1] == 2 && st[2] == 1 && st[3] == 4 && st[4] == 5 && c->i[0] == 1);
            st[0] = st[1] = st[2] = st[3] = 0; c->i[0] = 0; game_step(g, &in); CHECK(st[0] == 3 && st[3] == 4);   /* the next pass refills again */
            free(g);
        }
        Game *g = wave2b_game(9); GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 48100, 4000, 0, 2); c->hp = 8; c->speed = 0; c->yaw = 90; c->i[0] = 2; c->i[1] = 2;
        for (int i = 0; i < 6; i++) g->c130_left[0][i] = 0;
        game_step(g, &in); CHECK(c->active && c->i[1] == 1 && c->i[0] == 0);
        free(g);
    }
    {   /* V6: the drop needs d > 800 strictly (800.0 waits, 801 drops) */
        for (int k = 0; k < 2; k++) {
            Game *g = wave2b_game(9); GameEnt *c = spawn_unit(g, GK_C130, 0xD2, k ? 801.0f : 800.0f, 4000, 0, 2); c->hp = 8; c->speed = 0; c->yaw = 90; c->i[0] = 1; c->timer = 1; c->i[1] = 1;
            g->c130_left[0][4] = 5; game_step(g, &in); CHECK(g->c130_left[0][4] == (k ? 4 : 5));
            free(g);
        }
    }
    {   /* V4: empty-kind fallback order troops, h, a, p, m: h before a (roll k = 2 empty), a before p (roll k = 3 empty) */
        for (int c2 = 0; c2 < 2; c2++) {
            unsigned seed = 1; while ((roll_n(seed, 1) >> 12) != (c2 ? 3 : 2)) seed++;
            Game *g = wave2b_game(seed); GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 3000, 2); c->hp = 8; c->speed = 0; c->yaw = 90; c->i[0] = 1; c->timer = 1; c->i[1] = 1;
            int *st = g->c130_left[0]; for (int i = 0; i < 6; i++) st[i] = 0;
            if (c2 == 0) { st[0] = 1; st[1] = 1; game_step(g, &in); CHECK(st[0] == 0 && st[1] == 1); }
            else { st[1] = 1; st[2] = 1; game_step(g, &in); CHECK(st[1] == 0 && st[2] == 1); }
            free(g);
        }
    }
    {   /* V7: tank body order is dice first, then the box test (0x405529..0x405626): a wander roll (3 rolls) and the new goal's two rolls follow it */
        unsigned seed = wave2b_seed(310, 2); CHECK(seed > 0);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_TANK, 0x25, 10500, 0, 270);
        game_step(g, &in);
        CHECK(g->rng == adv(seed, 5) && e->f[0] == (float)(roll_n(seed, 4) >> 3) - 2048 && e->f[1] == (float)(roll_n(seed, 5) >> 3) - 2048);
        free(g);
    }
}


/* ---- S2: ground units on the original states (SPEC-GAME-097..100; derived-2026-11-28.md D14..D16) ---- */
static Game *s2_game(void) { return mk("Ammo 400 5 10 0\nAggression 3 3 3 3\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3); }   /* aim window 320..323 */
static int s2_roll(Game *g, GameEnt *e, unsigned rng) { g->rng = rng; ai_unit(g, e); return rolls_between(rng, g->rng); }   /* one unit's body and tail, rolls made */
static void s2_put(GameEnt *e, int state, float x, float z, float yaw, float speed) { e->state = state; e->pos[0] = x; e->pos[1] = 100; e->pos[2] = z; e->yaw = yaw; e->speed = speed; e->accel = 0; e->cmd = 0; e->timer = 0; e->f[2] = e->f[3] = 0; }
static float s2_want(float lz, float ly, float dist, float goal_y) { return FX_R2D(atan2f(goal_y - (100 + ly), dist + lz)); }   /* elevation from the gun origin of a flat unit at z = dist, yaw 0, to (0, goal_y, 0) */

static void test_s2_tank(void) {
    Game *g = s2_game(); GameEnt *e = wave2b_unit(g, GK_TANK, 0x25, 0, 5000, 180);
    /* the tail zeroes accel at the speed clamps (max 20, min 0) and keeps the yaw in [-180, 180] */
    s2_put(e, 6, 0, 5000, 180, 20); e->timer = 5; e->accel = 0.5f; s2_roll(g, e, 5); CHECK(e->speed == 20 && e->accel == 0);
    s2_put(e, 6, 0, 5000, 180, 0.3f); e->timer = 5; e->accel = -0.5f; s2_roll(g, e, 5); CHECK(e->speed == 0 && e->accel == 0);
    s2_put(e, 6, 0, 5000, 179.99f, 20); e->timer = 5; e->f[2] = 2.4f; e->f[3] = 24; s2_roll(g, e, 5); CHECK(e->yaw < -179 && e->yaw > -180);
    /* orig 2: accel +0.5, state 3, no roll */
    s2_put(e, 2, 0, 5000, 180, 0); CHECK(s2_roll(g, e, 12345) == 0 && e->state == 3 && e->accel == 0.5f && e->speed == 0.5f);
    /* orig 3: the aim window is [320, 320 + level value] on r6, one roll, brake set in the body (speed already 19.5 on the roll tick), no extra roll */
    static const struct { int v, hit; } AIM[] = { { 319, 0 }, { 320, 1 }, { 323, 1 }, { 324, 0 } };
    for (int i = 0; i < 4; i++) {
        s2_put(e, 3, 0, 5000, 180, 20); int n = s2_roll(g, e, seed_for_r6(AIM[i].v));
        CHECK(n == 1);
        CHECK(AIM[i].hit ? (e->state == 7 && e->accel == -0.5f && e->speed == 19.5f) : (e->state == 3 && e->speed == 20));
    }
    /* wander window 310, 311 only: rate then timer rolled (3 rolls), state 6 */
    static const struct { int v, hit; } WAN[] = { { 309, 0 }, { 310, 1 }, { 311, 1 }, { 312, 0 } };
    for (int i = 0; i < 4; i++) {
        s2_put(e, 3, 0, 5000, 180, 20); int n = s2_roll(g, e, seed_for_r6(WAN[i].v));
        CHECK(WAN[i].hit ? (n == 3 && e->state == 6 && e->timer >= 30 && e->timer < 94) : (n == 1 && e->state == 3));
    }
    /* the three blocks are independent ifs: outside the box a wander tick (5 rolls) and an aim tick (3 rolls) both end in orig 4; the timer / the brake stay */
    s2_put(e, 3, 10500, 0, 270, 20); CHECK(s2_roll(g, e, seed_for_r6(310)) == 5 && e->state == 4 && e->timer >= 30 && fabsf(e->f[3]) == 24);
    s2_put(e, 3, 10500, 0, 270, 20); CHECK(s2_roll(g, e, seed_for_r6(320)) == 3 && e->state == 4 && e->accel == -0.5f && e->speed == 19.5f);
    /* the box test reads the start-of-tick position, strict, both axes with fabs: 10000 is inside, 10001 outside */
    static const float BX[][2] = { { 10000, 0 }, { 10001, 0 }, { -10000, 0 }, { -10001, 0 }, { 0, 10000 }, { 0, 10001 }, { 0, -10000 }, { 0, -10001 } };
    for (int i = 0; i < 8; i++) { s2_put(e, 3, BX[i][0], BX[i][1], 90 * (i & 3), 0); int out = i & 1; CHECK(s2_roll(g, e, seed_for_r6(100)) == (out ? 3 : 1) && e->state == (out ? 4 : 3)); }
    /* held rate +-24 by the sign of the wrapped heading error; both signs seen */
    int seen[2] = { 0, 0 };
    for (unsigned rng = 1; rng < 200; rng++) {
        s2_put(e, 3, 10500, 0, 270, 0); e->f[3] = 0; e->f[2] = 0; if (((rng * 214013u + 2531011u) >> 16 & 0x7fff) >> 6 >= 300) continue;
        s2_roll(g, e, rng);
        float sg = wrap_deg(heading_deg(e->f[0] - 10500, e->f[1]) - 270) < 0 ? -24.0f : 24.0f;
        CHECK(e->f[3] == sg); seen[sg > 0] = 1;
    }
    CHECK(seen[0] && seen[1]);
    /* no goal re-roll within 400, no steering: a goal 50 away costs one roll and stays */
    s2_put(e, 3, 0, 5000, 180, 20); e->f[0] = 50; e->f[1] = 5000; CHECK(s2_roll(g, e, seed_for_r6(100)) == 1 && e->f[0] == 50 && e->f[1] == 5000 && e->f[2] == 0);
    /* orig 4: heading . goal > 0.99, strict: 8.0 degrees off turns to 5, 8.3 stays; the turret and gun return either way (gun by itself when |p| <= 1) */
    for (int i = 0; i < 2; i++) {
        float th = i ? 8.3f : 8.0f; s2_put(e, 4, 0, 0, 0, 0); e->f[3] = 24; e->f[0] = -1000 * sinf(th * 0.0174532925f); e->f[1] = -1000 * cosf(th * 0.0174532925f);
        e->turret_yaw = 10; e->gun_pitch = 0.8f; CHECK(s2_roll(g, e, 5) == 0);
        CHECK(i ? (e->state == 4 && e->f[3] == 24) : (e->state == 5 && e->f[3] == 0)); CHECK(e->turret_yaw == 8.5f && e->gun_pitch == 0);
    }
    s2_put(e, 4, 0, 0, 0, 0); e->f[3] = 24; e->f[0] = 0; e->f[1] = -1000; e->gun_pitch = 1.2f; e->turret_yaw = -1.6f; s2_roll(g, e, 5); CHECK(fabsf(e->gun_pitch - 0.7f) < 1e-6f && fabsf(e->turret_yaw + 0.1f) < 1e-6f);
    /* orig 5: z without fabs, strict: waits at x = +-10000 / z = 10000; a unit at z = -20000 returns at once */
    static const struct { float x, z; int back; } HOME[] = { { 0, -20000, 1 }, { -9999, 0, 1 }, { 0, 9999, 1 }, { 0, 10000, 0 }, { 10000, 0, 0 }, { -10000, 0, 0 } };
    for (int i = 0; i < 6; i++) { s2_put(e, 5, HOME[i].x, HOME[i].z, 90, 0); e->turret_yaw = 10; CHECK(s2_roll(g, e, 5) == 0 && e->state == (HOME[i].back ? 3 : 5) && e->turret_yaw == (HOME[i].back ? 8.5f : 10)); }   /* no turret return in 5 itself; the tick that ends in 3 does return it */
    /* orig 6: counts the timer, rolls nothing, ends at 0 with target 0; no turret return */
    s2_put(e, 6, 0, 5000, 180, 20); e->timer = 2; e->f[3] = 7; e->turret_yaw = 10; CHECK(s2_roll(g, e, 5) == 0 && e->state == 6 && e->timer == 1 && e->f[3] == 7 && e->turret_yaw == 10);
    CHECK(s2_roll(g, e, 5) == 0 && e->state == 3 && e->f[3] == 0 && e->turret_yaw == 8.5f);   /* ended in 3: returned */
    /* orig 7: waits for speed exactly 0 (read at the start of the tick), then the goal (0, 860, 0) */
    s2_put(e, 7, 0, 5000, 180, 0.5f); e->accel = -0.5f; e->f[0] = 300; e->f[1] = 400; CHECK(s2_roll(g, e, 5) == 0 && e->state == 7 && e->speed == 0);
    CHECK(s2_roll(g, e, 5) == 0 && e->state == 8 && e->f[0] == 0 && e->f[1] == 0);
    /* orig 8: turret error = wrapped hull error minus turret yaw, no second wrap, strict 0.25, step clamp 1.5 */
    static const struct { float tur, want, state; } TUR[] = { { 169.74f, 170.0f, 8 }, { 169.75f, 169.75f, 9 }, { 168.0f, 169.5f, 8 }, { 172.0f, 170.5f, 8 }, { -170.0f, -168.5f, 8 } };
    for (int i = 0; i < 5; i++) { s2_put(e, 8, 0, 1000, 190, 0); e->f[0] = e->f[1] = 0; e->turret_yaw = TUR[i].tur; e->timer = 7; CHECK(s2_roll(g, e, 5) == 0 && fabsf(e->turret_yaw - TUR[i].want) < 1e-3f && e->state == (int)TUR[i].state && (e->state == 9 ? e->timer == 0 : e->timer == 7)); }
    /* orig 9: finish at dot >= 0.9996 (1.60 degrees off finishes, 1.65 steps), step 0.5 and timer +-1 by dir.y against fwd.y, overshoot exit on an unsigned timer compare */
    float W = s2_want(-110, 119, 1000, 860);
    static const struct { float off; int timer; int state; float pitch; int ntimer; } GUN[] = {
        { -1.60f, 3, 10, 0, 75 }, { -1.65f, 3, 9, 0.5f, 4 },                                  /* threshold both sides (pitch given as an offset from the target W) */
        { 3.0f, 5, 10, -0.5f, 75 }, { -5.0f, 5, 9, 0.5f, 6 },                                 /* down with a smaller timer ends, up does not */
        { 3.0f, 0, 9, -0.5f, -1 }, { -5.0f, 0, 9, 0.5f, 1 },                                   /* the first step never ends it */
        { 3.0f, -1, 10, -0.5f, 75 }, { -5.0f, -1, 10, 0.5f, 75 } };                           /* from a wrapped timer the next step always ends it */
    for (int i = 0; i < 8; i++) {
        s2_put(e, 9, 0, 1000, 0, 0); e->f[0] = e->f[1] = 0; e->turret_yaw = 0; e->gun_pitch = W + GUN[i].off; e->timer = GUN[i].timer; float p0 = e->gun_pitch;
        CHECK(s2_roll(g, e, 5) == 0 && e->state == GUN[i].state && e->timer == GUN[i].ntimer);
        CHECK(fabsf(e->gun_pitch - (i == 0 ? p0 : p0 + GUN[i].pitch)) < 1e-4f);
    }
    /* orig 10: the fire request at the new timer 15, state 11 at 0 */
    static const struct { int timer, cmd, state; } FIRE[] = { { 17, 0, 10 }, { 16, 1, 10 }, { 15, 0, 10 }, { 2, 0, 10 }, { 1, 0, 11 } };
    for (int i = 0; i < 5; i++) { s2_put(e, 10, 0, 5000, 180, 0); e->timer = FIRE[i].timer; CHECK(s2_roll(g, e, 5) == 0 && e->cmd == FIRE[i].cmd && e->state == FIRE[i].state); }
    /* orig 11 is its own tick: accel +0.5, state 3, no roll */
    s2_put(e, 11, 0, 5000, 180, 0); CHECK(s2_roll(g, e, 5) == 0 && e->state == 3 && e->accel == 0.5f && e->speed == 0.5f);
    /* the tail returns turret and gun only after a body that ends in state 3 (1.5 clamp, gun by itself when |p| <= 1, else 0.5) */
    static const struct { float tur, gun, wt, wg; } RET[] = { { 10, 2, 8.5f, 1.5f }, { -10, -2, -8.5f, -1.5f }, { 1.5f, 1.0f, 0, 0 }, { 1.6f, 1.01f, 0.1f, 0.51f }, { 1.2f, -1.0f, 0, 0 } };
    for (int i = 0; i < 5; i++) { s2_put(e, 3, 0, 5000, 180, 20); e->turret_yaw = RET[i].tur; e->gun_pitch = RET[i].gun; s2_roll(g, e, seed_for_r6(100)); CHECK(fabsf(e->turret_yaw - RET[i].wt) < 1e-5f && fabsf(e->gun_pitch - RET[i].wg) < 1e-5f); }
    for (int st = 5; st <= 7; st++) { s2_put(e, st, 10500, 0, 180, 20); e->timer = 5; e->turret_yaw = 10; e->gun_pitch = 2; s2_roll(g, e, 5); CHECK(e->turret_yaw == 10 && e->gun_pitch == 2); }
    free(g);
}

static void test_s2_apc(void) {
    Game *g = s2_game(); GameEnt *e = wave2b_unit(g, GK_APC2, 0x4D, 0, 5000, 180); e->i[2] = 1;
    /* orig 2: lifetime (rand >> 8) + 400, accel +0.5, state 3 */
    s2_put(e, 2, 0, 5000, 180, 0); unsigned r = seed_for_r6(100); CHECK(s2_roll(g, e, r) == 1 && e->i[1] == 400 + (roll_n(r, 1) >> 8) && e->state == 3 && e->accel == 0.5f);
    /* orig 3, deployed: the aim window of APC2 is [320, 323] (one roll after the dice roll), APC3 rolls only with volleys left, window 160..163 */
    static const struct { int v, hit; } AIM[] = { { 319, 0 }, { 320, 1 }, { 323, 1 }, { 324, 0 } };
    for (int i = 0; i < 4; i++) { s2_put(e, 3, 0, 5000, 180, 20); e->i[2] = 1; unsigned sd = seed_for_r6_r6(100, AIM[i].v); int n = s2_roll(g, e, sd);
        CHECK(n == 2 && (AIM[i].hit ? (e->state == 12 && e->accel == -0.5f && e->speed == 19.5f) : e->state == 3)); }
    GameEnt *a1 = wave2b_unit(g, GK_APC1, 0x49, 0, 5000, 180); a1->i[2] = 1;   /* a deployed APC1 uses the APC2 window 320..323 (not the APC3 one) */
    s2_put(a1, 3, 0, 5000, 180, 20); CHECK(s2_roll(g, a1, seed_for_r6_r6(100, 321)) == 2 && a1->state == 12);
    s2_put(a1, 3, 0, 5000, 180, 20); CHECK(s2_roll(g, a1, seed_for_r6_r6(100, 161)) == 2 && a1->state == 3);
    GameEnt *a3 = wave2b_unit(g, GK_APC3, 0x51, 0, 5000, 180); a3->i[2] = 1;
    static const struct { int v, hit; } VOL[] = { { 159, 0 }, { 160, 1 }, { 163, 1 }, { 164, 0 } };
    for (int i = 0; i < 4; i++) { s2_put(a3, 3, 0, 5000, 180, 20); a3->i[3] = 2; int n = s2_roll(g, a3, seed_for_r6_r6(100, VOL[i].v)); CHECK(n == 2 && (VOL[i].hit ? (a3->state == 12 && a3->accel == -0.5f) : a3->state == 3)); }
    s2_put(a3, 3, 0, 5000, 180, 20); a3->i[3] = 0; CHECK(s2_roll(g, a3, seed_for_r6_r6(100, 160)) == 1 && a3->state == 3);   /* no volleys left: no aim roll */
    /* carrying: halt strictly inside 2800 from the start-of-tick position, lifetime below 0, no aim roll; a box exit skips the halt test and the lifetime step */
    GameEnt *c = wave2b_unit(g, GK_APC1, 0x49, 0, 2800, 0); c->speed = 0; CHECK(s2_roll(g, c, seed_for_r6(100)) == 1 && c->state == 3 && c->i[1] == 499);
    s2_put(c, 3, 0, 2799, 0, 0); CHECK(s2_roll(g, c, seed_for_r6(100)) == 1 && c->state == 7);
    s2_put(c, 3, 10500, 0, 270, 0); c->i[1] = 0; CHECK(s2_roll(g, c, seed_for_r6(100)) == 3 && c->state == 4 && c->i[1] == 0);
    /* orig 4 has no turret return; orig 3 does (APC2 and APC3, not APC1) */
    s2_put(e, 4, 0, 0, 0, 0); e->f[3] = 24; e->f[0] = 0; e->f[1] = -1000; e->turret_yaw = 10; s2_roll(g, e, 5); CHECK(e->turret_yaw == 10);
    s2_put(e, 3, 0, 5000, 180, 20); e->turret_yaw = 10; s2_roll(g, e, seed_for_r6(100)); CHECK(e->turret_yaw == 8.5f);
    s2_put(c, 3, 0, 5000, 180, 20); c->turret_yaw = 10; c->i[2] = 1; s2_roll(g, c, seed_for_r6(100)); CHECK(c->turret_yaw == 10);
    /* comfort stop (SPEC-GAME-071): a deployed APC goes to the aim brake with accel -0.5 */
    g->ground_min = 3000; s2_put(e, 3, 0, 2000, 180, 10); e->i[2] = 1; ai_unit(g, e); CHECK(e->state == 12 && e->accel == -0.5f); g->ground_min = 0;
    /* orig 7: outside the box cancels the halt, else brake; the target rate is not touched. orig 8 waits for speed exactly 0 */
    s2_put(c, 7, 10001, 0, 90, 0); c->f[3] = 7.5f; CHECK(s2_roll(g, c, 5) == 0 && c->state == 3 && c->f[3] == 7.5f);
    s2_put(c, 7, 10000, 0, 90, 20); c->f[3] = 7.5f; CHECK(s2_roll(g, c, 5) == 0 && c->state == 8 && c->accel == -0.5f && c->f[3] == 7.5f && c->speed == 19.5f);
    s2_put(c, 8, 0, 5000, 180, 0.5f); c->accel = -0.5f; CHECK(s2_roll(g, c, 5) == 0 && c->state == 8 && c->speed == 0); CHECK(s2_roll(g, c, 5) == 0 && c->state == 9);
    /* orig 9: ramp +2 per tick, at 120 the timer 90, carrying 0, six soldiers (the ramp is read after the add) */
    s2_put(c, 9, 0, 5000, 180, 0); c->i[2] = 0; c->ramp = 116; s2_roll(g, c, 5); CHECK(c->ramp == 118 && c->state == 9 && c->i[2] == 0);
    s2_roll(g, c, 5); CHECK(c->ramp == 120 && c->state == 10 && c->timer == 90 && c->i[2] == 1);
    int so = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) so += g->ents[i].active && g->ents[i].kind == GK_SOLDIER; CHECK(so == 6);
    /* orig 0xA: timer -1; at 0 APC1 parks (state 0), APC2 / APC3 close the ramp (0xB) */
    for (int k = 0; k < 2; k++) { GameEnt *u = k ? e : c; s2_put(u, 10, 0, 5000, 180, 0); u->timer = 2; s2_roll(g, u, 5); CHECK(u->state == 10 && u->timer == 1); s2_roll(g, u, 5); CHECK(u->state == (k ? 11 : 0)); }
    /* orig 0xB: ramp -2 per tick standing still, at 0 accel +0.5 and state 3 */
    s2_put(e, 11, 0, 5000, 180, 0); e->ramp = 4; s2_roll(g, e, 5); CHECK(e->ramp == 2 && e->state == 11 && e->speed == 0 && e->pos[2] == 5000);
    s2_roll(g, e, 5); CHECK(e->ramp == 0 && e->state == 3 && e->accel == 0.5f);
    /* orig 0xC: waits for speed 0, goal (0, 0); orig 0xD / 0xE as the tank on the turret base and gun (finish timer 60: APC2 -> 0xF, APC3 -> 0x12) */
    s2_put(e, 12, 0, 5000, 180, 0.5f); e->accel = -0.5f; e->f[0] = 9; e->f[1] = 9; s2_roll(g, e, 5); CHECK(e->state == 12); s2_roll(g, e, 5); CHECK(e->state == 13 && e->f[0] == 0 && e->f[1] == 0);
    s2_put(e, 14, 0, 1000, 0, 0); e->f[0] = e->f[1] = 0; e->turret_yaw = 0; e->gun_pitch = s2_want(-47, 175.5f, 1000, 860); e->timer = 3; s2_roll(g, e, 5); CHECK(e->state == 15 && e->timer == 60);
    s2_put(a3, 14, 0, 1000, 0, 0); a3->f[0] = a3->f[1] = 0; a3->turret_yaw = 0; a3->gun_pitch = s2_want(0, 192, 1000, 840); a3->timer = 3; s2_roll(g, a3, 5); CHECK(a3->state == 18 && a3->timer == 60);
    /* the APC3 aim point is (0, 840, 0), the APC2 one (0, 860, 0): at 250 away 20 units are 4.6 degrees, far outside the 0.9996 cone */
    s2_put(a3, 14, 0, 250, 0, 0); a3->f[0] = a3->f[1] = 0; a3->turret_yaw = 0; a3->gun_pitch = s2_want(0, 192, 250, 840); a3->timer = 3; s2_roll(g, a3, 5); CHECK(a3->state == 18);
    s2_put(e, 14, 0, 250, 0, 0); e->f[0] = e->f[1] = 0; e->turret_yaw = 0; e->gun_pitch = s2_want(0, 192, 250, 840); e->timer = 3; s2_roll(g, e, 5); CHECK(e->state == 14);   /* the same pitch is wrong for APC2 */
    /* orig 0xF: cmd at the new timer 20, 18, 16, 14 only */
    for (int t = 23; t >= 12; t--) { s2_put(e, 15, 0, 5000, 180, 0); e->timer = t; s2_roll(g, e, 5); int nt = t - 1; CHECK(e->cmd == (nt == 20 || nt == 18 || nt == 16 || nt == 14) && e->state == 15); }
    s2_put(e, 15, 0, 5000, 180, 0); e->timer = 1; s2_roll(g, e, 5); CHECK(e->state == 16);
    /* orig 0x12: at the new timer 20 the volley counter drops and cmd = 2 is raised (pod slot comes from i[3]); at 0 state 0x10 */
    s2_put(a3, 18, 0, 5000, 180, 0); a3->i[3] = 2; a3->timer = 21; s2_roll(g, a3, 5); CHECK(a3->cmd == 2 && a3->i[3] == 1);
    s2_put(a3, 18, 0, 5000, 180, 0); a3->i[3] = 1; a3->timer = 21; s2_roll(g, a3, 5); CHECK(a3->cmd == 2 && a3->i[3] == 0);
    s2_put(a3, 18, 0, 5000, 180, 0); a3->i[3] = 2; a3->timer = 22; s2_roll(g, a3, 5); CHECK(a3->cmd == 0 && a3->i[3] == 2);
    s2_put(a3, 18, 0, 5000, 180, 0); a3->timer = 1; s2_roll(g, a3, 5); CHECK(a3->state == 16);
    /* orig 0x10 is its own tick: accel +0.5, state 3, no roll */
    s2_put(e, 16, 0, 5000, 180, 0); CHECK(s2_roll(g, e, 5) == 0 && e->state == 3 && e->accel == 0.5f);
    /* KNOWN-GAPS 69 (D15.4): an APC2 that rolls a wander turn on the tick it halts keeps that target through the halt, the deploy, the ramp close and the resume */
    {
        GameEnt *u = wave2b_unit(g, GK_APC2, 0x4D, 0, 5000, 180); s2_put(u, 3, 0, 5000, 180, 10); u->i[1] = 0; u->i[2] = 0;   /* carrying, lifetime 0 -> the halt fires on this tick */
        unsigned sd = seed_for_r6(320); CHECK(s2_roll(g, u, sd) == 3 && u->state == 7 && fabsf(u->f[3] - ((float)(roll_n(sd, 2) >> 11) - 7.5f)) < 1e-6f);
        float tgt = u->f[3], yaw0 = u->yaw; CHECK(fabsf(wrap_deg(yaw0 - 180 - 0.1f * tgt * 10 * 0.0035f)) < 1e-4f);   /* the new rate drove this tick's tail with the old speed */
        for (int t = 0; t < 400 && u->state != 3; t++) { s2_roll(g, u, 5); CHECK(u->f[3] == tgt); }   /* halt (40 ticks), ramp (60), wait (90), close (60) */
        CHECK(u->state == 3 && u->f[3] == tgt && u->ramp == 0);
        float y1 = u->yaw; for (int t = 0; t < 5; t++) s2_roll(g, u, seed_for_r6(100)); CHECK(u->yaw != y1 && u->f[3] == tgt);   /* drives on turning */
    }
    free(g);
}

/* one tick of a game with unit `u` of kind uk at (ux, uz) facing yaw and a motionless candidate of kind ok (orig 0: tail only, no dice) at offset (dx, dz); returns the rolls made */
static int s2_avoid_tick(int uk, int ok, float ux, float uz, float yaw, float dx, float dz, unsigned seed, int ustate, GameEnt **uo, Game **go) {
    Game *g = s2_game(); GameInput in = { 0 };
    int us = uk == GK_TANK ? 0x25 : 0x4D, os = ok == GK_TANK ? 0x26 : ok == GK_APC1 ? 0x49 : 0x51;
    GameEnt *u = wave2b_unit(g, uk, us, ux, uz, yaw), *o = ok ? wave2b_unit(g, ok, os, ux + dx, uz + dz, 0) : NULL;
    u->speed = 0; u->accel = 0; u->state = ustate; u->timer = 5; u->i[2] = 0; u->i[1] = 500; if (o) { o->state = 0; o->speed = 0; }
    g->rng = seed; game_step(g, &in);
    int n = rolls_between(seed, g->rng); *uo = u; *go = g; return n;
}
static void test_s2_avoid(void) {
    GameEnt *u; Game *g;
    unsigned quiet[2] = { 0, 0 }; int nq = 0;                                  /* seeds whose first roll is quiet (r6 = 100) and whose pass roll is >= / < 0x4000 */
    for (unsigned sd = 1; nq < 2 && sd < 100000; sd++) if ((roll_n(sd, 1) >> 6) == 100 && (nq ? roll_n(sd, 2) >= 0x4000 && roll_n(sd, 2) < 0x6000 : roll_n(sd, 2) >= 0x2000 && roll_n(sd, 2) < 0x4000)) quiet[nq++] = sd;   /* [0]: roll in 0x2000..0x3FFF (-12), [1]: 0x4000..0x5FFF (+12) */
    CHECK(nq == 2);
    /* all four kind pairs, 500 ahead: the unit enters its avoidance state (tank orig 0xC, APC orig 0x11), one extra roll, +12 (roll >= 0x4000) or -12 (roll < 0x4000) */
    static const int KK[4][2] = { { GK_TANK, GK_APC1 }, { GK_TANK, GK_TANK }, { GK_APC2, GK_TANK }, { GK_APC2, GK_APC3 } };
    for (int k = 0; k < 4; k++) for (int q = 0; q < 2; q++) {
        int n = s2_avoid_tick(KK[k][0], KK[k][1], 0, 5000, 0, 0, -500, quiet[q], 3, &u, &g);
        CHECK(n == 2 && u->state == (KK[k][0] == GK_TANK ? 12 : 17) && u->f[3] == (q ? 12.0f : -12.0f));
        free(g);
    }
    /* a wreck stays a candidate (D16 reads only the active flag; untraced): a tank 500 ahead in GU_WRECK still sends the unit into orig 0xC */
    { Game *g3 = s2_game(); GameInput in = { 0 }; GameEnt *a = wave2b_unit(g3, GK_TANK, 0x25, 0, 5000, 0), *w = wave2b_unit(g3, GK_TANK, 0x26, 0, 4500, 0);
      a->speed = a->accel = 0; w->state = GU_WRECK; w->speed = 0; w->accel = 0; g3->rng = quiet[0]; game_step(g3, &in); CHECK(a->state == 12); free(g3); }
    /* nothing ahead: no roll, still orig 3 */
    CHECK(s2_avoid_tick(GK_TANK, GK_TANK, 0, 5000, 0, 0, 500, quiet[0], 3, &u, &g) == 1 && u->state == 3 && u->f[3] == 0); free(g);
    /* the match test is a square (strict 1500), the direction dot 0.95 for units: (dx, dz) with the unit facing -Z */
    static const struct { float dx, dz; int hit; } CAN[] = { { 0, -1499, 1 }, { 0, -1500, 0 }, { 300, -1499, 1 }, { 1499, -1499, 0 }, { 480, -1499, 1 }, { 520, -1499, 0 }, { 0, 1499, 0 }, { 1500, 0, 0 } };
    for (int i = 0; i < 8; i++) { int n = s2_avoid_tick(GK_TANK, GK_APC1, 0, 5000, 0, CAN[i].dx, CAN[i].dz, quiet[0], 3, &u, &g); CHECK(n == (CAN[i].hit ? 2 : 1) && (u->state == 12) == CAN[i].hit); free(g); }
    /* the square test on x: the unit faces -X (yaw 90) at (5000, 0): a candidate at dx = -1499 matches, -1500 does not */
    for (int i = 0; i < 2; i++) { int n = s2_avoid_tick(GK_TANK, GK_APC1, 5000, 0, 90, i ? -1500 : -1499, 0, quiet[0], 3, &u, &g); CHECK(n == (i ? 1 : 2) && (u->state == 12) == !i); free(g); }
    /* the passes run tanks first, then APCs: with a blocked tank and a blocked APC the tank takes the first pass roll, the APC the second */
    for (unsigned sd = 1; sd < 200000; sd++) {
        if ((roll_n(sd, 1) >> 6) != 100 || (roll_n(sd, 2) >> 6) != 100 || roll_n(sd, 3) >= 0x4000 || roll_n(sd, 4) < 0x4000) continue;
        Game *g2 = s2_game(); GameInput in = { 0 };
        GameEnt *tk = wave2b_unit(g2, GK_TANK, 0x25, 0, 5000, 0), *ob1 = wave2b_unit(g2, GK_APC1, 0x49, 0, 4500, 0), *ap = wave2b_unit(g2, GK_APC2, 0x4D, 8000, 5000, 0), *ob2 = wave2b_unit(g2, GK_TANK, 0x26, 8000, 4500, 0);
        tk->speed = ap->speed = 0; tk->accel = ap->accel = 0; ob1->state = ob2->state = 0; ob1->speed = ob2->speed = 0; ob1->accel = ob2->accel = 0; ap->i[2] = 0;
        g2->rng = sd; game_step(g2, &in);
        CHECK(tk->state == 12 && tk->f[3] == -12.0f && ap->state == 17 && ap->f[3] == 12.0f);
        free(g2); break;
    }
    /* the four points (+-200, +-200) use the dot 0.9: scan the heading of a unit at (800, 800) against an oracle (skipping headings within 1e-3 of the threshold) */
    for (int yaw = 0; yaw < 360; yaw += 3) {
        int want = 0, skip = 0; double hx = -sin(yaw * 0.017453292519943295), hz = -cos(yaw * 0.017453292519943295);
        static const double P[4][2] = { { -200, -200 }, { -200, 200 }, { 200, 200 }, { 200, -200 } };
        for (int p = 0; p < 4; p++) { double dx = P[p][0] - 800, dz = P[p][1] - 800, d = sqrt(dx * dx + dz * dz), dot = (hx * dx + hz * dz) / d; if (fabs(dot - 0.9) < 1e-3) skip = 1; want |= dot > 0.9; }
        if (skip) continue;
        s2_avoid_tick(GK_TANK, 0, 800, 800, (float)yaw, 0, 0, quiet[0], 3, &u, &g);
        CHECK((u->state == 12) == want); free(g);
    }
    /* the same scan for a unit candidate (0.95) 1000 ahead-right of a unit at (0, 5000) */
    for (int yaw = 0; yaw < 360; yaw += 3) {
        double hx = -sin(yaw * 0.017453292519943295), hz = -cos(yaw * 0.017453292519943295), dx = 400, dz = -1000, d = sqrt(dx * dx + dz * dz), dot = (hx * dx + hz * dz) / d;
        if (fabs(dot - 0.95) < 1e-3) continue;
        s2_avoid_tick(GK_TANK, GK_APC1, 0, 5000, (float)yaw, 400, -1000, quiet[0], 3, &u, &g);
        CHECK((u->state == 12) == (dot > 0.95)); free(g);
    }
    /* already avoiding with the candidate still ahead: no roll, the rate and state stay; the state has no body (no dice, no box test even outside), the tail turns by the held rate */
    { int n = s2_avoid_tick(GK_TANK, GK_TANK, 0, 5000, 0, 0, -500, 9, 12, &u, &g); CHECK(n == 0 && u->state == 12);   /* f[3] was 0 here: kept */
      free(g); Game *g2 = s2_game(); GameInput in = { 0 };
      GameEnt *a = wave2b_unit(g2, GK_TANK, 0x25, 10500, 0, 270); a->state = 12; a->f[3] = 12; a->speed = 20; g2->rng = 9; game_step(g2, &in);
      CHECK(g2->rng == 9 && a->state == 3 && a->f[3] == 0 && fabsf(wrap_deg(a->yaw - 270 - 0.1f * 12 * 20 * 0.0035f)) < 1e-4f);   /* no candidate: back to orig 3 with target 0, after a tail-only tick */
      free(g2); }
    /* a unit in a wander turn (state 6) is not examined */
    { int n = s2_avoid_tick(GK_TANK, GK_TANK, 0, 5000, 0, 0, -500, 9, 6, &u, &g); CHECK(n == 0 && u->state == 6); free(g); }
}

/* S2 SPEC-GAME-100: the AI body only sets cmd; the shell, bullet or rocket is made after the flight pass, so it has not moved yet */
static void test_s2_fire(void) {
    Game *g = s2_game(); GameInput in = { 0 };
    GameEnt *t = wave2b_unit(g, GK_TANK, 0x25, 0, 3000, 0); s2_put(t, 10, 0, 3000, 0, 0); t->timer = 16;
    game_step(g, &in);
    int n = 0; float z = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_ESHELL) { n++; z = g->ents[i].pos[2]; }
    float ty = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_ESHELL) ty = g->ents[i].pos[1];
    CHECK(n == 1 && t->cmd == 0 && fabsf(z - (3000 - 110 - 241)) < 1e-3f && fabsf(ty - (100 + 119)) < 1e-2f);   /* gun child height 119 (a flat unit stands at y = 100) */       /* at the muzzle: 241 ahead of the gun origin (110 in front of the hull centre), not yet flown 500 */
    game_step(g, &in); for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_ESHELL) z = g->ents[i].pos[2];
    CHECK(fabsf(z - (3000 - 110 - 241 - 500)) < 1.0f);                                 /* flies from the next tick on */
    free(g); g = s2_game();
    GameEnt *a = wave2b_unit(g, GK_APC2, 0x4D, 0, 3000, 0); s2_put(a, 15, 0, 3000, 0, 0); a->timer = 21;
    game_step(g, &in); n = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_EBULLET) { n++; z = g->ents[i].pos[2]; ty = g->ents[i].pos[1]; }
    CHECK(n == 1 && fabsf(z - (3000 - 47 - 201)) < 1e-3f && fabsf(ty - (100 + 175.5f)) < 1e-2f);   /* APC2 gun child height 175.5 */
    free(g); g = s2_game();
    GameEnt *r = wave2b_unit(g, GK_APC3, 0x51, 0, 3000, 0); s2_put(r, 18, 0, 3000, 0, 0); r->timer = 21; r->i[3] = 2;
    game_step(g, &in); n = 0; float px = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) { n++; px = g->ents[i].pos[0]; z = g->ents[i].pos[2]; ty = g->ents[i].pos[1]; }
    CHECK(n == 1 && fabsf(px + 48) < 1e-3f && fabsf(z - 3065) < 1e-3f && fabsf(ty - (100 + 192)) < 1e-2f && r->cmd == 0);   /* APC3 pod height 192; 1st volley = -48 * Col 0 */
    free(g);
}


/* S2 gun-shell pool (0x476E00: player and enemy shells): player hit is a point test on the position after the move, ground hit throws 30 debris rolls beyond 400 on either axis,
   then blasts soldiers within 400, and the ground is the nearest cell (0x417C94, 0x417DD7, 0x41891A; lesson L46) */
/* ---- S3 (spec/re/derived-2026-11-28.md D19): soldier bodies on the original states, nearest-cell heights ---- */
static Game *s3_game(const GameWorld *w) { Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", w, 5); g->cheat_shield = 1; return g; }
static GameEnt *s3_sol(Game *g, float x, float z, int state, float yaw, float speed, int anim) {
    GameEnt *s = spawn_soldier(g, x, z, 0, state, -1); s->yaw = yaw; s->speed = speed; s->anim = anim; s->vel[0] = -sinf(yaw * 0.017453293f); s->vel[2] = -cosf(yaw * 0.017453293f); return s;   /* the heading vector the common step slides along */
}
/* a seed whose next roll is above / not above `lim` */
static unsigned s3_seed(int above, int lim) { for (unsigned r = 1;; r++) { int v = roll_n(r, 1); if ((v > lim) == above) return r; } }
static void test_s3_soldier(void) {
    GameInput in = { 0 };
    /* exit (orig 9): the landing is tested only on sinking ticks (wait value >= 6) and against the nearest cell: wall 30 (240) is above the hull
       (y 233.2), the wait ticks must not land; a sinking tick lands at once. Wall 28 (224) is reached on the 4th sinking tick (233.2 - 9.6 = 223.6 < 224) and not on the 3rd (226.0) */
    for (int cell = 28; cell <= 30; cell += 2) {
        Game *g = s3_game(band_world(cell));
        GameEnt *s = s3_sol(g, 10000, 0, SO_EXIT, 90, 6, 87); s->pos[1] = 233.2f; s->f[2] = -14; s->f[3] = 2.4f;
        int land = 0; for (int t = 1; t <= 12 && !land; t++) { game_step(g, &in); if (s->state != SO_EXIT) land = t; if (t < 5) CHECK(s->state == SO_EXIT && fabsf(s->pos[1] - 233.2f) < 1e-3f); }
        CHECK(land == (cell == 30 ? 5 : 8));
        CHECK(fabsf(s->pos[1] - 8.0f * cell) < 1e-3f && s->state == SO_CHOOSE && fabsf(s->pos[0] - (10000 - 6.0f * land)) < 1e-2f);   /* moved 6 per tick incl. the landing tick, height = cell at the new x */
        free(g);
    }
    /* the exit landing uses the nearest cell too: at x 8990 (between column 1199 = 0 and the wall 40) the hull at y 150 would be below the interpolated 160 after one sink step, the nearest cell is 0: it keeps sinking */
    { Game *g = s3_game(band_world(40)); GameEnt *s = s3_sol(g, 8990, 0, SO_EXIT, 0, 0, 87); s->pos[1] = 150; s->f[2] = 10; s->f[3] = 2.4f;
      for (int t = 0; t < 5; t++) game_step(g, &in);
      CHECK(s->state == SO_EXIT && fabsf(s->pos[1] - (150 - 12.0f)) < 1e-3f); free(g); }
    /* the landing state (orig 2) keeps its height; the hang lands by the nearest cell: x 8990 (nearest 0, interpolated 160) keeps falling from y 165, x 9010 (column 1200, 320) lands */
    { Game *g = s3_game(band_world(40)); GameEnt *s = s3_sol(g, 8990, 0, SO_LAND, 0, 0, 235); s->pos[1] = 77; s->timer = 10; game_step(g, &in); CHECK(s->pos[1] == 77); free(g); }
    for (int k = 0; k < 2; k++) {
        Game *g = s3_game(band_world(40)); GameEnt *s = s3_sol(g, k ? 9010 : 8990, 0, SO_FALL, 0, 0, 230); s->pos[1] = 165;
        s->parent = 0; g->carrier[0].active = 1; g->carrier[0].pos[0] = s->pos[0]; g->carrier[0].pos[1] = 465; g->carrier[0].pos[2] = 0;   /* 300 above the trooper, falls 10 (SPEC-GAME-136) */
        game_step(g, &in);
        CHECK((s->state == SO_LAND) == k && (k ? s->pos[1] == 320 : fabsf(s->pos[1] - 155) < 1e-3f)); free(g);
    }
    /* nearest cell, not the interpolated height: x 8990 lies between column 1199 (0) and 1200 (wall 40); the settled soldier takes cell 0, interpolation would give 160 */
    { Game *g = s3_game(band_world(40)); GameEnt *s = s3_sol(g, 8990, 0, SO_IDLE, 0, 0, 80); s->i[1] = 1;
      game_step(g, &in); CHECK(s->pos[1] == 0 && game_ground(g, 8990, 0) > 100); free(g); }
    /* the sum x + 15000 is formed in double (x87): the float just below 9000 puts the soldier in column 1199 (0); a float sum would round up into the wall */
    { Game *g = s3_game(band_world(40)); GameEnt *s = s3_sol(g, nextafterf(9000.0f, 0.0f), 0, SO_IDLE, 0, 0, 80); s->i[1] = 1;
      game_step(g, &in); CHECK(s->pos[1] == 0); free(g); }
    /* choose: the goal is rolled from radial 2500 (2499.5: none, 2500.5: two rolls); far from a box side 2500 (2499.5 walk, 2500.5 far), near from 1200 */
    for (int k = 0; k < 2; k++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, k ? 2500.5f : 2499.5f, SO_CHOOSE, 0, 0, 87); unsigned r0 = g->rng; game_step(g, &in);
        CHECK(rolls_between(r0, g->rng) == (k ? 2 : 0)); free(g);
        g = s3_game(NULL); s = s3_sol(g, k ? 2500.5f : 2499.5f, 0, SO_CHOOSE, 0, 0, 87); g->rng = 777; game_step(g, &in); CHECK(k ? s->state == SO_FAR : s->state != SO_FAR); free(g);
        g = s3_game(NULL); s = s3_sol(g, k ? 2500.0f : 2500.5f, 0, SO_CHOOSE, 0, 0, 87); g->rng = 777; game_step(g, &in); CHECK(k ? s->state != SO_FAR : s->state == SO_FAR); free(g);
        g = s3_game(NULL); s = s3_sol(g, 0, k ? 2500.0f : 2500.5f, SO_CHOOSE, 0, 0, 87); g->rng = 777; game_step(g, &in); CHECK(k ? s->state != SO_FAR : s->state == SO_FAR); free(g);   /* strict: exactly 2500 is not far (z side too) */
        g = s3_game(NULL); s = s3_sol(g, k ? 1200.5f : 1199.5f, 0, SO_CHOOSE, 0, 0, 87); g->rng = 777; game_step(g, &in); CHECK(k ? s->state != SO_NEAR : s->state == SO_NEAR); free(g);
    }
    /* walk goes back to choose inside the 1200 box (1199.5 yes, 1200.5 no) */
    for (int k = 0; k < 2; k++) { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, k ? 1200.5f : 1199.5f, 0, SO_WALK, 90, 0, 87); unsigned r0 = g->rng; game_step(g, &in);
        CHECK((s->state == SO_CHOOSE) == !k && (g->rng == r0) == !k);   /* inside the box: choose and no roll (the box test comes first, even at counter 88) */ free(g); }
    /* choose moves on its own tick (the common step runs after the body): (0, 2000) heads for the gun and is at 1996 after one tick */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 2000, SO_CHOOSE, 0, 0, 87); game_step(g, &in);
      CHECK(s->state == SO_WALK && fabsf(s->pos[2] - 1996) < 1e-3f && s->anim == 88); free(g); }
    /* near: the radial test sees the position before the move (703 -> walks to 699 and stays near; the next tick settles without moving) */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 703, SO_NEAR, 0, 4, 79);
      game_step(g, &in); CHECK(s->state == SO_NEAR && fabsf(s->pos[2] - 699) < 1e-3f);
      game_step(g, &in); CHECK(s->state == SO_IDLE && s->speed == 0 && fabsf(s->pos[2] - 699) < 1e-3f); free(g); }
    /* far: leaves for choose only when both |x| and |z| are below 2500 before the move (2500.5 stays, 2499.5 goes) */
    for (int k = 0; k < 2; k++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, k ? 2499.5f : 2500.5f, SO_FAR, 0, 0, 79); game_step(g, &in);
        CHECK(s->state == (k ? SO_CHOOSE : SO_FAR)); free(g);
    }
    /* walk and near roll on every tick, the value counts at counter 88 only (no action before): counter 80 rolls (one call) and does nothing */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 2000, SO_WALK, 0, 4, 80); unsigned r0 = g->rng; game_step(g, &in);
      CHECK(g->rng != r0 && rolls_between(r0, g->rng) == 1 && s->state == SO_WALK); free(g); }
    /* aim A / B: 6 ticks, the soldier slides 4 per tick through the raise (speed unchanged), then strafe or run */
    for (int b = 0; b < 2; b++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 2000, SO_AIM, 0, 4, b ? 1 : 14); s->i[3] = b;
        for (int t = 1; t <= 6; t++) { game_step(g, &in); CHECK((t < 6) == (s->state == SO_AIM)); if (t < 6) CHECK(fabsf(s->pos[2] - (2000 - 4.0f * t)) < 1e-3f); }
        CHECK(s->state == SO_STRAFE || s->state == SO_RUN);
        CHECK(s->anim == (s->state == SO_RUN ? (b ? 39 : 27) : (b ? 65 : 51)) && s->speed == (s->state == SO_RUN ? 8.0f : 4.0f));
        free(g);
        for (int run = 0; run < 2; run++) {            /* both outcomes of the roll (>= 10000 is run) */
            g = s3_game(NULL); s = s3_sol(g, 0, 2000, SO_AIM, 0, 4, b ? 6 : 19); s->i[3] = b; g->rng = s3_seed(run, 9999); game_step(g, &in);
            CHECK(s->state == (run ? SO_RUN : SO_STRAFE) && s->speed == (run ? 8.0f : 4.0f)); free(g);
        }
    }
    /* run B loop end: counter 50 is the last, 51 wraps to 39 (no end roll there); run B counter 47 only rolls */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 2000, SO_RUN, 0, 8, 50); s->i[3] = 1; unsigned r0 = g->rng; game_step(g, &in); CHECK(g->rng == r0 && s->anim == 39); free(g); }
    /* strafe A / B and run A / B: the end roll is made at the end counter before any increment; success -> recover (counter 21 / 8, run speed 4), failure -> wrap to the loop start; one counter below makes no roll */
    { static const int END[4][4] = { { 64, 51, 21, 0 }, { 78, 65, 8, 1 }, { 30, 27, 21, 0 }, { 47, 39, 8, 1 } };   /* end counter, loop start, recover start, sense */
      for (int m = 0; m < 4; m++) for (int ok = 0; ok < 2; ok++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 2000, m & 2 ? SO_RUN : SO_STRAFE, 0, m & 2 ? 8 : 4, END[m][0]); s->i[3] = END[m][3];
        unsigned seed = s3_seed(ok, 28000); g->rng = seed; game_step(g, &in);
        if (ok) { CHECK(s->state == SO_RECOVER && s->anim == END[m][2] && s->speed == 4.0f); }
        else { CHECK(s->state == (m & 2 ? SO_RUN : SO_STRAFE) && s->anim == (m & 2 ? END[m][0] + 1 : END[m][1])); }   /* strafe wraps to the loop start (end counter = loop end); run continues to its loop end 38 / 50 */
        free(g);
        g = s3_game(NULL); s = s3_sol(g, 0, 2000, m & 2 ? SO_RUN : SO_STRAFE, 0, 4, END[m][0] - 1); s->i[3] = END[m][3]; unsigned r0 = g->rng; game_step(g, &in);
        CHECK(g->rng == r0 && s->anim == END[m][0]); free(g);
    } }
    /* recover A / B: 6 ticks, no roll, no shot, keeps sliding 4 per tick, then choose with counter 87 */
    for (int b = 0; b < 2; b++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 2000, SO_RECOVER, 0, 4, b ? 8 : 21); s->i[3] = b; unsigned r0 = g->rng;
        for (int t = 1; t <= 6; t++) { game_step(g, &in); CHECK((t < 6) == (s->state == SO_RECOVER)); CHECK(fabsf(s->pos[2] - (2000 - 4.0f * t)) < 1e-3f); }
        CHECK(g->rng == r0 && s->state == SO_CHOOSE && s->anim == 87 && count_ev(g, EV_SND_RIFLE) == 0); free(g);
    }
    /* temporary rifle poses: stand raise 125 -> 137 (12 ticks), hold 60 with the shot at wait 15, lower to < 125 (13 ticks) = choose after 85; crouch 118 -> 124 (6), 60, lower to < 118 (7) = 73 */
    for (int crouch = 0; crouch < 2; crouch++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 1000, 0, crouch ? SO_CROUCH : SO_RIFLE, 0, 0, crouch ? 118 : 125); int shot = 0, total = crouch ? 73 : 85, chose = 0;
        for (int t = 1; t <= total + 3; t++) { game_step(g, &in); if (count_ev(g, EV_SND_RIFLE)) shot = shot ? -1 : t; if (!chose && s->state == SO_CHOOSE) chose = t; }
        CHECK(shot == (crouch ? 51 : 57) && chose == total);
        free(g);
    }
    /* settled rifleman: after the 60-tick hold the wait is rerolled 30 + (r >> 10) and he stays; several shots, never leaves */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 1000, 0, SO_RIFLE, 0, 0, 125); s->i[1] = 1; int shots = 0;
      for (int t = 1; t <= 400; t++) { game_step(g, &in); shots += count_ev(g, EV_SND_RIFLE); CHECK(s->state == SO_RIFLE); }
      CHECK(shots >= 5 && shots <= 9); free(g); }   /* 12 + 45 for the first, then every 30..61 ticks */
    /* the action table of walk (r = rand >> 11: 2 aim A, 4 aim B, 6 stand) and near (1 aim A, 3 aim B, 5 stand, 9 crouch, 13 near throw); every other value does nothing */
    for (int near = 0; near < 2; near++) for (int r = 0; r < 16; r++) {
        unsigned seed = 1; for (;; seed++) if ((roll_n(seed, 1) >> 11) == r) break;
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, near ? 1000 : 2000, near ? SO_NEAR : SO_WALK, 0, 4, 87); g->rng = seed; game_step(g, &in);
        int want = SO_WALK + 0, anim = 88; want = near ? SO_NEAR : SO_WALK;
        if (!near && r == 2) { want = SO_AIM; anim = 14; } else if (!near && r == 4) { want = SO_AIM; anim = 1; } else if (!near && r == 6) { want = SO_RIFLE; anim = 125; }
        if (near && r == 1) { want = SO_AIM; anim = 14; } else if (near && r == 3) { want = SO_AIM; anim = 1; } else if (near && r == 5) { want = SO_RIFLE; anim = 125; }
        else if (near && r == 9) { want = SO_CROUCH; anim = 118; } else if (near && r == 13) { want = SO_GRENADE; anim = 93; }
        CHECK(s->state == want && s->anim == anim && (want == SO_AIM ? s->i[3] == (anim == 1) && s->speed == 4 : want == SO_RIFLE || want == SO_CROUCH || want == SO_GRENADE ? s->speed == 0 : 1));
        free(g);
    }
    /* the settled role pick (rand >> 13): 0 stand (125), 1 and 2 crouch (118), 3 grenadier (counter 93, wait 90) */
    for (int r = 0; r < 4; r++) {
        unsigned seed = 1; for (;; seed++) if ((roll_n(seed, 1) >> 13) == r) break;
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 600, SO_IDLE, 0, 0, 88); s->i[1] = 1; g->rng = seed; game_step(g, &in);
        CHECK(s->state == (r == 0 ? SO_RIFLE : r < 3 ? SO_CROUCH : SO_GRENADE) && s->i[0] == 1 + r && s->anim == (r == 0 ? 125 : r < 3 ? 118 : 93) && (r < 3 || s->timer == 90)); free(g);
    }
    /* settled hold: the new wait is exactly 30 + (rand >> 10) from the roll made on the tick the wait reaches 0 */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 1000, 0, SO_RIFLE, 0, 0, 137); s->i[1] = 1; s->i[2] = 1; s->timer = 1; g->rng = s3_seed(1, 20000); unsigned r0 = g->rng; game_step(g, &in);   /* a large roll, so a wrong shift shows */
      CHECK(s->timer == 30 + (roll_n(r0, 1) >> 10)); free(g); }
    /* shot height: 80 for the standing rifle, 100 for the crouching one (the tracer event carries the muzzle point) */
    for (int crouch = 0; crouch < 2; crouch++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 1000, 0, crouch ? SO_CROUCH : SO_RIFLE, 0, 0, crouch ? 124 : 137); s->i[2] = 1; s->timer = 16; s->pos[1] = 0; game_step(g, &in);
        int n; const GameEvent *e = game_events(g, &n), *f = NULL; for (int i = 0; i < n; i++) if (e[i].type == EV_SND_RIFLE) f = &e[i];
        CHECK(f && fabsf(f->pos[1] - (crouch ? 100 : 80)) < 1e-3f);   /* the soldier's y is 0 when the shot is made (the cell height follows in the common step) */ free(g);
    }
    /* near throw (0x23): counter 93 -> launch at 107 (tick 14) -> above 117 at tick 25: choose; one grenade */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 1000, SO_GRENADE, 0, 0, 93); unsigned seen = g->grenade_serial, at = 0, chose = 0;
      for (int t = 1; t <= 30; t++) { game_step(g, &in); if (g->grenade_serial != seen && !at) at = t; if (!chose && s->state == SO_CHOOSE) chose = t; }
      CHECK(at == 14 && chose == 25 && g->grenade_serial == seen + 1); free(g); }
    /* launch speeds: 40 for the near throw, 20 + (rand >> 11) for the grenadier (the fourth roll of the launch tick) */
    for (int settled = 0; settled < 2; settled++) {
        Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 1000, SO_GRENADE, 0, 0, 106); s->i[1] = settled; s->timer = 0; unsigned r0 = g->rng; game_step(g, &in);
        GameEnt *b = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_GRENADE) b = &g->ents[i];
        float want = settled ? 20.0f + (roll_n(r0, 4) >> 11) : 40.0f;
        float vy = b ? b->vel[1] + 1 : 0;   /* gravity -1 was applied by this tick's flight pass */
        CHECK(b && fabsf(sqrtf(b->vel[0] * b->vel[0] + vy * vy + b->vel[2] * b->vel[2]) - want) < 1e-3f); free(g);
    }
    /* a dying soldier takes the nearest-cell height too (orig 0x3C..0x42 >= 0x11): x 8990 is cell 0, interpolated 160 */
    { Game *g = s3_game(band_world(40)); GameEnt *s = s3_sol(g, 8990, 0, SO_IDLE, 0, 0, 80); s->pos[1] = 77; apply_hit(g, s, 0); game_step(g, &in); CHECK(s->state == SO_DYING && s->pos[1] == 0); free(g); }
    /* the common step keeps the product wide until the single store (x87), exit speed 6 and comfort scale included; the float formula gives other values here */
    for (int mode = 0; mode < 2; mode++) {
        float v = 6.0f * (mode ? 70 : 100) / 100, x0 = 0, w = 0, f = 0, d = 0;   /* search a start and a heading where the wide and the float formula part */
        for (int k = 0; k < 4000 && w == f; k++) { x0 = 20.1f + 0.013f * (k % 400); d = 0.3826834f + 1e-7f * (k / 400); w = f = x0; for (int t = 0; t < 100; t++) { w = (float)((double)w + (double)d * v); f += d * v; } }
        CHECK(mode == 0 || w != f);   /* at 70 % (speed 4.2) the float product rounds differently; at 6 the two agree */
        Game *g = s3_game(NULL); g->soldier_pct = mode ? 70 : 100; GameEnt *s = s3_sol(g, x0, 0, SO_WALK, 0, 6, 80); s->vel[0] = d; s->vel[2] = 0;
        for (int t = 0; t < 100; t++) { s->anim = 80; s->state = SO_WALK; game_step(g, &in); }
        CHECK(s->pos[0] == w); free(g);
    }
    { float y0 = 0, w = 0, f = 0;
      for (int k = 0; k < 400 && w == f; k++) { y0 = 233.123f + 0.01f * k; w = f = y0; for (int t = 0; t < 97; t++) { w = (float)((double)w - 2.4); f -= 2.4f; } }
      CHECK(w != f);
      Game *g = s3_game(band_world(0)); GameEnt *s = s3_sol(g, 0, 0, SO_EXIT, 0, 6, 87); s->pos[1] = y0; s->f[2] = 10; s->f[3] = 2.4f; s->vel[0] = s->vel[2] = 0;
      float e = y0; for (int t = 0; t < 97; t++) { e = (float)((double)e - 2.4); game_step(g, &in); CHECK(s->state == SO_EXIT && s->pos[1] == e); }
      free(g); }
    /* settled: no roll before counter 88 is seen at the start of the tick (87 only advances) */
    { Game *g = s3_game(NULL); GameEnt *s = s3_sol(g, 0, 600, SO_IDLE, 0, 0, 87); s->i[1] = 1; unsigned r0 = g->rng; game_step(g, &in); CHECK(g->rng == r0 && s->anim == 88 && s->state == SO_IDLE); free(g); }
}
/* S3: the bullet pool has no owner (0x416514 after the player test 0x416382): an enemy bullet kills a soldier on its line below Y 750 and tests the player at its end point */
static void test_s3_bullets(void) {
    GameInput in = { 0 };
    for (int c = 0; c < 4; c++) {   /* 0 hit, 1 lateral 31, 2 above Y 750, 3 below Y 750 (hit) */
        Game *g = s3_game(NULL); GameEnt *sd = s3_sol(g, c == 1 ? 31 : 0, 250, SO_IDLE, 0, 0, 80); sd->pos[1] = (c == 2 ? 750.1f : c == 3 ? 749.9f : 150) - 50; sd->hold = 1;
        GameEnt *b = ent_alloc(g, GK_EBULLET); b->active = 1; b->pos[0] = 0; b->pos[1] = c == 2 ? 750.1f : c == 3 ? 749.9f : 150; b->pos[2] = 500; b->vel[2] = -500; b->hp = 1; b->f[0] = 10; b->i[0] = 100;
        int enemy = g->enemy; unsigned r0 = g->rng; game_step(g, &in);
        int hit = c == 0 || c == 3;
        CHECK((sd->state == SO_DYING) == hit && (b->kind == GK_NONE) == hit && g->enemy == enemy - hit && rolls_between(r0, g->rng) == hit);   /* one roll at the hit: the sound */
        if (hit) { sd->hold = 0; r0 = g->rng; game_step(g, &in); CHECK(rolls_between(r0, g->rng) == 1 && sd->sub >= 0 && sd->sub <= 2); }   /* the pose roll is the next tick's (0x3C dispatch) */
        free(g);
    }
    /* the end point is tested, not the segment: a bullet passing through the aim point and ending 320 beyond it misses, one ending 280 beyond hits (< 300 of (0, 800, 0)) */
    for (int hit = 0; hit < 2; hit++) {
        Game *g = s3_game(NULL); g->cheat_shield = 0; int sh = g->shield;
        GameEnt *b = ent_alloc(g, GK_EBULLET); b->active = 1; b->pos[0] = 0; b->pos[1] = 800; b->pos[2] = hit ? 300 : 340; b->vel[2] = hit ? -580 : -660; b->hp = 1; b->f[0] = 300; b->i[0] = 100;
        game_step(g, &in); CHECK((b->kind == GK_NONE) == hit && g->shield == sh - hit);
        free(g);
    }
    /* the death pose follows the state at the hit: strafe / run A -> 4, B -> 5, a rifle hold -> 3 (no roll), anything else rolls; removed 14 ticks after the dispatch tick */
    for (int m = 0; m < 7; m++) {
        Game *g = s3_game(NULL); GameEnt *sd = s3_sol(g, 0, 2000, m < 4 ? (m & 2 ? SO_RUN : SO_STRAFE) : m == 6 ? SO_CROUCH : SO_RIFLE, 0, 0, 100);
        if (m < 4) sd->i[3] = m & 1; else { sd->i[2] = m == 4 || m == 6 ? 1 : 0; sd->i[1] = 0; }
        apply_hit(g, sd, 0); CHECK(sd->state == SO_DYING);
        unsigned r0 = g->rng; game_step(g, &in);
        int want = m < 4 ? (m & 1 ? 5 : 4) : m == 4 ? 3 : -1;
        if (want >= 0) CHECK(g->rng == r0 && sd->sub == want); else CHECK(rolls_between(r0, g->rng) == 1 && sd->sub >= 0 && sd->sub <= 2);
        int t = 0; while (sd->state == SO_DYING && t < 40) { game_step(g, &in); t++; }
        CHECK(t == 14 && sd->state == SO_DEAD && sd->kind == GK_SOLDIER && sd->active == 1);
        free(g);
    }
    /* the random pose: rand >> 13 of 0 or 1 -> 0, 2 -> 1, 3 -> 2 */
    for (int r = 0; r < 4; r++) {
        Game *g = s3_game(NULL); GameEnt *sd = s3_sol(g, 0, 2000, SO_IDLE, 0, 0, 100); apply_hit(g, sd, 0);
        unsigned seed = 1; for (;; seed++) if ((roll_n(seed, 1) >> 13) == r) break;
        g->rng = seed; game_step(g, &in); CHECK(sd->sub == (r < 2 ? 0 : r - 1)); free(g);
    }
    /* a hanging paratrooper is not a bullet target of the pool (state 1, SPEC-GAME-086) */
    { GameWorld w = *shape_world(BIGV, 0); ObhShape s8[8]; memcpy(s8, w.shapes.shapes, 7 * sizeof *s8);
      s8[7] = (ObhShape){ 0, 0, 0 }; w.shapes.shapes = s8; w.shapes.n_shapes = 8;
      Game *g = s3_game(&w); GameEnt *sd = s3_sol(g, 0, 250, SO_FALL, 0, 0, 230); sd->pos[1] = 100; sd->hold = 1;
      GameEnt *b = ent_alloc(g, GK_EBULLET); b->active = 1; b->pos[1] = 150; b->pos[2] = 500; b->vel[2] = -500; b->hp = 1; b->f[0] = 10; b->i[0] = 100;
      game_step(g, &in); CHECK(sd->state == SO_FALL && b->kind != GK_NONE); free(g); }
    /* the soldier test also runs on the tick the bullet hit the player (0x4164C3 follows 0x416382 either way) */
    { Game *g = s3_game(NULL); g->cheat_shield = 0; int sh = g->shield; GameEnt *sd = s3_sol(g, 0, 350, SO_IDLE, 0, 0, 80); sd->pos[1] = 699; sd->hold = 1;
      GameEnt *b = ent_alloc(g, GK_EBULLET); b->active = 1; b->pos[1] = 749; b->pos[2] = 600; b->vel[2] = -500; b->hp = 1; b->f[0] = 300; b->i[0] = 100;
      game_step(g, &in); CHECK(b->kind == GK_NONE && g->shield == sh - 1 && sd->state == SO_DYING); free(g); }
    /* with the sound off neither the armour roll nor the death sound roll is made (flag 0x43B07C) */
    { Game *g = s3_game(NULL); g->sound_on = 0; GameEnt *sd = s3_sol(g, 0, 250, SO_IDLE, 0, 0, 80); sd->pos[1] = 100; sd->hold = 1;
      GameEnt *b = ent_alloc(g, GK_EBULLET); b->active = 1; b->pos[1] = 150; b->pos[2] = 500; b->vel[2] = -500; b->hp = 1; b->f[0] = 10; b->i[0] = 100;
      unsigned r0 = g->rng; game_step(g, &in); CHECK(sd->state == SO_DYING && g->rng == r0);
      g->cheat_shield = 0; player_hurt(g, 1); CHECK(g->rng == r0); free(g); }
}
static void test_s2_shell(void) {
    GameInput in = { 0 };
    /* player hit: < 250 from (0, 800, 0) at the end point; a shell whose segment crosses the player but ends 251 away misses */
    static const struct { float z; int hit; } HIT[] = { { -200, 1 }, { -249, 1 }, { -251, 0 }, { -500, 0 } };
    for (int i = 0; i < 4; i++) {
        Game *g = so_game(); GameEnt *sh = ent_alloc(g, GK_ESHELL); sh->active = 1; sh->pos[0] = 0; sh->pos[1] = 800; sh->pos[2] = 500; sh->vel[2] = HIT[i].z - 500; sh->hp = 5; sh->f[0] = 250; sh->i[0] = 100;
        int s0 = g->shield; game_step(g, &in);
        CHECK(g->shield == s0 - (HIT[i].hit ? 5 : 0) && (sh->kind == GK_NONE) == HIT[i].hit);
        free(g);
    }
    /* ground impact: 30 rolls when |x| or |z| of the impact exceeds 400 (per axis: (399, 399) is 564 away and makes none), for both owners of the pool */
    static const struct { float x, z; int rolls; } IMP[] = { { 401, 0, 30 }, { 0, -401, 30 }, { -401, 0, 30 }, { 399, 399, 0 }, { 400, 400, 0 }, { 0, 400, 0 } };
    for (int i = 0; i < 6; i++) for (int k = 0; k < 2; k++) {
        Game *g = so_game(); GameEnt *sh = ent_alloc(g, k ? GK_PSHELL : GK_ESHELL); sh->active = 1; sh->pos[0] = IMP[i].x; sh->pos[1] = 50; sh->pos[2] = IMP[i].z; sh->i[0] = 100; sh->hp = 5; sh->f[0] = 250;
        unsigned before = g->rng; game_step(g, &in); CHECK(rolls_between(before, g->rng) == IMP[i].rolls && sh->kind == GK_NONE);
        /* SPEC-ENGINE-080: those 30 rolls are six black-smoke puffs of five rolls (x, z, vx, vz, vy); none when no rolls */
        CHECK(count_ev(g, EV_FX_PUFF) == (IMP[i].rolls ? 6 : 0));
        if (IMP[i].rolls) {
            const GameEvent *pf = NULL; for (int e = 0; e < g->n_events && !pf; e++) if (g->events[e].type == EV_FX_PUFF) pf = &g->events[e];
            CHECK(fabsf(pf->pos[0] - (IMP[i].x + (roll_n(before, 1) - 16384) * 0.004f)) < 1e-2f && fabsf(pf->pos[2] - (IMP[i].z + (roll_n(before, 2) - 16384) * 0.004f)) < 1e-2f);
            CHECK(fabsf(pf->vel[0] - (roll_n(before, 3) - 16384) * 0.004f) < 1e-3f && fabsf(pf->vel[2] - (roll_n(before, 4) - 16384) * 0.004f) < 1e-3f && fabsf(pf->vel[1] - roll_n(before, 5) * 0.003f) < 1e-3f);
        }
        free(g);
    }
    /* soldiers within 400 of the impact are blasted after the 30 debris rolls (the soldier gets roll 31), at 401 they are not */
    for (int near = 0; near < 2; near++) {
        Game *g = so_game(); GameEnt *sd = spawn_soldier(g, 500 + (near ? 399 : 401), 0, 0, SO_IDLE, -1); sd->hold = 1;
        GameEnt *sh = ent_alloc(g, GK_ESHELL); sh->active = 1; sh->pos[0] = 500; sh->pos[1] = 50; sh->pos[2] = 0; sh->i[0] = 100; sh->hp = 5; sh->f[0] = 250;
        unsigned before = g->rng; game_step(g, &in);
        CHECK(near ? (sd->state == SO_BLAST && fabsf(sd->vel[1] - (20 + roll_n(before, 31) * 0.0005f)) < 1e-4f) : (sd->state == SO_IDLE && rolls_between(before, g->rng) == 30));
        free(g);
    }
    /* the ground is the nearest cell for shells and for pool bullets (S3, 0x4158C3..0x41593B), never the interpolated height: at x = 8999 the wall (cell 7 -> 56) is one column away: nearest 0, bilinear about 56 */
    for (int k = 0; k < 4; k++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", band_world(7), 3);
        GameEnt *sh = ent_alloc(g, k == 3 ? GK_PBULLET : k == 1 ? GK_EBULLET : k ? GK_PSHELL : GK_ESHELL); sh->active = 1; sh->pos[0] = 8999; sh->pos[1] = 30; sh->pos[2] = 0; sh->i[0] = 100; sh->hp = 1; sh->f[0] = 10;
        game_step(g, &in); CHECK(sh->kind != GK_NONE);   /* flies on over the nearest cell 0 (interpolated it would be about 54, above y 30) */
        sh->kind = GK_NONE; sh->active = 0;
        sh = ent_alloc(g, k == 3 ? GK_PBULLET : k == 1 ? GK_EBULLET : k ? GK_PSHELL : GK_ESHELL); sh->active = 1; sh->pos[0] = 9001; sh->pos[1] = 30; sh->pos[2] = 0; sh->i[0] = 100; sh->hp = 1; sh->f[0] = 10;
        game_step(g, &in); CHECK(sh->kind == GK_NONE);   /* column 1200 is the wall (56): the other side of the cell boundary hits */
        free(g);
    }
    /* beyond |x| or |z| 15000 (0x417BF8..0x417C57) a shell is only tested for y < 0 and freed silently (no dust, no rolls, no soldier loop); y >= 0 it flies on; 14999 is the inside branch (impact, 30 rolls) */
    static const struct { float x, z, y; int dead, rolls, dust; } BAND[] = {
        { 14999, 0, 50, 1, 30, 1 }, { 15000, 0, 50, 0, 0, 0 }, { 15000, 0, -5, 1, 0, 0 }, { 0, 15000, 50, 0, 0, 0 }, { 0, -15000, -5, 1, 0, 0 }, { -15001, 0, 50, 0, 0, 0 }, { 0, 14999, 50, 1, 30, 1 } };
    for (int i = 0; i < 7; i++) for (int k = 0; k < 2; k++) {
        Game *g = so_game(); GameEnt *sh = ent_alloc(g, k ? GK_PSHELL : GK_ESHELL); sh->active = 1; sh->pos[0] = BAND[i].x; sh->pos[1] = BAND[i].y; sh->pos[2] = BAND[i].z; sh->i[0] = 100; sh->hp = 5; sh->f[0] = 250;
        GameEnt *sd = spawn_soldier(g, BAND[i].x + 100, BAND[i].z, 0, SO_IDLE, -1); sd->hold = 1;
        unsigned before = g->rng; game_step(g, &in);
        CHECK((sh->kind == GK_NONE) == BAND[i].dead && rolls_between(before, g->rng) == BAND[i].rolls + (BAND[i].dust ? 3 : 0) && (count_ev(g, EV_FX_DUST) > 0) == BAND[i].dust && (sd->state == SO_IDLE) == !BAND[i].dust);
        free(g);
    }
}

/* T1 (KNOWN-GAPS 75..77): ground East/West X-then-Z roll order, APC3 spawn rand>>12 roll, and Delay-less t=0 spawn. */
static void test_t1_spawn_ring_order(void) {
    static const char *const KIND[2] = { "TANK", "APC1" };
    static const char *const SIDE[4] = { "North", "South", "East", "West" };
    static const float YAW[4] = { 180, 0, 90, 270 };
    static const int SLOT[2] = { 0x25, 0x49 };
    unsigned seed = 1;
    while ((roll_n(seed, 1) >> 1) == (roll_n(seed, 2) >> 1) || (roll_n(seed, 1) >> 4) == (roll_n(seed, 2) >> 4)) seed++;
    GameInput in = { 0 };
    for (int k = 0; k < 2; k++) for (int s = 0; s < 4; s++) {
        char lv[128]; snprintf(lv, sizeof lv, "Ammo 400 5 10 0\nDaytime\nObject %s\n%s\nDelay 1\nEnd\n", KIND[k], SIDE[s]);
        Game *g = mk(lv, NULL, seed); unsigned r0 = g->rng; game_step(g, &in);
        const GameEnt *e = &g->ents[SLOT[k]];
        float want_x = s < 2 ? (float)(roll_n(seed, 1) >> 1) - 8192 : (s == 2 ? 1 : -1) * (7500.0f + (roll_n(seed, 1) >> 4));
        float want_z = s < 2 ? (s == 1 ? 1 : -1) * (7500.0f + (roll_n(seed, 2) >> 4)) : (float)(roll_n(seed, 2) >> 1) - 8192;
        CHECK(rolls_between(r0, g->rng) == 2 && e->yaw == YAW[s] && e->pos[0] == want_x && e->pos[2] == want_z);
        free(g);
    }
}
static void test_t1_apc3_spawn_roll(void) {
    unsigned seed = 1;
    while ((roll_n(seed, 1) >> 13) == (roll_n(seed, 2) >> 13)) seed++;
    GameInput in = { 0 };
    Game *g2 = mk("Ammo 400 5 10 0\nDaytime\nObject APC2\nSouth\nDelay 1\nEnd\n", NULL, seed);
    Game *g3 = mk("Ammo 400 5 10 0\nDaytime\nObject APC3\nSouth\nDelay 1\nEnd\n", NULL, seed);
    unsigned r2 = g2->rng, r3 = g3->rng;
    game_step(g2, &in); game_step(g3, &in);
    const GameEnt *e3 = &g3->ents[0x51];
    CHECK(rolls_between(r2, g2->rng) == 2 && rolls_between(r3, g3->rng) == 3);
    CHECK(e3->pos[0] == (float)(roll_n(seed, 2) >> 1) - 8192 && e3->pos[2] == 7500.0f + (roll_n(seed, 3) >> 4));
    free(g2); free(g3);
    /* without a side keyword, the 0x4066cd roll still runs before side_of (roll 2 picks the side) */
    static const float YAW[4] = { 180, 0, 90, 270 };
    Game *g0 = mk("Ammo 400 5 10 0\nDaytime\nObject APC3\nDelay 1\nEnd\n", NULL, seed);
    unsigned r0 = g0->rng; game_step(g0, &in);
    CHECK(rolls_between(r0, g0->rng) == 4 && g0->ents[0x51].yaw == YAW[roll_n(seed, 2) >> 13]);
    free(g0);
}
static void test_t1_tick0_no_delay(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject JET\nSouth\nObjectInc\nDelay 30\nObject TANK\nSouth\nObjectInc\nDelay 30\nObjectInc\nDelay 0\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    CHECK(g->tick == 0);
    CHECK(g->ents[0x75].active && g->ents[0x75].state != GU_SPAWN);
    CHECK(g->ents[0x25].active && g->ents[0x25].state == 2 && hypotf(g->ents[0x25].pos[0], g->ents[0x25].pos[2]) > 7000);
    CHECK(!g->ents[0x76].active && g->ents[0x76].delay == 30 && g->ents[0x76].state == GU_SPAWN);
    CHECK(!g->ents[0x26].active && g->ents[0x26].delay == 30 && g->ents[0x26].state == GU_SPAWN);
    CHECK(!g->ents[0x27].active && g->ents[0x27].delay == 0);
    steps(g, &in, 29);
    CHECK(!g->ents[0x76].active && g->ents[0x76].delay == 1 && !g->ents[0x26].active && g->ents[0x26].delay == 1);
    game_step(g, &in);
    CHECK(g->tick == 30 && g->ents[0x76].active && g->ents[0x76].state != GU_SPAWN);
    CHECK(g->ents[0x26].active && g->ents[0x26].state == 2 && !g->ents[0x27].active);
    free(g);
}

static void test_a2_exit_state0(void) {
    GameInput in = { 0 };
    /* CH53 orig 12 -> 0 -> inactive (0x40FEAC, 0x40ECF8): two tail ticks, 0 rand calls, no respawn */
    Game *g = wave2b_game(1);
    GameEnt *ch = spawn_unit(g, GK_CH53, 0xB2, 60100, 4000, 0, 12);
    ch->yaw = 90; ch->speed = 140; ch->delay = 0;
    unsigned r0 = g->rng; float x0 = ch->pos[0];
    game_step(g, &in);
    CHECK(ch->active && ch->kind == GK_CH53 && ch->state == 0 && ch->pos[0] < x0 - 100 && g->rng == r0);
    float x1 = ch->pos[0];
    game_step(g, &in);
    CHECK(!ch->active && ch->kind == GK_NONE && ch->pos[0] < x1 - 100 && g->rng == r0);
    float x2 = ch->pos[0];
    steps(g, &in, 3);
    CHECK(!ch->active && ch->pos[0] == x2 && g->rng == r0);
    free(g);
    /* C130 orig 4 -> 0 -> inactive (0x40A35E, 0x409452): final tail tick on orig 0, 0 rand calls */
    g = wave2b_game(1);
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 48100, 4000, 0, 2);
    c->yaw = 270; c->speed = 140; c->i[0] = 2; c->i[1] = 1; c->delay = 0;
    r0 = g->rng; x0 = c->pos[0];
    game_step(g, &in);
    CHECK(c->active && c->kind == GK_C130 && c->state == 0 && fabsf(c->pos[0] - (x0 + 140)) < 1e-2f && g->rng == r0);
    x1 = c->pos[0];
    game_step(g, &in);
    CHECK(!c->active && c->kind == GK_NONE && fabsf(c->pos[0] - (x1 + 140)) < 1e-2f && g->rng == r0);
    x2 = c->pos[0];
    steps(g, &in, 3);
    CHECK(!c->active && c->pos[0] == x2 && g->rng == r0);
    free(g);
}

static void test_a3_terrain_debris(void) {
    GameInput in = { 0 };
    static const int PK[4] = { GK_EROCKET, GK_BOMB, GK_MISSILE, GK_GRENADE };
    /* 1. Nearest-cell height (band_world(7): col 1199 = 0, col 1200 = 56; interpolated at x=8999 is ~54) */
    for (int k = 0; k < 4; k++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", band_world(7), 3);
        GameEnt *p = ent_alloc(g, PK[k]); p->active = 1; p->pos[0] = 8999; p->pos[1] = 30; p->pos[2] = 0; p->i[0] = 100;
        game_step(g, &in); CHECK(p->kind == PK[k]);
        p->kind = GK_NONE; p->active = 0;
        p = ent_alloc(g, PK[k]); p->active = 1; p->pos[0] = 9001; p->pos[1] = 30; p->pos[2] = 0; p->i[0] = 100;
        game_step(g, &in); CHECK(p->kind == GK_NONE);
        free(g);
    }
    /* 2. Outside 15000: y >= 0 flies on, y < 0 frees silently (0 rolls, no explosion, nearby soldier untouched) */
    for (int k = 0; k < 4; k++) {
        for (int neg = 0; neg < 2; neg++) {
            Game *g = so_game();
            GameEnt *sd = spawn_soldier(g, 15100, 0, 0, SO_IDLE, -1); sd->hold = 1;
            GameEnt *p = ent_alloc(g, PK[k]); p->active = 1; p->pos[0] = 15000; p->pos[1] = neg ? -5.0f : 50.0f; p->pos[2] = 0; p->i[0] = 100;
            unsigned before = g->rng; game_step(g, &in);
            CHECK((p->kind == GK_NONE) == neg && rolls_between(before, g->rng) == 0 && count_ev(g, EV_FX_EXPLOSION) == 0 && sd->state == SO_IDLE);
            free(g);
        }
    }
    /* 3. Rocket expiry fall-through (0x41bae9, 0x41c654): expired above ground = 0 rolls; below ground = 30 rolls + soldier blast */
    for (int below = 0; below < 2; below++) {
        Game *g = so_game();
        GameEnt *sd = spawn_soldier(g, 600, 0, 0, SO_IDLE, -1); sd->hold = 1;
        GameEnt *r = ent_alloc(g, GK_EROCKET); r->active = 1; r->pos[0] = 500; r->pos[1] = below ? 50.0f : 200.0f; r->pos[2] = 0; r->i[0] = 1;
        unsigned before = g->rng; game_step(g, &in);
        CHECK(r->kind == GK_NONE);
        if (below) CHECK(sd->state == SO_BLAST && rolls_between(before, g->rng) == 33 && fabsf(sd->vel[1] - (20 + roll_n(before, 31) * 0.0005f)) < 1e-4f);
        else CHECK(sd->state == SO_IDLE && rolls_between(before, g->rng) == 0 && count_ev(g, EV_FX_EXPLOSION) == 0);
        free(g);
    }
    /* 4. 30 debris rolls on Bomb/Rocket (radial > 400) and Player Missile (per-axis |x|>400 || |z|>400), before soldier blast */
    for (int k = 0; k < 2; k++) {   /* 0 = GK_BOMB, 1 = GK_MISSILE */
        static const struct { float x, z; int rolls[2]; } D[] = {
            { 300, 300, { 30, 0 } }, { 280, 280, { 0, 0 } }, { 401, 0, { 30, 30 } }, { 400, 400, { 30, 0 } }
        };
        for (int i = 0; i < 4; i++) {
            Game *g = so_game();
            GameEnt *p = ent_alloc(g, k ? GK_MISSILE : GK_BOMB);
            p->active = 1; p->pos[0] = D[i].x; p->pos[1] = 50; p->pos[2] = D[i].z; p->i[0] = 100;
            unsigned before = g->rng; game_step(g, &in);
            CHECK(p->kind == GK_NONE && rolls_between(before, g->rng) == D[i].rolls[k]);
            free(g);
        }
        Game *g = so_game();
        GameEnt *sd = spawn_soldier(g, 800, 0, 0, SO_IDLE, -1); sd->hold = 1;
        GameEnt *p = ent_alloc(g, k ? GK_MISSILE : GK_BOMB);
        p->active = 1; p->pos[0] = 500; p->pos[1] = 50; p->pos[2] = 0; p->i[0] = 100;
        unsigned before = g->rng; game_step(g, &in);
        CHECK(sd->state == SO_BLAST && rolls_between(before, g->rng) == 33 && fabsf(sd->vel[1] - (20 + roll_n(before, 31) * 0.0005f)) < 1e-4f);
        free(g);
    }
}

static void test_a4_grenade_launch_dir(void) {
    /* BH2.exe @ 0x41272f..0x41280f: velocity direction uses s->pos[1] (feet), while spawn pos_y = s->pos[1] + 120 */
    Game *g = so_game();
    GameInput in = { 0 };
    GameEnt *s = spawn_soldier(g, 0, 1000, 100, SO_GRENADE, -1);
    s->anim = 106; s->i[1] = 0; s->speed = 0;
    unsigned seed = g->rng;
    float tx = (float)(roll_n(seed, 1) >> 6) - 256, ty = 1024 + (float)(roll_n(seed, 2) >> 5), tz = (float)(roll_n(seed, 3) >> 6) - 256;
    float dx = tx - 0, dy = ty - 100, dz = tz - 1000, l = sqrtf(dx * dx + dy * dy + dz * dz);
    float vy0 = dy / l * 40.0f - 1.0f;   /* update_projectiles subtracts 1 gravity and steps on the launch tick */
    game_step(g, &in);
    GameEnt *gr = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_GRENADE) gr = &g->ents[i];
    CHECK(gr != NULL && fabsf(gr->vel[1] - vy0) < 1e-4f && fabsf(gr->pos[1] - (220 + vy0)) < 1e-3f);
    free(g);
}

static void test_a5_gun_phase(void) {
    /* Free-running 0x44784c phase (starts at 1 for tick 1, advances even without fire, resets only on Spacebar 0x401404) */
    Game *g = mk("Ammo 400 5 10 0\nAltGun\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    CHECK(g->gun_phase == 1);
    for (int t = 1; t <= 4; t++) game_step(g, &in);   /* ticks 1..4 idle: phase 1->2->0->1->2 */
    CHECK(g->gun_phase == 2);
    in.fire = 1;
    int fired = 0;
    for (int t = 5; t <= 9; t++) { game_step(g, &in); if (count_ev(g, EV_SND_MG)) fired = (fired << 4) | t; }
    CHECK(fired == 0x69);                              /* matches snd-l1-weapons orig ticks 6, 9 */
    in.fire = 0; in.next_weapon = 1; game_step(g, &in);
    CHECK(g->weapon == 1 && g->gun_phase == 0);
    free(g);

    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    in = (GameInput){ 0 };
    for (int t = 1; t <= 4; t++) game_step(g, &in);
    in.fire = 1; fired = 0;
    for (int t = 5; t <= 14; t++) { game_step(g, &in); if (count_ev(g, EV_SND_MG)) fired = (fired << 4) | t; }
    CHECK(fired == 0x7AE);                             /* matches snd-l24-weapons orig ticks 7, 10, 14 */
    free(g);
}

static void test_a6_sound_toggle(void) {
    /* S key / Fx off (0x43b07c == 0, 0x401775..0x401810): suppresses all EV_SND_* and keeps paused S in sync */
    Game *g = mk("Ammo 400 5 10 0\nAltGun\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    CHECK(g->sound_on == 1);
    in.sound_toggle = 1; game_step(g, &in);
    CHECK(g->sound_on == 0);
    in.sound_toggle = 0; in.fire = 1;
    unsigned r0;
    for (int t = 0; t < 6; t++) {
        game_step(g, &in);
        for (int i = 0; i < g->n_events; i++) CHECK(g->events[i].type > EV_SND_CANNONFAR);
    }
    CHECK(g->bullets < 400);                           /* gun still fired */
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[1] = 105; sh->pos[2] = 500; sh->vel[1] = -20;
    in.fire = 0; game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && !count_ev(g, EV_SND_EXMUFFLE));
    r0 = g->rng; player_hurt(g, 1);
    CHECK(g->rng == r0 && !count_ev(g, EV_SND_ARMOUR));
    in.pause = 1; in.sound_toggle = 1; game_step(g, &in);
    CHECK(g->paused == 1 && g->sound_on == 0);         /* paused S does not toggle */
    in.sound_toggle = 0; game_step(g, &in);            /* unpause */
    in.pause = 0; in.sound_toggle = 1; game_step(g, &in);
    CHECK(g->sound_on == 1);
    in.sound_toggle = 0; in.fire = 1;
    int mg = 0; for (int t = 0; t < 3; t++) { game_step(g, &in); mg += count_ev(g, EV_SND_MG); }
    CHECK(mg == 1);
    free(g);
}

static void test_a9_shot_down_fall(void) {
    GameInput in = { 0 };
    /* 1. Cobra shot down via game_step (part 1 -> 2 HP -> GU_DEAD_FALL with i[3]=1 -> orig 0xE start -> orig 0xF fall) */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", shape_world(BIGV, 1), 1);
    GameEnt *cb = spawn_unit(g, GK_COBRA, 0x8E, 0, 1500, 2000, 2);
    cb->hp = 2; cb->speed = 100; cb->yaw = 0; cb->hold = 1;
    GameEnt *pb = ent_alloc(g, GK_PBULLET); pb->active = 1; pb->pos[0] = 0; pb->pos[1] = 1500; pb->pos[2] = 1700; pb->vel[2] = 500;
    g->enemy = 20;
    game_step(g, &in);
    CHECK(cb->state == GU_DEAD_FALL && cb->i[3] == 1 && cb->accel == 0 && g->enemy == 20);
    g->world = NULL; cb->hold = 0;

    /* orig 0xE start tick: 2 rnd calls, no smoke, accel=-1, vyt=-1, vel[1]=0, shared tail runs */
    unsigned r0 = g->rng; float spd0 = cb->speed, y0 = cb->pos[1];
    game_step(g, &in);
    CHECK(rolls_between(r0, g->rng) == 2 && count_ev(g, EV_FX_SMOKE) == 0);
    CHECK(cb->i[3] == 0 && cb->accel == -1.0f && cb->vyt == -1.0f && cb->vel[1] == 0.0f);
    CHECK(cb->tturn == (float)(roll_n(r0, 1) >> 13) && cb->tprate == (float)((roll_n(r0, 2) >> 10) - 16));
    CHECK(fabsf(cb->speed - (spd0 - 1.0f)) < 1e-4f && fabsf(cb->f[3] - 0.05f * cb->tturn) < 1e-4f && fabsf(cb->prate - 0.05f * cb->tprate) < 1e-4f);
    CHECK(cb->vy != 0.0f && cb->pos[1] != y0);

    /* orig 0xF fall ticks: smoke only on odd g->tick (0x44789C == 0 -> 3 rnd calls), even g->tick -> 0 rnd calls */
    g->tick = 2; r0 = g->rng;
    game_step(g, &in);
    CHECK(rolls_between(r0, g->rng) == 0 && count_ev(g, EV_FX_SMOKE) == 0 && cb->vel[1] == -1.0f);
    g->tick = 3; r0 = g->rng;
    game_step(g, &in);
    CHECK(rolls_between(r0, g->rng) == 3 && count_ev(g, EV_FX_SMOKE) == 1 && cb->vel[1] == -2.0f);

    /* Cobra low-speed wobble (<30) in crash fall */
    cb->speed = 10; cb->roll = 0; cb->f[3] = 0; cb->tturn = 0; g->wob[2] = 90.0f;
    game_step(g, &in);
    CHECK(cb->roll != 0.0f);
    free(g);

    /* Nearest-cell ground impact (< ground + 200) and player blast (|x|,|z| < 300) for Cobra */
    for (int side = 0; side < 2; side++) {
        g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", band_world(7), 1);
        cb = spawn_unit(g, GK_COBRA, 0x8E, side ? 9001 : 8999, 210, 0, GU_DEAD_FALL);
        cb->speed = 0; cb->vel[1] = 0; cb->i[3] = 0; g->enemy = 20;
        game_step(g, &in);
        if (side) CHECK(cb->kind == GK_NONE && g->enemy == 10 && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_CRASH));
        else CHECK(cb->kind == GK_COBRA && g->enemy == 20);
        free(g);
    }
    for (int in_blast = 1; in_blast >= 0; in_blast--) {
        g = so_game(); g->shield = 100; g->enemy = 20; g->shake = 0;
        cb = spawn_unit(g, GK_COBRA, 0x8E, in_blast ? 299 : 300, 250, 0, GU_DEAD_FALL);
        cb->speed = 0; cb->vel[1] = 0; cb->i[3] = 0;
        game_step(g, &in);
        CHECK(cb->kind == GK_NONE && g->enemy == 10 && g->shield == (in_blast ? 95 : 100) && g->shake == (in_blast ? 2.0f : 0.0f));
        free(g);
    }

    /* 2. CH53 shot down via game_step (part 1 -> 2 HP -> orig 0xD start -> orig 0xE fall -> ground + 300) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", shape_world(BIGV, 1), 1);
    GameEnt *ch = spawn_unit(g, GK_CH53, 0xB2, 0, 1500, 2000, 2);
    ch->hp = 2; ch->speed = 100; ch->yaw = 0; ch->hold = 1; g->enemy = 20;
    pb = ent_alloc(g, GK_PBULLET); pb->active = 1; pb->pos[0] = 0; pb->pos[1] = 1500; pb->pos[2] = 1700; pb->vel[2] = 500;
    game_step(g, &in);
    CHECK(ch->state == GU_DEAD_FALL && ch->i[3] == 1 && g->enemy == 14);
    g->world = NULL; ch->hold = 0;

    /* orig 0xD start tick: 2 rnd calls, no smoke, tail runs */
    r0 = g->rng; spd0 = ch->speed;
    game_step(g, &in);
    CHECK(rolls_between(r0, g->rng) == 2 && count_ev(g, EV_FX_SMOKE) == 0);
    CHECK(ch->i[3] == 0 && ch->accel == -1.0f && ch->vyt == -1.0f && ch->vel[1] == 0.0f);
    CHECK(fabsf(ch->speed - (spd0 - 1.0f)) < 1e-4f && ch->vy == -1.0f && fabsf(ch->pos[1] - 1499.0f) < 1e-3f);

    /* orig 0xE fall ticks: smoke only on odd g->tick */
    g->tick = 2; r0 = g->rng;
    game_step(g, &in);
    CHECK(rolls_between(r0, g->rng) == 0 && count_ev(g, EV_FX_SMOKE) == 0 && ch->vel[1] == -1.0f);
    g->tick = 3; r0 = g->rng;
    game_step(g, &in);
    CHECK(rolls_between(r0, g->rng) == 3 && count_ev(g, EV_FX_SMOKE) == 1 && ch->vel[1] == -2.0f);
    free(g);

    /* CH53 nearest-cell impact (< ground + 300) and NO player/enemy damage */
    for (int side = 0; side < 2; side++) {
        g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", band_world(7), 1);
        ch = spawn_unit(g, GK_CH53, 0xB2, side ? 9001 : 8999, 310, 0, GU_DEAD_FALL);
        ch->speed = 0; ch->vel[1] = 0; ch->i[3] = 0; g->enemy = 20;
        game_step(g, &in);
        if (side) CHECK(ch->kind == GK_NONE && g->enemy == 20 && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_CRASH));
        else CHECK(ch->kind == GK_CH53 && g->enemy == 20);
        free(g);
    }
    g = so_game(); g->shield = 100; g->enemy = 20; g->shake = 0;
    ch = spawn_unit(g, GK_CH53, 0xB2, 0, 350, 0, GU_DEAD_FALL);
    ch->speed = 0; ch->vel[1] = 0; ch->i[3] = 0;
    game_step(g, &in);
    CHECK(ch->kind == GK_NONE && g->shield == 100 && g->shake == 0.0f && g->enemy == 20);
    free(g);
}

/* A10: WPN-06 (part >= 3 deals 0 HP + spark, C130 crash subtracts troops at terrain), WPN-21 (360 wrap, unshaken shots, view_shake phase),
   WPN-22 (jet bullet -801*Col2), WPN-23/24 (APC3 3D <300 vs Cobra ground <300), LVL-23 (far lane == -4096 shifts to -8192). */
static void test_a10_wpn_and_lvl23(void) {
    GameInput in = { 0 };

    /* 1. WPN-06: part >= 3 deals 0 HP, emits EV_FX_SPARK and never EV_FX_SMOKE */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", shape_world(BIGV, 3), 1);
    GameEnt *jt = spawn_unit(g, GK_JET, 0x75, 0, 2000, 2000, 2); jt->hp = 4; jt->hold = 1;
    { float a[3] = { 0, 2000, 1700 }, b[3] = { 0, 2000, 2300 }; fly(g, GK_PBULLET, a, b); }
    CHECK(jt->hp == 4 && jt->state == 2 && count_ev(g, EV_FX_SPARK) == 1 && count_ev(g, EV_FX_SMOKE) == 0);
    for (int i = 0; i < g->n_events; i++) if (g->events[i].type == EV_FX_SPARK) CHECK(g->events[i].arg == 500);
    free(g);

    /* WPN-06: C130 hp <= 0 crash keeps ENEMY until terrain impact (0x40a6be); part 0 shatters & subtracts immediately */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\ntroops1 5\ntroops2 3\nEnd\n", shape_world(BIGV, 1), 1);
    GameEnt *c1 = &g->ents[0xd2]; c1->pos[0] = 0; c1->pos[1] = 1350; c1->pos[2] = 2000; c1->yaw = 0; c1->speed = 0; c1->hp = 1; c1->hold = 1;
    CHECK(g->enemy == 8);
    { float a[3] = { 0, 1350, 1700 }, b[3] = { 0, 1350, 2300 }; fly(g, GK_PBULLET, a, b); }
    CHECK(c1->state == GU_DEAD_FALL && g->enemy == 8 && g->c130_left[0][4] == 5 && g->c130_left[0][5] == 3);
    c1->hold = 0; c1->pos[1] = 190; c1->vel[1] = -20;
    game_step(g, &in);
    CHECK(c1->kind == GK_NONE && g->enemy == 0 && count_ev(g, EV_SND_CRASH));
    free(g);

    /* 2. WPN-21: yaw == 360 stays 360, > 360 wraps; shots are unshaken; view_shake leads shake by one CamMatrix step */
    g = so_game();
    g->yaw = 358.0f; in.mouse_x = -100; game_step(g, &in);   /* 358 - (-100)*0.02 = 360.0 exact */
    CHECK(g->yaw == 360.0f);
    in.mouse_x = -50; game_step(g, &in);                    /* 360 + 1 -> wraps to 1.0 */
    CHECK(fabsf(g->yaw - 1.0f) < 1e-4f);
    in.mouse_x = 0; g->yaw = 180.0f; g->pitch = 0; g->shake = 2.0f; g->bullets = 100; in.fire = 1;
    game_step(g, &in);                                      /* view_shake = 2.0, shake -> -1.7, bullet fires along unshaken yaw=180 (+Z) */
    CHECK(fabsf(g->view_shake - 2.0f) < 1e-4f && fabsf(g->shake + 1.7f) < 1e-4f);
    GameEnt *pb = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_PBULLET) pb = &g->ents[i];
    CHECK(pb && fabsf(pb->vel[0]) < 1e-3f && pb->vel[2] > 499.0f);
    in.fire = 0;
    /* On hit tick: view_shake stays 0 for that frame's render, shake = 2.0; next tick view_shake = 2.0, shake = -1.7 */
    g->shake = 0; g->view_shake = 0; g->shield = 100;
    GameEnt *bm = ent_alloc(g, GK_BOMB); bm->active = 1; bm->pos[0] = 0; bm->pos[1] = 5; bm->pos[2] = 100; bm->vel[1] = -20;
    game_step(g, &in);
    CHECK(g->shield == 95 && g->shake == 2.0f && g->view_shake == 0.0f);
    game_step(g, &in);
    CHECK(fabsf(g->view_shake - 2.0f) < 1e-4f && fabsf(g->shake + 1.7f) < 1e-4f);
    /* F5 (VIS-21): shake decay uses double constants -0.85 (0x43a138) and 0.1 (0x43a010) */
    g->shake = 2.0f; float dref = 2.0f, fref = 2.0f;
    for (int t = 0; t < 18; t++) { game_step(g, &in); dref = (float)((double)dref * -0.85); fref *= -0.85f; }
    CHECK(g->shake == dref && g->shake != fref);
    { Game q = *g; q.yaw = 180; q.pitch = 0; q.shake = 2.0f; float d[3]; game_view_dir(&q, d); CHECK(d[0] < 0.0f && fabsf(d[0] + sinf(2.0f * 0.017453293f)) < 1e-5f); }   /* S0-d: rendered yaw = yaw - shake (0x403d9b) */
    g->shake = 0.09999999f; game_step(g, &in); CHECK(g->shake == 0.0f && g->view_shake == 0.0f);
    free(g);

    /* F5: carrier pass (0x4108ff) updates pitch swing (45 -> 0.992/0.008) & y -= 10 before crates & soldiers, crate lands on nearest cell */
    g = so_game();
    GameEnt *c130 = spawn_unit(g, GK_C130, 0xD2, 8999, 365, 0, 3);
    c130->speed = 0; c130->timer = 1; c130->i[0] = 1;
    g->c130_left[0][0] = 1; g->c130_left[0][4] = 0; g->rng = 0;   /* rnd>>12 == 0 -> health crate (hdrop) */
    g->world = band_world(40);                                    /* cell 6 = 0, cell 7 (x>=9000) = 320; bilinear at 8999 is ~318 */
    game_step(g, &in);                                            /* spawns at y=365-250=115, carrier drops to 105: 105-50=55 >= 0 (survives) */
    GameEnt *cr = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_CRATE) cr = &g->ents[i];
    CHECK(cr && fabsf(cr->pos[1] - 105.0f) < 1e-4f && fabsf(g->carrier[cr->parent].prate - (-45.0f * 0.008f)) < 1e-5f && fabsf(g->carrier[cr->parent].pitch - (45.0f - 45.0f * 0.008f)) < 1e-4f);
    c130->active = 0;
    g->carrier[cr->parent].pos[0] = 9001; g->carrier[cr->parent].pos[1] = 625;   /* carrier drops to 615: crate 365, 365-50=315 < nearest cell 320 -> lands/clears */
    game_step(g, &in);
    CHECK(cr->kind == GK_NONE);
    g->world = NULL;
    free(g);

    /* 3. WPN-22: Jet bullet spawns at pos - 50*Col1 - 801*Col2 */
    g = so_game();
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 2000, 5000, 13);
    j->yaw = 0; j->pitch = 0; j->roll = 0; j->speed = 0; j->i[0] = 2; j->hold = 1;
    j->cmd = 1; enemy_fire(g);
    GameEnt *eb = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_EBULLET) eb = &g->ents[i];
    CHECK(eb && fabsf(eb->pos[0]) < 1e-3f && fabsf(eb->pos[1] - 1950.0f) < 1e-3f && fabsf(eb->pos[2] - 4199.0f) < 1e-3f);
    free(g);

    /* 4. WPN-23/24: APC3 rocket tests 3D < 300 airborne (not ground < 300); Cobra rocket tests ground d_xz < 300 (not airborne) */
    g = so_game(); g->shield = 100; g->shake = 0;
    GameEnt *ar1 = ent_alloc(g, GK_EROCKET); ar1->active = 1; ar1->sub = 1; ar1->hp = 5; ar1->f[0] = 300; ar1->i[0] = 100;
    ar1->pos[0] = 0; ar1->pos[1] = 800; ar1->pos[2] = 299; ar1->vel[2] = 0;
    game_step(g, &in);
    CHECK(ar1->kind == GK_NONE && g->shield == 95 && g->shake == 2.0f && count_ev(g, EV_SND_HITPLAYER));
    g->shield = 100; g->shake = 0;
    GameEnt *ar2 = ent_alloc(g, GK_EROCKET); ar2->active = 1; ar2->sub = 1; ar2->hp = 5; ar2->f[0] = 300; ar2->i[0] = 100;
    ar2->pos[0] = 0; ar2->pos[1] = 50; ar2->pos[2] = 0; ar2->vel[1] = -20;   /* hits ground at (0, 30, 0): d_xz=0 but 3D dist to 800 is 770 >= 300 */
    game_step(g, &in);
    CHECK(ar2->kind == GK_NONE && g->shield == 100 && g->shake == 0.0f);
    GameEnt *cr1 = ent_alloc(g, GK_EROCKET); cr1->active = 1; cr1->sub = 0; cr1->hp = 5; cr1->f[0] = 300; cr1->i[0] = 100;
    cr1->pos[0] = 0; cr1->pos[1] = 800; cr1->pos[2] = 0;   /* airborne Cobra rocket never hurts player */
    game_step(g, &in);
    CHECK(cr1->kind == GK_EROCKET && g->shield == 100);
    cr1->pos[0] = 299; cr1->pos[1] = 50; cr1->pos[2] = 0; cr1->vel[1] = -20;
    game_step(g, &in);
    CHECK(cr1->kind == GK_NONE && g->shield == 95 && g->shake == 2.0f);
    free(g);

    /* 5. LVL-23: C130 far with lane == -4096 (roll 3 >> 2 == 0) shifts by -4096 to -8192 */
    unsigned far_seed = 0;
    for (unsigned s = 1; s < 100000; s++) if ((roll_n(s, 3) >> 2) == 0) { far_seed = s; break; }
    CHECK(far_seed > 0);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\nNorth\nfar\ntroops1 1\nEnd\n", NULL, far_seed);
    CHECK(fabsf(g->ents[0xd2].pos[0] - 8192.0f) < 1.0f);   /* yaw 180 -> x = cos(180)*(-8192) = +8192 */
    free(g);
}

/* A11: AUD-06 (missile launches at Y=800, ahead=0), AUD-09 (pistol/cannon share gun_phase; G keeps phase; pistol_held waits for shot). */
static void test_a11_sound(void) {
    /* 1. AUD-06: level-pitch missile spawns at Mount (Y=800, ahead=0) and stays unguided at Y=800 */
    Game *g = mk("Ammo 400 5 10 2\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    g->yaw = 180.0f; g->pitch = 0.0f;
    in.missile = 1; game_step(g, &in); in.missile = 0;
    GameEnt *m = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_MISSILE) m = &g->ents[i];
    CHECK(m && fabsf(m->pos[1] - GAME_PLAYER_Y) < 1e-4f && fabsf(m->pos[0] - 100.0f) < 1e-3f && fabsf(m->pos[2]) < 1e-3f);   /* launch record at the muzzle (WPN-14 item 3, lock-wpn-missile t=100 z=0) */
    for (int t = 0; t < 10; t++) game_step(g, &in);
    CHECK(fabsf(m->pos[1] - GAME_PLAYER_Y) < 1e-4f);
    free(g);

    /* 2. AUD-09: snd-l1-weapons sequence: Cannon -> Pistol with shared gun_phase (no Spacebar reset on G) */
    g = mk("Ammo 400 5 10 2\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    in = (GameInput){ 0 };
    g->weapon = 1; g->gun_phase = 0;
    in.fire = 1; game_step(g, &in); in.fire = 0;   /* fires cannon: gun_phase 0 -> 1 -> 2 */
    CHECK(g->shells == 4 && g->gun_phase == 2);
    steps(g, &in, 6);                              /* 6 idle cannon ticks: gun_phase -> 8 */
    CHECK(g->gun_phase == 8);
    in.pistol = 1; game_step(g, &in); in.pistol = 0; /* G keeps gun_phase=8 -> ++9 > 3 -> 0 */
    CHECK(g->weapon == 2 && g->gun_phase == 0);
    steps(g, &in, 3);                              /* 3 idle pistol ticks: phase 1, 2, 3 */
    CHECK(g->gun_phase == 3);
    in.fire = 1; game_step(g, &in);                /* held on phase 3 -> skips & wraps to 0 without latching pistol_held */
    CHECK(g->clip == 15 && g->pistol_held == 0 && g->gun_phase == 0);
    game_step(g, &in);                             /* fires next tick on phase 0 */
    CHECK(g->clip == 14 && g->pistol_held == 1 && count_ev(g, EV_SND_PISTOL) == 1);
    free(g);
}

/* A12: enemy_ai C130-before-Jet/Cobra pass order, dedicated 0x166..0x1C5 soldier ring, global 12-slot cobra rocket ring,
   bare C130 mdrop carryover (Level_13), and shared shell/bullet collision pools (BH2.exe 0x4164C3, 0x4189CF). */
static void test_a12_lvl_states(void) {
    GameInput in = { 0 };

    /* 1. C130 runs before Jet and Cobra in enemy_ai (0x4051C8): compare spawn RNG against C130-alone */
    Game *g_both = mk("Ammo 400 5 10 0\nDaytime\nObject JET\nDelay 1\nObject C130\nDelay 1\nEnd\n", NULL, 77);
    Game *g_c130 = mk("Ammo 400 5 10 0\nDaytime\nObject C130\nDelay 1\nEnd\n", NULL, 77);
    game_step(g_both, &in); game_step(g_c130, &in);
    CHECK(fabsf(g_both->ents[0xD2].pos[0] - g_c130->ents[0xD2].pos[0]) < 1e-3f &&
          fabsf(g_both->ents[0xD2].pos[2] - g_c130->ents[0xD2].pos[2]) < 1e-3f);
    free(g_both); free(g_c130);

    /* 2. F2: linear non-wrapping soldier cursor 0x166..0x1C5 (0x447d20): never mixes with projectiles, never wraps/scans freed slots, drops past 96, resets on level load */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameEnt *p = ent_alloc(g, GK_EROCKET); CHECK(p != NULL);
    int p_slot = (int)(p - g->ents);
    CHECK(p_slot >= GAME_LEVEL_ENTS && p_slot < 0x166);
    GameEnt *s1 = spawn_soldier(g, 0, 1000, 100, SO_WALK, -1);
    p->kind = GK_NONE; p->active = 0;   /* free earlier projectile slot */
    GameEnt *s2 = spawn_soldier(g, 100, 1000, 100, SO_WALK, -1);
    int i1 = (int)(s1 - g->ents), i2 = (int)(s2 - g->ents);
    CHECK(i1 == 0x166 && i2 == 0x167);
    s1->kind = GK_NONE; s1->active = 0;   /* freeing slot 0x166 must not wrap or reuse it */
    for (int k = 2; k < 96; k++) {
        GameEnt *sk = spawn_soldier(g, 0, 1000, 100, SO_WALK, -1);
        CHECK(sk && (int)(sk - g->ents) == 0x166 + k);
    }
    GameEnt *s97;
    GameEnt *cz = &g->ents[0x1c6]; cz->kind = GK_CRATE; cz->active = 1;   /* a crate lives in the first slot past the soldier pool */
    CHECK(g->soldier_ring == 96);
    s97 = spawn_soldier(g, 0, 1000, 100, SO_WALK, -1);
    CHECK(s97 == cz && s1->kind == GK_NONE && g->soldier_ring == 97 && cz->kind == GK_SOLDIER);   /* MD-6A / SPEC-GAME-141: slot 0x1c6 overwritten without running ai_soldier */
    GameEnt *ms = &g->ents[0x1c7]; ms->kind = GK_MISSILE; ms->active = 1;
    CHECK(spawn_soldier(g, 0, 1000, 100, SO_WALK, -1) == ms && ms->kind == GK_SOLDIER);
    in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
    steps(g, &in, 150);
    CHECK(g->state == GS_PLAY && g->level == 2 && g->soldier_ring == 0);
    GameEnt *s_next = spawn_soldier(g, 0, 1000, 100, SO_WALK, -1);
    CHECK(s_next && (int)(s_next - g->ents) == 0x166);
    free(g);

    /* 3. Cobra global rocket ring (0..11): two separate cobras alternate pods (+105*c0 then -105*c0) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nObjectInc\nEnd\n", NULL, 1);
    GameEnt *cb0 = &g->ents[0x8E], *cb1 = &g->ents[0x8F];
    cb0->pos[0] = 0; cb0->pos[1] = 1500; cb0->pos[2] = 5000; cb0->yaw = cb0->pitch = cb0->roll = 0; cb0->hold = 1; cb0->cmd = 2;
    cb1->pos[0] = 0; cb1->pos[1] = 1500; cb1->pos[2] = 5000; cb1->yaw = cb1->pitch = cb1->roll = 0; cb1->hold = 1; cb1->cmd = 2;
    enemy_fire(g);
    float rx[2] = { 0, 0 }; int rn = 0;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS && rn < 2; i++)
        if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) rx[rn++] = g->ents[i].pos[0];
    CHECK(rn == 2 && fabsf(rx[0] - 105.0f) < 1.0f && fabsf(rx[1] + 105.0f) < 1.0f && g->cobra_rocket_ring == 2);
    free(g);

    /* 4. Bare mdrop after troops1 6 yields mdrop=4 (Level_13, BH2.exe 0x429D5C) */
    ObhLevel lv;
    const char *txt = "Object C130\ntroops1 6\nmdrop\npasses 1\nEnd\n";
    CHECK(obh_level_parse(txt, strlen(txt), &lv) == 0 && lv.c130[0].troops1 == 6 && lv.c130[0].mdrop == 4);

    /* 5. Shared shell & bullet pools: enemy tank shell destroys another tank (< 750), enemy bullet damages jet (>= 750) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", shape_world(BIGV, 0), 1);
    GameEnt *tk = &g->ents[0x25]; tk->pos[0] = 0; tk->pos[1] = 100; tk->pos[2] = 1000; tk->hold = 1;
    GameEnt *es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 100; es->pos[2] = 700; es->vel[2] = 400; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(tk->state == GU_WRECK && es->kind == GK_NONE);
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject JET\nEnd\n", shape_world(BIGV, 1), 1);
    GameEnt *jt = &g->ents[0x75]; jt->pos[0] = 0; jt->pos[1] = 1500; jt->pos[2] = 1000; jt->hp = 4; jt->hold = 1; jt->yaw = 0;
    GameEnt *eb = ent_alloc(g, GK_EBULLET); eb->active = 1; eb->pos[0] = 0; eb->pos[1] = 1500; eb->pos[2] = 700; eb->vel[2] = 500; eb->f[0] = 300; eb->hp = 1;
    game_step(g, &in);
    CHECK(jt->hp == 2 && eb->kind == GK_NONE);
    free(g);
}

static void test_c1_dead_soldier_pitch(void) {
    GameInput in = { 0 };
    Game *g = s3_game(NULL);
    g->enemy = 5;
    GameEnt *sd = s3_sol(g, 0, 2000, SO_IDLE, 0, 0, 80);
    sd->pos[1] = 100;
    apply_hit(g, sd, 0);
    for (int t = 0; t < 15; t++) game_step(g, &in);   /* 1 dispatch tick + 14 dying ticks -> SO_DEAD */
    CHECK(sd->kind == GK_SOLDIER && sd->active == 1 && sd->state == SO_DEAD && g->enemy == 4);
    float px = sd->pos[0], py = sd->pos[1], pz = sd->pos[2];
    g->pitch = 20.0f;
    GameEnt *b = ent_alloc(g, GK_PBULLET); b->active = 1; b->pos[0] = 0; b->pos[1] = 150; b->pos[2] = 2250; b->vel[2] = -500; b->hp = 1; b->f[0] = 10;
    for (int t = 0; t < 5; t++) game_step(g, &in);
    CHECK(sd->kind == GK_SOLDIER && sd->active == 1 && sd->state == SO_DEAD && g->enemy == 4 &&
          sd->pos[0] == px && sd->pos[1] == py && sd->pos[2] == pz);
    g->pitch = 20.1f;
    game_step(g, &in);
    CHECK(sd->kind == GK_NONE && sd->active == 0);
    free(g);
}

static void test_c2_ownerless_shell(void) {
    GameInput in = { 0 };
    /* 1. Enemy tank shell destroys another enemy APC (< 750) and a low CH53 (< 750, tested before the y < 750 split) */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject APC2\nEnd\n", shape_world(BIGV, 1), 1);
    GameEnt *ap = &g->ents[0x4d]; ap->pos[0] = 0; ap->pos[1] = 100; ap->pos[2] = 1000; ap->hold = 1;
    GameEnt *es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 100; es->pos[2] = 700; es->vel[2] = 400; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(ap->kind == GK_NONE && es->kind == GK_NONE);
    free(g);

    g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nEnd\n", shape_world(BIGV, 5), 1);
    GameEnt *ch = &g->ents[0xb2]; ch->pos[0] = 0; ch->pos[1] = 200; ch->pos[2] = 1000; ch->hold = 1;
    es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 200; es->pos[2] = 700; es->vel[2] = 400; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(ch->kind == GK_NONE && es->kind == GK_NONE);
    free(g);

    /* 2. Gun shell pool (0x476E00) tests a crate through its carrier parachute (0x4184ed.., prize at 0x41871a) and uses the 640 bomber radius */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject BOMBER\nEnd\n", shape_world(BIGV, 3), 1);
    GameEnt *cr = ent_alloc(g, GK_CRATE); cr->active = 1; cr->sub = PRIZE_SHELLS; cr->pos[0] = 0; cr->pos[1] = 2000; cr->pos[2] = 1000;
    es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 2000; es->pos[2] = 700; es->vel[2] = 400; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(cr->kind == GK_NONE && es->kind == GK_NONE && g->shells == 9);   /* owner-less: an enemy shell gives the prize too */
    GameEnt *bm = &g->ents[0x85]; bm->pos[0] = 0; bm->pos[1] = 2000; bm->pos[2] = 1000; bm->hold = 1;
    es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 650; es->pos[1] = 2000; es->pos[2] = 700; es->vel[2] = 400; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(bm->kind == GK_BOMBER);
    free(g);

    /* 3. Terrain hit falls through (0x417ce5 -> 0x4181dd -> 0x41891a) to both entity hits and player < 250 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", shape_world(BIGV, 0), 1);
    GameEnt *tk = &g->ents[0x25]; tk->pos[0] = 0; tk->pos[1] = 100; tk->pos[2] = 1000; tk->hold = 1;
    es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 95; es->pos[2] = 700; es->vel[2] = 400; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(tk->state == GU_WRECK && es->kind == GK_NONE && count_ev(g, EV_FX_DUST) > 0);
    free(g);

    GameWorld *hw = band_world(0);
    memset(hw->hmap.v, 90, 1501 * 1501);   /* gh = 720 everywhere */
    g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", hw, 1);
    g->cheat_shield = 0; int sh0 = g->shield;
    es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 700; es->pos[2] = 0; es->f[0] = 250; es->hp = 5;
    game_step(g, &in);
    CHECK(g->shield == sh0 - 5 && g->shake == 2.0f && es->kind == GK_NONE && count_ev(g, EV_FX_DUST) > 0);
    free(g);

    /* 4. F1 (AI-19): one shell hits multiple targets in the same tick without stopping (CH53 -> carrier -> y<750 Tank+APC / y>=750 Jet+Bomber+Cobra+C130) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nObject TANK\nObject APC2\nEnd\n", shape_world(BIGV, 0), 1);
    ch = &g->ents[0xb2]; ch->pos[0] = 0; ch->pos[1] = 600; ch->pos[2] = 1000; ch->yaw = 0; ch->hold = 1;
    GameEnt *sf = spawn_soldier(g, 0, 1000, 300, SO_FALL, -1); sf->yaw = 0; sf->hold = 1;
    tk = &g->ents[0x25]; tk->pos[0] = 0; tk->pos[1] = 600; tk->pos[2] = 1000; tk->yaw = 0; tk->hold = 1;
    ap = &g->ents[0x4d]; ap->pos[0] = 0; ap->pos[1] = 600; ap->pos[2] = 1000; ap->yaw = 0; ap->hold = 1;
    GameEnt *ps = ent_alloc(g, GK_PSHELL); ps->active = 1; ps->pos[0] = 0; ps->pos[1] = 600; ps->pos[2] = 700; ps->vel[2] = 400;
    game_step(g, &in);
    CHECK(ch->kind == GK_NONE && sf->kind == GK_NONE && tk->state == GU_WRECK && ap->kind == GK_NONE && ps->kind == GK_NONE);
    free(g);

    g = mk("Ammo 400 5 10 0\nDaytime\nObject JET\nObject BOMBER\nObject COBRA\nObject C130\nEnd\n", shape_world(BIGV, 0), 1);
    GameEnt *jt = &g->ents[0x75]; jt->pos[0] = 0; jt->pos[1] = 1500; jt->pos[2] = 1000; jt->yaw = 0; jt->hold = 1;
    bm = &g->ents[0x85]; bm->pos[0] = 0; bm->pos[1] = 1500; bm->pos[2] = 1000; bm->yaw = 0; bm->hold = 1;
    GameEnt *cb = &g->ents[0x8e]; cb->pos[0] = 0; cb->pos[1] = 1500; cb->pos[2] = 1000; cb->yaw = 0; cb->hold = 1;
    GameEnt *c1 = &g->ents[0xd2]; c1->pos[0] = 0; c1->pos[1] = 1500; c1->pos[2] = 1000; c1->yaw = 0; c1->hold = 1;
    es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 1500; es->pos[2] = 800; es->vel[2] = 400;
    game_step(g, &in);
    CHECK(jt->kind == GK_NONE && bm->kind == GK_NONE && cb->kind == GK_NONE && c1->kind == GK_NONE && es->kind == GK_NONE);
    free(g);

    /* 5. F1 (AI-19): GK_PSHELL hits player < 250 of (0,800,0) with no owner check and continues to hit targets; >= 10000 bounds hit still tests CH53 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nEnd\n", shape_world(BIGV, 5), 1);
    g->cheat_shield = 0; sh0 = g->shield;
    ch = &g->ents[0xb2]; ch->pos[0] = 0; ch->pos[1] = 800; ch->pos[2] = 0; ch->yaw = 0; ch->hold = 1;
    ps = ent_alloc(g, GK_PSHELL); ps->active = 1; ps->pos[0] = 0; ps->pos[1] = 800; ps->pos[2] = -200; ps->vel[2] = 400;
    game_step(g, &in);
    CHECK(g->shield == sh0 - 5 && g->shake == 2.0f && ch->kind == GK_NONE && ps->kind == GK_NONE);
    free(g);

    g = mk("Ammo 400 5 10 0\nDaytime\nObject CH53\nEnd\n", shape_world(BIGV, 5), 1);
    ch = &g->ents[0xb2]; ch->pos[0] = 0; ch->pos[1] = 9950; ch->pos[2] = 1000; ch->yaw = 0; ch->hold = 1;
    ps = ent_alloc(g, GK_PSHELL); ps->active = 1; ps->pos[0] = 0; ps->pos[1] = 10005; ps->pos[2] = 700; ps->vel[2] = 400;
    game_step(g, &in);
    CHECK(ch->kind == GK_NONE && ps->kind == GK_NONE);
    free(g);
}

static void test_c3_rocket_ring_alternation(void) {
    GameInput in = { 0 };
    /* 1. F6 (AI-03): APC3 rocket pods depend on per-unit ammo i[3] (0x420aeb..0x420e0c): ammo != 0 -> -48*Col0 + 65*Col2, ammo == 0 -> +48*Col0 + 65*Col2 */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject APC3\nObjectInc\nEnd\n", NULL, 1);
    GameEnt *a0 = &g->ents[0x51], *a1 = &g->ents[0x52];
    s2_put(a0, 18, 0, 3000, 0, 0); a0->timer = 21; a0->i[3] = 1; a0->hold = 1;
    s2_put(a1, 18, 0, 3000, 0, 0); a1->timer = 21; a1->i[3] = 1; a1->hold = 1;
    a0->cmd = 2; a1->cmd = 2;
    enemy_fire(g);
    float rx[2] = { 0, 0 }; int rn = 0;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS && rn < 2; i++)
        if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) rx[rn++] = g->ents[i].pos[0];
    CHECK(rn == 2 && fabsf(rx[0] + 48.0f) < 1e-3f && g->ents[0x1d8].kind == GK_EROCKET && g->ents[0x1d9].kind == GK_EROCKET);   /* SPEC-GAME-116 (replaces the F6-c reading): slot = 0x1d8 + hull index, so two APC3 do not share a slot (byte 0x420dfa..0x420e09 + trace L32) */

    /* 2. 2nd volley (i[3]==0) uses +48*Col0 (with full 3D Col0 on rolled hull); cobra_rocket_ring wraps 11 -> 0 */
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) { g->ents[i].active = 0; g->ents[i].kind = GK_NONE; }
    a0->i[3] = 0; a0->roll = 10.0f; a0->cmd = 2;
    enemy_fire(g);
    GameEnt *last = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
        if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) last = &g->ents[i];
    double r10 = 10.0 * (double)0.017453293f;
    float want_x = (float)(48.0 * cos(r10) - 192.0 * sin(r10));   /* org.x = -192*sin(roll), +48*Col0.x = 48*cos(roll) */
    float want_y = (float)(a0->pos[1] + 192.0 * cos(r10) + 48.0 * sin(r10));
    CHECK(last && fabsf(last->pos[0] - want_x) < 1e-2f && fabsf(last->pos[1] - want_y) < 1e-2f);

    /* 3. cobra_rocket_ring does not reset on level advance (0x429201) */
    g->cobra_rocket_ring = 3;
    in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
    steps(g, &in, 150);
    CHECK(g->state == GS_PLAY && g->level == 2 && g->cobra_rocket_ring == 3);
    free(g);
}

/* F6-c: APC3 pod rockets go to fixed slots 0x1d8 (ammo != 0) / 0x1dc (ammo == 0), life 0x82, and overwrite a player missile there (BH2.exe 0x420aeb..0x420b72) */
static void test_f6c_apc3_fixed_slots(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject APC3\nObjectInc\nObjectInc\nObjectInc\nEnd\n", NULL, 1);
    GameEnt *a0 = &g->ents[0x51];
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) { g->ents[i].active = 0; g->ents[i].kind = GK_NONE; }
    s2_put(a0, 18, 0, 3000, 0, 0); a0->timer = 21; a0->i[3] = 1; a0->cmd = 2;
    g->ents[0x1d8].kind = GK_MISSILE; g->ents[0x1d8].active = 1;   /* a player missile in the first pod slot */
    enemy_fire(g);
    CHECK(g->ents[0x1d8].kind == GK_EROCKET && g->ents[0x1d8].active && g->ents[0x1d8].i[0] == 0x82);
    a0->state = 18; a0->timer = 21; a0->i[3] = 0; a0->cmd = 2;
    enemy_fire(g);
    CHECK(g->ents[0x1dc].kind == GK_EROCKET && g->ents[0x1dc].active && g->ents[0x1dc].i[0] == 0x82);
    GameEnt *a2 = &g->ents[0x53];                                      /* SPEC-GAME-116: the third hull uses base + 2 (original L32 slot 0x1da), not a shared slot */
    s2_put(a2, 18, 0, 3000, 0, 0); a2->timer = 21; a2->i[3] = 1; a2->cmd = 2;
    enemy_fire(g);
    CHECK(g->ents[0x1da].kind == GK_EROCKET && g->ents[0x1da].active && g->ents[0x1dc].kind == GK_EROCKET);
    free(g);
}

static void test_c4_global_wobble(void) {
    GameInput in = { 0 };
    /* 1. Tick 1 sees 1*WD (matching BH2.exe frame 0 running 0x401F8F); CH53 keeps pitch = speed*-0.05 + prate + 1.0*wobble */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 7);
    GameEnt *ch = spawn_unit(g, GK_CH53, 0xB2, 0, 3000, 0, 2);
    ch->hp = 8; ch->f[0] = 0; ch->f[1] = -50000; ch->speed = 0; ch->prate = 2; ch->tprate = 2;
    game_step(g, &in);
    double s0 = sin(4.1 * 0.0174532925), s1 = sin(6.0 * 0.0174532925), s2 = sin(9.5 * 0.0174532925);
    CHECK(fabsf(g->wob[0] - 4.1f) < 1e-4f && fabsf(ch->pos[0] - (float)((s0 + s2) * 2)) < 1e-4f &&
          fabsf(ch->pitch - (2.0f + (float)(s0 + s1 + s2))) < 1e-4f);

    /* 2. Phases persist across level advance (load_level / 0x429201 does not reset 0x447830..0x44783c) */
    float w0 = g->wob[0], w3 = g->wob[3];
    in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
    steps(g, &in, 150);
    CHECK(g->state == GS_PLAY && g->level == 2 && g->wob[0] > w0 && g->wob[3] != w3);
    free(g);
}

static void test_c6_dual_countdown(void) {
    GameInput in = { 0 };
    /* 1. Win-only: decrements by 1/tick from 150, advances on 150th tick */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
    g->enemy = 0;
    game_step(g, &in);
    CHECK(g->state == GS_WON_COUNT && g->countdown == 149);
    steps(g, &in, 148);
    CHECK(g->state == GS_WON_COUNT && g->countdown == 1);
    game_step(g, &in);
    CHECK(g->state == GS_PLAY && g->level == 2);
    free(g);

    /* 2. Lose-only: decrements by 1/tick from 150, ends in GS_END_LOST on 150th tick */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
    g->shield = 0;
    game_step(g, &in);
    CHECK(g->state == GS_LOST_COUNT && g->countdown == 149);
    steps(g, &in, 148);
    CHECK(g->state == GS_LOST_COUNT && g->countdown == 1);
    game_step(g, &in);
    CHECK(g->state == GS_END_LOST && g->end_state == 0);
    free(g);

    /* 3. Both active together with even countdown (150): -2/tick -> tick 75 hits 2->1 (Win) then 1->0 (Lose) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
    g->enemy = 0; g->shield = 0;
    game_step(g, &in);
    CHECK(g->countdown == 148);
    steps(g, &in, 73);
    CHECK(g->countdown == 2 && g->state == GS_LOST_COUNT);
    game_step(g, &in);
    CHECK(g->state == GS_END_LOST && g->end_state == 0 && g->countdown == 0);
    free(g);

    /* 4. Both active together with odd countdown (149): tick 75 hits 1->0 (Win) -> next level */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
    g->enemy = 0; game_step(g, &in);
    CHECK(g->countdown == 149 && g->state == GS_WON_COUNT);
    g->shield = 0;
    steps(g, &in, 73);
    CHECK(g->countdown == 3);
    game_step(g, &in);
    CHECK(g->countdown == 1);
    game_step(g, &in);
    CHECK(g->state == GS_PLAY && g->level == 2);
    free(g);
}

/* SPEC-DEBUG-107 / NGT-02: the searchlight rule is false at shield 25 and true at 26 (shared by main.c and ctl.c spot_on) */
static void test_spot_on_threshold(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", NULL, 1);
    g->lv.spotlight = 1;
    g->shield = 25; CHECK(game_spot_on(g) == 0);
    g->shield = 26; CHECK(game_spot_on(g) == 1);
    g->lv.spotlight = 0; CHECK(game_spot_on(g) == 0);
    free(g);
}

/* Wave Z (AI-12, SPEC-GAME-104): 0x4045AF double-product trig precision (-157.5f -> 0xBEC3EF16 / -0.382683456f),
   C130 [-180, 180] yaw wrap (0x40A89C), and 0x409733 spawn math. */
static void test_z_yaw_matrix(void) {
    GameInput in = { 0 };
    /* 1. Unit step at yaw 202.5 -> wrapped to -157.5f (0xC31D8000): fx = +0.382683456f (-0xBEC3EF16), fz = +0.923879504f (-0xBF6C835E) */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\nWest\ntroops1 1\nEnd\n", NULL, 1);
    GameEnt *c = &g->ents[0xd2];
    CHECK(c->yaw == -90.0f);   /* West (side 4): 270.0f wrapped to [-180, 180] on spawn tick */
    c->pos[0] = 0; c->pos[1] = 4000; c->pos[2] = 0; c->yaw = 202.5f; c->speed = 1.0f; c->state = 2; c->i[0] = 0; c->i[1] = 2;
    game_step(g, &in);
    float neg_sx = -c->pos[0], neg_cz = -c->pos[2];
    uint32_t sx_bits = 0, cz_bits = 0;
    memcpy(&sx_bits, &neg_sx, 4); memcpy(&cz_bits, &neg_cz, 4);
    CHECK(c->yaw == -157.5f && sx_bits == 0xBEC3EF16u && cz_bits == 0xBF6C835Eu);
    free(g);

    /* 2. squad-long s1 bit-exact trajectory from 0x409733 spawn x=-15794.3203125f, yaw=202.5->-157.5f, speed=140 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\nNorth\ntroops1 1\nEnd\n", NULL, 1);
    c = &g->ents[0xd2];
    c->pos[0] = -15794.3203125f; c->pos[1] = 4000; c->pos[2] = 0; c->yaw = 202.5f; c->speed = 140.0f; c->state = 2; c->i[0] = 0; c->i[1] = 2;
    game_step(g, &in);
    CHECK(c->yaw == -157.5f && fabsf(c->pos[0] - (-15740.744141f)) < 1e-5f);
    steps(g, &in, 246);
    CHECK(fabsf(c->pos[0] - (-2561.057617f)) < 1e-5f);

    /* 3. C130 pass turnaround keeps yaw in [-180, 180] (90 + 180 -> -90, not 270) */
    c->pos[0] = -48100.0f; c->pos[2] = 0; c->yaw = 90.0f; c->speed = 140.0f; c->state = 2; c->i[0] = 1; c->i[1] = 2;   /* pass end tests the pre-move pose: start beyond 48000 */
    game_step(g, &in);
    CHECK(c->yaw == -90.0f);
    free(g);

    /* 4. C130 GU_SPAWN with side=0 wraps yaw to [-180, 180] and uses (float)(yaw * 0.0174532925) + double sin/cos */
    for (unsigned seed = 1; seed <= 16; seed++) {
        g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\ntroops1 1\nEnd\n", NULL, seed);
        c = &g->ents[0xd2];
        CHECK(c->yaw >= -180.0f && c->yaw <= 180.0f);
        free(g);
    }
}

/* F7: Jet crash states 0xF/0x10 (0x40BD69..0x40C1F8) and shared bullet pool fall-through + Y=800 spawn */
/* F7-deb (SPEC-GAME-112): a crash burns 6 rolls per debris piece; the delta between a crash tick and a flying tick is the table. */
static unsigned f7_crash_rolls(int kind, int slot, float y) {
    Game *g = so_game(); GameInput in = { 0 };
    g->cheat_shield = 0; g->shield = 100; g->enemy = 50; g->rng = 4242;
    GameEnt *e = spawn_unit(g, kind, slot, 0, 500, 0, 0);
    e->state = GU_DEAD_FALL; e->i[3] = 0; e->pos[0] = 0; e->pos[1] = y; e->pos[2] = 0; e->vel[1] = 0; e->pitch = -30;
    unsigned r0 = g->rng; game_step(g, &in); unsigned r1 = g->rng; free(g);
    return rolls_between(r0, r1);
}
static void test_f7_debris_rolls(void) {
    static const struct { int kind, slot, pieces; } k[] = { { GK_JET, 0x75, 9 }, { GK_COBRA, 0x80, 12 }, { GK_CH53, 0x90, 15 }, { GK_C130, 0xd2, 9 } };
    for (int i = 0; i < 4; i++) {
        int crash = (int)f7_crash_rolls(k[i].kind, k[i].slot, -500), fly = (int)f7_crash_rolls(k[i].kind, k[i].slot, 5000);
        CHECK(crash - fly == 6 * k[i].pieces);   /* ground crash (0x4237f2 / ground tests) */
    }
    /* instant kill (0x4232fa): apply_hit part 0 on each kind */
    static const struct { int kind, slot, rolls; } inst[] = { { GK_JET, 0x75, 54 }, { GK_BOMBER, 0x85, 60 }, { GK_COBRA, 0x80, 72 }, { GK_CH53, 0x90, 90 }, { GK_APC1, 0x49, 78 }, { GK_TANK, 0x25, 4 } };   /* tank: no shatter pieces, but the 4 turret rolls of a shell / missile kill (SPEC-GAME-118, trace lock-tank-shot-s1 t=265) */
    for (int i = 0; i < 6; i++) {
        Game *g = so_game(); g->cheat_shield = 0; g->shield = 100; g->enemy = 50; g->rng = 4242;
        GameEnt *e = spawn_unit(g, inst[i].kind, inst[i].slot, 0, 500, 0, 0); e->hp = 1; e->state = 2;
        unsigned r0 = g->rng; apply_hit(g, e, 0);
        CHECK(rolls_between(r0, g->rng) == inst[i].rolls);
        free(g);
    }
}
/* F7-i (SPEC-GAME-112): the jet crash entry sets the roll rate from its third roll. */
static void test_f7_jet_rrate(void) {
    Game *g = so_game(); GameInput in = { 0 };
    g->cheat_shield = 0; g->shield = 100; g->enemy = 50;
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 500, 0, 0);
    j->state = GU_DEAD_FALL; j->i[3] = 1; j->pos[1] = 3000; j->speed = 0; j->rrate = 99;
    unsigned seed = 555; g->rng = seed; game_step(g, &in);
    CHECK(j->rrate == (float)(roll_n(seed, 3) >> 11) - 7.5f && j->rrate != 99);
    CHECK(fabsf(j->roll - (30 * j->f[3] + j->rrate)) < 1e-4f);
    free(g);
}

static void test_f7_jet_crash(void) {
    Game *g = so_game(); GameInput in = { 0 };
    g->cheat_shield = 0; g->shield = 100; g->enemy = 10;
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 500, 0, 0);
    j->state = 2; j->hp = 1; j->speed = 160; j->pitch = 0; j->yaw = 0;
    apply_hit(g, j, 1);
    CHECK(j->state == GU_DEAD_FALL && j->i[3] == 1 && g->enemy == 10);

    unsigned r0 = g->rng;
    game_step(g, &in);   /* g->tick 0 -> 1: orig 0xF rolls 3 times, clears i[3], runs tail */
    CHECK(j->i[3] == 0 && rolls_between(r0, g->rng) == 3);

    r0 = g->rng;
    game_step(g, &in);   /* g->tick 1 -> 2: orig 0x10 odd g->tick emits smoke (3 rolls) */
    CHECK(rolls_between(r0, g->rng) == 3 && count_ev(g, EV_FX_SMOKE) == 1);

    r0 = g->rng;
    game_step(g, &in);   /* g->tick 2 -> 3: even g->tick -> 0 smoke, 0 rolls */
    CHECK(rolls_between(r0, g->rng) == 0 && count_ev(g, EV_FX_SMOKE) == 0);

    j->pitch = -20.1f; j->tprate = -1.0f;
    game_step(g, &in);
    CHECK(j->tprate == 0.0f);

    j->pos[0] = 0; j->pos[1] = 90; j->pos[2] = 0;
    game_step(g, &in);
    CHECK(j->kind == GK_NONE && g->enemy == 0 && g->shield == 95 && count_ev(g, EV_SND_CRASH));
    free(g);
}

static void test_f7_bullet_fallthrough_and_y(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
    GameInput in = { 0 }; g->pitch = 0; g->gun_phase = 0; in.fire = 1;
    game_step(g, &in);
    GameEnt *pb = NULL;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
        if (g->ents[i].active && g->ents[i].kind == GK_PBULLET) pb = &g->ents[i];
    CHECK(pb && fabsf(pb->pos[1] - GAME_PLAYER_Y) < 1.0f);
    free(g);

    GameWorld *hw = band_world(0);
    memset(hw->hmap.v, 40, 1501 * 1501);   /* terrain height = 320 everywhere */
    g = s3_game(hw);
    GameEnt *sd = s3_sol(g, 0, 250, SO_IDLE, 0, 0, 80); sd->pos[1] = 100; sd->hold = 1;
    GameEnt *b = ent_alloc(g, GK_PBULLET); b->active = 1; b->pos[0] = 0; b->pos[1] = 150; b->pos[2] = 500; b->vel[2] = -500;
    game_step(g, &(GameInput){ 0 });
    CHECK(b->kind == GK_NONE && sd->state == SO_DYING && count_ev(g, EV_FX_DUST) == 1);
    free(g);

    /* crates are hit through the parachute, centred 250 above the crate (0x415f2b, 0x4186b4, hang 0x40a0e5), by bullets and shells alike */
    int kinds[2] = { GK_PBULLET, GK_PSHELL };
    for (int k = 0; k < 2; k++) {
        g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
        GameEnt *cr = ent_alloc(g, GK_CRATE); cr->active = 1; cr->sub = PRIZE_SHELLS; cr->pos[0] = 0; cr->pos[1] = 2000; cr->pos[2] = 1000;
        GameEnt *pr = ent_alloc(g, kinds[k]); pr->active = 1; pr->pos[0] = 0; pr->pos[1] = 1400; pr->pos[2] = 1000;   /* 600 from the crate, 850 from the parachute */
        game_step(g, &(GameInput){ 0 });
        CHECK(cr->kind == GK_CRATE && pr->kind == kinds[k] && g->shells == 5);
        pr->pos[1] = 2900;                                                                                          /* 900 from the crate, 650 from the parachute */
        game_step(g, &(GameInput){ 0 });
        CHECK(cr->kind == GK_NONE && pr->kind == GK_NONE && g->shells == 9);
        free(g);
    }

    /* bounds kill only strictly beyond 25000 / 10000 (test ah,0x41 at 0x415815, 0x417ba6) */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 1);
    for (int k = 0; k < 2; k++) {
        GameEnt *e1 = ent_alloc(g, kinds[k]); e1->active = 1; e1->pos[0] = 25000; e1->pos[1] = 5000; e1->pos[2] = 0;
        GameEnt *e2 = ent_alloc(g, kinds[k]); e2->active = 1; e2->pos[0] = 0; e2->pos[1] = 10000; e2->pos[2] = 25000;
        GameEnt *e3 = ent_alloc(g, kinds[k]); e3->active = 1; e3->pos[0] = 25001; e3->pos[1] = 5000; e3->pos[2] = 0;
        game_step(g, &(GameInput){ 0 });
        CHECK(e1->kind == kinds[k] && e2->kind == kinds[k] && e3->kind == GK_NONE);
        e1->kind = GK_NONE; e1->active = 0; e2->kind = GK_NONE; e2->active = 0;
    }
    free(g);
}

/* F8-h: CH53 orig 4 divides by the frame local the previous CH53 slot left (0x40F313); L40 s1 t297 slots 6 and 7 */
static void test_f8h_ch53_tmp(void) {
    Game *g = flat_game();
    GameEnt *a = spawn_unit(g, GK_CH53, 0xB8, -13220.998f, 2839, -2107.286f, 6); a->hp = 8; a->speed = 140; a->yaw = -79.321f; a->timer = 1; a->f[0] = -6260; a->f[1] = -3420;
    GameEnt *b = spawn_unit(g, GK_CH53, 0xB9, 811, 2971, 17102.359f, 4); b->hp = 8; b->speed = 140; b->yaw = 0; b->f[0] = -7180; b->f[1] = 12380;
    enemy_ai(g); CHECK(b->state == 5 && b->tturn == 2.0f && b->timer == 1);   /* slot 6 left its distance 7083 in the local: acos(0.667) = 48 deg, turn right */
    b->state = 4; b->pos[2] = 17102.359f; b->tturn = 0; a->active = 0; a->kind = GK_NONE; enemy_ai(g); CHECK(b->state == 5 && b->tturn == -2.0f);   /* alone: local 0 -> NaN -> -2 */
    free(g);
}

/* F8-h review (B1-01/02): units before the CH53 pass write the same frame local [ebp-0x48] (tank turret return 0x40593a / 0x4059d1, jet state 9
   0x40B794, cobra state 9 0x40DAF9, air spawn angle 0x40AC25 / 0x40CFF9 / 0x40EF59), and nothing zeroes it between them and the CH53 code. */
static void test_f8h_frame_local_writers(void) {
    for (int c = 0; c < 2; c++) {
        Game *g = flat_game();
        GameEnt *t = spawn_unit(g, GK_TANK, 0x10, 0, 800, 0, 4); t->hp = 4; t->turret_yaw = 10; t->gun_pitch = c ? 0.6f : 0; t->f[0] = 3000; t->f[1] = 0;
        GameEnt *b = spawn_unit(g, GK_CH53, 0xB9, 0, 2971, 0, 4); b->hp = 8; b->speed = 140; b->yaw = 0; b->f[0] = -3000; b->f[1] = -1;
        enemy_ai(g);
        /* yaw return leaves 1.5: acos(1/1.5) = 48 deg, +2; with a tilted gun the pitch return writes 0.6 last: 1/0.6 > 1 -> NaN -> -2 */
        CHECK(b->state == 5 && b->tturn == (c ? -2.0f : 2.0f));   /* zeroed local (old): -2 in both cases */
        free(g);
    }
    Game *g = flat_game();
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, -20000, 3000, 0, 9); j->hp = 4; j->speed = 160; j->i[0] = 100;
    enemy_ai(g); CHECK(fabsf(g->frame_tmp + 90) < 0.01f);
    free(g);
    /* B1-03: the jet degree constant is the double 57.2957795 at 0x43A170; 180/pi rounds this bearing to ...8602 instead of ...7839 */
    g = flat_game();
    j = spawn_unit(g, GK_JET, 0x75, 28272.451171875f, 3000, -7058.80126953125f, 9); j->hp = 4; j->speed = 160; j->i[0] = 100;
    enemy_ai(g); CHECK(g->frame_tmp == 104.01847839355469f);
    free(g);
    g = flat_game();
    GameEnt *k = spawn_unit(g, GK_COBRA, 0x8E, -20000, 1500, 0, 9); k->hp = 8; k->speed = 140; k->timer = 50;
    enemy_ai(g); CHECK(fabsf(g->frame_tmp + 90) < 0.01f);
    free(g);
    g = flat_game(); g->frame_tmp = 99;
    GameEnt *s = spawn_unit(g, GK_JET, 0x75, 0, 0, 0, GU_SPAWN); s->hp = 4;
    enemy_ai(g); CHECK(g->frame_tmp != 99 && g->frame_tmp < 4.8f && g->frame_tmp >= 0);   /* spawn angle in radians */
    free(g);
}

/* B1-04: a NaN heading error (axis-aligned goal whose acos argument rounds above 1, 1/16001 * 16001) is "negative" at the state-9 entry
   (fcomp / test ah,1 / je: 0x40B11D, 0x40D420, 0x40D633) and "aligned" in the state bodies (0x40B7B3, 0x40DB18, 0x40DE0D). */
static void test_f8h_nan_heading_error(void) {
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nAggression 300 1023 300 3\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 11);
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 16001, 2); j->hp = 4; j->speed = 160;
    int hit = 0;
    for (int n = 0; n < 4000 && !hit; n++) {
        if (j->state != 9) { j->state = 2; j->pos[0] = 0; j->pos[1] = 3000; j->pos[2] = 16001; j->yaw = 0; j->f[3] = 0; j->tturn = 0; j->prate = j->tprate = 0; }
        game_step(g, &in);
        if (j->state == 9) hit = 1;
    }
    CHECK(hit && j->tturn == -2.0f);                  /* old: NaN < 0 is false, +2 */
    free(g);
    g = flat_game();
    j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 16001, 9); j->hp = 4; j->speed = 160; j->i[0] = 100;
    enemy_ai(g); CHECK(j->state == 12);               /* NaN error counts as aligned */
    free(g);
    g = flat_game();
    GameEnt *k = spawn_unit(g, GK_COBRA, 0x8E, 0, 1500, 8000, 9); k->hp = 8; k->speed = 140; k->timer = 50;
    enemy_ai(g); CHECK(k->state == 10);
    free(g);
}

/* B1-06/B1-08: the tail pitch is `speed * -0.05 + prate` with the double -0.05 (0x40E6E0 cobra, 0x41044D CH53), one rounding; the CH53
   state-4 bearing divides in double and its > 180 test sees the unrounded difference (0x40F313, 0x40F366). */
static void test_f8h_pitch_and_quotient(void) {
    int moved = 0;
    for (int kind = 0; kind < 2; kind++)
        for (int i = 0; i < 40; i++) {
            Game *g = flat_game();
            float sp = 100.0f + (float)i * 0.9371f;
            GameEnt *e = spawn_unit(g, kind ? GK_CH53 : GK_COBRA, kind ? 0xB9 : 0x8E, 0, 2000, 0, 8); e->hp = 8; e->speed = sp; e->timer = 50; e->prate = 3.3f + (float)i * 0.173f;
            ai_unit(g, e);
            float want = (float)((double)sp * -0.05 + e->prate);
            moved += want != (float)(sp * -0.05f + e->prate);
            CHECK(e->pitch == want);
            free(g);
        }
    CHECK(moved > 3);
    Game *g = flat_game();
    GameEnt *b = spawn_unit(g, GK_CH53, 0xB9, 0, 2971, 0, 4); b->hp = 8; b->speed = 140; b->yaw = -58.35712814331055f; b->f[0] = -1000; b->f[1] = -4668.19873046875f;
    g->frame_tmp = 4745.86181640625f;
    ai_unit(g, b); CHECK(b->state == 5 && g->frame_tmp == 68.73674774169922f);   /* old float quotient and rounded sum: 68.73675537 */
    free(g);
}

/* F8-f: the state-9 entry sign at a heading error of exactly 180 (0x40B0A0: the > 180 test sees the unrounded difference) and the
   shared jet tail in doubles (0x40C20A) with the nose-vector move rounded once (0x40C3F9..0x40C480); numbers are L24/L25 s1 */
static void test_f8f_jet_tail_and_sign(void) {
    GameInput in = { 0 };
    static const float C[2][4] = { { 1747.06591796875f, 2596.444f, 22691.896484375f, -175.59744262695312f },
                                   { 17181.072265625f, 3582.585f, -707.0896606445312f, -87.64331817626953f } };
    for (int c = 0; c < 2; c++) {
        Game *g = mk("Ammo 400 5 10 0\nAggression 300 300 300 3\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 11);
        GameEnt *j = spawn_unit(g, GK_JET, 0x75, C[c][0], C[c][1], C[c][2], 2); j->hp = 4; j->speed = 185; j->yaw = C[c][3];
        int hit = 0;
        for (int n = 0; n < 3000 && !hit; n++) {
            if (j->state != 9) { j->state = 2; j->pos[0] = C[c][0]; j->pos[1] = C[c][1]; j->pos[2] = C[c][2]; j->yaw = C[c][3]; j->f[3] = 0; j->tturn = 0; j->prate = j->tprate = 0; }
            game_step(g, &in);
            if (j->state == 9) hit = 1;
        }
        CHECK(hit && j->tturn == -2.0f);   /* old code: +2 (180.0 is not > 180) */
        free(g);
    }
    Game *g = flat_game();
    GameEnt *j = spawn_unit(g, GK_JET, 0x76, -14228.5f, 3245, 162.49275207519531f, 2); j->hp = 4; j->speed = 160; j->yaw = 116.37961578369141f; j->f[3] = 1.4561198949813843f;
    ai_unit(g, j);
    CHECK(j->state == 2 && j->pos[0] == -14370.1376953125f && j->pos[2] == 236.91505432128906f && j->yaw == 117.71924591064453f && j->f[3] == 1.3396302461624146f);
    free(g);
}

/* F8-e: cobra heading error and snap precision (0x40D9E9..0x40DAFC, 0x40DB5E; L12 s1 slots 0x8E t187 and 0x8F t290), and the ordnance
   impact shield test reading the distance of the last qualifying soldier (0x41C0C7 / 0x41C3EE; L66 s1 t1799) */
static void test_f8e_cobra_bearing_and_blast(void) {
    GameInput in = { 0 };
    Game *g = so_game();
    GameEnt *c = spawn_unit(g, GK_COBRA, 0x8E, 1040.75745f, 1501, 16129.8887f, 9); c->hp = 8; c->speed = 140; c->yaw = 0.100000001f; c->tturn = 2; c->f[3] = 0.1f; c->f[2] = 1501; c->timer = 150;
    ai_unit(g, c);
    CHECK(fabsf(c->yaw - 0.413261682f) < 5e-7f);   /* old atan2f form: 0.413263649 */
    c->state = 9; c->timer = 110; c->pos[0] = 5165.71191f; c->pos[1] = 1858; c->pos[2] = 13705.7959f; c->yaw = 20.1554260f; c->tturn = 2; c->f[3] = 0.1373269f; c->f[2] = 1858;
    ai_unit(g, c);
    CHECK(c->state == 10 && fabsf(c->yaw - 20.6514206f) < 1e-6f);   /* old 20.6514168 */
    free(g);
    for (int k = 0; k < 2; k++) {
        g = so_game(); g->shield = 100; g->cheat_shield = 0;
        if (k) { GameEnt *s = spawn_unit(g, GK_SOLDIER, GAME_LEVEL_ENTS, 5000, 0, 0, SO_WALK); s->hp = 1; }
        GameEnt *r = ent_alloc(g, GK_EROCKET); r->active = 1; r->i[0] = 50; r->pos[0] = 200; r->pos[1] = 5; r->pos[2] = 0; r->vel[1] = -50;
        game_step(g, &in);
        CHECK(r->kind == GK_NONE && g->shield == (k ? 100 : 95));   /* a far soldier leaves the stale distance at 5000: old code hurt in both */
        free(g);
    }
}

/* F8-e: an air spawn stores yaw * 0.0174532925 as a FLOAT before sin/cos (0x40CFF3, 0x40CFF9 into the shared frame local). The 90 / 270 degree
   sides are checked on that stored angle (exactly the float of the product, not the double; the spawn position cannot be compared: the spawn
   tick's tail moves the unit and the old `> 5e-4` threshold sat inside the real 270 degree offset 0.0004..0.0006, B1-07). */
static void test_f8e_air_spawn_angle(void) {
    int seen = 0;
    for (unsigned seed = 1; seed <= 60; seed++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nObjectInc\nDelay 30\nEnd\n", NULL, seed);
        const GameEnt *c = &g->ents[0x8E];
        if (c->active && (c->yaw == 90 || c->yaw == 270)) {
            double rd = (double)c->yaw * 0.0174532925;
            seen++; CHECK(g->frame_tmp == (float)rd && (double)g->frame_tmp != rd);
        }
        free(g);
    }
    CHECK(seen > 3);
}

/* F9-burn: vehicle-death soldier burning (SPEC-GAME-106) */
static void test_f9_burn(void) {
    GameInput in = { 0 };
    /* 1) Trigger specificity + strict < 600.0f XZ boundary + Fire fields + 0 Soldead */
    static const struct { int kind, slot, state, hit_mode, want; } TR[] = {
        /* hit_mode: 0=pshell, 1=missile, 2=pbullet, 3=crash */
        { GK_APC1,   0x49, 2,           0, 1 },
        { GK_APC2,   0x4D, 2,           1, 1 },
        { GK_CH53,   0xB2, 7,           2, 1 },
        { GK_CH53,   0xB2, 8,           2, 1 },
        { GK_JET,    0x75, GU_DEAD_FALL,3, 1 },
        { GK_COBRA,  0x8E, GU_DEAD_FALL,3, 1 },
        { GK_CH53,   0xB2, GU_DEAD_FALL,3, 1 },
        { GK_C130,   0xD2, GU_DEAD_FALL,3, 1 },
        { GK_TANK,   0x25, 2,           0, 0 },
        { GK_BOMBER, 0x85, 2,           2, 0 },
        { GK_CH53,   0xB2, 2,           2, 0 },
        { GK_CH53,   0xB2, 7,           0, 0 },
    };
    for (int i = 0; i < (int)(sizeof TR / sizeof *TR); i++) {
        Game *g = so_game();
        float uy = TR[i].kind == GK_BOMBER ? 1000.0f : (TR[i].kind == GK_CH53 && TR[i].hit_mode != 3) ? 338.0f
                 : TR[i].hit_mode == 3 ? (TR[i].kind == GK_COBRA ? 250.0f : TR[i].kind == GK_CH53 ? 350.0f : 150.0f) : 100.0f;
        GameEnt *u = spawn_unit(g, TR[i].kind, TR[i].slot, 0, uy, 1000, TR[i].state);
        u->hp = 4; u->timer = 50;
        if (TR[i].hit_mode == 3) { u->pitch = -30; }
        else u->hold = 1;
        GameEnt *s599 = idle_soldier(g, -599, 1000), *s600 = idle_soldier(g, -600, 1000), *s601 = idle_soldier(g, -601, 1000);
        if (TR[i].hit_mode != 3) {
            int pk = TR[i].hit_mode == 0 ? GK_PSHELL : TR[i].hit_mode == 1 ? GK_MISSILE : GK_PBULLET;
            GameEnt *p = ent_alloc(g, pk); p->active = 1; p->pos[0] = 0; p->pos[1] = uy; p->pos[2] = 1200; p->vel[2] = -200; p->i[0] = 125;
        }
        game_step(g, &in);
        CHECK((s599->state == SO_BURN) == TR[i].want && s600->state == SO_IDLE && s601->state == SO_IDLE);
        CHECK(count_ev(g, EV_SND_SOLDEAD) == 0);
        if (TR[i].want) {
            const GameFire *f = &g->fires[s599->i[0]];
            CHECK(f->active == 1 && f->w == 0.25f && f->h == 0.50f && s599->sub == 6);
        } else CHECK(!g->fires[0].active);
        free(g);
    }

    /* 2) SO_RIFLE i[2]==1 vanishes immediately (0 burn rolls, no Fire), while SO_RIFLE i[2]==0 and SO_CROUCH i[2]==1 ignite */
    {
        Game *g0 = so_game(), *g1 = so_game();
        g1->rng = g0->rng = 7777;
        for (int k = 0; k < 2; k++) {
            Game *g = k ? g1 : g0;
            GameEnt *a = spawn_unit(g, GK_APC1, 0x49, 0, 100, 1000, 2); a->hold = 1; a->i[2] = 1;
            GameEnt *p = ent_alloc(g, GK_PSHELL); p->active = 1; p->pos[1] = 100; p->pos[2] = 1200; p->vel[2] = -200;
        }
        GameEnt *sr1 = idle_soldier(g1, 100, 1000); sr1->state = SO_RIFLE; sr1->i[2] = 1; sr1->timer = 50;
        int e0 = g1->enemy;
        game_step(g0, &in); game_step(g1, &in);
        CHECK(sr1->kind == GK_NONE && !sr1->active && g1->enemy == e0 - 1 && g1->fire_cursor == 0 && !g1->fires[0].active && g1->rng == g0->rng);
        free(g0); free(g1);

        Game *g = so_game();
        GameEnt *a = spawn_unit(g, GK_APC1, 0x49, 0, 100, 1000, 2); a->hold = 1; a->i[2] = 1;
        GameEnt *p = ent_alloc(g, GK_PSHELL); p->active = 1; p->pos[1] = 100; p->pos[2] = 1200; p->vel[2] = -200;
        GameEnt *sr0 = idle_soldier(g, 100, 1000); sr0->state = SO_RIFLE; sr0->anim = 125; sr0->i[2] = 0;
        GameEnt *sc1 = idle_soldier(g, -100, 1000); sc1->state = SO_CROUCH; sc1->anim = 124; sc1->i[2] = 1; sc1->timer = 50;
        e0 = g->enemy;
        game_step(g, &in);
        CHECK(sr0->state == SO_BURN && sc1->state == SO_BURN && g->enemy == e0 && g->fires[0].active && g->fires[1].active);
        free(g);
    }

    /* 3) Variants A (SO_STRAFE i[3]=0), B (SO_RUN i[3]=1), C (SO_IDLE) full lifecycle + SO_DEAD cleanup */
    for (int v = 0; v < 3; v++) {
        Game *g = so_game();
        g->rng = 12345u + 97u * (unsigned)v;
        GameEnt *a = spawn_unit(g, GK_APC1, 0x49, 0, 100, 1000, 2); a->hold = 1; a->i[2] = 1;
        GameEnt *p = ent_alloc(g, GK_PSHELL); p->active = 1; p->pos[1] = 100; p->pos[2] = 1200; p->vel[2] = -200;
        GameEnt *s = spawn_soldier(g, 0, 1000, 100, v == 0 ? SO_STRAFE : v == 1 ? SO_RUN : SO_IDLE, -1);
        s->i[3] = v == 1 ? 1 : 0; s->anim = v == 2 ? 79 : (v == 0 ? 51 : 39); s->speed = 0;
        int e0 = g->enemy;
        game_step(g, &in);   /* ignition */
        CHECK(s->state == SO_BURN && s->i[1] == v && s->i[2] == 0 && g->enemy == e0);
        GameFire *f = &g->fires[s->i[0]];
        CHECK(f->active == 1 && f->w == 0.25f && f->h == 0.50f);

        unsigned r0 = g->rng;
        game_step(g, &in);   /* phase 0 (0x32/0x35/0x38) */
        CHECK(rolls_between(r0, g->rng) == (v < 2 ? 1 : 2) && s->i[2] == 1);
        CHECK(s->speed == (v < 2 ? 8.0f : 0.0f) && fabsf(f->pos[1] - (s->pos[1] + 60.0f)) < 1e-4f);

        int t_init = s->timer, saw_tan = 0, saw_hi = 0, ticks = 0;
        while (s->state == SO_BURN && s->i[2] == 1 && ticks++ < 200) {
            float x0 = s->pos[0], z0 = s->pos[2];
            int before_anim = s->anim;
            r0 = g->rng; game_step(g, &in);
            CHECK(g->rng == r0 && g->enemy == e0);
            if (v < 2 && s->i[2] == 1) {
                float dx = s->pos[0] - x0, dz = s->pos[2] - z0;
                CHECK(fabsf(hypotf(dx, dz) - 8.0f) < 1e-3f);
                CHECK(v == 0 ? dx < 0 : dx > 0);   /* A: (-nz, nx) -> -x at z>0; B: (nz, -nx) -> +x */
                saw_tan = 1;
                if (s->anim == (v == 0 ? 38 : 50)) saw_hi = 1;
            } else if (v < 2 && s->i[2] == 2) {
                CHECK(before_anim == (v == 0 ? 37 : 49) && s->anim == (v == 0 ? 240 : 255));
            }
            CHECK(fabsf(f->pos[1] - (s->pos[1] + 60.0f)) < 1e-4f);
        }
        CHECK(s->i[2] == 2 && (v == 2 || (saw_tan && saw_hi && ticks == t_init * 12 - 1 && ticks >= 40)) && s->speed == 0 && g->enemy == e0);
        int cend = v == 0 ? 254 : v == 1 ? 269 : 305;
        double drop = v < 2 ? 4.65 : 4.375;
        int cticks = 0;
        while (s->state == SO_BURN && s->i[2] == 2 && cticks++ < 30) {
            float fy0 = f->pos[1];
            r0 = g->rng; game_step(g, &in);
            CHECK(g->rng == r0 && fabsf(f->pos[1] - (float)((double)fy0 - drop)) < 1e-4f);
            if (s->i[2] == 2) CHECK(g->enemy == e0);
        }
        CHECK(s->i[2] == 3 && s->anim == cend && g->enemy == e0 - 1 && cticks == (v < 2 ? 14 : 16));

        int shrinks = 0;
        while (s->state == SO_BURN && shrinks++ < 60) { r0 = g->rng; game_step(g, &in); CHECK(g->rng == r0); }
        CHECK(shrinks == 49 && !f->active && s->state == SO_DEAD && s->sub == 6 && s->anim == cend);
        g->pitch = 20.0f; game_step(g, &in);
        CHECK(s->kind == GK_SOLDIER && s->active && s->state == SO_DEAD && s->sub == 6);
        g->pitch = 20.1f; game_step(g, &in);
        CHECK(s->kind == GK_NONE && !s->active);
        free(g);
    }

    /* 4) Bullet absorption, blast exclusion (GK_BOMB, GK_PSHELL, GK_MISSILE), and 12-slot Fire ring wrap */
    {
        Game *g = so_game();
        GameEnt *burn = idle_soldier(g, 0, -800), *behind = idle_soldier(g, 0, -900);
        burn->state = SO_BURN; burn->i[0] = 0; burn->i[1] = 2; burn->i[2] = 1; burn->sub = 6; burn->anim = 280; burn->timer = 5;
        g->fires[0] = (GameFire){ .active = 1, .w = 0.25f, .h = 0.50f, .pos = { -5, 160, -805 } };
        unsigned r0 = g->rng;
        shoot(g, 0, 180, -1000, 0);
        CHECK(burn->state == SO_BURN && behind->state == SO_IDLE && count_ev(g, EV_FX_BLOOD) == 0 && count_ev(g, EV_SND_SOLDEAD) == 0 && g->rng == r0);
        free(g);

        static const int BPK[] = { GK_BOMB, GK_PSHELL, GK_MISSILE };
        for (int k = 0; k < 3; k++) {
            g = so_game();
            burn = idle_soldier(g, 0, -800);
            GameEnt *ctrl = idle_soldier(g, 0, -850);
            burn->state = SO_BURN; burn->i[0] = 0; burn->i[1] = 2; burn->i[2] = 1; burn->sub = 6; burn->anim = 280; burn->timer = 5;
            g->fires[0] = (GameFire){ .active = 1, .w = 0.25f, .h = 0.50f, .pos = { -5, 160, -805 } };
            GameEnt *p = ent_alloc(g, BPK[k]);
            p->active = 1; p->pos[0] = 0; p->pos[1] = 5; p->pos[2] = -800; p->vel[1] = -50;
            if (BPK[k] == GK_MISSILE) p->i[0] = 50;
            int e0 = g->enemy;
            game_step(g, &in);
            CHECK(burn->state == SO_BURN && ctrl->state == SO_BLAST && g->enemy == e0 - 1);
            free(g);
        }

        g = so_game();
        GameEnt *a = spawn_unit(g, GK_APC1, 0x49, 0, 100, 1000, 2); a->hold = 1; a->i[2] = 1;
        GameEnt *p = ent_alloc(g, GK_PSHELL); p->active = 1; p->pos[1] = 100; p->pos[2] = 1200; p->vel[2] = -200;
        GameEnt *sols[13];
        for (int i = 0; i < 13; i++) sols[i] = idle_soldier(g, (float)(i * 10 - 60), 1000);
        game_step(g, &in);
        for (int i = 0; i < 13; i++) CHECK(sols[i]->state == SO_BURN);
        CHECK(g->fire_cursor == 1 && sols[11]->i[0] == 11 && sols[12]->i[0] == 0);
        free(g);
    }
}

/* W2-C6 (SPEC-GAME-140, F8 / WPN-12): all 4 ground-impact soldier-blast sites, radii (<400 / <500),
   [2, 0x29] eligibility (SO_FALL skipped, SO_RIFLE blasted), |x|,|z|<=400 shell gate, vel/rrate/0x46..0x4A. */
static void test_f8_shell_blast(void) {
    static const struct { int kind, sub; float px, pz, rad; } S[] = {
        { GK_PSHELL,  0,  100,  100, 400 },   /* |x|,|z| <= 400 skips debris_puffs only, still blasts soldiers */
        { GK_MISSILE, 0, 2000, 2000, 400 },
        { GK_EROCKET, 0, 3000, 3000, 500 },
        { GK_BOMB,    0, 4000, 4000, 500 },
        { GK_EROCKET, 1, 5000, 5000, 500 },
    };
    GameInput in = { 0 };
    for (int i = 0; i < (int)(sizeof S / sizeof *S); i++) {
        Game *g = so_game();
        GameEnt *s_in = idle_soldier(g, S[i].px + S[i].rad - 1.0f, S[i].pz);
        GameEnt *s_out = idle_soldier(g, S[i].px + S[i].rad, S[i].pz);
        GameEnt *s_hang = spawn_soldier(g, S[i].px + 50.0f, S[i].pz, 900.0f, SO_FALL, -1);
        GameEnt *s_rifle = spawn_soldier(g, S[i].px, S[i].pz + 50.0f, 100.0f, SO_RIFLE, -1);
        s_rifle->i[2] = 1; s_rifle->timer = 60;
        GameEnt *s_dying = spawn_soldier(g, S[i].px, S[i].pz - 50.0f, 100.0f, SO_DYING, -1);
        s_dying->timer = 14;
        GameEnt *p = ent_alloc(g, S[i].kind);
        p->active = 1; p->sub = S[i].sub; p->pos[0] = S[i].px; p->pos[1] = 99.0f; p->pos[2] = S[i].pz; p->vel[1] = -10.0f;
        if (S[i].kind == GK_MISSILE || S[i].kind == GK_EROCKET) p->i[0] = 50;
        if (S[i].kind == GK_BOMB) p->f[0] = -10.0f;
        int e0 = g->enemy;
        game_step(g, &in);
        CHECK(p->kind == GK_NONE && g->enemy == e0 - 2);
        CHECK(s_in->state == SO_BLAST && s_rifle->state == SO_BLAST);
        CHECK(s_out->state == SO_IDLE && s_hang->state == SO_FALL && s_dying->state == SO_DYING);
        free(g);
    }

    static const int POSE[8][2] = { { 138, 145 }, { 138, 145 }, { 146, 153 }, { 146, 153 }, { 154, 161 }, { 154, 161 }, { 222, 229 }, { 270, 274 } };
    int seen = 0;
    for (unsigned seed = 1; seed <= 200 && seen != 0xFF; seed++) {
        Game *g = so_game(); g->rng = seed;
        GameEnt *s = idle_soldier(g, 120, 80);
        float p[3] = { 100, 100, 100 };
        unsigned r1 = roll_n(seed, 1), r2 = roll_n(seed, 2), r3 = roll_n(seed, 3);
        int b = (int)(r3 >> 12), e0 = g->enemy;
        soldier_blast(g, s, p);
        CHECK(g->enemy == e0 - 1 && s->state == SO_BLAST && s->vel[0] == 1.0f && s->vel[2] == -1.0f);
        CHECK(s->vel[1] == 20.0f + (int)r1 * 0.0005f && s->rrate == ((int)r2 - 16384) * 0.0005f);
        CHECK(s->anim == POSE[b][0] && s->timer == POSE[b][1]);
        seen |= 1 << b;
        free(g);
    }
    CHECK(seen == 0xFF);
}

/* W2-A (SPEC-GAME-107..111): nearest polygon wins, both ends strict, direction need not be unit. */
static void test_w2a_ray_test(void) {
    static float V[18] = { -500, -500, 0,  500, -500, 0,  0, 500, 0,   -500, -500, -200,  500, -500, -200,  0, 500, -200 };
    static ObhShapePoly P[2] = { { 0, 3, 1 }, { 3, 3, 2 } }; static ObhShape Sh[1] = { { 0, 2, 3 } };
    ObhShapeData sd = { Sh, 1, P, 2, V, 6 };
    const float E[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, rp[3] = { 0, 0, 1000 };   /* far plane at 1000, near plane at 800 */
    GameRay r = { { 0, 0, 0 }, { 0, 0, 1 }, 1100 };
    CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == 2);                     /* nearest wins, not file order */
    r.len = 900; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == 2);
    r.len = 800; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == -1);       /* zhit == -L is a miss */
    r.len = 1100; r.d[2] = 0.25; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == 2);   /* length of d is ignored */
    r.o[0] = 600; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == -1);      /* beside the triangles */
    r.o[0] = 0; r.o[2] = 801; r.len = 1100; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == 1);   /* origin just past the near plane: only the far one counts */
    r.o[2] = 1500; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == -1);     /* both behind the origin */
    r.o[2] = 0; r.d[2] = 0; r.d[0] = 0; r.d[1] = 1; CHECK(ray_shape_hit(&sd, 0, E, rp, &r) == -1);   /* vertical ray: no hit */
    { static float W[3 * 30]; static ObhShapePoly Q[1] = { { 0, 30, 1 } }; static ObhShape Sq[1] = { { 0, 1, 2 } };   /* a 30-gon was skipped when MAXV was 24 */
      for (int i = 0; i < 30; i++) { W[3 * i] = 500 * cosf(i * 0.20943951f); W[3 * i + 1] = 500 * sinf(i * 0.20943951f); W[3 * i + 2] = 0; }
      ObhShapeData big = { Sq, 1, Q, 1, W, 30 }; GameRay q = { { 0, 0, 0 }, { 0, 0, 1 }, 1100 };
      CHECK(ray_shape_hit(&big, 0, E, rp, &q) == 1); }
}

/* S0-a (SPEC-GAME-109/115): a tank is tested un-rotated at its world position in every state, not only while it aims (lvl-4 original: an MG bullet is consumed by a tank in state 10). */
static void test_w2a_tank_pose(void) {
    GameInput in = { 0 };
    for (int st = 3; st <= 10; st += 7) {                             /* driving (3) and fire wait (10): neither is the aim state */
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", shape_world(BIGV, 0), 1);
        GameEnt *tk = &g->ents[0x25]; tk->pos[0] = 300; tk->pos[1] = 100; tk->pos[2] = 1000; tk->hold = 1; tk->yaw = 45; tk->state = st; tk->speed = 0;
        GameEnt *sh = ent_alloc(g, GK_ESHELL); sh->active = 1; sh->pos[0] = 300; sh->pos[1] = 100; sh->pos[2] = 700; sh->vel[2] = 400; sh->f[0] = 250; sh->hp = 5;
        game_step(g, &in);
        CHECK(tk->state == GU_WRECK && sh->kind == GK_NONE);          /* the world-space shell hits the hull plane at z = 1000 although yaw = 45 is ignored */
        free(g);
    }
}

/* P1 (SPEC-GAME-117): the gun and shell shots are made after the projectile pass: the round sits at its muzzle (1 further ahead than the old 265 / 220 / 100) in the record of the tick it is fired and first moves next tick. */
static void test_p1_player_shot_timing(void) {
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    g->weapon = 1; g->yaw = 180; g->pitch = 0; g->gun_phase = 0; in.fire = 1;
    game_step(g, &in);
    GameEnt *sh = NULL; for (int i = 0; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_PSHELL) sh = &g->ents[i];
    CHECK(sh != NULL);
    if (sh) {
        float d0 = hypotf(sh->pos[0], sh->pos[2]);
        CHECK(fabsf(d0 - 266) < 0.01f);                               /* muzzle 266 ahead, not moved in the firing tick */
        in.fire = 0; game_step(g, &in);
        CHECK(fabsf(hypotf(sh->pos[0], sh->pos[2]) - 666) < 0.01f);   /* first move: +400 */
    }
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    g->weapon = 0; g->yaw = 180; g->pitch = 0; g->gun_phase = 0; in.fire = 1;
    game_step(g, &in);
    GameEnt *b = NULL; for (int i = 0; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind == GK_PBULLET) b = &g->ents[i];
    CHECK(b != NULL);
    if (b) CHECK(fabsf(hypotf(b->pos[0], b->pos[2]) - hypotf(30, 221)) < 0.01f);   /* twin barrel: 221 ahead, 30 aside */
    free(g);
}

/* SPEC-GAME-120: a brass casing (AltGun, AltGun2, pistol) costs 4 rolls; twin barrels none. A held-fire tick must advance the generator by exactly the shot rolls. */
static void test_w120_brass_rolls(void) {
    static const char *L[] = { "AltGun\n", "AltGun2\n", "", "" };
    static const int W[] = { 0, 0, 0, 2 }, WANT[] = { 4, 4, 0, 4 };
    for (int c = 0; c < 4; c++) {
        char lv[128]; snprintf(lv, sizeof lv, "Ammo 400 5 10 0\n%sDaytime\nObject TANK\nDelay 9000\nEnd\n", L[c]);
        Game *a = mk(lv, NULL, 1), *b = mk(lv, NULL, 1);
        GameInput in = { 0 }, fi = { 0 }; fi.fire = 1;
        a->weapon = b->weapon = W[c]; a->gun_phase = b->gun_phase = 0;
        game_step(a, &in); game_step(b, &fi);
        unsigned want = a->rng; for (int r = 0; r < WANT[c]; r++) want = want * 214013u + 2531011u;
        CHECK(b->rng == want);
        free(a); free(b);
    }
}

/* P1 (SPEC-GAME-118): a tank killed by a shell or missile makes the 4 turret rolls, then runs the shared tail as a wreck (accel -1, the turn keeps running). */
static void test_p1_tank_kill_rolls_and_wreck_tail(void) {
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    game_step(g, &in);
    GameEnt *tk = &g->ents[0x25]; tk->hold = 0;
    unsigned want = g->rng; for (int r = 0; r < 4; r++) want = want * 214013u + 2531011u;
    apply_hit(g, tk, 0);
    CHECK(tk->state == GU_WRECK && tk->accel == -1 && g->rng == want);
    tk->speed = 20; tk->f[2] = 0; tk->f[3] = 10; float yaw0 = tk->yaw;
    game_step(g, &in);
    CHECK(tk->speed == 19 && fabsf(tk->yaw - yaw0) > 0.05f);     /* rate 1.0 * speed 20 * 0.0035 = 0.07 */
    free(g);
}

/* SPEC-GAME-127: the live turret (index = tank slot - 0x25) is attached from load; a tank kill detaches it (kill-tick sample = hull + 37, then y falls 3 per tick) and it is gone the tick after its first sample below the terrain (flat ground at 0 here: y after n steps = 37n - 1.5n(n-1) is below 0 from n = 26, gone at the 27th step). */
static void test_k4_tank_turret_entity(void) {
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    game_step(g, &in);
    GameEnt *tk = &g->ents[0x25]; tk->hold = 0;
    CHECK(g->turret[0].active && g->turret[0].parent == 0x25);
    apply_hit(g, tk, 0);
    CHECK(g->turret[0].active && g->turret[0].parent == -1 && g->turret[0].vel[1] == 40);
    int life = 0;
    while (g->turret[0].active && life < 500) { game_step(g, &in); life++; }
    CHECK(life == 30 && !g->turret[0].active);   /* hull y 100: y = 40n - 1.5n(n+1) + 100 first below 0 at n = 29 */
    free(g);
}

/* SPEC-GAME-132: the turret's four kill rolls (pitch, roll, x, z) set the flight; y = 40n - 3n(n+1)/2 after n steps, x and z scaled by 0.98 per step, removed on the step after y < 0. */
static void test_s2_turret_flight(void) {
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    game_step(g, &in);
    GameEnt *tk = &g->ents[0x25]; tk->hold = 0;
    g->rng = 12345u;
    unsigned s = g->rng; int r[4];
    for (int i = 0; i < 4; i++) { s = s * 214013u + 2531011u; r[i] = (int)((s >> 16) & 0x7fff) - 16384; }   /* the four kill rolls, in draw order */
    apply_hit(g, tk, 0);
    CHECK(fabsf(g->turret[0].vel[0] - r[2] / 1000.0f) < 1e-6f && fabsf(g->turret[0].vel[2] - r[3] / 1000.0f) < 1e-6f && g->rng == s);
    float x0 = g->turret[0].pos[0], z0 = g->turret[0].pos[2], y0 = g->turret[0].pos[1], vx = g->turret[0].vel[0], vz = g->turret[0].vel[2];
    float sum = 0, p = 1;
    for (int n = 1; n <= 5; n++) {
        game_step(g, &in);
        p *= 0.98f; sum += p;
        CHECK(g->turret[0].active && fabsf(g->turret[0].pos[1] - (y0 + 40.0f * n - 1.5f * n * (n + 1))) < 1e-3f);
        CHECK(fabsf(g->turret[0].pos[0] - (x0 + vx * sum)) < 1e-3f && fabsf(g->turret[0].pos[2] - (z0 + vz * sum)) < 1e-3f);
    }
    free(g);
}

/* P3 (SPEC-GAME-119): a cobra rocket is entity 0x1E0 + ring index and overwrites a live rocket in that slot (lvl-79 s1 t=1259: slot 0x1E2 life 56 replaced by a fresh one). */
static void test_p3_cobra_rocket_ring_overwrite(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nDelay 9000\nEnd\n", NULL, 3);
    GameEnt *c = &g->ents[0x8e]; c->active = 1; c->state = 10; c->pos[1] = 2000; c->pos[2] = 12000; c->cmd = 2;
    GameEnt *old = &g->ents[0x1e5]; memset(old, 0, sizeof *old); old->kind = GK_EROCKET; old->active = 1; old->i[0] = 56; old->pos[1] = 9000; old->pos[0] = 111;
    g->cobra_rocket_ring = 5;
    enemy_fire(g);
    int n = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) n += g->ents[i].kind == GK_EROCKET;
    CHECK(n == 1 && g->cobra_rocket_ring == 6 && old->i[0] == 100 && old->pos[0] != 111);
    free(g);
}

/* S1-b (SPEC-GAME-121): tank shells use a six-row ring and replace a live occupant (lvl-70 s3 t=507). */
/* SPEC-GAME-124: bullets take rows by cursor, wrap at 80 and replace; the flight pass walks rows in row order */
static void test_s4_bullet_ring(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 3);
    GameEnt *first = ent_alloc(g, GK_EBULLET); first->active = 1; first->pos[0] = 111;
    CHECK(g->bullet_ring == 1);
    for (int i = 1; i < 80; i++) { GameEnt *x = ent_alloc(g, i & 1 ? GK_PBULLET : GK_EBULLET); x->active = 1; }
    CHECK(g->bullet_ring == 0);
    GameEnt *nw = ent_alloc(g, GK_PBULLET);               /* the 81st bullet wraps onto row 0 */
    int n = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) n += g->ents[i].kind == GK_EBULLET || g->ents[i].kind == GK_PBULLET;
    CHECK(nw == first && n == 80 && nw->pos[0] != 111);
    /* a bullet fired first into row 70 and one fired later into row 5: the pass flies row 5 first (slot order would put row 70's first) */
    memset(g->ents + GAME_LEVEL_ENTS, 0, (GAME_MAX_ENTS - GAME_LEVEL_ENTS) * sizeof g->ents[0]); g->bullet_ring = 70;
    GameEnt *late = ent_alloc(g, GK_EBULLET); late->active = 1; late->pos[0] = 3000; late->pos[1] = -50; late->vel[1] = -1;
    g->bullet_ring = 5;
    GameEnt *early = ent_alloc(g, GK_EBULLET); early->active = 1; early->pos[0] = 4000; early->pos[1] = -50; early->vel[1] = -1;
    GameInput in = { 0 }; game_step(g, &in);
    int first_x = -1; for (int i = 0; i < g->n_events && first_x < 0; i++) if (g->events[i].type == EV_FX_DUST) first_x = (int)g->events[i].pos[0];
    CHECK(first_x == 4000);
    free(g);
}

static void test_s1b_shell_ring_overwrite(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 3);
    GameEnt *old = ent_alloc(g, GK_ESHELL); old->active = 1; old->pos[0] = 111;
    for (int i = 0; i < 5; i++) { GameEnt *x = ent_alloc(g, GK_ESHELL); x->active = 1; }
    GameEnt *nw = ent_alloc(g, GK_ESHELL);          /* the 7th shell wraps onto row 0 */
    int n = 0; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) n += g->ents[i].kind == GK_ESHELL;
    CHECK(nw == old && n == 6 && g->shell_ring == 1 && nw->pos[0] != 111);
    free(g);
}

/* Z2 (SPEC-GAME-122): a hanging paratrooper is traced at carrier + ent_matrix(yaw, pitch, 0) * (0,-300,0). */
static void test_z2_hang_swing(void) {
    GameEnt s; memset(&s, 0, sizeof s); s.kind = GK_SOLDIER; s.state = SO_FALL;
    s.pos[0] = -4704.1f; s.pos[1] = 3692.0f; s.pos[2] = -4748.2f; s.pitch = 44.64f; s.roll = -157.5f;
    float w[3], E[9]; game_ent_pos(&s, w); ent_matrix(s.roll, s.pitch, 0, E);
    CHECK(fabsf(w[0] - (s.pos[0] - 300 * E[1])) < 1e-3f);
    CHECK(fabsf(w[1] - (s.pos[1] + 300 - 300 * E[4])) < 1e-3f);
    CHECK(fabsf(w[2] - (s.pos[2] - 300 * E[7])) < 1e-3f);
    s.state = SO_CHOOSE; game_ent_pos(&s, w);
    CHECK(w[0] == s.pos[0] && w[1] == s.pos[1] && w[2] == s.pos[2]);   /* landed: plain position */
}

/* LVL-22/23: a parented prize crate hangs at carrier + C.mat * (0,-250,0). */
static void test_crate_hang_swing(void) {
    GameEnt c; memset(&c, 0, sizeof c); c.kind = GK_CRATE; c.parent = 0;
    c.pos[0] = -2786.0f; c.pos[1] = 3692.0f; c.pos[2] = -4810.0f; c.pitch = 44.64f; c.roll = 0.0f;
    float w[3], E[9]; game_ent_pos(&c, w); ent_matrix(c.roll, c.pitch, 0, E);
    CHECK(fabsf(w[0] - (c.pos[0] - 250 * E[1])) < 1e-3f);
    CHECK(fabsf(w[1] - (c.pos[1] + 250 - 250 * E[4])) < 1e-3f);
    CHECK(fabsf(w[2] - (c.pos[2] - 250 * E[7])) < 1e-3f);
    c.parent = -1; game_ent_pos(&c, w);
    CHECK(w[0] == c.pos[0] && w[1] == c.pos[1] && w[2] == c.pos[2]);   /* unparented: plain position */
}

/* SPEC-GAME-126: the cobra gun bullet starts 601 ahead (-600 * Col2 and the extra -1 * Col2 term, 0x421438..0x42156c); L45 s1 t=1201: ours stood 1.0 short. */
static void test_z4_cobra_gun_origin(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject COBRA\nDelay 9000\nEnd\n", NULL, 3);
    GameEnt *c = spawn_unit(g, GK_COBRA, 0x8F, 0, 2000, 12000, 0);
    c->state = 13; c->pitch = 0; c->roll = 0; c->yaw = 0; c->speed = 0;
    c->vel[0] = 0; c->vel[1] = 800; c->vel[2] = 0;
    c->cmd = 1; enemy_fire(g);
    GameEnt *eb = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_EBULLET) eb = &g->ents[i];
    CHECK(eb && fabsf(eb->pos[2] - (12000.0f - 601.0f)) < 1e-2f && fabsf(eb->pos[1] - (2000.0f - 190.0f)) < 1e-2f);
    free(g);
}

/* Z3 (SPEC-GAME-123): apc1-long s2 t=269 -> 270: the hull z step is computed wide (orig -4077.971923828125; the float path gives -4077.97168). */
static void test_z3_move_wide(void) {
    GameEnt e; memset(&e, 0, sizeof e);
    e.pos[0] = 5777.0615234375f; e.pos[2] = -4097.6435546875f; e.yaw = 169.60513305664062f; e.speed = 20;
    move_fwd(&e);
    CHECK(e.pos[2] == -4077.971923828125f);
}

/* grenade ground end (SPEC-GAME-085): sphere first, so a tick inside both the 200 sphere and the ground frees it as a hit (shield -5, no explosion); a ground landing spawns the explosion at the cell height */
static void test_grenade_order(void) {
    GameWorld *hw = band_world(0);
    memset(hw->hmap.v, 90, 1501 * 1501);   /* gh = 720 everywhere */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", hw, 1);
    GameInput in = { 0 };
    g->cheat_shield = 0; g->shield = 100;
    GameEnt *a = ent_alloc(g, GK_GRENADE); a->active = 1; a->pos[1] = 700; a->hp = 5; a->f[0] = 200;   /* after the move (0,699,0): inside 200, below 720 */
    game_step(g, &in);
    CHECK(a->kind == GK_NONE && g->shield == 95 && !count_ev(g, EV_FX_EXPLOSION));
    GameEnt *b = ent_alloc(g, GK_GRENADE); b->active = 1; b->pos[0] = 300; b->pos[1] = 500; b->hp = 5; b->f[0] = 200;   /* outside the sphere, below 720 */
    game_step(g, &in);
    int n; const GameEvent *e = game_events(g, &n); int hit = 0;
    for (int k = 0; k < n; k++) if (e[k].type == EV_FX_EXPLOSION) { hit++; CHECK(e[k].pos[0] == 300 && e[k].pos[1] == 720.0f); }
    CHECK(b->kind == GK_NONE && hit == 1 && g->shield == 95);
    free(g);
}

/* a level load selects the MG (orig tank-shot s1 t414: wmode 1 -> 0 with 500 rounds), or the pistol when there are no rounds */
static void test_level_change_resets_weapon(void) {
    static ObhLevel lv;
    Game *z = mk("Ammo 0 5 10 0\nDaytime\nEnd\n", NULL, 1); CHECK(z->weapon == 2); free(z);   /* no bullets: pistol */
    if (obh_level_load(1, &lv) < 0 || obh_level_load(2, &lv) < 0) return;   /* needs the shipped Level_01 and Level_02 */
    Game *g = malloc(sizeof *g);
    CHECK(game_init(g, NULL, 1, 1) == 0 && g->weapon == 0);
    g->weapon = 1; g->enemy = 0; g->countdown = 1;
    GameInput in = { 0 }; game_step(g, &in);
    CHECK(g->level == 2 && g->bullets > 0 && g->weapon == 0);
    free(g);
}

/* WPN-18 Space cycle (REA 0x4013F4..0x401480): all start weapon x rounds x clip x shells combinations; shells never change the result */
static void test_wpn_cycle_table(void) {
    for (int w = 0; w < 3; w++) for (int b = 0; b < 2; b++) for (int c = 0; c < 2; c++) for (int s = 0; s < 2; s++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
        g->weapon = w; g->bullets = b ? 7 : 0; g->clip = c ? 3 : 0; g->shells = s ? 5 : 0;
        int want = w != 1 ? 1 : b ? 0 : c ? 2 : 0;
        GameInput in = { 0 }; in.next_weapon = 1; game_step(g, &in);
        CHECK(g->weapon == want);
        free(g);
    }
}

/* SPEC-GAME-137 c: firing with 0 ammo does not auto-switch weapon */
static void test_empty_fire_keeps_weapon(void) {
    for (int w = 0; w < 3; w++) {
        Game *g = mk("Ammo 0 0 0 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
        g->weapon = w; g->gun_phase = 0;
        g->bullets = w == 0 ? 0 : 10; g->shells = w == 1 ? 0 : 5; g->clip = w == 2 ? 0 : 10;
        GameInput in = { 0 }; in.fire = 1;
        for (int t = 0; t < 16; t++) { game_step(g, &in); CHECK(g->weapon == w); }
        free(g);
    }
}

/* SPEC-GAME-052 pass end: |X| or |Z| > 48000 is tested on the pre-move pose (orig c130-alt seed 1: z 48039 still state 4 at tick 603, state 0 at 604, inactive at 605) */
static void test_c130_exit_pre_move(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject C130\nEnd\n", NULL, 5);
    GameInput in = { 0 }; game_step(g, &in);
    GameEnt *e = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 47990, 2);   /* yaw 180 heads +Z: pre-move 47990, post-move 48130 */
    e->hp = 8; e->speed = 140; e->yaw = 180; e->i[0] = 2; e->i[1] = 1; e->timer = 0;
    game_step(g, &in);
    CHECK(e->state == 2 && e->pos[2] > 48000);                        /* the crossing tick still moves, the pass ends next tick */
    game_step(g, &in);
    CHECK(e->state == 0 && e->active == 1);                           /* orig 0 tail runs on the following tick */
    game_step(g, &in);
    CHECK(e->active == 0);
    free(g);
}

/* SPEC-GAME-135 / LVL-22 (L88 t1182/t1183): ground_align uses acos(span / float(sqrt(span^2 + d^2))) so small slopes round pitch to 0 and roll to -0.02238116, keeping the 4e-7 gun-aim tie below 0.9996 at gun_pitch 3.5 */
static void test_ground_align_acos_tie(void) {
    GameWorld w; if (!game_world_load(&w)) return;
    Game *g = calloc(1, sizeof *g); game_init(g, &w, 88, 1);
    GameEnt *e = &g->ents[40];
    e->active = 1; e->kind = GK_TANK; e->state = 7; e->speed = 0; e->accel = 0;
    e->pos[0] = -7245.9526367f; e->pos[2] = 204.4483643f;
    e->yaw = -1.9343739f; e->f[0] = 0; e->f[1] = 0; e->f[2] = 0; e->f[3] = 0;
    GameInput in = { 0 };
    game_step(g, &in);   /* ground_align sets pitch=0, roll=-0.02238116 */
    CHECK(e->pitch == 0.0f && fabsf(e->roll - (-0.02238116f)) < 1e-6f);
    e->state = 9; e->timer = 7; e->turret_yaw = -86.4494247f; e->gun_pitch = 3.5f;
    game_step(g, &in);
    CHECK(e->state == 9 && e->gun_pitch == 4.0f);
    game_step(g, &in);
    CHECK(e->state == 10 && e->timer == 75);
    free(g); game_world_free(&w);
}

static void test_w3_polish_src(void) {
    /* VIS-20: EV_FX_DUST spawns at nearest-cell gh, not b->pos[1] below gh */
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", band_world(40), 1);
    GameInput in = { 0 };
    GameEnt *b = ent_alloc(g, GK_PBULLET);
    b->active = 1; b->pos[0] = 9010; b->pos[1] = 330; b->pos[2] = 0; b->vel[1] = -100;
    game_step(g, &in);
    int n; const GameEvent *e = game_events(g, &n), *du = NULL;
    for (int i = 0; i < n; i++) if (e[i].type == EV_FX_DUST) du = &e[i];
    CHECK(du && du->pos[1] == 320.0f);

    /* NGT-04: flare_step terminates against game_ground_cell (0 at x=8999, 320 at x=9001), not bilinear game_ground (~318 at x=8999) */
    GameEnt *f0 = ent_alloc(g, GK_FLARE);
    f0->active = 1; f0->i[1] = 1; f0->pos[0] = 8999; f0->pos[1] = 100; f0->pos[2] = 0; f0->vel[1] = -7.5f;
    GameEnt *f1 = ent_alloc(g, GK_FLARE);
    f1->active = 1; f1->i[1] = 1; f1->pos[0] = 9001; f1->pos[1] = 100; f1->pos[2] = 0; f1->vel[1] = -7.5f;
    game_step(g, &in);
    CHECK(f0->active && f0->kind == GK_FLARE && !f1->active && f1->kind == GK_NONE);
    free(g);
}

/* P1-03c: GK_TANK kill keeps earlier unit's shatter_n and stores SPEC-GAME-132 turret pitch/roll rates */
static void test_p103c_tank_shatter_and_turret_rates(void) {
    Game *g = mk("Ammo 400 10 10 0\nDaytime\nObject APC1\nDelay 1\nObject TANK\nDelay 1\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    game_step(g, &in);   /* tick 1: both spawn */
    GameEnt *apc = NULL, *tank = NULL;
    for (int i = 0; i < GAME_LEVEL_ENTS; i++) if (g->ents[i].active) {
        if (g->ents[i].kind == GK_APC1) apc = &g->ents[i];
        if (g->ents[i].kind == GK_TANK) tank = &g->ents[i];
    }
    CHECK(apc && tank);
    apc->hp = 1; tank->hp = 1; apc->hold = 1; tank->hold = 1;
    /* Two player shells hitting APC1 then TANK in the same game_step */
    GameEnt *s0 = ent_alloc(g, GK_PSHELL);
    s0->active = 1; memcpy(s0->pos, apc->pos, sizeof s0->pos); s0->pos[1] += 10; s0->vel[1] = -10;
    GameEnt *s1 = ent_alloc(g, GK_PSHELL);
    s1->active = 1; memcpy(s1->pos, tank->pos, sizeof s1->pos); s1->pos[1] += 10; s1->vel[1] = -10;
    unsigned seed_before_tank = 0;
    { Game probe = *g; apply_hit(&probe, &probe.ents[apc - g->ents], 0); seed_before_tank = probe.rng; }
    unsigned r = seed_before_tank * 214013u + 2531011u; int pr = (int)((r >> 16) & 0x7fff) - 16384;
    r = r * 214013u + 2531011u; int rr = (int)((r >> 16) & 0x7fff) - 16384;
    g->shatter_n = 0;
    game_step(g, &in);
    CHECK(g->shatter_n == 13 && tank->state == GU_WRECK);
    int ti = tank->slot - 0x25;
    CHECK(ti >= 0 && ti < 12 && g->turret[ti].parent == -1);
    CHECK(fabsf(g->turret[ti].prate - pr / 8000.0f) < 1e-6f && fabsf(g->turret[ti].rrate - rr / 8000.0f) < 1e-6f);
    free(g);
}

/* P2-01 (SPEC-GAME-133): held fire across level win -> next level is suppressed until released and pressed again */
static void test_p201_held_fire_across_level_win(void) {
    static ObhLevel lv;
    if (obh_level_load(1, &lv) < 0 || obh_level_load(2, &lv) < 0) return;
    Game *g = malloc(sizeof *g);
    CHECK(game_init(g, NULL, 1, 1) == 0);
    g->enemy = 0; g->countdown = 1;
    GameInput in = { .fire = 1 };
    game_step(g, &in);
    CHECK(g->level == 2 && g->state == GS_PLAY);
    int b0 = g->bullets;
    for (int t = 0; t < 5; t++) game_step(g, &in);
    CHECK(g->bullets == b0);
    in.fire = 0; game_step(g, &in);
    in.fire = 1;
    int fired = 0;
    for (int t = 0; t < 5; t++) { game_step(g, &in); if (g->bullets < b0) { fired = 1; break; } }
    CHECK(fired);
    /* Fresh game_init with fire already held on tick 0 still fires */
    CHECK(game_init(g, NULL, 1, 1) == 0);
    b0 = g->bullets;
    for (int t = 0; t < 5; t++) game_step(g, &in);
    CHECK(g->bullets < b0);
    free(g);
}

/* P3-02d (VIS-19): AltGun2 shot sets 2-tick barrel spin (-30 deg/tick on slot 25) */
static void test_p302d_altgun2_spin(void) {
    Game *g = mk("Ammo 400 5 10 0\nAltGun2\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameInput in = { 0 }, fire = { .fire = 1 };
    CHECK(g->altgun2_roll == 0 && g->altgun2_spin == 0);
    game_step(g, &in);   /* gun_phase 1 -> 2 */
    game_step(g, &in);   /* gun_phase 2 -> 0 */
    CHECK(g->altgun2_roll == 0);
    game_step(g, &fire); /* gun_phase 0 fires -> spin=2, roll=-30, spin=1 */
    CHECK(g->altgun2_roll == -30.0f && g->altgun2_spin == 1);
    game_step(g, &in);   /* next tick -> roll=-60, spin=0 */
    CHECK(g->altgun2_roll == -60.0f && g->altgun2_spin == 0);
    game_step(g, &in);   /* 3rd tick -> held at -60 */
    CHECK(g->altgun2_roll == -60.0f && g->altgun2_spin == 0);
    game_step(g, &fire); /* next shot at phase 0 -> roll=-90 */
    CHECK(g->altgun2_roll == -90.0f && g->altgun2_spin == 1);
    free(g);
}

/* WPN-17: SO_BLAST checks pos[1] < 0 before moving (1 extra tick when crossing below 0) */
static void test_wpn17_so_blast_exit_order(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    GameEnt *s = spawn_soldier(g, 0, 1000, 1, SO_BLAST, -1);
    s->vel[0] = 0; s->vel[1] = 0; s->vel[2] = 0; s->timer = 150; s->anim = 135;
    GameInput in = { 0 };
    game_step(g, &in); /* pos[1]=1 >= 0 -> moves to pos[1]=-1, stays active */
    CHECK(s->active == 1 && s->kind == GK_SOLDIER && s->pos[1] < 0);
    game_step(g, &in); /* next tick: pos[1] < 0 checked first -> clears */
    CHECK(s->active == 0 && s->kind == GK_NONE);
    free(g);
}

/* P3-02b (VIS-13): shatter_rolls uses /2000, /200 (no +20 on y) for aircraft and /1000, /800, %500+20 for APCs */
static void test_p302b_shatter_rolls(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 12345);
    void shatter_rolls(Game *g, int kind);
    unsigned s0 = g->rng;
    shatter_rolls(g, GK_JET);
    CHECK(g->shatter_n == 9);
    unsigned r = s0;
    for (int i = 0; i < 9; i++) {
        int exp[6];
        for (int j = 0; j < 3; j++) { r = r * 214013u + 2531011u; exp[j] = ((int)((r >> 16) & 0x7fff) - 16384) / 2000; }
        for (int j = 3; j < 6; j++) { r = r * 214013u + 2531011u; exp[j] = ((int)((r >> 16) & 0x7fff) - 16384) / 200; }
        CHECK(g->shatter[i][0] == exp[0] && g->shatter[i][1] == exp[1] && g->shatter[i][2] == exp[2]);
        CHECK(g->shatter[i][3] == exp[3] && g->shatter[i][4] == exp[5] && g->shatter[i][5] == exp[4]);
    }
    s0 = g->rng;
    shatter_rolls(g, GK_APC1);
    CHECK(g->shatter_n == 13);
    r = s0;
    for (int i = 0; i < 13; i++) {
        int exp[6];
        for (int j = 0; j < 3; j++) { r = r * 214013u + 2531011u; exp[j] = ((int)((r >> 16) & 0x7fff) - 16384) / 1000; }
        for (int j = 3; j < 5; j++) { r = r * 214013u + 2531011u; exp[j] = ((int)((r >> 16) & 0x7fff) - 16384) / 800; }
        r = r * 214013u + 2531011u; exp[5] = (int)((r >> 16) & 0x7fff) / 500 + 20;
        CHECK(g->shatter[i][0] == exp[0] && g->shatter[i][1] == exp[1] && g->shatter[i][2] == exp[2]);
        CHECK(g->shatter[i][3] == exp[3] && g->shatter[i][4] == exp[5] && g->shatter[i][5] == exp[4]);
    }
    free(g);
}

/* W2-SRC-2 (SPEC-GAME-141): fixed 4-slot crate ring 0x1c6..0x1d5 overwrites in place, and soldier overflow >=0x1c6 skips ai_soldier */
static void test_w2_crate_ring_and_overflow(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 2000, 0);
    c->state = 3; c->speed = 0; c->yaw = 0; c->i[0] = 1;
    g->c130_left[0][0] = 5; g->c130_left[0][3] = 4; g->enemy = 1;
    for (int r = 0; r < 5; r++) {
        c->timer = 1;
        game_step(g, &in);
        CHECK(g->ents[0x1c6 + (r & 3)].kind == GK_CRATE && g->ents[0x1c6 + (r & 3)].i[0] == r + 1);
    }
    for (int r = 0; r < 4; r++) {
        c->timer = 1;
        game_step(g, &in);
        CHECK(g->ents[0x1d2 + r].kind == GK_CRATE && g->ents[0x1d2 + r].i[1] == (r == 3));
    }
    GameEnt *ent_alloc(Game *g, int kind);
    g->soldier_ring = 96;
    GameEnt *ov = ent_alloc(g, GK_SOLDIER);
    CHECK(ov == &g->ents[0x1c6] && ov->kind == GK_SOLDIER);
    ov->active = 1; ov->state = SO_LAND; ov->timer = 5; ov->anim = 230;
    game_step(g, &in);
    CHECK(ov->timer == 5 && ov->anim == 230);   /* >= 0x1c6 is skipped by ai_soldier */
    free(g);
}

int main(void) {
    test_level_change_resets_weapon(); test_wpn_cycle_table(); test_empty_fire_keeps_weapon();
    test_load_and_delay(); test_aim(); test_weapons(); test_muzzle_flash(); test_flash_brass_launch(); test_kill_and_prize(); test_damage_matrix(); test_tank_wreck(); test_bomber_raid(); test_cobra_rocket_window(); test_c130_waves(); test_c130_exit_pre_move(); test_ch53_unload(); test_apc_deploy(); test_after_99(); test_flow(); test_damage_sources(); test_soldier_rifle(); test_sounds_and_grenade(); test_tank_cannon_sound(); test_missile_flare_jitter(); test_missile_rails(); test_missile_turn(); test_missile_flight_length(); test_ordnance_and_states(); test_bomber_spawn_drop(); test_cobra_volley(); test_comfort(); test_soldier_blast(); test_soldier_hit_box(); test_apc_exit_queue(); test_ch53_exit_queue(); test_paratrooper_fall(); test_soldier_choose(); test_soldier_roll_rate(); test_soldier_settle(); test_squad_phases(); test_soldier_strafe_run(); test_soldier_run_stats(); test_grenadier_cycle(); test_settled_roles(); test_grenade_flight(); test_grenade_order(); test_wave2a_air(); test_wave2a_fix(); test_s1_air(); test_s1_air2(); test_wave2b(); test_wave2b_guards(); test_s2_tank(); test_s2_apc(); test_s2_avoid(); test_s2_fire(); test_s2_shell(); test_s3_soldier(); test_s3_bullets();
    test_t1_spawn_ring_order(); test_t1_apc3_spawn_roll(); test_t1_tick0_no_delay(); test_a2_exit_state0(); test_a3_terrain_debris(); test_a4_grenade_launch_dir(); test_a5_gun_phase(); test_a6_sound_toggle();
    test_a9_shot_down_fall(); test_a10_wpn_and_lvl23(); test_a11_sound(); test_a12_lvl_states();
    test_c1_dead_soldier_pitch(); test_c2_ownerless_shell(); test_c3_rocket_ring_alternation(); test_c4_global_wobble(); test_c6_dual_countdown();
    test_z_yaw_matrix(); test_spot_on_threshold();
    test_fx31_aim_dice_apc3(); test_fx32_avoid_wreck(); test_ground_rate_double_chain(); test_fx33_34_40_destroy_events(); test_fx36_paratrooper_fall(); test_fx37_39_air_smoothing_geometry(); test_fx38_air_crash(); test_fx41_c130_mdrop_cap(); test_fx42_ent_hit_bounds(); test_fx42_gate_radii(); test_fx42_ent_hit_3d(); test_w2a_ray_test(); test_w2a_tank_pose(); test_fx43_weapons_clamps(); test_fx44_delay_same_tick_spawn();
    test_f7_jet_crash(); test_f7_bullet_fallthrough_and_y();
    /* lane-G tests */
    test_f6c_apc3_fixed_slots();
    /* ---- */
    /* lane-A tests */
    test_f8f_jet_tail_and_sign(); test_f8e_cobra_bearing_and_blast(); test_f8e_air_spawn_angle();
    test_f7_debris_rolls(); test_f7_jet_rrate(); test_f8h_ch53_tmp(); test_f8h_frame_local_writers(); test_f8h_nan_heading_error(); test_f8h_pitch_and_quotient();
    /* ---- */
    /* ---- */
    /* lane-N tests */
    test_f7h_dying_stops_bullet();
    test_f9_burn();
    test_f8_shell_blast();
    test_s4_bullet_ring(); test_p1_player_shot_timing(); test_w120_brass_rolls(); test_p1_tank_kill_rolls_and_wreck_tail(); test_k4_tank_turret_entity(); test_s2_turret_flight(); test_p3_cobra_rocket_ring_overwrite(); test_s1b_shell_ring_overwrite(); test_z2_hang_swing(); test_crate_hang_swing(); test_s12b_carrier_reparent(); test_s12d_canopy_carrier_pose(); test_crate_canopy_carrier_pose(); test_empty_canopy(); test_z3_move_wide(); test_z4_cobra_gun_origin();
    test_ground_align_acos_tie();
    test_w3_polish_src();
    test_p103c_tank_shatter_and_turret_rates();
    test_p201_held_fire_across_level_win();
    test_p302d_altgun2_spin();
    test_wpn17_so_blast_exit_order();
    test_p302b_shatter_rolls();
    test_w2_crate_ring_and_overflow();
    /* ---- */
    /* ---- */
    test_bot_synthetic(); test_bot_level1(); test_all_levels(); test_fuzz_levels();
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    puts("game tests ok"); return 0;
}
