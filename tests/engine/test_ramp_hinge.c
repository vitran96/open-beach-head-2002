/* SPEC-ENGINE-075: ramp children pitch about X through their Translate point, with one sign for every angle; turrets are not involved. Skipped without assets. */
#include "engine/engine.h"
#include <math.h>
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static int check_ramp(int child, const float hinge[3], float max_deg) {
    const float top[3] = { 0, 92, 0 }; float p[3], h[3];
    gfx_child_point(child, 0, 0, top, p);
    for (int c = 0; c < 3; c++) h[c] = p[c] - top[c];                    /* closed: the point sits at hinge + (0, 92, 0) */
    CHECK(fabsf(h[0] - hinge[0]) < 1e-3f && fabsf(h[1] - hinge[1]) < 1e-3f && fabsf(h[2] - hinge[2]) < 1e-3f);
    float s = 0;
    for (float a = 10; a <= max_deg; a += 10) {
        float r = a * 3.14159265f / 180; gfx_child_point(child, 0, a, top, p);
        float sg = (p[2] - h[2]) / (92 * sinf(r));                       /* the sign of the swing, the same for every angle */
        CHECK(fabsf(p[0] - h[0]) < 1e-3f && fabsf(p[1] - h[1] - 92 * cosf(r)) < 1e-3f && fabsf(fabsf(sg) - 1) < 1e-3f);
        if (s == 0) s = sg; CHECK(sg == s || fabsf(sg - s) < 1e-3f);
    }
    CHECK(s > 0);                                                        /* +Z = rear: the free edge swings outward */
    float q[3]; gfx_child_point(child, 77, 90, top, q); gfx_child_point(child, -33, 90, top, p);
    CHECK(fabsf(p[0] - q[0]) + fabsf(p[1] - q[1]) + fabsf(p[2] - q[2]) < 1e-3f);   /* a turret yaw leaves a ramp pose unchanged */
    return 0;
}

int main(void) {
    if (gfx_load_data()) { puts("ramp hinge test skipped (no assets)"); return 0; }
    static const float apc[3] = { 0, 59, 177 }, ch53[3] = { 0, -289, 307 };
    if (check_ramp(0x55, apc, 120) || check_ramp(0xBA, ch53, 35)) return 1;
    float top[3] = { 0, 92, 0 }, p[3]; gfx_child_point(0x55, 0, 120, top, p);
    CHECK(p[1] < 59);                                                    /* at 120 degrees the plate top is below the hinge */
    /* FX-30: gun child (0x3D) pitches about X when gun_pitch != 0 */
    float g0[3], g1[3]; gfx_gun_point(0x3D, 0, top, g0); gfx_gun_point(0x3D, 30, top, g1);
    CHECK(fabsf(g1[1] - g0[1]) > 5.0f && fabsf(g1[2] - g0[2]) > 5.0f);
    CHECK(fabsf(g1[0] - g0[0]) < 1e-3f && fabsf(g1[1] - g0[1] - 92 * (cosf(0.5235988f) - 1)) < 1e-2f && fabsf(g1[2] - g0[2] - 92 * 0.5f) < 1e-2f);   /* VF-04: about X, +gun_pitch swings +Z */
    float g2[3]; gfx_gun_point(0x3D, -20, top, g2); CHECK(g2[2] - g0[2] < 0);
    CHECK(eng_armour_sound(6) == S_RICOCHT3 && eng_armour_sound(7) == S_RICOCHT3);
    /* VIS-17: per-entity rotor/prop rates & axes (Cobra +55 Y / -40 X, CH53 +25 Y / -40 X, C130 -34/-36/+35/+33 Z) */
    const float px[3] = { 10, 0, 0 }, py[3] = { 0, 10, 0 }; float r0[3], r1[3];
    gfx_child_point(0x9A, 0, 0, px, r0); gfx_child_point(0x9A, 1, 0, px, r1);
    CHECK(fabsf((r1[2] - r0[2]) - (-10 * sinf(55.0f * 3.14159265f / 180))) < 1e-2f);
    gfx_child_point(0xC2, 0, 0, px, r0); gfx_child_point(0xC2, 1, 0, px, r1);
    CHECK(fabsf((r1[2] - r0[2]) - (-10 * sinf(25.0f * 3.14159265f / 180))) < 1e-2f);
    gfx_child_point(0xA6, 0, 0, py, r0); gfx_child_point(0xA6, 1, 0, py, r1);
    CHECK(fabsf((r1[2] - r0[2]) - (10 * sinf(-40.0f * 3.14159265f / 180))) < 1e-2f);
    gfx_child_point(0xCA, 0, 0, py, r0); gfx_child_point(0xCA, 1, 0, py, r1);
    CHECK(fabsf((r1[2] - r0[2]) - (10 * sinf(-40.0f * 3.14159265f / 180))) < 1e-2f);
    static const float cr[4] = { -34, -36, 35, 33 };
    for (int i = 0; i < 4; i++) {
        gfx_child_point(0xDA + i * 8, 0, 0, px, r0); gfx_child_point(0xDA + i * 8, 1, 0, px, r1);
        CHECK(fabsf((r1[1] - r0[1]) - (10 * sinf(cr[i] * 3.14159265f / 180))) < 1e-2f);
    }
    puts("ramp hinge ok"); return 0;
}
