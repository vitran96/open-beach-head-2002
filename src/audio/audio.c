/* raylib side of the audio module. Loops are AudioStreams fed from the decoded wave in a ring: no retrigger gap. */
#include "audio.h"
#include "engine/engine.h"
#include "obh/assets_rl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>

static const struct { const char *file; int voices; float db; } DEF[S_COUNT] = {
    [S_ANTIAIR] = { "AntiAir.wav", 10, 0 }, [S_MACHINEGUN] = { "MachineGun.wav", 10, 0 }, [S_TANK] = { "Tank.wav", 1, 0 },
    [S_TRUCK] = { "Truck.wav", 1, 0 }, [S_JET] = { "Jet.wav", 1, 0 }, [S_BOMBER] = { "Bomber.wav", 1, 0 },
    [S_COBRA] = { "Cobra.wav", 1, 0 }, [S_CH53] = { "CH53.wav", 1, 0 }, [S_C130] = { "C130.wav", 1, 0 },
    [S_PRIZE] = { "Prize.wav", 1, 0 }, [S_METALBIG] = { "Metalbig.wav", 1, 0 }, [S_METALSHORT] = { "Metalshort.wav", 1, 0 },
    [S_RICOCHT1] = { "Ricocht1.wav", 1, 0 }, [S_RICOCHT2] = { "Ricocht2.wav", 1, 0 }, [S_RICOCHT3] = { "Ricocht3.wav", 2, 0 }, [S_RICOCHT4] = { "Ricocht4.wav", 1, 0 },
    [S_PISTOL] = { "Pistol.wav", 2, 0 }, [S_RIFLE] = { "Rifle.wav", 4, 0 }, [S_MISSILE] = { "Missile.wav", 2, 0 },
    [S_CANNONCLOSE] = { "CannonClose.wav", 2, 0 }, [S_CANNONFAR] = { "CannonFar.wav", 2, 0 },
    [S_EXCLOSE] = { "ExClose.wav", 4, 0 }, [S_EXFAR] = { "ExFar.wav", 4, 0 }, [S_EXMUFFLE] = { "ExMuffle.wav", 6, 0 },
    [S_EXHIT] = { "ExHit.wav", 2, 0 }, [S_EXBIG] = { "ExBig.wav", 1, 0 },
    [S_SOLDEAD1] = { "Soldead1.wav", 1, -15 }, [S_SOLDEAD2] = { "Soldead2.wav", 1, -5 },
    [S_SOLDEAD3] = { "Soldead3.wav", 1, -15 }, [S_SOLDEAD4] = { "Soldead4.wav", 1, -5 },
};
static const int LOOP_SND[7] = { S_TANK, S_TRUCK, S_JET, S_BOMBER, S_COBRA, S_CH53, S_C130 };
#define CHUNK 2048
#define BANK_MAX 5

static Sound V[S_COUNT][10];
static int NV[S_COUNT], next[S_COUNT], fx_on = 1, ok;
static struct { Wave w; AudioStream st; size_t pos; int live; } LP[7];
static Sound BANK[BANK_MAX]; static int bank_ok[BANK_MAX];
static Music MU[3]; static int mu_ok[3], mu_cur = -1, mu_on = 1;
static float mu_vol = 1.0f;
/* SPEC-AUDIO-017: raylib's pan law plays a centred buffer at 0.5 * 0.5 * (3 - 0.25) = 0.6875; the original plays it at 1. Every volume goes through CENTRE. */
#define CENTRE (1 / 0.6875f)
#define BANK_VOL (0.125f * CENTRE)     /* menu sounds: 1/8 of full scale */
#define MUSIC_VOL (0.243f * CENTRE)    /* menu music: level measured on the original */

static float db_lin(float db) { return powf(10.0f, db / 20.0f); }

int audio_loop_snd_index(int g) { return g >= 0 && g < 7 ? LOOP_SND[g] : -1; }

static void load_music(void) {
    static const char *const MF[3] = { "sfx/preludio.xm", "sfx/Menu.xm", "sfx/Menu.xm" }; char p[512];
    for (int i = 0; i < 3; i++) {
        if (i == 2) {   /* bh2.ews @ 0x402351 [esi+0x82c]==1 -> 0x40e500(12, 31): start Menu.xm at order 12, row 31 */
            size_t len = 0; unsigned char *buf = obh_asset_read(MF[i], &len);
            if (buf) { audio_xm_seek_patch(buf, len, 12, 31); MU[i] = LoadMusicStreamFromMemory(".xm", buf, (int)len); free(buf); }
        } else if (!obh_asset_find(MF[i], p, sizeof p)) {
            MU[i] = LoadMusicStream(p);
        }
        mu_ok[i] = MU[i].frameCount > 0;
        if (mu_ok[i]) SetMusicVolume(MU[i], MUSIC_VOL * mu_vol);
    }
}
static void load_bank(void) {              /* sonidos.dat: SPEC-AUDIO-008 */
    size_t len; unsigned char *buf = obh_asset_read("sfx/sonidos.dat", &len);
    ObhPcm pcm[OBH_SONIDOS_MAX]; int n = 0;
    if (buf && !obh_sonidos_parse(buf, len, pcm, &n))
        for (int i = 0; i < n && i < BANK_MAX; i++) { Wave w = obh_pcm_to_wave(&pcm[i]); if (w.frameCount) { BANK[i] = LoadSoundFromWave(w); SetSoundVolume(BANK[i], BANK_VOL); bank_ok[i] = 1; } UnloadWave(w); }
    free(buf);
}

