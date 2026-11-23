/* SPEC-ENGINE-076: the grenade is a camera-facing sprite (the Grenades model quad has no positions of its own, so a model
   draws nothing). For any view yaw eng_scene emits one FX_GRENADE sprite at the grenade and no model. */
#include "engine/engine.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void) {
    Game *g = calloc(1, sizeof *g);
    g->ents[0x2ff] = (GameEnt){ .kind = GK_GRENADE, .active = 1, .slot = -1, .pos = { 100, 900, -2000 } };
    for (int yaw = 0; yaw < 360; yaw += 90) {
        g->yaw = (float)yaw; g->pitch = -12;
        EngModel m[8]; EngSprite s[8]; EngScene sc = { m, 0, 8, s, 0, 8 };
        eng_scene(g, &sc);
        CHECK(sc.nm == 0 && sc.ns == 1 && s[0].kind == FX_GRENADE);
        CHECK(s[0].x == 100 && s[0].y == 900 && s[0].z == -2000 && s[0].size == 16);
    }
    free(g); puts("grenade billboard ok"); return 0;
}
