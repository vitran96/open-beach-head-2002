/* SPEC-ENGINE-074: eng_scene draws every active entity at any distance: the 32700 limit is view depth, cut by the far plane. */
#include "engine/engine.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int drawn(Game *g, int slot, int kind, float x, float y, float z) {
    GameEnt *e = &g->ents[slot]; *e = (GameEnt){ .kind = kind, .active = 1, .slot = slot, .pos = { x, y, z } };
    EngModel m[64]; EngSprite s[64]; EngScene sc = { m, 0, 64, s, 0, 64 };
    eng_scene(g, &sc); e->active = 0;
    int n = 0; for (int i = 0; i < sc.nm; i++) n += m[i].slot == slot;
    return n;
}

int main(void) {
    Game *g = calloc(1, sizeof *g);
    CHECK(drawn(g, 0xd0, GK_JET, 0, 2500, 14000) == 1);        /* was culled at 5670 */
    CHECK(drawn(g, 0x25, GK_TANK, 700, 0, 5900) == 1);         /* was culled at 5288 */
    CHECK(drawn(g, 0xd0, GK_JET, 0, 2500, 33000) == 1);        /* nearer than 32700 in view depth when the camera is pitched */
    free(g); puts("scene far ok"); return 0;
}
