/* SPEC-ENGINE-085: a hanging paratrooper (SO_FALL) is drawn with the Parachute object (294) 300 above it; a landed one without. */
#include "engine/engine.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int canopy(Game *g, int state, float *y) {
    GameEnt *e = &g->ents[0x130]; *e = (GameEnt){ .kind = GK_SOLDIER, .active = 1, .state = state, .pos = { 100, 1000, 200 } };
    EngModel m[64]; EngSprite s[64]; EngScene sc = { m, 0, 64, s, 0, 64 };
    eng_scene(g, &sc); e->active = 0;
    int n = 0; for (int i = 0; i < sc.nm; i++) if (m[i].slot == 294) { n++; *y = m[i].y; }
    return n;
}

int main(void) {
    Game *g = calloc(1, sizeof *g); float y = 0;
    CHECK(canopy(g, SO_FALL, &y) == 1 && y == 1300);
    CHECK(canopy(g, SO_LAND, &y) == 0);
    free(g); puts("canopy ok"); return 0;
}
