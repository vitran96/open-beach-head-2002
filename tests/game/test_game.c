/* Headless sim tests: synthetic levels (no game data); the real-Level_01 bot runs only if assets exist. */
#include "obh/game.h"
void player_hurt(Game *g, int amount);   /* internal, see src/game/game_int.h */
void apply_hit(Game *g, GameEnt *e, int part);
int projectile_hit(Game *g, GameEnt *t, int part, int pk, const float p[3]);
GameEnt *spawn_soldier(Game *g, float x, float z, float y, int state, int parent);
GameEnt *ent_alloc(Game *g, int kind);
void ai_unit(Game *g, GameEnt *e);
void enemy_fire(Game *g);
void soldier_blast(Game *g, GameEnt *t, const float p[3]);
GameEnt *soldier_grenade(Game *g, const float from[3], const float target[3], float speed);
GameEnt *fire_at_player(Game *g, int kind, const float from[3], float speed, float jitter, int dmg, float radius);
#include <math.h>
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
    in.fire = 0; in.pistol = 1; game_step(g, &in); in.pistol = 0; CHECK(g->weapon == 2);
    in.fire = 1; game_step(g, &in); CHECK(g->clip == 14); steps(g, &in, 5); CHECK(g->clip == 14); /* needs release */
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
    g->shells = 1; g->pitch = 0; steps(g, &in, 12);
    CHECK(g->shells == 5 && g->countdown > 0);
    free(g);
    /* one shared counter: a prize during the level-end countdown restarts it at 150 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    memset(&in, 0, sizeof in);
    g->enemy = 0; steps(g, &in, 31);
    CHECK(g->state == GS_WON_COUNT && g->countdown == 120);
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
    g->ground_min = 3000; t->pos[0] = 0; t->pos[2] = 2000; t->state = 2; t->timer = 0; t->speed = 10;   /* timer 0: past the silent first state-2 tick */
    game_step(g, &in);
    CHECK(t->state == 3 || t->state == 4);              /* braking into the aim cycle instead of driving closer */
    GameEnt *s = spawn_soldier(g, 0, 5000, 0, SO_WALK, -1);
    g->soldier_pct = 50; float z0 = s->pos[2];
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
        int used = projectile_hit(g, e, T[i].part, T[i].pk, p);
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
    projectile_hit(g, t, 2, GK_PSHELL, p);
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
        e->pos[0] = 0; e->pos[2] = 6000; e->yaw = 0; e->speed = 20; e->state = 2; e->timer = 0; e->i[1] = 500; e->f[0] = e->f[1] = 0; e->turret_yaw = 0;
        g->shield = 100; g->cheat_shield = 1;
        int t = 0, stop_t = -1, ramp_t = -1; float halt = 0;
        for (; t < 400; t++) {
            game_step(g, &in);
            if (stop_t < 0 && e->state == 6) { stop_t = t; halt = hypotf(e->pos[0], e->pos[2]); }
            if (ramp_t < 0 && e->state == 7) ramp_t = t;
            if (e->state == 8) break;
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
        steps(g, &in, 89); CHECK(e->state == 8);                        /* 90-tick wait */
        steps(g, &in, 2);
        if (k == 0) { CHECK(e->state == 0); steps(g, &in, 300); CHECK(e->state == 0 && e->speed == 0); }   /* APC1 parked for good */
        else CHECK(e->state != 0 && e->state != 8 && e->ramp < 120);                              /* APC2 drives again */
        free(g);
    }
}

/* SPEC-UI-086: after level 99 the original replays 91..99; no end state (needs the real level files) */
static void test_after_99(void) {
    Game *g = malloc(sizeof *g);
    if (game_init(g, NULL, 99, 1) == 0) {
        GameInput in = { 0 }; in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
        steps(g, &in, 150);
        CHECK(g->state == GS_PLAY && g->level == 100);
        CHECK(game_init(g, NULL, 109, 1) == 0 && g->level == 109);
    }
    free(g);
}

