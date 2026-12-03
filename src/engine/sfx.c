/* Thin wrappers: the sound code lives in src/audio (SPEC-AUDIO-001..012). */
#include "engine.h"
#include "audio/audio.h"

void sfx_init(void) { audio_init(); }
void sfx_shutdown(void) { audio_shutdown(); }
void sfx_play(int s) { audio_play(s); }
void sfx_explosion(float z) { audio_explosion(z); }
void sfx_crash(float z) { audio_crash(z); }
void sfx_toggle(void) { audio_fx(!audio_fx_on()); }
int sfx_on(void) { return audio_fx_on(); }
void sfx_loop(int g, float d) { audio_loop(g, d); }
void sfx_silence(void) { audio_silence(); }
