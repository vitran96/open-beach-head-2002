/* Sim dev actions (SPEC-DEBUG-007..011, 016, 018): invulnerable, infinite ammo, kill, spawn, level set/skip, game over, seed restart. */
#include "game/game_dev.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
static char out[96];
static int act(Game *g, const char *name, DevArgs a) { return dev_action(g, dev_find(name), &a, out, sizeof out); }
static void run(Game *g, int n, int fire) { for (int i = 0; i < n; i++) game_step(g, &(GameInput){ .fire = (unsigned char)fire }); }
static int hostile_alive(const Game *g) {
    int c = 0;
    for (int i = 0; i < GAME_MAX_ENTS; i++) { const GameEnt *e = &g->ents[i]; if (e->active && game_is_hostile(e->kind) && e->state != GU_DEAD_FALL && e->state != GU_WRECK && e->state != GU_SPAWN && e->state != SO_DEAD && e->state != SO_DYING && e->state != SO_BURN) c++; }
    return c;
}

int main(void) {
    GameWorld w; game_world_load(&w);
    static Game g;
    if (game_init(&g, &w, 9, 1)) { puts("level 9 not available: skipping"); return 0; }
    /* 007 invulnerable: 1000 ticks of level 9 never lose */
    CHECK(act(&g, "invulnerable", (DevArgs){ .on = 1 }) == 0);
    for (int t = 0; t < 1000; t++) { run(&g, 1, 0); CHECK(g.state != GS_LOST_COUNT && g.state != GS_END_LOST); }
    /* 008 infinite ammo: counts unchanged after 300 ticks of fire */
    game_init(&g, &w, 1, 1);
    CHECK(act(&g, "infinite_ammo", (DevArgs){ .on = 1 }) == 0);
    int b = g.bullets, s = g.shells; run(&g, 300, 1);
    CHECK(g.bullets == b && g.shells == s);
    /* 010 spawn: every kind lands in its slot range and is active; a full range fails cleanly */
    game_init(&g, &w, 1, 1); g.enemy = 100;
    CHECK(act(&g, "spawn", (DevArgs){ .value = 9 }) == 0 && act(&g, "spawn", (DevArgs){ .value = 10 }) == 0);   /* soldier, crate */
    static const int kinds[9] = { GK_TANK, GK_APC1, GK_APC2, GK_APC3, GK_JET, GK_BOMBER, GK_COBRA, GK_CH53, GK_C130 };
    for (int k = 0; k < 9; k++) {
        CHECK(act(&g, "spawn", (DevArgs){ .value = k, .has_pos = 1, .x = 1000, .z = -1000 }) == 0);
        int hit = 0; for (int s2 = 0; s2 < GAME_LEVEL_ENTS; s2++) { const GameEnt *e = &g.ents[s2]; if (e->kind == kinds[k] && e->active && e->state != GU_SPAWN && e->pos[0] == 1000 && e->pos[2] == -1000) hit = 1; }
        CHECK(hit);
    }
    { int n = 0, r; do { r = act(&g, "spawn", (DevArgs){ .value = 0 }); n += r == 0; } while (r == 0 && n < 100);
      CHECK(r < 0 && n < 100 && strstr(out, "no free slot")); Game copy = g; CHECK(act(&g, "spawn", (DevArgs){ .value = 0 }) < 0 && !memcmp(&copy, &g, sizeof g)); }
    /* 009 kill next: the nearest spawned enemy dies and the ENEMY counter drops by exactly its weight (tank 10) */
    game_init(&g, &w, 1, 1); g.enemy = 100;
    CHECK(act(&g, "spawn", (DevArgs){ .value = 0, .dist = 500 }) == 0);
    CHECK(act(&g, "kill_next", (DevArgs){ 0 }) == 0 && g.enemy == 90);
    /* kill all: nothing spawned stays alive */
    run(&g, 200, 0); int before = g.enemy;
    act(&g, "kill_all", (DevArgs){ 0 }); CHECK(hostile_alive(&g) == 0 && g.enemy <= before);
    /* 011 level skip: level 3 -> level 4 with level-4 ammo; set: fresh level N */
    game_init(&g, &w, 3, 1); run(&g, 10, 1);
    CHECK(act(&g, "level_skip", (DevArgs){ 0 }) == 0); run(&g, 2, 0);
    static Game ref; game_init(&ref, &w, 4, 1);
    CHECK(g.level == 4 && g.state == GS_PLAY && g.bullets == ref.bullets && g.shells == ref.shells && g.missiles == ref.missiles);
    CHECK(act(&g, "level_set", (DevArgs){ .value = 5 }) == 0 && g.level == 5 && g.tick == 0);
    CHECK(act(&g, "level_set", (DevArgs){ .value = 100 }) < 0 && g.level == 5);
    /* 016 force game over: lost, then the end state, within the countdown */
    CHECK(act(&g, "invulnerable", (DevArgs){ .on = 1 }) == 0 && act(&g, "force_game_over", (DevArgs){ 0 }) == 0);
    run(&g, 1, 0); CHECK(g.state == GS_LOST_COUNT);
    run(&g, 160, 0); CHECK(g.state == GS_END_LOST && g.end_state == 0);
    /* 018 seed restart: same seed, no input, identical state after 600 ticks */
    static Game a, c;
    game_init(&a, &w, 1, 7);
    CHECK(act(&a, "seed_restart", (DevArgs){ .value = 99 }) == 0 && a.seed == 99); run(&a, 600, 0);
    CHECK(act(&a, "seed_restart", (DevArgs){ .value = 99 }) == 0); run(&a, 600, 0);
    game_init(&c, &w, 1, 99); run(&c, 600, 0);
    CHECK(!memcmp(&a, &c, sizeof a));
    CHECK(act(&a, "seed_restart", (DevArgs){ .value = -1 }) < 0);
    /* 057 hash: equal states hash equal, one tick later it changes */
    CHECK(dev_state_hash(&a) == dev_state_hash(&c)); run(&c, 1, 0); CHECK(dev_state_hash(&a) != dev_state_hash(&c));
    { unsigned h0 = dev_state_hash(&a); a.bomb_ring = 5; CHECK(dev_state_hash(&a) != h0); a.bomb_ring = 0; CHECK(dev_state_hash(&a) == h0); }   /* the global rings are part of the hash (S0-c) */
    /* 052..054 shield, ammo, refill */
    game_init(&g, &w, 1, 1); game_init(&ref, &w, 1, 1);
    CHECK(act(&g, "set_shield", (DevArgs){ .value = 37 }) == 0 && g.shield == 37 && act(&g, "set_shield", (DevArgs){ .value = 101 }) < 0);
    CHECK(act(&g, "set_ammo", (DevArgs){ .value = 7, .which = 2 }) == 0 && g.shells == 7 && g.bullets == ref.bullets);
    CHECK(act(&g, "set_ammo", (DevArgs){ .value = 3 }) == 0 && g.bullets == 3 && g.flares == 3);
    run(&g, 300, 1);
    CHECK(act(&g, "refill", (DevArgs){ 0 }) == 0 && g.bullets == ref.bullets && g.shells == ref.shells && g.missiles == ref.missiles && g.flares == ref.flares);
    /* 055 kill_level: waiting units too; ENEMY reaches 0 and the level is won */
    game_init(&g, &w, 1, 1); act(&g, "invulnerable", (DevArgs){ .on = 1 });
    CHECK(act(&g, "kill_level", (DevArgs){ 0 }) == 0 && g.enemy == 0);
    for (int t = 0; t < 400 && g.level == 1; t++) run(&g, 1, 0);
    CHECK(g.level == 2);
    /* 101..104 controlled play: yaw/hold on spawn, place, hold; held units consume no rand; restart clears the flag */
    game_init(&g, &w, 1, 1);
    CHECK(act(&g, "spawn", (DevArgs){ .value = 0, .has_pos = 1, .x = 3000, .z = 0, .has_yaw = 1, .yaw = 90, .hold = 1 }) == 0);
    int ts = -1; for (int s2 = 0; s2 < GAME_LEVEL_ENTS; s2++) if (g.ents[s2].kind == GK_TANK && g.ents[s2].active && g.ents[s2].pos[0] == 3000) ts = s2;
    CHECK(ts >= 0 && g.ents[ts].yaw == 90 && g.ents[ts].hold == 1);
    { float p0 = g.ents[ts].pos[0], p2 = g.ents[ts].pos[2]; run(&g, 40, 0);
      CHECK(g.ents[ts].pos[0] == p0 && g.ents[ts].pos[2] == p2 && g.ents[ts].yaw == 90); }
    { int st = g.ents[ts].state; CHECK(act(&g, "place", (DevArgs){ .has_slot = 1, .slot = ts, .has_pos = 1, .x = 1200, .z = -800, .has_yaw = 1, .yaw = 45 }) == 0);
      CHECK(g.ents[ts].pos[0] == 1200 && g.ents[ts].pos[2] == -800 && g.ents[ts].yaw == 45 && g.ents[ts].state == st); }
    CHECK(act(&g, "place", (DevArgs){ .has_slot = 1, .slot = 0x30 + 100 }) < 0);   /* inactive or free slot: clean error */
    CHECK(act(&g, "hold", (DevArgs){ .on = 1 }) < 0 && strstr(out, "needs slot"));
    CHECK(act(&g, "hold", (DevArgs){ .on = 0, .has_slot = 1, .slot = ts }) == 0 && g.ents[ts].hold == 0);
    { float p0 = g.ents[ts].pos[0]; run(&g, 20, 0); CHECK(g.ents[ts].pos[0] != p0); }   /* released: drives */
    CHECK(act(&g, "hold", (DevArgs){ .on = 1, .all = 1 }) == 0);
    { int held = 0; for (int s2 = 0; s2 < GAME_MAX_ENTS; s2++) held += g.ents[s2].hold == 1; CHECK(held >= 1); }   /* `all` froze every hostile unit */
    game_init(&g, &w, 1, 1);
    { int any = 0; for (int s2 = 0; s2 < GAME_MAX_ENTS; s2++) any |= g.ents[s2].hold; CHECK(!any); }
    game_world_free(&w);
    puts("dev actions ok");
    return 0;
}
