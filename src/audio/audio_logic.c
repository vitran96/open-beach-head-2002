#include "audio.h"
#include <math.h>
#include <string.h>

/* SPEC-ENGINE-033: attenuation = (d >> shift) hundredths of dB, cut-off at limit */
static const struct { int shift, limit; } LOOP[7] = { { 0, 6501 }, { 0, 6501 }, { 3, 30001 }, { 2, 18001 }, { 2, 18001 }, { 2, 18001 }, { 3, 30001 } };

int audio_explosion_pick(float z) { z = fabsf(z); return z < 1001 ? 0 : z < 4000 ? 1 : 2; }

int audio_crash_volume(float z) { int v = (int)(fabs((double)z) * -0.15); return v < -10000 ? -10000 : v; }

float audio_loop_gain(int g, float d) {
    if (g < 0 || g > 6 || d < 0 || d >= LOOP[g].limit) return -1;
    /* BH2.exe @ 0x424e63: Jet (g == 2) uses `neg; sar 3` ((-id) >> 3 == -ceil(id/8)), others use `sar; neg` (-(id >> shift)). */
    int s = LOOP[g].shift, db = -(((int)d + (g == 2 ? (1 << s) - 1 : 0)) >> s);
    return powf(10.0f, db / 100.0f / 20.0f);
}

void audio_loop_fill(const unsigned char *src, size_t frames, size_t *pos, unsigned char *dst, size_t n, size_t frame) {
    if (!frames || !frame) { memset(dst, 0, n * frame); return; }
    while (n) {
        size_t k = frames - *pos < n ? frames - *pos : n;
        memcpy(dst, src + *pos * frame, k * frame);
        dst += k * frame; n -= k; *pos = (*pos + k) % frames;
    }
}

/* bh2.ews linear XM fade: state 100 play fade (0x4038f3, 500ms: 64 - ms/10), state 90 final card (0x40398a, 3000ms: 64 - ms/50) */
float audio_music_fade(int mode, float elapsed_sec) {
    if ((mode != 1 && mode != 2) || elapsed_sec <= 0) return 1.0f;
    int ms = (int)(elapsed_sec * 1000.0f);
    int v = 64 - (mode == 1 ? ms / 10 : ms / 50);
    return v <= 0 ? 0.0f : v >= 64 ? 1.0f : v / 64.0f;
}

static unsigned u16le(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static size_t u32le(const unsigned char *p) { return (size_t)p[0] | ((size_t)p[1] << 8) | ((size_t)p[2] << 16) | ((size_t)p[3] << 24); }

/* Patch an unused pattern in an XM buffer to jump to (order, row) on tick 1 via Bxx + Dyy, then assign orders[0] to it. */
int audio_xm_seek_patch(unsigned char *buf, size_t len, int order, int row) {
    if (!buf || len < 336 || memcmp(buf, "Extended Module: ", 17) != 0) return 0;
    size_t hdr_size = u32le(buf + 60);
    if (hdr_size < 20 || 60 + hdr_size > len) return 0;
    unsigned song_len = u16le(buf + 64), nch = u16le(buf + 68), npat = u16le(buf + 70);
    if (!song_len || song_len > 256 || nch < 2 || (unsigned)order >= song_len || row < 0 || row > 99) return 0;
    if (80 + song_len > 60 + hdr_size) return 0;
    size_t pos = 60 + hdr_size;
    for (unsigned p = 0; p < npat; p++) {
        if (pos + 9 > len) return 0;
        size_t ph_len = u32le(buf + pos);
        unsigned nrows = u16le(buf + pos + 5), packed_sz = u16le(buf + pos + 7);
        if (ph_len < 9 || pos + ph_len + packed_sz > len) return 0;
        int used = 0;
        for (unsigned i = 1; i < song_len; i++) if (buf[80 + i] == p) { used = 1; break; }
        if (!used && nrows >= 1 && packed_sz >= nrows * nch + 4) {
            unsigned char *body = buf + pos + ph_len;
            memset(body, 0x80, packed_sz);
            body[0] = 0x98; body[1] = 0x0B; body[2] = (unsigned char)order;
            body[3] = 0x98; body[4] = 0x0D; body[5] = (unsigned char)(((row / 10) << 4) | (row % 10));
            buf[80] = (unsigned char)p;
            return 1;
        }
        pos += ph_len + packed_sz;
    }
    return 0;
}
