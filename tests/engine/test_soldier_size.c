/* SPEC-ENGINE-086: every soldier sprite is the 128 x 127 Geometry.3D quad, bottom on the entity position, whatever the state. */
#include "engine/engine.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void) {
    Game *g = calloc(1, sizeof *g);
    int st[] = { SO_FALL, SO_LAND, SO_WALK, SO_RIFLE, SO_CROUCH, SO_DYING };
    for (unsigned i = 0; i < sizeof st / sizeof *st; i++) {
        GameEnt *e = &g->ents[0x130]; *e = (GameEnt){ .kind = GK_SOLDIER, .active = 1, .state = st[i], .pos = { 100, 1000, 200 } };
        EngModel m[64]; EngSprite s[64]; EngScene sc = { m, 0, 64, s, 0, 64 };
        eng_scene(g, &sc); e->active = 0;
        int n = 0;
        for (int k = 0; k < sc.ns; k++) if (s[k].kind == FX_SOLDIER || s[k].kind == FX_SOLDIER2) {
            n++; CHECK(s[k].size == 128 && s[k].size_y == 127 && s[k].y == 1063.5f);
        }
        CHECK(n == 1);
    }
    free(g); puts("soldier size ok"); return 0;
}
