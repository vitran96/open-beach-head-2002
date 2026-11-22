/* Sound: SPEC-ENGINE-030..034. Mono centre-panned, no pitch; per-sample polyphony; distance loops. */
#include "engine.h"
#include "tune.h"
#include "obh/assets_rl.h"
#include <math.h>
#include <stdlib.h>
#include <raylib.h>

static const struct { const char *file; int voices; float db; } DEF[S_COUNT] = {
    [S_ANTIAIR] = { "AntiAir.wav", 10, 0 }, [S_MACHINEGUN] = { "MachineGun.wav", 10, 0 }, [S_TANK] = { "Tank.wav", 1, 0 },
    [S_TRUCK] = { "Truck.wav", 1, 0 }, [S_JET] = { "Jet.wav", 1, 0 }, [S_BOMBER] = { "Bomber.wav", 1, 0 },
    [S_COBRA] = { "Cobra.wav", 1, 0 }, [S_CH53] = { "CH53.wav", 1, 0 }, [S_C130] = { "C130.wav", 1, 0 },
    [S_PRIZE] = { "Prize.wav", 1, 0 }, [S_METALBIG] = { "Metalbig.wav", 1, 0 }, [S_METALSHORT] = { "Metalshort.wav", 1, 0 },
    [S_RICOCHT1] = { "Ricocht1.wav", 1, 0 }, [S_RICOCHT2] = { "Ricocht2.wav", 1, 0 }, [S_RICOCHT3] = { "Ricocht3.wav", 1, 0 }, [S_RICOCHT4] = { "Ricocht4.wav", 1, 0 },
    [S_PISTOL] = { "Pistol.wav", 2, 0 }, [S_RIFLE] = { "Rifle.wav", 4, 0 }, [S_MISSILE] = { "Missile.wav", 2, 0 },
    [S_CANNONCLOSE] = { "CannonClose.wav", 2, 0 }, [S_CANNONFAR] = { "CannonFar.wav", 2, 0 },
    [S_EXCLOSE] = { "ExClose.wav", 4, 0 }, [S_EXFAR] = { "ExFar.wav", 4, 0 }, [S_EXMUFFLE] = { "ExMuffle.wav", 6, 0 },
    [S_EXHIT] = { "ExHit.wav", 2, 0 }, [S_EXBIG] = { "ExBig.wav", 1, 0 },
    [S_SOLDEAD1] = { "Soldead1.wav", 1, -15 }, [S_SOLDEAD2] = { "Soldead2.wav", 1, -5 },
    [S_SOLDEAD3] = { "Soldead3.wav", 1, -15 }, [S_SOLDEAD4] = { "Soldead4.wav", 1, -5 },
};
static const struct { int snd, shift, limit; } LOOP[7] = {   /* SPEC-ENGINE-033: atten = d >> shift hundredths dB */
    { S_TANK, 0, 6501 }, { S_TRUCK, 0, 6501 }, { S_JET, 3, 30001 }, { S_BOMBER, 2, 18001 },
    { S_COBRA, 2, 18001 }, { S_CH53, 2, 18001 }, { S_C130, 3, 30001 } };

static Sound V[S_COUNT][10];
static int NV[S_COUNT], next[S_COUNT], on = 1, ok;

static float db_lin(float db) { return powf(10.0f, db / 20.0f); }

void sfx_init(void) {
    InitAudioDevice();
    ok = IsAudioDeviceReady();
    if (!ok) { TraceLog(LOG_WARNING, "sfx: no audio device"); return; }
    for (int s = 0; s < S_COUNT; s++) {
        Wave w = obh_wave_load(DEF[s].file);
        if (!w.frameCount) continue;
        V[s][0] = LoadSoundFromWave(w); UnloadWave(w);
        for (int i = 1; i < DEF[s].voices; i++) V[s][i] = LoadSoundAlias(V[s][0]);
        for (int i = 0; i < DEF[s].voices; i++) SetSoundVolume(V[s][i], db_lin(DEF[s].db));
        NV[s] = DEF[s].voices;
    }
}

void sfx_shutdown(void) {
    if (!ok) return;
    for (int s = 0; s < S_COUNT; s++) for (int i = NV[s] - 1; i >= 0; i--) { if (i) UnloadSoundAlias(V[s][i]); else UnloadSound(V[s][0]); }
    CloseAudioDevice(); ok = 0;
}

void sfx_play(int s) {
    if (!ok || !on || s < 0 || s >= S_COUNT || !NV[s]) return;
    PlaySound(V[s][next[s]]); next[s] = (next[s] + 1) % NV[s];
}
void sfx_explosion(float z) { z = fabsf(z); sfx_play(z < 1001 ? S_EXCLOSE : z < 4000 ? S_EXFAR : S_EXMUFFLE); }
void sfx_toggle(void) { on = !on; if (!on) sfx_silence(); }
int sfx_on(void) { return on; }

void sfx_loop(int g, float d) {
    if (!ok || g < 0 || g > 6 || !NV[LOOP[g].snd]) return;
    Sound s = V[LOOP[g].snd][0];
    if (on && d >= 0 && d < LOOP[g].limit) {
        SetSoundVolume(s, db_lin(-((int)d >> LOOP[g].shift) / 100.0f));
        if (!IsSoundPlaying(s)) PlaySound(s);               /* retrigger = loop (gap of one frame) */
    } else if (IsSoundPlaying(s)) StopSound(s);
}

void sfx_silence(void) {
    if (!ok) return;
    for (int s = 0; s < S_COUNT; s++) for (int i = 0; i < NV[s]; i++) StopSound(V[s][i]);
}
