/* Headless audio logic tests (SPEC-AUDIO-004..006, 009, 012). */
#include "audio.h"
#include <raylib.h>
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

    /* C7: bh2.ews linear fade (500ms play fade, 3000ms final card fade) */
    CHECK(fabsf(audio_music_fade(0, 1.0f) - 1.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(1, 0.0f) - 1.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(1, 0.25f) - 39.0f / 64.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(1, 0.50f) - 14.0f / 64.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(1, 1.00f) - 0.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(2, 0.0f) - 1.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(2, 1.50f) - 34.0f / 64.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(2, 3.00f) - 4.0f / 64.0f) < 1e-6f);
    CHECK(fabsf(audio_music_fade(2, 3.50f) - 0.0f) < 1e-6f);

    /* C7: Menu.xm seek patch to (order=12, row=31) using unused pattern 0 */
    unsigned char xm[400];
    memset(xm, 0, sizeof xm);
    memcpy(xm, "Extended Module: ", 17);
    xm[60] = 20; xm[61] = 1; /* hdr_size = 276 */
    xm[64] = 16;             /* song_len = 16 */
    xm[68] = 2;              /* nch = 2 */
    xm[70] = 2;              /* npat = 2 */
    for (int i = 0; i < 16; i++) xm[80 + i] = 1; /* orders[0..15] = pat 1; pat 0 unused */
    xm[336] = 9; xm[336 + 5] = 4; xm[336 + 7] = 16; /* pat 0: ph_len=9, nrows=4, packed_sz=16 >= 4*2+4 */
    xm[336 + 9 + 16] = 9; xm[336 + 9 + 16 + 5] = 4; xm[336 + 9 + 16 + 7] = 8; /* pat 1 */
    CHECK(audio_xm_seek_patch(xm, sizeof xm, 12, 31) == 1);
    CHECK(xm[80] == 0 && xm[80 + 12] == 1);
    CHECK(xm[345] == 0x98 && xm[346] == 0x0B && xm[347] == 12);
    CHECK(xm[348] == 0x98 && xm[349] == 0x0D && xm[350] == 0x31);
    CHECK(xm[351] == 0x80 && xm[360] == 0x80);
    CHECK(audio_xm_seek_patch(xm, 100, 12, 31) == 0);
    xm[0] = 'X'; CHECK(audio_xm_seek_patch(xm, sizeof xm, 12, 31) == 0);

    /* F4 (AUD-02): render patched XM through raylib jar_xm to prove playback jumps to (order 12, row 31) */
    SetTraceLogLevel(LOG_WARNING);
    InitAudioDevice();
    CHECK(IsAudioDeviceReady());
    unsigned char xm_play[600];
    memset(xm_play, 0, sizeof xm_play);
    memcpy(xm_play, "Extended Module: ", 17);
    xm_play[37] = 0x1a; xm_play[58] = 0x04; xm_play[59] = 0x01;   /* XM v0x0104 */
    xm_play[60] = 20; xm_play[61] = 1;                              /* hdr_size = 276 */
    xm_play[64] = 16; xm_play[68] = 2; xm_play[70] = 2; xm_play[72] = 1;   /* 16 orders, 2 ch, 2 pats, 1 inst */
    xm_play[76] = 6; xm_play[78] = 125;                             /* tempo 6, bpm 125 -> 0.12 s/row */
    for (int i = 0; i < 16; i++) xm_play[80 + i] = 1;
    xm_play[336] = 9; xm_play[336 + 5] = 4; xm_play[336 + 7] = 16;   /* pat 0 unused, 4 rows */
    memset(xm_play + 336 + 9, 0x80, 16);
    size_t p1 = 336 + 9 + 16;
    xm_play[p1] = 9; xm_play[p1 + 5] = 64; xm_play[p1 + 7] = 128;   /* pat 1: 64 rows */
    memset(xm_play + p1 + 9, 0x80, 128);
    xm_play[p1 + 9 + 128] = 29;                                     /* minimal 1-inst header */
    size_t xm_len = p1 + 9 + 128 + 29;
    Music m0 = LoadMusicStreamFromMemory(".xm", xm_play, (int)xm_len);
    CHECK(audio_xm_seek_patch(xm_play, xm_len, 12, 31) == 1);
    Music m1 = LoadMusicStreamFromMemory(".xm", xm_play, (int)xm_len);
    m0.looping = false; m1.looping = false;
    /* unpatched: 16 * 64 = 1024 rows (5898240 frames); patched: 1 + (64 - 31) + 3 * 64 = 226 rows (1301760 frames) */
    CHECK(IsMusicValid(m0) && IsMusicValid(m1) && m0.frameCount == 5898240u && m1.frameCount == 1301760u);
    PlayMusicStream(m1);
    for (int i = 0; i < 5; i++) UpdateMusicStream(m1);
    CHECK(GetMusicTimePlayed(m1) > 0.0f);
    UnloadMusicStream(m0); UnloadMusicStream(m1);
    CloseAudioDevice();
    return fails ? 1 : 0;
}
