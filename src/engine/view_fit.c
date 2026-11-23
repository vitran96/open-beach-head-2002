#include "view_fit.h"
#include <math.h>

ViewFit view_fit(int out_w, int out_h, int log_w, int log_h) {
    float a = (float)out_w / log_w, b = (float)out_h / log_h, s0 = a < b ? a : b, n = floorf(s0);
    float s = n >= 1 && n >= 0.9f * s0 ? n : s0;   /* integer scale when it loses at most 10 percent */
    ViewFit f = { s, 0, 0, (int)lroundf(log_w * s), (int)lroundf(log_h * s) };
    f.x = (out_w - f.w) / 2; f.y = (out_h - f.h) / 2;
    return f;
}

void view_unfit(const ViewFit *f, float px, float py, float *lx, float *ly) { *lx = (px - f->x) / f->s; *ly = (py - f->y) / f->s; }

float view_hfov_deg(float aspect) { return 2 * atanf(0.375f * aspect) * 180.0f / 3.14159265f; }
