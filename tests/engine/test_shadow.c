/* SPEC-ENGINE-073: every shadow vertex sits 12 above the terrain at that vertex; the yaw turns the mesh. Skipped without assets. */
#include "engine/engine.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void) {
    if (gfx_load_data()) { puts("shadow test skipped (no assets)"); return 0; }
    /* SPEC-ENGINE-097: rows of a smoke ring are turned against each other and repeat after 8 */
    CHECK(memcmp(gfx_effect_uv(FX_SMOKE, 0), gfx_effect_uv(FX_SMOKE, 1), sizeof(float[4][2])) && !memcmp(gfx_effect_uv(FX_SMOKE, 0), gfx_effect_uv(FX_SMOKE, 8), sizeof(float[4][2])));
    static float a[384][5], b[384][5]; int tex = -1, tex2 = -1;
    int na = gfx_drape(250, 1000, -2000, 0, NULL, a, 384, &tex), nb = gfx_drape(250, 1000, -2000, 90, NULL, b, 384, &tex2);
    CHECK(na > 0 && na % 3 == 0 && na == nb && tex == 15 && tex2 == 15);
    int differ = 0;   /* the nearest cell, not the interpolated height: some vertex must tell the two samplers apart */
    for (int i = 0; i < na; i++) { CHECK(fabsf(a[i][1] - (gfx_ground_cell(a[i][0], a[i][2]) + 12)) < 0.01f); differ += fabsf(gfx_ground(a[i][0], a[i][2]) - gfx_ground_cell(a[i][0], a[i][2])) > 0.05f; }
    CHECK(differ > 0);
    CHECK(fabsf(b[0][0] - 1000) + fabsf(b[0][2] + 2000) > 1.0f);   /* yaw 90 moves the first corner */
    CHECK(gfx_drape(286, 0, 0, 0, (float[3]){ 0, 9000, 0 }, a, 384, &tex) == 312 && gfx_drape(286, 0, 0, 0, (float[3]){ 0, -9000, 0 }, a, 384, &tex) == 0);   /* seen from above: all; from below: none */
    CHECK(gfx_drape(286, 0, 0, 0, NULL, a, 384, &tex) == 312);   /* CH53: 51 quads + 2 triangles, the largest shadow; a buffer of 192 left holes */
    for (int o = 250; o <= 293; o++) { int n = gfx_drape(o, 0, 0, 0, NULL, a, 384, &tex); if (n <= 0 || tex != (o < 274 ? 15 : 16)) fprintf(stderr, "obj %d n=%d tex=%d\n", o, n, tex); CHECK(n > 0 && tex == (o < 274 ? 15 : 16)); }   /* every unit slot has a mesh */
    puts("shadow drape ok");
    return 0;
}
