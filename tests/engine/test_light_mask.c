/* SPEC-ENGINE-078: per-object night flare/spotlight mask (derived-2026-11-28.md D13). */
#include "engine/engine.h"
#include <math.h>
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void) {
    const float fl0[1][3] = { { 0, 4000, 0 } };   /* high Y: must be ignored in horizontal distance */

    /* Daytime: always 1, no pass */
    CHECK(gfx_light_mask(0xD2, 99999, 99999, 1, 0, fl0, 1) == 1);
    CHECK(gfx_light_mask(480, 0, 0, 1, 0, fl0, 1) == 1);

    /* Class table strict < 5000 + R, plus children and 0x71 quirk */
    static const struct { int slot, r; } C[] = {
        { 0x25, 288 }, { 0x31, 288 }, { 0x3D, 288 },
        { 0x49, 268 }, { 0x55, 268 }, { 0x61, 268 }, { 0x69, 268 }, { 0x72, 268 },
        { 0x75, 670 }, { 0x85, 1100 }, { 0x8E, 590 }, { 0xB2, 933 }, { 0xBA, 933 },
        { 0xD2, 1270 }, { 0x126, 130 }, { 0x1C6, 300 }, { 0x1D6, 144 }, { 0x1D8, 144 },
    };
    for (unsigned i = 0; i < sizeof C / sizeof *C; i++) {
        float lim = 5000.0f + C[i].r;
        CHECK(gfx_light_mask(C[i].slot, lim - 0.5f, 0, 0, 0, fl0, 1) == 4);
        CHECK(gfx_light_mask(C[i].slot, lim, 0, 0, 0, fl0, 1) == 0);
        CHECK(gfx_light_mask(C[i].slot, lim + 0.5f, 0, 0, 0, fl0, 1) == 0);
        CHECK(gfx_light_mask(C[i].slot, lim + 50, 0, 0, 1, fl0, 1) == 2);   /* spot ignores distance */
    }
    /* C130 diagonal distance */
    CHECK(gfx_light_mask(0xD2, 4430, 4430, 0, 0, fl0, 1) == 4);   /* hypot = 6264.97 < 6270 */
    CHECK(gfx_light_mask(0xD2, 4440, 4440, 0, 0, fl0, 1) == 0);   /* hypot = 6279.11 >= 6270 */

    /* Unlisted classes and excluded children: always 0 at night (even at origin with spot + flare) */
    static const int UNLISTED[] = { 8, 9, 21, 29, 0x71, 0x9A, 0xC2, 0xDA, 250, 480, 496, 533 };
    for (unsigned i = 0; i < sizeof UNLISTED / sizeof *UNLISTED; i++)
        CHECK(gfx_light_mask(UNLISTED[i], 0, 0, 0, 1, fl0, 1) == 0);

    /* Terrain tiles 10..18 strict zone rules */
    const float f_pp[1][3] = { { 100, 0, 100 } }, f_np[1][3] = { { -100, 0, 100 } }, f_edge[1][3] = { { 10000, 0, 0 } };
    for (int t = 10; t <= 18; t++) {
        int want_pp = (t == 14 || t == 15 || t == 17 || t == 18) ? 4 : 0;
        int want_np = (t == 13 || t == 14 || t == 16 || t == 17) ? 4 : 0;
        int want_ed = (t == 15) ? 4 : 0;   /* x == 10000 drops col 1; z == 0 drops rows 0 & 2 */
        CHECK(gfx_light_mask(t, 0, 0, 0, 0, f_pp, 1) == want_pp);
        CHECK(gfx_light_mask(t, 0, 0, 0, 0, f_np, 1) == want_np);
        CHECK(gfx_light_mask(t, 0, 0, 0, 0, f_edge, 1) == want_ed);
        CHECK(gfx_light_mask(t, 0, 0, 0, 1, f_edge, 1) == (want_ed | 2));
    }

    /* SandBags (532) and FoliageNight (534) special cases + 4 flare bits */
    const float fl4[4][3] = { { 50000, 0, 0 }, { 0, 0, 50000 }, { -50000, 0, 0 }, { 0, 0, -50000 } };
    CHECK(gfx_light_mask(532, 0, 0, 0, 1, fl4, 4) == (4 | 8 | 16 | 32));       /* no spot bit on SandBags */
    CHECK(gfx_light_mask(534, 0, 0, 0, 1, fl4, 4) == (2 | 4 | 8 | 16 | 32));   /* spot + all flares */

    /* Multi-flare selective bits on a C130 at (0, 0) */
    const float fl_sel[4][3] = { { 7000, 0, 0 }, { 6200, 0, 0 }, { 0, 0, 6270 }, { 0, 0, -6269 } };
    CHECK(gfx_light_mask(0xD2, 0, 0, 0, 0, fl_sel, 4) == (8 | 32));

    /* SPEC-ENGINE-098: the spot sits at (0,820,0) of object 1: level view = straight above, 30 degrees down at yaw 0 (forward -z) = 410 forward; the shake does not move it */
    float p[3], d[3];
    gfx_spot(&(EngView){ 0 }, p, d);
    CHECK(fabsf(p[1] - 820) < .01f && fabsf(p[2]) < .01f && fabsf(d[2] + 1) < 1e-5f);
    gfx_spot(&(EngView){ .yaw = -2, .shake = 2, .pitch = -30 }, p, d);
    CHECK(fabsf(p[0]) < .01f && fabsf(p[1] - 710.14f) < .1f && fabsf(p[2] + 410) < .1f && fabsf(d[1] + .5f) < 1e-5f && fabsf(d[0]) < 1e-5f);

    puts("light mask ok");
    return 0;
}