static void test_flow(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    GameInput in = { 0 };
    in.clear_enemy = 1; game_step(g, &in); in.clear_enemy = 0;
    CHECK(g->state == GS_WON_COUNT && g->enemy == 0);
    steps(g, &in, 150);                                    /* next level (real file or end) */
    CHECK(g->state == GS_END_WON || (g->state == GS_PLAY && g->level == 2));
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    g->shield = 0; game_step(g, &in);
    CHECK(g->state == GS_LOST_COUNT); steps(g, &in, 150);
    CHECK(g->state == GS_END_LOST && g->end_state == 0);
    free(g);
    g = mk("Ammo 0 0 0 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);   /* no ammo at all: pistol, then out */
    g->clip = 0; game_step(g, &in); CHECK(g->state == GS_LOST_COUNT);
    steps(g, &in, 70); CHECK(g->shield == 0);              /* shield forced to 0 when countdown hits 90 */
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
    for (int w = 0; w < 3; w++) {
        Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
        GameInput in = { 0 }; g->weapon = w; g->lv.altgun = w == 0; in.fire = 1;
        int flash = 0, brass = 0, n; const GameEvent *e;
        game_step(g, &in); e = game_events(g, &n);
        for (int i = 0; i < n; i++) { if (e[i].type == EV_FX_MUZZLE) flash = e[i].arg; brass += e[i].type == EV_FX_BRASS; }
        CHECK(flash == want[w]); CHECK(brass == (w == 0 || w == 2));
        free(g);
    }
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
                              (e->kind == GK_SOLDIER && e->state != SO_DYING) || e->kind == GK_CRATE);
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
    int wins = 0, N = 5;   /* APCs no longer home on the player (wave 2b D6): losses end with 6..12 APC troops parked, faithful; the sim must still be winnable (final code wins seeds 1, 3 of the first 5) */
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
    CHECK(m && m->i[0] <= 130 && m->i[0] >= 128);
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
    for (int k = 1; k <= 5; k++) { shoot(g, 2016, 180, -1000, 0); int dead = 0; for (int i = 0; i < 5; i++) dead += pile[i]->state == SO_DYING; CHECK(dead == k); }
    /* hanging paratroopers (SO_FALL) are not box targets: FX-24 owns that test */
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
    e->pos[0] = 0; e->pos[2] = 3000; e->yaw = 0; e->speed = 0; e->state = 7; e->ramp = 118; e->i[2] = 0; g->cheat_shield = 1;   /* next tick: ramp 120, deploy */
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

/* SPEC-GAME-082: the paratrooper falls 10 per tick with its carrier, lands on the terrain, shows the touch-down for 10 ticks, then chooses */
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
/* a soldier held in walk rolls exactly once per 14 ticks (the roll draws rand; nothing else in walking does) */
static void test_soldier_roll_rate(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *s = spawn_soldier(g, 0, 2000, 100, SO_CHOOSE, -1); game_step(g, &in); int rolls = 0;
    for (int t = 0; t < 1400; t++) {
        s->state = SO_WALK; s->pos[0] = 0; s->pos[2] = 2000;          /* held in walk, away from every box edge */
        int a = s->anim; unsigned r0 = g->rng; game_step(g, &in); rolls += g->rng != r0;
        if (s->state != SO_WALK) { s->state = SO_WALK; s->anim = a + 1 > 92 ? 79 : a + 1; }   /* a roll that raised the rifle: undo, keep the phase */
    }
    CHECK(rolls == 100);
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
    GameEnt *s = spawn_soldier(g, 0, 600, 100, SO_IDLE, -1); s->i[1] = 1; s->i[0] = 4; s->timer = 90; s->speed = 0; s->anim = 79;
    unsigned seen = g->grenade_serial; int launch[3], n = 0;
    for (int t = 1; t <= 340 && n < 3; t++) {
        game_step(g, &in);
        if (g->grenade_serial != seen) { seen = g->grenade_serial; launch[n++] = t; }
        CHECK(s->i[0] == 4 && s->kind == GK_SOLDIER);
    }
    CHECK(n == 3 && abs(launch[0] - 103) <= 1 && abs(launch[1] - 217) <= 1 && abs(launch[2] - 331) <= 1);
    free(g);
}
static void test_settled_roles(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *s = spawn_soldier(g, 0, 600, 100, SO_IDLE, -1); s->i[1] = 1; s->speed = 0;
    int share[5] = { 0 }, N = 4000;
    for (int i = 0; i < N; i++) { s->state = SO_IDLE; s->i[0] = 0; s->anim = 87; game_step(g, &in); share[s->i[0]]++; }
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
    tk->state = 4; tk->speed = 0; tk->i[1] = 200; tk->yaw = 0; tk->turret_yaw = 0;
    for (int t = 0; t < 80 && tk->state == 4; t++) game_step(g, &in);
    CHECK(tk->state == 5);
    float want_tk = FX_R2D(atan2f(860.0f - (tk->pos[1] + 170), 1000.0f));
    CHECK(fabsf(tk->gun_pitch - want_tk) < 1.7f);

    GameEnt *a3 = spawn_unit(g, GK_APC3, 0x51, 0, 100, 1000, 0);
    a3->state = 4; a3->speed = 0; a3->i[1] = 200; a3->i[2] = 1; a3->i[3] = 2; a3->yaw = 0; a3->turret_yaw = 0;
    for (int t = 0; t < 80 && a3->state == 4; t++) game_step(g, &in);
    CHECK(a3->state == 5);
    float want_a3 = FX_R2D(atan2f(840.0f - (a3->pos[1] + 170), 1000.0f));
    CHECK(fabsf(a3->gun_pitch - want_a3) < 1.7f && tk->gun_pitch > a3->gun_pitch);

    /* APC3 pod volley 1 (-48) & volley 2 (+48) with -65*fwd (rocket spawns at Z=1065 then moves -280 -> ~785; +65*fwd would give ~655) */
    float p1[3] = { 0 }, p2[3] = { 0 }; int n = 0;
    for (int t = 0; t < 80 && n < 1; t++) {
        game_step(g, &in);
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
            if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) { memcpy(p1, g->ents[i].pos, sizeof p1); g->ents[i].active = 0; g->ents[i].kind = GK_NONE; n++; break; }
    }
    CHECK(n == 1 && fabsf(p1[0] - (-48.0f)) < 2.0f && p1[2] > 740.0f && p1[2] < 820.0f);
    a3->state = 5; a3->timer = 21; a3->gun_pitch = want_a3;
    for (int t = 0; t < 5 && n < 2; t++) {
        game_step(g, &in);
        for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++)
            if (g->ents[i].active && g->ents[i].kind == GK_EROCKET) { memcpy(p2, g->ents[i].pos, sizeof p2); n++; break; }
    }
    CHECK(n == 2 && fabsf(p2[0] - 48.0f) < 2.0f && p2[2] > 740.0f && p2[2] < 820.0f);
    GameEnt *a2 = spawn_unit(g, GK_APC2, 0x5F, 0, 100, 1000, 0);
    a2->state = 4; a2->speed = 0; a2->i[1] = 200; a2->yaw = 0; a2->turret_yaw = 0;
    for (int t = 0; t < 80 && a2->state == 4; t++) game_step(g, &in);
    CHECK(a2->state == 5 && fabsf(a2->gun_pitch - want_tk) < 1.7f);

    /* Discriminating wander & aim dice: Tank 310|311, APC2 320|321, APC3 160..163 */
    tk->active = 1; a2->active = 0; a3->active = 0;
    tk->state = 2; tk->speed = 20; tk->pos[0] = 0; tk->pos[2] = 5000; tk->i[0] = 0;
    g->rng = seed_for_r6(310); game_step(g, &in);
    CHECK(tk->i[0] >= 30 && tk->state == 2);
    tk->i[0] = 0; g->rng = seed_for_r6(321); game_step(g, &in);
    CHECK(tk->i[0] == 0);

    tk->active = 0; a2->active = 1;
    a2->state = 2; a2->speed = 20; a2->pos[0] = 0; a2->pos[2] = 5000; a2->i[0] = 0; a2->i[2] = 1;
    g->rng = seed_for_r6(310); game_step(g, &in);
    CHECK(a2->i[0] == 0);
    g->rng = seed_for_r6(321); game_step(g, &in);
    CHECK(a2->i[0] >= 30);

    a2->active = 0; a3->active = 1;
    a3->state = 2; a3->timer = 0; a3->i[0] = 0; a3->speed = 20; a3->pos[0] = 0; a3->pos[2] = 5000; a3->i[2] = 1; a3->i[3] = 2;
    g->rng = seed_for_r6_r6(310, 321); game_step(g, &in);
    CHECK(a3->state == 2);                                   /* second (aim) roll 321 is outside 160..163 */
    g->rng = seed_for_r6_r6(310, 163); game_step(g, &in);
    CHECK(a3->state == 3);                                   /* APC3 aims on its own second roll */
    a3->state = 2; a3->i[0] = 0; g->rng = seed_for_r6_r6(163, 310); game_step(g, &in);
    CHECK(a3->state == 2);                                   /* a first roll of 163 is not an aim roll for APC3 */

    /* V4-01 / V5-01 / V5-02: player & enemy tank shells bin by |Z|; enemy bullet ground hit is silent at tick=8, Z=5000 */
    a3->active = 0;
    GameEnt *gs = ent_alloc(g, GK_PSHELL); gs->active = 1; gs->pos[0] = 0; gs->pos[1] = 105; gs->pos[2] = 500; gs->vel[1] = -20;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && count_ev(g, EV_SND_EXCLOSE));
    GameEnt *gs2 = ent_alloc(g, GK_PSHELL); gs2->active = 1; gs2->pos[0] = 0; gs2->pos[1] = 105; gs2->pos[2] = 2000; gs2->vel[1] = -20;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && count_ev(g, EV_SND_EXFAR));
    GameEnt *gs3 = ent_alloc(g, GK_PSHELL); gs3->active = 1; gs3->pos[0] = 0; gs3->pos[1] = 105; gs3->pos[2] = 5000; gs3->vel[1] = -20;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && count_ev(g, EV_SND_EXMUFFLE));
    GameEnt *es = ent_alloc(g, GK_ESHELL); es->active = 1; es->pos[0] = 0; es->pos[1] = 105; es->pos[2] = 2000; es->vel[1] = -20;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && count_ev(g, EV_SND_EXFAR));
    GameEnt *gb = ent_alloc(g, GK_EBULLET); gb->active = 1; gb->pos[0] = 0; gb->pos[1] = 105; gb->pos[2] = 5000; gb->vel[1] = -20;
    g->tick = 8; /* update_projectiles runs before g->tick++ -> (g->tick & 7) == 0 */
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_DUST) && !count_ev(g, EV_SND_EXCLOSE) && !count_ev(g, EV_SND_EXFAR) && !count_ev(g, EV_SND_EXMUFFLE) && !count_ev(g, EV_FX_EXPLOSION));
    free(g);
}

