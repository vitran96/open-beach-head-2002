/* SPEC-ENGINE-085 / SPEC-GAME-148: every active carrier is drawn as the Parachute object (294), with or without a child. */
#include "engine/engine.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int canopy(Game *g, int active, float *y) {
    g->carrier[5].active = active; g->carrier[5].pos[1] = 1300;
    EngModel m[64]; EngSprite s[64]; EngScene sc = { m, 0, 64, s, 0, 64 };
    eng_scene(g, &sc);
    int n = 0; for (int i = 0; i < sc.nm; i++) if (m[i].slot == 294) { n++; *y = m[i].y; }
    return n;
}

int main(void) {
    Game *g = calloc(1, sizeof *g); float y = 0;
    CHECK(canopy(g, 1, &y) == 1 && y == 1300);
    CHECK(canopy(g, 0, &y) == 0);
    free(g); puts("canopy ok"); return 0;
}
