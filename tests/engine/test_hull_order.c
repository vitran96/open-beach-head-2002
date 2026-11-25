/* VF-04: hull pose order is roll(Z), pitch(X), yaw(Y), then translate; a reversed order moves these points. */
#include "engine/engine.h"
#include <math.h>
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
static int near3(const float a[3], float x, float y, float z) { return fabsf(a[0] - x) < 1e-3f && fabsf(a[1] - y) < 1e-3f && fabsf(a[2] - z) < 1e-3f; }

int main(void) {
    const float pos[3] = { 10, 20, 30 }, px[3] = { 1, 0, 0 }, o[3] = { 0, 0, 0 }; float p[3];
    gfx_hull_point(0, 0, 0, pos, o, p); CHECK(near3(p, 10, 20, 30));
    /* roll 90 then yaw 90: +X -> +Y (roll) -> stays +Y (yaw about Y). Reversed (yaw first) would give +X -> -Z -> -Z. */
    gfx_hull_point(90, 0, 90, pos, px, p); CHECK(near3(p, 10, 21, 30));
    /* pitch 90 then yaw 90 on +X: pitch about X leaves +X, yaw maps +X -> -Z. Reversed: yaw -> -Z, pitch -> -Y. */
    gfx_hull_point(0, 90, 90, pos, px, p); CHECK(near3(p, 10, 20, 29));
    puts("hull order ok"); return 0;
}