/* FX-32: Tank inward spawn (0,0) straight line, 0xC avoidance away from obstacle + (+-200,+-200), GU_WRECK missile spark + ExFar */
static void test_fx32_avoid_wreck(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 3000, 0);
    tk->state = 2; tk->speed = 20; tk->yaw = 0; tk->f[0] = 0; tk->f[1] = 0;
    game_step(g, &in);
    CHECK(fabsf(tk->yaw) < 1e-3f);   /* straight inward without diagonal steering toward (0,0) */
    /* Place an obstacle Tank slightly to the right (+X=20) at Z=2500 (500 ahead): avoidance must steer LEFT (yaw increases) */
    GameEnt *obs = spawn_unit(g, GK_TANK, 0x26, 20, 100, 2500, 0);
    obs->state = 3; obs->speed = 0;
    float y0 = tk->yaw;
    for (int t = 0; t < 5; t++) game_step(g, &in);
    CHECK(tk->yaw > y0 + 0.1f && tk->yaw < 180.0f);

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
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 1000, 0); tk->state = 2;
    GameEnt *b = ent_alloc(g, GK_PBULLET); b->active = 1; b->pos[0] = 0; b->pos[1] = 150; b->pos[2] = 600; b->vel[2] = 500;
    game_step(g, &in);
    CHECK(count_ev(g, EV_FX_SPARK) && !count_ev(g, EV_FX_DUST) && tk->state == 2);

    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = 0; sh->pos[1] = 150; sh->pos[2] = 600; sh->vel[2] = 400;
    game_step(g, &in);
    CHECK(tk->state == GU_WRECK && tk->gun_pitch == -20 && count_ev(g, EV_SND_EXFAR) == 1 && count_ev(g, EV_FX_DEBRIS));

    /* CH53 instant kill (shell) emits EV_FX_EXPLOSION + EV_SND_EXFAR; HP<=0 crash emits neither in mid-air */
    GameEnt *ch1 = spawn_unit(g, GK_CH53, 0xB2, 0, 1500, 2000, 0); ch1->state = 2; ch1->hp = 8;
    GameEnt *sh2 = ent_alloc(g, GK_PSHELL); sh2->active = 1; sh2->pos[0] = 0; sh2->pos[1] = 1500; sh2->pos[2] = 1800; sh2->vel[2] = 400;
    game_step(g, &in);
    CHECK(ch1->kind == GK_NONE && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_EXFAR));

    GameEnt *ch2 = spawn_unit(g, GK_CH53, 0xB3, 0, 1500, 2000, 0); ch2->state = 2; ch2->hp = 1;
    g->world = shape_world(BIGV, 2); ch2->hold = 1;   /* VF-12: a stepped bullet that hits part 2 takes 1 HP */
    { float a[3] = { 0, 1500, 1700 }, b[3] = { 0, 1500, 2300 }; fly(g, GK_PBULLET, a, b); }
    g->world = NULL;
    CHECK(ch2->state == GU_DEAD_FALL && !count_ev(g, EV_FX_EXPLOSION) && !count_ev(g, EV_SND_EXFAR));

    GameEnt *ch3 = spawn_unit(g, GK_CH53, 0xB4, 0, 1500, 2000, 0); ch3->state = 2; ch3->hp = 8;
    GameEnt *pb_ch = ent_alloc(g, GK_PBULLET); pb_ch->active = 1; pb_ch->pos[0] = 0; pb_ch->pos[1] = 1500; pb_ch->pos[2] = 1800; pb_ch->vel[2] = 500;
    game_step(g, &in);
    CHECK(ch3->kind == GK_NONE && count_ev(g, EV_FX_EXPLOSION) && count_ev(g, EV_SND_EXFAR));

    /* GK_BOMBER is targetable in game_step() */
    GameEnt *bm = spawn_unit(g, GK_BOMBER, 0x85, 0, 2000, 2000, 0); bm->state = 2;
    GameEnt *bb = ent_alloc(g, GK_PBULLET); bb->active = 1; bb->pos[0] = 0; bb->pos[1] = 2000; bb->pos[2] = 1600; bb->vel[2] = 500;
    game_step(g, &in);
    CHECK(bm->kind == GK_NONE);
    free(g);
}

