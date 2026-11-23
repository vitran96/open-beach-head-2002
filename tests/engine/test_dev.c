/* Cheat menu gating (SPEC-DEBUG-002/004): inert unless enabled; chord opens/closes; Esc closes; navigation; table dispatch.
   Needs no window: key state comes through the input seam. */
#include "engine/engine.h"
#include "game/game_dev.h"
#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static void chord(void) {
    in_inject_begin_frame();
    in_inject_key(KEY_LEFT_CONTROL, IN_DOWN); in_inject_key(KEY_LEFT_SHIFT, IN_DOWN); in_inject_key(KEY_D, IN_PRESS);
}
static void release(void) { in_inject_begin_frame(); in_inject_key(KEY_LEFT_CONTROL, IN_UP); in_inject_key(KEY_LEFT_SHIFT, IN_UP); }

/* 600 ticks of a scripted run, optionally with the chord pressed every 50 frames while the menu is not enabled */
static int run_hash(Game *g, const GameWorld *w, int with_chord, unsigned char *out, size_t n) {
    if (game_init(g, (GameWorld *)w, 1, 4242)) return -1;
    for (int t = 0; t < 600; t++) {
        if (with_chord && t % 50 == 0) chord(); else release();
        if (dev_overlay_update()) return -2;
        GameInput in = { .fire = t % 7 < 3 };
        game_step(g, &in);
    }
    memcpy(out, g, n < sizeof *g ? n : sizeof *g);
    return 0;
}

int main(void) {
    /* 1. not enabled: the chord does nothing, and the sim state is the same with or without it */
    chord(); CHECK(!dev_overlay_update() && !dev_overlay_is_open());
    GameWorld w; game_world_load(&w);
    Game *a = calloc(1, sizeof *a), *b = calloc(1, sizeof *b);
    int ra = run_hash(a, &w, 0, (unsigned char *)a, 0), rb = run_hash(b, &w, 1, (unsigned char *)b, 0);
    if (ra == -1 || rb == -1) puts("level 1 not available: skipping state comparison");
    else CHECK(ra == 0 && rb == 0 && !memcmp(a, b, sizeof *a));
    CHECK(!in_gate(0));   /* gate never closed */
    free(a); free(b); game_world_free(&w);

    /* 2. enabled: chord opens (gating input), Down/Enter run an item through the table, Esc closes, chord toggles */
    static Game g; dev_overlay_enable(&g, 0);
    chord(); CHECK(dev_overlay_update() == 1 && dev_overlay_is_open());
    in_inject_begin_frame(); CHECK(dev_overlay_update() == 1);
    CHECK(!in_key_pressed(KEY_ENTER));                       /* gated: the game would not see keys while open */
    in_gate(0);
    in_inject_begin_frame(); in_inject_key(KEY_DOWN, IN_PRESS); CHECK(dev_overlay_update() == 1);
    in_inject_begin_frame(); in_inject_key(KEY_ENTER, IN_PRESS); CHECK(dev_overlay_update() == 1);   /* item 1 (infinite_ammo): stub, must not crash */
    in_inject_begin_frame(); in_inject_key(KEY_ESCAPE, IN_PRESS); CHECK(dev_overlay_update() == 0);
    chord(); CHECK(dev_overlay_update() == 1);
    release(); CHECK(dev_overlay_update() == 1);
    chord(); CHECK(dev_overlay_update() == 0);

    /* 3. table: names resolve, unknown id fails, sim actions refuse without a running game */
    char out[96]; DevArgs args = { 0 };
    CHECK(dev_find("invulnerable") == 0 && dev_find("nope") < 0 && dev_nitems() > 10);
    CHECK(dev_action(&g, dev_find("kill_all"), &args, out, sizeof out) < 0 && !strcmp(out, "no game running"));
    CHECK(dev_action(&g, 999, &args, out, sizeof out) < 0);
    /* 4. view actions through the same table: time control, effect toggles + sprite filter, counters */
    CHECK(!dev_overlay_time_paused() && dev_overlay_time_scale() == 1);
    CHECK(dev_action(&g, dev_find("time_pause"), &(DevArgs){ .on = 1 }, out, sizeof out) == 0 && dev_overlay_time_paused());
    CHECK(dev_action(&g, dev_find("time_step"), &(DevArgs){ .value = 5 }, out, sizeof out) == 0 && dev_overlay_take_steps() == 5 && dev_overlay_take_steps() == 0);
    CHECK(dev_action(&g, dev_find("time_scale"), &(DevArgs){ .value = 1 }, out, sizeof out) == 0 && dev_overlay_time_scale() == 2);
    CHECK(dev_action(&g, dev_find("time_scale"), &(DevArgs){ .value = 9 }, out, sizeof out) == 0 && dev_overlay_time_scale() == 4);
    EngSprite sp[4] = { { FX_SHADOW }, { FX_EXPLODE_F }, { FX_SMOKE }, { FX_TRACER } };
    EngScene sc = { NULL, 0, 0, sp, 4, 4 };
    dev_overlay_filter(&sc); CHECK(sc.ns == 4);
    CHECK(dev_action(&g, dev_find("hide_shadows"), &(DevArgs){ .on = 1 }, out, sizeof out) == 0 && (dev_overlay_hidden() & HIDE_SHADOWS));
    CHECK(dev_action(&g, dev_find("hide_particles"), &(DevArgs){ .on = 1 }, out, sizeof out) == 0);
    dev_overlay_filter(&sc); CHECK(sc.ns == 2 && sp[0].kind == FX_EXPLODE_F && sp[1].kind == FX_TRACER);
    CHECK(dev_action(&g, dev_find("hide_shadows"), &(DevArgs){ .on = 0 }, out, sizeof out) == 0 && !(dev_overlay_hidden() & HIDE_SHADOWS) && (dev_overlay_hidden() & HIDE_PARTICLES));
    /* 5. hitboxes + free-fly (DBG-12): hook set/cleared; camera detaches, moves with arrows, empty slot refused */
    EngView ev = { 0 };
    CHECK(dev_action(&g, dev_find("hitboxes"), &(DevArgs){ .on = 1 }, out, sizeof out) == 0 && gfx_overlay3d);
    CHECK(dev_action(&g, dev_find("hitboxes"), &(DevArgs){ .on = 0 }, out, sizeof out) == 0 && !gfx_overlay3d);
    dev_overlay_view(&ev); CHECK(!ev.fly);
    CHECK(dev_action(&g, dev_find("free_fly"), &(DevArgs){ .on = 1 }, out, sizeof out) == 0);
    dev_overlay_view(&ev); CHECK(ev.fly && ev.fy == 820);
    CHECK(dev_action(&g, dev_find("fly_to"), &(DevArgs){ .value = 5 }, out, sizeof out) < 0);
    CHECK(dev_action(&g, dev_find("free_fly"), &(DevArgs){ .on = 0 }, out, sizeof out) == 0);
    dev_overlay_view(&ev); CHECK(!ev.fly);
    puts("dev menu ok");
    return 0;
}