void audio_init(void) {
    if (!IsAudioDeviceReady()) InitAudioDevice();
    ok = IsAudioDeviceReady();
    if (!ok) { TraceLog(LOG_WARNING, "audio: no device"); return; }
    for (int s = 0; s < S_COUNT; s++) {
        Wave w = obh_wave_load(DEF[s].file);
        if (!w.frameCount) continue;
        for (int g = 0; g < 7; g++) if (LOOP_SND[g] == s && !LP[g].w.frameCount) {   /* keep a private copy for the stream ring */
            LP[g].w = WaveCopy(w); WaveFormat(&LP[g].w, LP[g].w.sampleRate, 16, LP[g].w.channels);
            SetAudioStreamBufferSizeDefault(CHUNK);
            LP[g].st = LoadAudioStream(LP[g].w.sampleRate, 16, LP[g].w.channels);
        }
        V[s][0] = LoadSoundFromWave(w); UnloadWave(w);
        for (int i = 1; i < DEF[s].voices; i++) V[s][i] = LoadSoundAlias(V[s][0]);
        for (int i = 0; i < DEF[s].voices; i++) SetSoundVolume(V[s][i], db_lin(DEF[s].db) * CENTRE);
        NV[s] = DEF[s].voices;
    }
    SetAudioStreamBufferSizeDefault(0);
    load_bank(); load_music();
}

/* Mixed-output recorder (SPEC-DEBUG-090): taps the final mix on the audio thread, 16-bit stereo PCM WAV.
   shortcut: fwrite from the audio callback (no ring); the device rate has no raylib getter, so it is frames / wall time snapped to a standard rate (wrong for a recording under ~0.5 s). */
#include <math.h>
#include <stdio.h>
#include <string.h>
static FILE *rec_f; static unsigned long rec_frames; static double rec_t0;
static void rec_cb(void *buf, unsigned n) {
    const float *f = buf; short o[2048];
    while (n && rec_f) {
        unsigned c = n < 1024 ? n : 1024;
        for (unsigned i = 0; i < c * 2; i++) { float v = f[i] * 32767.f; o[i] = (short)(v > 32767.f ? 32767 : v < -32768.f ? -32768 : v); }
        fwrite(o, 4, c, rec_f); rec_frames += c; f += c * 2; n -= c;
    }
}
int audio_record_start(const char *path) {
    if (!ok || rec_f) return -1;
    rec_f = fopen(path, "wb"); if (!rec_f) return -1;
    unsigned char h[44] = {0}; fwrite(h, 1, 44, rec_f); rec_frames = 0;
    rec_t0 = GetTime(); AttachAudioMixedProcessor(rec_cb); return 0;
}
long audio_record_stop(int *rate) {
    if (!rec_f) return -1;
    DetachAudioMixedProcessor(rec_cb);   /* takes the audio lock: the callback is not running after this */
    static const unsigned STD[] = { 22050, 32000, 44100, 48000, 88200, 96000 };
    double est = rec_frames / (GetTime() - rec_t0 + 1e-9); unsigned r = 44100;
    for (int i = 0; i < 6; i++) if (fabs(STD[i] - est) < fabs((double)r - est)) r = STD[i];
    unsigned long d = rec_frames * 4; unsigned br = r * 4; unsigned short fmt = 1, ch = 2, al = 4, bits = 16; unsigned fl = 16, rl = 36 + (unsigned)d;
    unsigned char h[44]; memcpy(h, "RIFF", 4); memcpy(h + 4, &rl, 4); memcpy(h + 8, "WAVEfmt ", 8); memcpy(h + 16, &fl, 4);
    memcpy(h + 20, &fmt, 2); memcpy(h + 22, &ch, 2); memcpy(h + 24, &r, 4); memcpy(h + 28, &br, 4); memcpy(h + 32, &al, 2); memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4); unsigned dd = (unsigned)d; memcpy(h + 40, &dd, 4);
    fseek(rec_f, 0, SEEK_SET); fwrite(h, 1, 44, rec_f); fclose(rec_f); rec_f = NULL;
    if (rate) *rate = (int)r;
    return (long)rec_frames;
}

