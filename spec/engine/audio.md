# Engine: sound events, buffers, volume (FU-7)
- Work package F   - Tier: elephant   - Date: 2026-11-22
- Evidence: `BH2.exe` 0x42AC3C (DirectSound init + loader), 0x424AEF (looping emitter updater), call sites in 0x4051C8 / 0x4154B7. Static (ADR-0008). Sound files: `BH2Game/*.wav` (see `spec/re/fmt-audio.md`).

**SPEC-ENGINE-030 - Sound set (confirmed).** The game loads exactly these samples as **mono 8-bit PCM** (the `.wav` header is skipped; the engine assumes 22050 Hz except where noted): AntiAir, MachineGun, Tank, Truck, Jet, Bomber, Cobra, CH53, C130, Prize, Metalbig, Metalshort, Ricocht1/2/3/4 (11025 Hz), Pistol, Rifle, Missile, CannonClose, CannonFar, ExClose, ExFar, ExMuffle, ExHit, ExBig, Soldead1..4 (11025 Hz). Files must be read by name from the asset dir; the byte counts are fixed in code (a port should read the real `data` chunk instead).
**SPEC-ENGINE-031 - Polyphony (confirmed).** Buffers per sound (round-robin voices; start the next free copy): AntiAir 10, MachineGun 10, Ricocht3 2, Pistol 2, Rifle 4, Missile 2, CannonClose 2, CannonFar 2, ExClose 4, ExFar 4, ExMuffle 6, ExHit 2, all others 1.
**SPEC-ENGINE-032 - Mix (confirmed).** Every sample plays at full volume except Soldead1 and Soldead3 at -15 dB and Soldead2 and Soldead4 at -5 dB. **No pan, no pitch change and no 3D positioning anywhere** (mono output centre-panned). `S` toggles `g->sound_on` and `audio_fx`: when off, `BH2.exe` (`0x4017a4..0x401810`) stops the 7 loop buffers (`0x14..0x1A`) and skips `Play` (`0x43b07c == 0`), and the port calls `audio_silence()` (stopping all 7 loops and one-shots), suppresses `EV_SND_*` in `ev()` (including the `EV_SND_ARMOUR`/`EV_SND_SOLDEAD` `rnd` rolls), and keeps `audio_play`/`audio_loop` silent until re-enabled. Raylib: `SetSoundVolume` = 10^(dB/20), no pan.
**SPEC-ENGINE-033 - Looping emitter loops (confirmed).** Each tick (when sound is on) for each group below, take `d` = the smallest over *active* members of the Chebyshev distance `max(|X|,|Z|)` (units, relative to the player at the origin; Y ignored). If `d` < threshold: set the loop volume to `-atten` dB/100 (DirectSound hundredths-of-dB, so `-d` hundredths = d/100 dB) and start the loop if not playing; otherwise stop it. Tank and truck groups additionally require the unit's state value != 0 (alive/moving).
| Group (slots) | Sample (loop) | Attenuation (hundredths dB) | Threshold d < |
|---|---|---|---|
| TANK 0x25-0x30 | Tank | d | 6501 |
| APC 0x49-0x54 | Truck | d | 6501 |
| JET 0x75-0x84 | Jet | d >> 3 | 30001 |
| BOMBER 0x85-0x8D | Bomber | d >> 2 | 18001 |
| COBRA 0x8E-0x99 | Cobra | d >> 2 | 18001 |
| CH53 0xB2-0xB9 | CH53 | d >> 2 | 18001 |
| C130 0xD2-0xD9 | C130 | d >> 3 | 30001 |
Acceptance: a tank 3000 units away is audible at -30 dB, at 6500 about -65 dB, beyond silent; a jet fades over about 30000 units. (Chebyshev, not Euclidean, is deliberate.)
**SPEC-ENGINE-034 - One-shot events (observed-static, WP-I: every Play call site was enumerated in `BH2.exe` and its sample read off the sound-array slot; slot k of the pointer array at 0x45FB20 is the k-th loader entry).**
Sample table indices (loader order): AntiAir 0-9, MachineGun 10-19, Tank..C130 20-26, Prize 27, Metalbig 28, Metalshort 29, Ricocht1..3 30-33 (**`Ricocht4.wav` is never opened; `0x42AC3C` loads `Ricocht3.wav` into both `32` and `33`**), Pistol 34-35, Rifle 36-39, Missile 40-41, CannonClose 42-43, CannonFar 44-45, ExClose 46-49, ExFar 50-53, ExMuffle 54-59, ExHit 60-61, ExBig 62, Soldead1..4 63-66 (HeliAttack.wav is never loaded).
| Event | Sample (every site plays only while sound is on) |
|---|---|
| Player **twin gun** (default) shot | **AntiAir**, one play per shot, 10-voice rotation |
| Player **AltGun / AltGun2** shot | **MachineGun**, one play per shot, 10-voice rotation (earlier spec had these swapped) |
| Player cannon shot | CannonClose, 2-voice rotation |
| Tank gun shot (slots 0x3D-0x48 only; APC guns are silent) | CannonFar, 2-voice rotation |
| Pistol / Missile / Flare launch | Pistol (2 voices) / Missile (2 voices) / Missile (2 voices) |
| Soldier rifle shot (all four rifle poses) | Rifle on **every** shot, 4-voice rotation (not once per ring wrap: the ring counter only recycles tracer slots) |
| Any **bullet-class hit on the player** (soldier rifle roll, jet / cobra / APC2 gun bullets, shield -1) | armour sample chosen by `rand>>12` (0..7): 0,1 Metalbig; 2,3 Metalshort; 4 Ricocht1; 5 Ricocht2; 6,7 Ricocht3 |
| Shell / rocket / grenade hit on the player (shield -5) | ExHit, 2-voice rotation (screen shake 2.0) |
| Cannon shell (`GK_PSHELL`, `GK_ESHELL`) or player missile (`GK_MISSILE`) hits terrain inside `\|x\|,\|z\| < 15000` | **ExMuffle** unconditionally (`0x417d9e`, `0x41a55d`, no `\|Z\|` distance branch; outside `15000`, silent) |
| Enemy rocket (`GK_EROCKET`) or bomber bomb (`GK_BOMB`) hits terrain inside `\|x\|,\|z\| < 15000` | ExClose (`\|Z\| <= 1000`), ExFar (`1001..3999`), ExMuffle (`>= 4000`) (`0x41c27d..0x41c3ed`, `0x41cd40..0x41ce5a`; enemy bullets and grenades on ground are silent) |
| Instant unit/wreck kills | ExFar regardless of Z (`GU_DEAD_FALL` aircraft emit ExBig on crash impact) |
| Aircraft crash (jet, cobra, CH53, C130) | ExBig |
| Soldier hit by the player | `rand>>12` (0..7): 0 Soldead1, 2 Soldead2, 4 Soldead3, 6 Soldead4; **odd values play nothing (half of the deaths are silent)** |
| Prize pickup (all four kinds) | Prize |
Acceptance: the port plays exactly these samples at these events; `tests/game` checks the event contract (armour pick 0..7 for dmg-1 hits, ExHit for dmg-5, Soldead 1..4 on ~50% of kills, CannonFar per tank shot).

## Open questions
- Bomber / looping engine samples use only the loop emitters; no one-shot Play of Bomber exists.
- ~~Whether looping buffers are paused with the `P` key.~~ Decided 2026-11-24: yes, SPEC-AUDIO-013.
- **SPEC-AUDIO-013** `P` pause freezes every playing one-shot and loop where it is and resumes them from there on the second `P` (`audio_pause`, `src/audio/audio.c`, called each frame from `src/main.c` with `paused && playing`). Esc while paused leaves play and `sfx_silence` stops them. Acceptance: by ear (pause during a tank loop and a shot: silence, then continues); not unit-testable here (no audio device in tests).
