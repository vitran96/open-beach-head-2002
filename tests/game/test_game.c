/* Headless sim tests: synthetic levels (no game data); the real-Level_01 bot runs only if assets exist. */
#include "obh/game.h"
void player_hurt(Game *g, int amount);   /* internal, see src/game/game_int.h */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    CHECK(g->enemy == 0 && g->ents[0x25].kind == GK_NONE);
    CHECK(g->state == GS_WON_COUNT);
    free(g);
    g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nDelay 9000\nEnd\n", NULL, 1);
    in.fire = 1;
    /* prize crate */
    GameEnt *c = &g->ents[GAME_LEVEL_ENTS]; memset(c, 0, sizeof *c);
    c->kind = GK_CRATE; c->active = 1; c->sub = PRIZE_SHELLS; c->pos[2] = 3000; c->pos[1] = 800; c->slot = -1;
    g->shells = 1; g->pitch = 0; steps(g, &in, 12);
    CHECK(g->shells == 5 && g->msg_timer > 0);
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
}

static void test_damage_sources(void) {
    Game *g = mk("Ammo 400 5 10 0\nDaytime\nObject TANK\nEnd\n", NULL, 1);
    player_hurt(g, 5); CHECK(g->shield == 95 && g->shake == 2.0f);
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
    int wins = 0, N = 5;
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

int main(void) {
    test_load_and_delay(); test_aim(); test_weapons(); test_kill_and_prize(); test_flow(); test_damage_sources();
    test_bot_synthetic(); test_bot_level1();
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    puts("game tests ok"); return 0;
}