void audio_shutdown(void) {
    if (rec_f) audio_record_stop(NULL);
    if (!ok) return;
    for (int s = 0; s < S_COUNT; s++) for (int i = NV[s] - 1; i >= 0; i--) { if (i) UnloadSoundAlias(V[s][i]); else UnloadSound(V[s][0]); }
    for (int g = 0; g < 7; g++) if (LP[g].w.frameCount) { UnloadAudioStream(LP[g].st); UnloadWave(LP[g].w); }
    for (int i = 0; i < BANK_MAX; i++) if (bank_ok[i]) UnloadSound(BANK[i]);
    for (int i = 0; i < 3; i++) if (mu_ok[i]) UnloadMusicStream(MU[i]);
    CloseAudioDevice(); ok = 0;
}

void audio_play(int s) {
    if (!ok || !fx_on || s < 0 || s >= S_COUNT || !NV[s]) return;
    PlaySound(V[s][next[s]]); next[s] = (next[s] + 1) % NV[s];
}
void audio_explosion(float z) { int k = audio_explosion_pick(z); audio_play(k == 0 ? S_EXCLOSE : k == 1 ? S_EXFAR : S_EXMUFFLE); }

void audio_crash(float z) {
    if (!ok || !fx_on || !NV[S_EXBIG]) return;
    SetSoundVolume(V[S_EXBIG][0], db_lin(audio_crash_volume(z) / 100.0f) * CENTRE);
    audio_play(S_EXBIG);
}

static void loop_stop(int g) { if (LP[g].live) { StopAudioStream(LP[g].st); LP[g].live = 0; } }

void audio_loop(int g, float d) {
    if (!ok || g < 0 || g > 6 || !LP[g].w.frameCount) return;
    float gain = fx_on ? audio_loop_gain(g, d) : -1;
    if (gain < 0) { loop_stop(g); return; }
    SetAudioStreamVolume(LP[g].st, gain * CENTRE);
    if (!LP[g].live) { LP[g].live = 1; PlayAudioStream(LP[g].st); }
}

void audio_silence(void) {
    if (!ok) return;
    for (int s = 0; s < S_COUNT; s++) for (int i = 0; i < NV[s]; i++) StopSound(V[s][i]);
    for (int g = 0; g < 7; g++) loop_stop(g);
}

/* P pause (SPEC-AUDIO-013): freeze one-shots and loops in place, resume where they were. Music is not touched (none plays in a run). */
void audio_pause(int on) {
    static int paused;
    if (!ok || on == paused) return;
    paused = on;
    for (int s = 0; s < S_COUNT; s++) for (int i = 0; i < NV[s]; i++) { if (on) PauseSound(V[s][i]); else ResumeSound(V[s][i]); }
    for (int g = 0; g < 7; g++) if (LP[g].live) { if (on) PauseAudioStream(LP[g].st); else ResumeAudioStream(LP[g].st); }
}

void audio_fx(int on) { fx_on = on != 0; if (!fx_on) audio_silence(); }
int  audio_fx_on(void) { return fx_on; }
void audio_master(float v) { if (ok) SetMasterVolume(v < 0 ? 0 : v > 1 ? 1 : v); }

void audio_bank_play(int e) { if (ok && fx_on && e >= 0 && e < BANK_MAX && bank_ok[e]) PlaySound(BANK[e]); }

static void music_apply(void) {
    int want = mu_on ? mu_cur : -1;
    for (int i = 0; i < 3; i++) if (mu_ok[i]) {
        int pl = IsMusicStreamPlaying(MU[i]);
        if (i == want && !pl) PlayMusicStream(MU[i]);
        else if (i != want && pl) StopMusicStream(MU[i]);
    }
}
void audio_music(int t) { mu_cur = t; music_apply(); }
void audio_music_enable(int on) { mu_on = on != 0; music_apply(); }
void audio_music_volume(float v) {
    mu_vol = v < 0 ? 0 : v > 1 ? 1 : v;
    for (int i = 0; i < 3; i++) if (mu_ok[i]) SetMusicVolume(MU[i], MUSIC_VOL * mu_vol);
}

void audio_update(void) {
    if (!ok) return;
    for (int g = 0; g < 7; g++) if (LP[g].live) {
        static unsigned char buf[CHUNK * 4 * 2];       /* 16-bit, up to stereo */
        size_t fr = (size_t)LP[g].w.channels * 2;
        while (IsAudioStreamProcessed(LP[g].st)) {
            audio_loop_fill(LP[g].w.data, LP[g].w.frameCount, &LP[g].pos, buf, CHUNK, fr);
            UpdateAudioStream(LP[g].st, buf, CHUNK);
        }
    }
    for (int i = 0; i < 3; i++) if (mu_ok[i] && IsMusicStreamPlaying(MU[i])) UpdateMusicStream(MU[i]);
}