/* FX-36: SO_FALL lateral velocity initialized & damped 0.992, bullet hits at Y>=750 */
static void test_fx36_paratrooper_fall(void) {
    Game *g = so_game(); GameInput in = { 0 };
    GameEnt *c = spawn_unit(g, GK_C130, 0xD2, 0, 4000, 2000, 0);
    c->state = 3; c->speed = 140; c->yaw = 90; c->timer = 1; c->i[0] = 1;   /* armed: the drop is due on this tick */
    g->c130_left[0][4] = 1; g->enemy = 1;
    game_step(g, &in);
    GameEnt *s = NULL; for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_SOLDIER) s = &g->ents[i];
    CHECK(s && s->state == SO_FALL && fabsf(s->vel[0]) > 100.0f);
    float v0 = s->vel[0];
    game_step(g, &in);
    CHECK(fabsf(s->vel[0] - v0 * 0.992f) < 0.1f);

    /* Bullet at Y >= 750 hits parachute carrier (+300 above hanging soldier, accounting for 1 tick of lateral drift) */
    c->active = 0;
    GameEnt *pb = ent_alloc(g, GK_PBULLET); pb->active = 1;
    pb->pos[0] = s->pos[0] + s->vel[0]; pb->pos[1] = s->pos[1] + 290; pb->pos[2] = s->pos[2] + s->vel[2] - 200; pb->vel[2] = 500;
    game_step(g, &in);
    CHECK(s->kind == GK_NONE && g->enemy == 0 && count_ev(g, EV_FX_BLOOD));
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

    /* Cobra 0xB 0.0625*err & <30 4-axis hover wobble */
    GameEnt *cb = spawn_unit(g, GK_COBRA, 0x8E, 0, 1500, 8000, 0);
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
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_CRATE && g->ents[i].sub == 3) { mcnt++; norew += g->ents[i].i[1]; }
    CHECK(g->crate_ring[3] >= 5);   /* more drops than slots: the ring wrapped */
    CHECK(mcnt == 4);               /* 4 slots alive, none refused */
    CHECK(norew <= 1);              /* at most the 4th ring slot is reward-free */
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
    /* Tank rotated yaw=90: triangle in local XY plane now lies in world YZ plane; bullet along X hits, along Z at X=50 misses */
    GameEnt *tk = spawn_unit(g, GK_TANK, 0x25, 0, 100, 1000, 0); tk->state = 2; tk->yaw = 90;
    GameEnt *sh = ent_alloc(g, GK_PSHELL); sh->active = 1; sh->pos[0] = -200; sh->pos[1] = 100; sh->pos[2] = 1000; sh->vel[0] = 400;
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


