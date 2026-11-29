# Audio module (`src/audio`)
Implements playback for the behaviour recovered in `spec/engine/audio.md` (SPEC-ENGINE-030..034). Sample choice per game event stays in `src/engine/events.c`; this module owns devices, voices, loops, the UI sound bank and music.

- SPEC-AUDIO-001 `audio_init` opens the device if needed; with no device every call is a silent no-op.
- SPEC-AUDIO-002 One-shot samples have a fixed voice count (table in `audio.c`, from SPEC-ENGINE-031); `audio_play` round-robins voices (aliases share the data).
- SPEC-AUDIO-003 Per-sample trim in dB (Soldead variants) is applied as sound volume.
- SPEC-AUDIO-004 `audio_explosion(z)` picks close (|z| < 1001), far (< 4000), muffled otherwise.
- SPEC-AUDIO-005 Distance loops (tank, apc, jet, bomber, cobra, ch53, c130): gain = 10^(-(d >> shift)/100/20), silent and stopped at or beyond the group's limit or d < 0 (SPEC-ENGINE-033).
- SPEC-AUDIO-006 Loops are gapless: each loop owns an AudioStream fed from a private 16-bit copy of the wave in a ring (`audio_loop_fill`); `audio_update` must run every frame (main loop and UI frames do).
- SPEC-AUDIO-007 `audio_fx(0)` (effects option, in-game S key) stops everything and ignores further plays and loops; `audio_fx_on` reads it back.
- SPEC-AUDIO-008 `sonidos.dat` is parsed once into up to five sounds; `audio_bank_play(entry)` plays one (the menu plays entries 0, 2 and 3 only, SPEC-UI-051).
- SPEC-AUDIO-009 Music: `audio_music(0)` = `sfx/preludio.xm` (intro/title), `1` = `sfx/Menu.xm` from `(0, 0)` (every front-end screen except intro/title before any run), `2` = `sfx/Menu.xm` seeked to `(12, 31)` (the front-end after a run: `bh2.ews @ 0x402351` tests `[esi+0x82c] == 1` once at Run entry, true only for a launch without `"intro"`; a title button never seeks), `-1` = none; `audio_music_enable` is the Music option; `audio_music_volume(v)` scales the stream volume in `[0, 1]` (base `0.6f`). When seeked (`track 2`), `Menu.xm` starts at order `12`, row `31` (`bh2.ews @ 0x4023cf -> 0x40e500(12, 31) -> 0x4170f0`, patched in memory via an unused pattern `B0C + D31` by `audio_xm_seek_patch` because raylib `SeekMusicStream` is a no-op on `MUSIC_MODULE_XM`), playing orders `12..31` and looping `20..31` via `Menu.xm`'s `B14` at order `31` row `63`. `audio_music_fade(mode, elapsed_sec)` computes the linear fade multiplier from `bh2.ews`: mode `1` (`0x4038c2..0x403929`, play fade `500 ms`) `(64 - ms / 10) / 64.0f`, mode `2` (`0x40392e..0x4039bb`, `US_FINAL` `3000 ms`) `(64 - ms / 50) / 64.0f`. Streams are stepped by `audio_update`.
- SPEC-AUDIO-010 `audio_master(v)` sets master volume 0..1 (hook for a future volume option; no UI uses it yet).
- SPEC-AUDIO-011 `engine.h` `sfx_*` stay as thin wrappers over `audio_*` so the sim/event code is unchanged.
- SPEC-AUDIO-012 Tests: `tests/audio` (ctest `audio_logic`) covers explosion pick, loop gain/limits, ring wrap, `audio_music_fade`, `audio_xm_seek_patch`, and rendering rows of a patched XM through raylib's `LoadMusicStreamFromMemory` / `UpdateMusicStream` to verify the jump to `(order 12, row 31)`.

Open: sample picks that are guesses are listed in KNOWN-GAPS; XM playback quality via raylib's jar_xm not compared with the original.
