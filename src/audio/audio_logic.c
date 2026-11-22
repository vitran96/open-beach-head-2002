#include "audio.h"
#include <math.h>
#include <string.h>

/* SPEC-ENGINE-033: attenuation = (d >> shift) hundredths of dB, cut-off at limit */
static const struct { int shift, limit; } LOOP[7] = { { 0, 6501 }, { 0, 6501 }, { 3, 30001 }, { 2, 18001 }, { 2, 18001 }, { 2, 18001 }, { 3, 30001 } };

int audio_explosion_pick(float z) { z = fabsf(z); return z < 1001 ? 0 : z < 4000 ? 1 : 2; }

float audio_loop_gain(int g, float d) {
    if (g < 0 || g > 6 || d < 0 || d >= LOOP[g].limit) return -1;
    return powf(10.0f, -((int)d >> LOOP[g].shift) / 100.0f / 20.0f);
}

void audio_loop_fill(const unsigned char *src, size_t frames, size_t *pos, unsigned char *dst, size_t n, size_t frame) {
    if (!frames || !frame) { memset(dst, 0, n * frame); return; }
    while (n) {
        size_t k = frames - *pos < n ? frames - *pos : n;
        memcpy(dst, src + *pos * frame, k * frame);
        dst += k * frame; n -= k; *pos = (*pos + k) % frames;
    }
}