/* VF-05 FX-42: bullet gate radii (Tank/APC 500, Jet 670, Cobra 590, CH53 900, C130 1270, Bomber bullet 1100): a shot 5 inside hits, 5 outside misses */
static void test_fx42_gate_radii(void) {
    static const struct { int kind, slot; float rad; } T[] = { { GK_TANK, 0x25, 500 }, { GK_APC1, 0x3D, 500 }, { GK_APC2, 0x4D, 500 }, { GK_APC3, 0x5D, 500 },
        { GK_JET, 0x75, 670 }, { GK_BOMBER, 0x85, 1100 }, { GK_COBRA, 0x8E, 590 }, { GK_CH53, 0xB2, 900 }, { GK_C130, 0xD2, 1270 } };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nEnd\n", shape_world(BIGV, 0), 1);
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        int ground = T[i].kind <= GK_APC3;
        for (int in_side = 1; in_side >= 0; in_side--) {
            GameEnt *e = spawn_unit(g, T[i].kind, T[i].slot, 0, ground ? 100 : 2000, 1000, 2); e->hp = 8; e->hold = 1;
            float cy = e->pos[1] + (ground ? 100 : 0), x = T[i].rad + (in_side ? -5 : 5);
            float a[3] = { x, cy, 700 }, b[3] = { x, cy, 1300 };
            fly(g, ground ? GK_PSHELL : GK_PBULLET, a, b);
            int killed = e->kind == GK_NONE || e->state == GU_WRECK;
            CHECK(killed == in_side);
            e->kind = GK_NONE; e->active = 0;
        }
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
    GameEnt *t = spawn_unit(g, GK_TANK, 0x25, 0, 1000, 1000, 2); t->hold = 1; t->yaw = yaw; t->pitch = pitch; t->roll = roll;
    float L[3] = { 300, 140, 0 }, n[3] = { 0, 0, 1 }; pose(mode, yaw, pitch, roll, L); pose(mode, yaw, pitch, roll, n);
    float a[3] = { L[0] - 300 * n[0], 1100 + L[1] - 300 * n[1], 1000 + L[2] - 300 * n[2] }, b[3] = { L[0] + 300 * n[0], 1100 + L[1] + 300 * n[1], 1000 + L[2] + 300 * n[2] };
    fly(g, GK_PSHELL, a, b);
    int hit = t->state == GU_WRECK; free(g); return hit;
}
static void test_fx42_ent_hit_3d(void) {
    static const float A[][3] = { { 0, 0, 0 }, { 90, 0, 0 }, { 0, 30, 0 }, { 0, 0, 40 }, { 25, 30, 40 }, { -60, 20, -35 } };
    for (unsigned i = 0; i < sizeof A / sizeof *A; i++) CHECK(plate_hit(A[i][0], A[i][1], A[i][2], 0));
    CHECK(plate_hit(25, 30, 40, 0) && !plate_hit(25, 30, 40, 1));    /* swapped order would aim elsewhere */
    CHECK(!plate_hit(25, 30, 40, 2) && !plate_hit(0, 30, 40, 2));     /* a yaw-only inverse (the old shortcut) misses */
    CHECK(!plate_hit(-60, 20, -35, 2));
}

