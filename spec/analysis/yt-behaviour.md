# Object behaviour seen in the playthrough videos (first pass)
- Card: YT-04..YT-09 (partial)   - Author tier: goldfish x4, consolidated by the caller   - Date: 2026-11-24
- Sources: local playthrough videos (ADR-0023: never committed), per-frame scans (`scripts/yt/scan.mjs`), level segments (`scripts/yt/segments.mjs`). Evidence pointers `Yxx t=` are file id (local inventory) and seconds. Ticks = seconds x 32 (`yt-tick-rate.md`).
- Status: first pass. Timing, HUD numbers and events are solid; speeds, distances, fire periods and animation lengths are NOT measured (see "Not measurable from these videos").

## Method and its limits
Videos are 24..30 fps (Y01, Y02 24 fps, Y03 25 fps), 800x600 stretched to about 1280x718, mouse aim moves the camera all the time, objects are 15..90 px. The HUD is the reliable instrument: the SHIELD bar (full = about 159 px) and the ENEMY bar (full = about 160 px) are read per frame from a fixed crop, so damage taken and enemy weight removed are measurable. Shots 3 ticks apart (about 2.8 frames) and effects shorter than 3 frames are not.

## Confirmed by the videos (match our spec/port)
| Item | Observation | Evidence | Spec |
|---|---|---|---|
| Kill weights on the ENEMY bar | one APC1 kill removes 26 px of a 38-unit bar = 6 units; APC2/APC3 about 10..11 units (17..20 px of 92); cobra 10 units (42 px of 38); tank about 10 (16..17 px of 92) | Y01 t=47.2, 40.8, 51.9; Y01 L4 t=270.9..283.5 | SPEC-GAME-008, behaviour-damage.md section 2 |
| ENEMY total per level | L1 38, L4 92, L11 24 are consistent with the bar steps above | same | `levels.tsv`; test `video-expectations.test.mjs` |
| Shell damage to the player | SHIELD steps of 8 px (about 5 points) while a tank/cobra fires; smaller 2..3 px steps (about 1..2 points) from rifles | Y03 L10 t=45.8, 46.4, 48.0; Y01 t=39.9, 64.0 | player damage 5 per shell, rifle 1 |
| Level end banner | 150-tick banner, 4.63..4.72 s, median 4.667 s (42 runs) | `yt-tick-rate.md` | SPEC-GAME-049; test `video-expectations.test.mjs` |
| Level 1 flow | first APC1 on screen about 14 s (448 ticks) after level start, killed about 4 s later; soldiers appear at about 31 s into the level from the right-hand APC | Y01 t=43.2, 47.2, 60.2 | spawning.md, SPEC-GAME-080 (timing only) |
| APC death | fireball with flying parts, about 0.4..0.5 s to full blast | Y01 t=46.8..47.2, 56.8..57.0 | SPEC-ENGINE-040 (ExplodeA 32 frames = 1 s: consistent if the fireball peaks early) |
| Aircraft passes | Level_05 jets return again and again over 106 s (about 12 sightings, each visible 2..4 s); one jet exploded in the air | Y01 t=360..466, 411.5 | SPEC-GAME-053 turn-around and return |
| C130 drop | Level_24 C130 drops crates and parachuting soldiers around the player | Y05 t=590..610 | SPEC-GAME-028, 082 |
| Gun counter shows the selected weapon | AMMO is green bullets or a red shell/missile bar, depending on the weapon | Y01 t=36..68 | SPEC-ENGINE-064 |

## New or contradicting (open; added to KNOWN-GAPS rows 37..40)
1. **ENEMY bar on a CH53 level moves in 25 steps of about 1 unit** (L11, four CH53, total 24; Y03 t=181.6..250.4), not in steps of 6. Hypothesis (unproven): each soldier a CH53 carries weighs 1 and the six per helicopter make its 6. Check in the original's code (weight added per soldier vs per CH53).
2. **Bullet AMMO moves in steps of 10..12 about every 2 s** (396 to 384, 374, 364 on Level 1) and did not change during a 3-s burst. Our port decrements per shot. Cause unknown (clip refill? display rounding?). Needs the trace.
3. **No muzzle flash visible at 30 fps** in 18 consecutive frames while firing the Level 1 gun (a spark at the aim point and a four-part crosshair are visible). SPEC-ENGINE-072 gives a 5-tick flash (156 ms at 32/s). Either the flash is smaller than assumed or too short for these frames.
4. **Smoke-trailed projectiles near the player on the night Level_24** (Y05 t=523..545) where the spec says jets never fire ordnance. Could be flak or a jet weapon; attribution unproven.
5. **Dotted white tracer-like stream from jets** toward the player (Y01 t=461.6; Y05 t=525..545).
6. **CH53 not seen in 98 s of the night Level_11** (Y03) and no ramp, soldier grenade or soldier death pose seen in any close-up.
7. **Shield loss of about 9 points in one sample** (Y01 L4 t=266.3) has no single source in the spec (two hits within one sample is likely).

## Not measurable from these videos (move to the trace probe, `spec/ROADMAP-FIDELITY.md`)
Speeds and stop distances of tank, APC, jet, cobra and soldiers; ramp angle and direction; exit queue spacing; strafe and run; grenade flight and landing; shell, rocket and missile speed; fire periods of guns and enemies; cannon reload (rec2 1.0..1.1 s vs 30 ticks = 0.94 s at 32/s stays open); flash length; rotor rate; altitudes; delay units (first jet 2 s after start for delay 20, first cobra +10 s for delay 10: consistent with ticks plus travel time, not proven). Reason: moving camera, no scale reference, objects 15..90 px, 30 fps.

## Test expectations
| Expectation | Scenario (control channel) | Expected | Status |
|---|---|---|---|
| ENEMY totals | level 1 / 4 / 11, `state` | 38 / 92 / 24 | test written, passes |
| Banner length | level 1, `kill_level`, `events` | level_start 150 +-1 ticks after level_won | test written, passes |
| Kill weights | level 1, spawn + `kill_next` per kind, `enemy` delta | APC1 6, APC2/3 11, cobra 10, tank 10 | not written: spawn does not raise ENEMY (SPEC-DEBUG-007 note), needs a level start with that kind; do with the trace |
| Shell damage | debug room, spawn tank in range, wait for a hit event, `shield` delta | 5 per shell | not written: needs the hit event (open: no `snd_hitplayer` pairing seen in state) |
| Native-rate checks (flash, fire period, ramp) | trace probe vs port | per card FT-2x | after the probe (FT-03) |
