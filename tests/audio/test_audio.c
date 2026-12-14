/* Headless audio logic tests (SPEC-AUDIO-004..006, 009, 012). */
#include "audio.h"
#include <raylib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static volatile long long probe_frames, probe_onset = -1;   /* written on the audio thread */
static void probe_cb(void *buf, unsigned n) {                 /* float stereo; first non-silent frame */
    const float *f = buf;
    for (unsigned i = 0; i < n; i++) if (probe_onset < 0 && (fabsf(f[2 * i]) > 0.01f || fabsf(f[2 * i + 1]) > 0.01f)) probe_onset = probe_frames + i;
    probe_frames += n;
}

int main(void) {
    CHECK(audio_explosion_pick(0) == 0 && audio_explosion_pick(-1000) == 0 && audio_explosion_pick(1001) == 1
          && audio_explosion_pick(3999) == 1 && audio_explosion_pick(4000) == 2);
    /* SPEC-AUDIO-014: ExBig = (long)(|z| * -0.15): the trace's -184 is |z| 1227 */
    CHECK(audio_crash_volume(0) == 0 && audio_crash_volume(1227) == -184 && audio_crash_volume(-1227) == -184);
    CHECK(audio_crash_volume(100) == -15 && audio_crash_volume(1e9f) == -10000);
    CHECK(fabsf(audio_loop_gain(0, 0) - 1) < 1e-6f);                  /* tank at 0 = full */
    CHECK(audio_loop_gain(0, 6501) < 0 && audio_loop_gain(0, 6500) > 0);
    CHECK(audio_loop_gain(2, 30000) > 0 && audio_loop_gain(2, 30001) < 0);
    CHECK(audio_loop_gain(0, -1) < 0 && audio_loop_gain(7, 0) < 0 && audio_loop_gain(-1, 0) < 0);
    CHECK(fabsf(audio_loop_gain(0, 2000) - powf(10, -1.0f)) < 1e-4f); /* 2000 hundredths dB = 20 dB */
    CHECK(audio_loop_gain(2, 8000) > audio_loop_gain(2, 16000));      /* monotonic */
    /* Jet.wav (g=2) rounds toward -inf ((-d)>>3), unlike Cobra.wav (g=4) which truncates toward 0 (-(d>>2)) */
    CHECK(fabsf(audio_loop_gain(2, 1) - powf(10.0f, -1.0f / 2000.0f)) < 1e-6f);
    CHECK(fabsf(audio_loop_gain(2, 8) - powf(10.0f, -1.0f / 2000.0f)) < 1e-6f);
    CHECK(fabsf(audio_loop_gain(2, 9) - powf(10.0f, -2.0f / 2000.0f)) < 1e-6f);
    CHECK(fabsf(audio_loop_gain(4, 1) - 1.0f) < 1e-6f);
    CHECK(fabsf(audio_loop_gain(4, 7) - powf(10.0f, -1.0f / 2000.0f)) < 1e-6f);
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

    /* F4 (AUD-02): play the patched XM through raylib's jar_xm and listen for WHEN the first row with a note sounds.
       pattern 1 is silent except a note at row 31: unpatched it starts 31 rows (3.7 s) in, patched (jump to order 12 row 31) within ~1 row. */
    SetTraceLogLevel(LOG_WARNING);
    InitAudioDevice();
    if (!IsAudioDeviceReady()) { puts("audio_logic: no audio device, XM playback check skipped"); return fails ? 1 : 0; }
    unsigned char xm_play[1000];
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
    xm_play[p1] = 9; xm_play[p1 + 5] = 64; xm_play[p1 + 7] = 132;   /* pat 1: 64 rows x 2 ch, packed */
    memset(xm_play + p1 + 9, 0x80, 132);
    size_t note = p1 + 9 + 62;                                      /* slot 62 = row 31, channel 0: note C-4 + instrument 1; slot 64 = row 32 */
    xm_play[note] = 0x83; xm_play[note + 1] = 49; xm_play[note + 2] = 1;
    xm_play[note + 4] = 0x98; xm_play[note + 5] = 0x0C; xm_play[note + 6] = 0;   /* row 32: C00 cuts it (raylib's jar_xm_reset keeps the last note ringing, which would hide the start) */
    size_t in = p1 + 9 + 132;                                       /* instrument: one 8-sample forward-looped DC sample (delta coded 100, 0, ...) */
    xm_play[in] = 7; xm_play[in + 1] = 1;   /* 263 = 0x107 */ xm_play[in + 27] = 1; xm_play[in + 29] = 40;   /* header size 263, 1 sample, sample header 40 */
    size_t sh = in + 263;
    xm_play[sh] = 8; xm_play[sh + 8] = 8; xm_play[sh + 12] = 64; xm_play[sh + 14] = 1; xm_play[sh + 15] = 128;
    xm_play[sh + 40] = 100;
    size_t xm_len = sh + 40 + 8;
    Music m0 = LoadMusicStreamFromMemory(".xm", xm_play, (int)xm_len);
    CHECK(audio_xm_seek_patch(xm_play, xm_len, 12, 31) == 1);
    Music m1 = LoadMusicStreamFromMemory(".xm", xm_play, (int)xm_len);
    m0.looping = false; m1.looping = false;
    /* unpatched: 16 * 64 = 1024 rows (5898240 frames); patched: 1 + (64 - 31) + 3 * 64 = 226 rows (1301760 frames) */
    CHECK(IsMusicValid(m0) && IsMusicValid(m1) && m0.frameCount == 5898240u && m1.frameCount == 1301760u);
    AttachAudioStreamProcessor(m1.stream, probe_cb);
    PlayMusicStream(m1);
#ifdef _WIN32
void __stdcall Sleep(unsigned long);
#define SLEEP_5MS() Sleep(5)
#else
#define SLEEP_5MS() nanosleep(&(struct timespec){ 0, 5000000 }, NULL)
#endif

    for (int n = 0; probe_onset < 0 && n < 300; n++) { UpdateMusicStream(m1); SLEEP_5MS(); }   /* <= 1.5 s (raylib's GetTime/WaitTime need a window) */
    DetachAudioStreamProcessor(m1.stream, probe_cb);
    CHECK(probe_onset >= 0 && probe_onset < (long long)(0.5 * m1.stream.sampleRate));   /* ~1 row; the unpatched file is silent for 3.7 s */
    UnloadMusicStream(m0); UnloadMusicStream(m1);
    CloseAudioDevice();
    return fails ? 1 : 0;
}