/* FX-43: Cannon no-shake, missile rail alternation under cheat_ammo, pistol brass arg=1 & cheat_ammo clip dec, flare sound & clamps */
static void test_fx43_weapons_clamps(void) {
    Game *g = so_game(); GameInput in = { 0 };
    g->weapon = 1; g->shells = 5; in.fire = 1; g->shake = 0;
    game_step(g, &in);
    CHECK(g->cannon_cd == 30 && g->shake == 0.0f && count_ev(g, EV_SND_CANNON));

    in.fire = 0; g->cheat_ammo = 1; g->missiles = 10; in.missile = 1;
    game_step(g, &in);
    game_step(g, &in);
    int r[2] = { -1, -1 }, rn = 0;
    for (int i = GAME_LEVEL_ENTS; i < GAME_MAX_ENTS; i++) if (g->ents[i].active && g->ents[i].kind == GK_MISSILE && rn < 2) r[rn++] = g->ents[i].sub;
    CHECK(rn == 2 && r[0] != r[1]);

    in.missile = 0; g->lv.daytime = 0; g->flares = 5; in.flare = 1;
    game_step(g, &in);
    CHECK(count_ev(g, EV_SND_FLARE) && g->flares == 5);   /* cheat_ammo preserves flares */

    in.flare = 0; g->weapon = 2; g->clip = 5; in.fire = 1;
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
    CHECK(g->ents[0x25].active && g->ents[0x25].state == 2 && g->ents[0x4D].state == 2 && g->ents[0x25].timer == -1 && g->ents[0x4D].timer == -1);
    CHECK(g->ents[0x25].f[0] == 0 && g->ents[0x25].f[1] == 0 && g->ents[0x4D].f[0] == 0 && g->ents[0x4D].f[1] == 0 && g->ents[0x4D].i[1] == 0);
    unsigned r0 = g->rng; game_step(g, &in);
    CHECK(g->ents[0x25].state == 2 && g->ents[0x4D].state == 2 && g->ents[0x25].timer == 0);   /* the silent tick is over */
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
        GameEnt *t = spawn_unit(g, GK_TANK, 0x25, 0, 0, 5000, 2); t->hp = 5; t->i[3] = 2; t->timer = 0; t->f[0] = 3000; t->f[1] = 3000;
        GameEnt *j = spawn_unit(g, GK_JET, 0x75, 17000, 3000, 0, 2); j->hp = 4; j->speed = 0; j->yaw = 90;
        int tank_aims = 0, jet_returns = 0;
        for (int n = 0; n < 600; n++) {
            if (t->state == 2) { t->speed = 0; }
            if (j->state != 9) { j->state = 2; j->pos[0] = 17000; j->pos[1] = 3000; }
            game_step(g, &in); tank_aims += t->state >= 3 && t->state <= 5; jet_returns += j->state == 9;
            if (t->state != 2) t->state = 2;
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
    GameInput in = { 0 };
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 16000, 9); j->hp = 4; j->speed = 100;
    /* orig 9: aligning tick makes exactly one discarded roll and hands over to 12 with both rates 0 (0x40B7D9) */
    j->yaw = 0.2f; j->i[0] = 50; j->tturn = 2; g->rng = 77; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j);
    CHECK(g->rng == adv(77, 1) && j->state == 12 && j->tturn == 0 && j->prate == 0);
    /* the +-2 target is held from entry: a large error of the other sign does not flip it; inside 32 degrees the current rate is err / 16 */
    j->state = 9; j->yaw = 100; j->tturn = 2; j->f[3] = 0; j->i[0] = 50; g->rng = 77; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j);
    CHECK(j->tturn == 2 && fabsf(j->f[3] - 0.08f * 2) < 1e-5f && g->rng == 77);
    j->state = 9; j->yaw = 10; j->f[3] = 0; j->i[0] = 50; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j);
    CHECK(fabsf(j->f[3] - (0.92f * (-10 * 0.0625f) + 0.08f * 2)) < 1e-5f);
    j->state = 9; j->yaw = 31.9f; j->i[0] = 50; j->f[3] = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(fabsf(j->f[3] - (0.92f * (-31.9f * 0.0625f) + 0.16f)) < 1e-4f);
    j->state = 9; j->yaw = 33; j->i[0] = 50; j->f[3] = 0; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(fabsf(j->f[3] - 0.16f) < 1e-5f);   /* outside 32: only the tail pulls toward the target */
    j->state = 9; j->yaw = 100; j->i[0] = 1; j->pos[0] = 0; j->pos[2] = j->pos[2] > 15000 || j->pos[2] < 0 ? 16000 : j->pos[2]; ai_unit(g, j); CHECK(j->state == 2 && j->tturn == 0);          /* timer 0: back to cruise, target 0 */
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

    /* CH53 orig 3: strict box on both axes; orig 4: either axis within 4800 (strict) fires, turn target -2 (stale-temp quirk), timer 1 */
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3);
    GameEnt *h = spawn_unit(g, GK_CH53, 0xB2, 20000, 2500, 0, 3); h->hp = 8; h->speed = 140; h->f[0] = 5000; h->f[1] = 5000;
    ai_unit(g, h); CHECK(h->state == 3);
    h->pos[0] = 19999; h->pos[2] = 20000; ai_unit(g, h); CHECK(h->state == 3);
    h->pos[0] = 19999; h->pos[2] = 19999; ai_unit(g, h); CHECK(h->state == 4);
    h->pos[0] = -9800; h->pos[2] = -20000; h->f[0] = -5000; h->f[1] = 10000; ai_unit(g, h); CHECK(h->state == 4);   /* |gx - x| = 4800: not strictly inside */
    h->pos[0] = -9799; ai_unit(g, h); CHECK(h->state == 5 && h->tturn == -2 && h->timer == 1);
    h->state = 4; h->pos[0] = -15000; h->pos[2] = 5300; h->f[0] = 5000; h->f[1] = 9000; ai_unit(g, h); CHECK(h->state == 5);   /* z alone fires */
    h->state = 4; h->pos[0] = 15000; h->pos[2] = 5300; h->f[0] = -5000; h->f[1] = 9000; h->yaw = 0; h->tturn = 0; ai_unit(g, h); CHECK(h->state == 5 && h->tturn == -2);   /* error +100 degrees, still -2 (the stale-temp quirk) */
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
    GameEnt *a = spawn_unit(g, GK_APC2, 0x4D, 0, 0, 2000, 2); a->hp = 5; a->timer = 1; a->f[3] = 24; a->f[0] = 5000; a->f[1] = 5000; a->i[3] = 2; a->i[1] = 500; a->speed = 10;
    ai_unit(g, a); CHECK(a->state == 2 && (a->timer == 1 || a->timer == 2));
    a->timer = 0; a->state = 2; ai_unit(g, a); CHECK(a->state == 6);   /* timer 0: the comfort stop applies (APC_STOPPING) */
    free(g);
}

