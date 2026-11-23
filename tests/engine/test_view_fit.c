/* SPEC-ENGINE-060/062 vectors (R-01). */
#include "engine/view_fit.h"
#include <math.h>
#include <stdio.h>
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static const struct { int ow, oh; float s; int x, y, w, h; } V[] = {
    { 640, 480, 1, 0, 0, 640, 480 }, { 800, 600, 1.25f, 0, 0, 800, 600 }, { 1024, 768, 1.6f, 0, 0, 1024, 768 },
    { 1280, 720, 1.5f, 160, 0, 960, 720 }, { 1366, 768, 1.6f, 171, 0, 1024, 768 }, { 1600, 900, 1.875f, 200, 0, 1200, 900 },
    { 1920, 1080, 2.25f, 240, 0, 1440, 1080 }, { 2560, 1440, 3, 320, 0, 1920, 1440 }, { 3840, 2160, 4.5f, 480, 0, 2880, 2160 },
    { 1300, 980, 2, 10, 10, 1280, 960 }, { 500, 400, 0.78125f, 0, 12, 500, 375 },
};
int main(void) {
    for (unsigned i = 0; i < sizeof V / sizeof *V; i++) {
        ViewFit f = view_fit(V[i].ow, V[i].oh, 640, 480);
        int ok = fabsf(f.s - V[i].s) < 1e-4f && f.x == V[i].x && f.y == V[i].y && f.w == V[i].w && f.h == V[i].h;
        if (!ok) printf("vector %dx%d got s=%g (%d,%d,%d,%d)\n", V[i].ow, V[i].oh, f.s, f.x, f.y, f.w, f.h);
        CHECK(ok);
    }
    ViewFit f = view_fit(1920, 1080, 640, 480); float x, y;
    view_unfit(&f, 960, 540, &x, &y); CHECK(fabsf(x - 320) < 1e-3f && fabsf(y - 240) < 1e-3f);
    view_unfit(&f, 240, 0, &x, &y); CHECK(fabsf(x) < 1e-3f && fabsf(y) < 1e-3f);
    CHECK(fabsf(view_hfov_deg(4.0f / 3) - 53.13f) < 0.01f); CHECK(fabsf(view_hfov_deg(1.6f) - 61.93f) < 0.01f);
    CHECK(fabsf(view_hfov_deg(16.0f / 9) - 67.38f) < 0.01f);
    puts(bad ? "view_fit FAILED" : "view_fit ok"); return bad != 0;
}
