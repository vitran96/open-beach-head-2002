/* Audio module (SPEC-AUDIO-001..012): one-shot samples, gapless distance loops, sonidos.dat bank, XM music, option hooks.
   Sound ids S_* live in engine/engine.h (shared with the sim's event code). */
#ifndef OBH_AUDIO_H
#define OBH_AUDIO_H
#include <stddef.h>

void audio_init(void);                           /* opens the device; silent no-op module if there is none */
void audio_shutdown(void);
void audio_update(void);                         /* every frame: refills loop streams and music */
void audio_play(int snd);                        /* one-shot, round-robin voices */
void audio_explosion(float z);
void audio_crash(float z);                       /* ExBig at |z| * -0.15 hundredths dB (SPEC-AUDIO-014) */
void audio_loop(int group, float dist);          /* groups 0..6; dist < 0 = none; gapless while in range */
void audio_silence(void);                        /* stop one-shots and loops */
void audio_pause(int on);                        /* P pause: freeze/resume one-shots and loops */
void audio_fx(int on);                           /* sound-effects option */
int  audio_fx_on(void);
void audio_bank_play(int entry);                 /* sonidos.dat entry (UI sounds), honours the fx option */
void audio_music(int track);                     /* -1 off, 0 intro (preludio.xm), 1 menu unseeked (Menu.xm), 2 menu seeked (12,31) */
void audio_music_enable(int on);                 /* music option */
void audio_music_volume(float v);                /* 0..1 multiplier on menu/intro music volume (fade-out) */
int  audio_record_start(const char *wav);        /* tap the final mix to a 16-bit stereo WAV; -1 when no device/already recording/cannot open */
long audio_record_stop(int *rate);               /* writes the header, returns frames (-1 when not recording) */
void audio_master(float v);                      /* 0..1 */

/* pure helpers (audio_logic.c, unit-tested) */
int   audio_crash_volume(float z);               /* (long)(|z| * -0.15), clamped to -10000 (SPEC-AUDIO-014) */
int   audio_explosion_pick(float z);             /* 0 close, 1 far, 2 muffled (SPEC-AUDIO-004) */
float audio_loop_gain(int group, float dist);    /* linear gain, or -1 when out of range (SPEC-AUDIO-005) */
int   audio_loop_snd_index(int group);           /* index into the loop table: 0..6 -> sample slot kind */
float audio_music_fade(int mode, float elapsed_sec); /* 0 none, 1 play fade (500ms), 2 final card (3000ms) */
int   audio_xm_seek_patch(unsigned char *buf, size_t len, int order, int row); /* patch unused pattern -> Bxx+Dyy jump */
/* copy n frames of looping source into dst, advancing *pos (wraps); frame = bytes per frame. SPEC-AUDIO-006 */
void  audio_loop_fill(const unsigned char *src, size_t frames, size_t *pos, unsigned char *dst, size_t n, size_t frame);
#endif