/* wave S1 verifier round (V2/V3): the remaining numeric guards of the jet, cobra and CH53 bodies, each pinned on both sides of its value */
static Game *flat_game(void) { return mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 90000\nEnd\n", NULL, 3); }
static void test_s1_air2(void) {
    Game *g = flat_game();
    GameEnt *j = spawn_unit(g, GK_JET, 0x75, 0, 3000, 16000, 9); j->hp = 4; j->speed = 100;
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
    GameEnt *e = spawn_unit(g, kind, slot, x, 0, z, 2); e->hp = 5; e->yaw = yaw; e->i[1] = 500; e->i[3] = 2; return e;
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
        CHECK(e->f[3] == tgt && e->i[0] == T && g->rng == adv(seed, 3) && fabsf(e->f[2] - 0.1f * tgt) < 1e-5f);
        CHECK(fabsf(e->yaw - 180 - e->f[2] * 10 * 0.0035f) < 1e-4f);   /* the tail turns by the speed from before this tick's acceleration (10, not 10.5) */
        float r = e->f[2]; for (int n = 1; n <= T; n++) { game_step(g, &in); r = 0.9f * r + (n < T ? 0.1f * tgt : 0); }
        CHECK(e->i[0] == 0 && fabsf(e->f[2] - r) < 1e-3f && g->rng == adv(seed, 3));   /* no dice while it turns */
        free(g);
    }
    {   /* D6: an APC never steers toward the player: with no wander roll its heading stays put (the port used to bend it toward (0,0)); a tank keeps its goal steering */
        unsigned seed = 1; Game *g = NULL; GameEnt *e = NULL;
        for (; seed < 60; seed++) {
            free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC2, 0x4D, 0, 5000, 150);
            for (int t = 0; t < 12; t++) game_step(g, &in);
            if (e->i[0] == 0 && e->state == 2) break;
        }
        CHECK(seed < 60 && fabsf(e->yaw - 150) < 1e-3f && e->f[2] == 0 && e->f[0] == 0 && e->f[1] == 0);
        free(g); g = wave2b_game(5); e = wave2b_unit(g, GK_TANK, 0x25, 0, 5000, 150); e->f[0] = 3000; e->f[1] = 3000;
        for (int t = 0; t < 6; t++) game_step(g, &in);
        CHECK(e->f[2] != 0 && e->yaw != 150);
        free(g);
    }
    {   /* D6: an APC outside +-10000 (position at the start of the tick) rolls one dice value, a new goal (two rolls) and turns at full rate (+-24, the sign of the
           heading error) that same tick; it makes no other roll until heading . goal > 0.99, then waits (original state 5) until |x| < 10000 and z < 10000 */
        unsigned seed = wave2b_quiet(320);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_APC1, 0x49, 10500, 0, 270);
        game_step(g, &in);
        float gx = (float)(roll_n(seed, 2) >> 3) - 2048, gz = (float)(roll_n(seed, 3) >> 3) - 2048;
        float sg = wrap_deg(heading_deg(gx - 10500, gz) - 270) < 0 ? -24.0f : 24.0f;
        CHECK(e->f[0] == gx && e->f[1] == gz && e->f[3] == sg && e->timer == 1 && g->rng == adv(seed, 3) && fabsf(e->f[2] - 0.1f * sg) < 1e-5f && e->i[1] == 500);
        int turned = 0, waited = 0, back = 0;
        for (int t = 0; t < 900 && !back; t++) {
            int ph = e->timer; unsigned r0 = g->rng; float f2 = e->f[2], tg = e->f[3];
            float cs = cosf(wrap_deg(heading_deg(e->f[0] - e->pos[0], e->f[1] - e->pos[2]) - e->yaw) * 0.0174532925f);   /* heading . goal at the start of the tick */
            game_step(g, &in);
            if (ph == 1 || ph == 2) CHECK(g->rng == r0 && e->i[1] == 500);   /* the goal turn and the wait roll nothing and spend no lifetime */
            if (ph == 1) CHECK((e->timer == 2) == (cs > 0.99f));            /* the turn ends on the first tick whose heading . goal > 0.99 */
            if (ph == 1) CHECK(fabsf(e->f[2] - (0.9f * f2 + (cs > 0.99f ? 0 : 0.1f * tg))) < 1e-4f);   /* the tick that ends the turn already uses target 0 */
            turned += ph == 1; waited += ph == 2; back = e->timer == 0;
        }
        CHECK(turned > 0 && waited > 0 && back);
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 10015, 0, 90); e->speed = 20; game_step(g, &in);
        CHECK(e->timer == 1 && e->pos[0] < 10000);                                  /* out at the start of the tick although the move brings it inside */
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 9995, 0, 270); e->speed = 20; game_step(g, &in);
        CHECK(e->timer == 0 && e->pos[0] > 10000);                                  /* inside at the start: no exit although the move leaves the box */
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 0, 0, 0);
        e->timer = 2; e->pos[0] = 0; e->pos[2] = -10500; game_step(g, &in); CHECK(e->timer == 0);   /* the original tests z without fabs: z = -10500 ends the wait */
        e->timer = 2; e->pos[0] = 10500; e->pos[2] = 0; game_step(g, &in); CHECK(e->timer == 2);
        free(g);
    }
    {   /* D6: a carrying APC rolls its dice before the halt test (the halting tick still makes the roll) and tests the position from the START of the tick:
           2810 from the origin at speed 20 is not yet inside 2800, the next tick halts */
        unsigned seed = wave2b_quiet(320);
        Game *g = wave2b_game(seed); GameEnt *e = wave2b_unit(g, GK_APC1, 0x49, 0, 2810, 0); e->speed = 20;
        game_step(g, &in); CHECK(e->state == 2 && g->rng == adv(seed, 1));
        game_step(g, &in); CHECK(e->state == 6 && g->rng == adv(seed, 2) && e->i[1] == 498);   /* APC_STOPPING */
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
    {   /* D4: cannon barrel recoil along the model's +Z: 36, 72, 60, 48, 36, 24, 12, 0 on the ticks from the firing tick, nothing before or after (0x4155A0) */
        static const float RC[9] = { 36, 72, 60, 48, 36, 24, 12, 0, 0 };
        Game *g = wave2b_game(5); g->weapon = 1; g->shells = 5; GameInput fire = { 0 }; fire.fire = 1;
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
            game_step(g, &in); CHECK(e->i[0] > 0 && g->rng == adv(seed, 3));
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
        game_step(g, &in); CHECK(e->state == 6);
        free(g); g = wave2b_game(seed); e = wave2b_unit(g, GK_APC1, 0x49, 0, 5000, 180); e->i[1] = 1;
        game_step(g, &in); CHECK(e->state == 2 && e->i[1] == 0);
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

int main(void) {
    test_load_and_delay(); test_aim(); test_weapons(); test_muzzle_flash(); test_kill_and_prize(); test_damage_matrix(); test_tank_wreck(); test_bomber_raid(); test_cobra_rocket_window(); test_c130_waves(); test_ch53_unload(); test_apc_deploy(); test_after_99(); test_flow(); test_damage_sources(); test_soldier_rifle(); test_sounds_and_grenade(); test_tank_cannon_sound(); test_missile_flare_jitter(); test_ordnance_and_states(); test_cobra_volley(); test_comfort(); test_soldier_blast(); test_soldier_hit_box(); test_apc_exit_queue(); test_ch53_exit_queue(); test_paratrooper_fall(); test_soldier_choose(); test_soldier_roll_rate(); test_soldier_settle(); test_squad_phases(); test_soldier_strafe_run(); test_soldier_run_stats(); test_grenadier_cycle(); test_settled_roles(); test_grenade_flight(); test_wave2a_air(); test_wave2a_fix(); test_s1_air(); test_s1_air2(); test_wave2b(); test_wave2b_guards();
    test_fx31_aim_dice_apc3(); test_fx32_avoid_wreck(); test_fx33_34_40_destroy_events(); test_fx36_paratrooper_fall(); test_fx37_39_air_smoothing_geometry(); test_fx38_air_crash(); test_fx41_c130_mdrop_cap(); test_fx42_ent_hit_bounds(); test_fx42_gate_radii(); test_fx42_ent_hit_3d(); test_fx43_weapons_clamps(); test_fx44_delay_same_tick_spawn();
    test_bot_synthetic(); test_bot_level1(); test_all_levels(); test_fuzz_levels();
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    puts("game tests ok"); return 0;
}
