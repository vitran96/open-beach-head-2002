/* Headless audio logic tests (SPEC-AUDIO-004..006). */
#include "audio.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void) {
    CHECK(audio_explosion_pick(0) == 0 && audio_explosion_pick(-1000) == 0 && audio_explosion_pick(1001) == 1
          && audio_explosion_pick(3999) == 1 && audio_explosion_pick(4000) == 2);
    CHECK(fabsf(audio_loop_gain(0, 0) - 1) < 1e-6f);                  /* tank at 0 = full */
    CHECK(audio_loop_gain(0, 6501) < 0 && audio_loop_gain(0, 6500) > 0);
    CHECK(audio_loop_gain(2, 30000) > 0 && audio_loop_gain(2, 30001) < 0);
    CHECK(audio_loop_gain(0, -1) < 0 && audio_loop_gain(7, 0) < 0 && audio_loop_gain(-1, 0) < 0);
    CHECK(fabsf(audio_loop_gain(0, 2000) - powf(10, -1.0f)) < 1e-4f); /* 2000 hundredths dB = 20 dB */
    CHECK(audio_loop_gain(2, 8000) > audio_loop_gain(2, 16000));      /* monotonic */
    /* ring fill: wraps without a gap, any chunk size */
    unsigned char src[5 * 2]; for (int i = 0; i < 10; i++) src[i] = (unsigned char)i;
    unsigned char dst[40]; size_t pos = 0;
    audio_loop_fill(src, 5, &pos, dst, 7, 2); CHECK(pos == 2 && dst[0] == 0 && dst[13] == 3);
    audio_loop_fill(src, 5, &pos, dst + 14, 13, 2); CHECK(pos == 0);
    for (int i = 0; i < 40; i++) CHECK(dst[i] == (unsigned char)(i % 10));
    audio_loop_fill(src, 0, &pos, dst, 3, 2); CHECK(dst[0] == 0 && dst[5] == 0);
    return fails ? 1 : 0;
}
