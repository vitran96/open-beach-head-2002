# Audio module (`src/audio`)
Implements playback for the behaviour recovered in `spec/engine/audio.md` (SPEC-ENGINE-030..034). Sample choice per game event stays in `src/engine/events.c`; this module owns devices, voices, loops, the UI sound bank and music.

- SPEC-AUDIO-001 `audio_init` opens the device if needed; with no device every call is a silent no-op.
- SPEC-AUDIO-002 One-shot samples have a fixed voice count (table in `audio.c`, from SPEC-ENGINE-031); `audio_play` round-robins voices (aliases share the data).
- SPEC-AUDIO-003 Per-sample trim in dB (Soldead variants) is applied as sound volume.
- SPEC-AUDIO-004 `audio_explosion(z)` picks close (|z| < 1001), far (< 4000), muffled otherwise.
- SPEC-AUDIO-005 Distance loops (tank, apc, jet, bomber, cobra, ch53, c130): gain = 10^(-(d >> shift)/100/20), silent and stopped at or beyond the group's limit or d < 0 (SPEC-ENGINE-033).
- SPEC-AUDIO-006 Loops are gapless: each loop owns an AudioStream fed from a private 16-bit copy of the wave in a ring (`audio_loop_fill`); `audio_update` must run every frame (main loop and UI frames do).
- SPEC-AUDIO-007 `audio_fx(0)` (effects option, in-game S key) stops everything and ignores further plays and loops; `audio_fx_on` reads it back.
- SPEC-AUDIO-008 `sonidos.dat` is parsed once into up to five sounds; `audio_bank_play(entry)` plays one (UI click/back/play use entries 0/1/2, a guess, SPEC-UI-051).
- SPEC-AUDIO-009 Music: `audio_music(0)` = `sfx/preludio.xm` (intro), `1` = `sfx/Menu.xm`, `-1` = none; `audio_music_enable` is the Music option. Streams are stepped by `audio_update`.
- SPEC-AUDIO-010 `audio_master(v)` sets master volume 0..1 (hook for a future volume option; no UI uses it yet).
- SPEC-AUDIO-011 `engine.h` `sfx_*` stay as thin wrappers over `audio_*` so the sim/event code is unchanged.
- SPEC-AUDIO-012 Tests: `tests/audio` (ctest `audio_logic`) covers explosion pick, loop gain/limits and ring wrap.

Open: sample picks that are guesses are listed in KNOWN-GAPS; XM playback quality via raylib's jar_xm not compared with the original.
