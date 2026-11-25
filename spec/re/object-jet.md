# Object Dossier: Jet & Bomber (`BH2.exe`)
- Card: RD-23   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8` (`0x40AAA5..` last entry `0x40BDF2`; `0x40C782..` last entry `0x40CA80`), `0x4050F1`, `0x4154B7`, `0x423D9D`, `0x424AEF`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## 1. Jet (`0x75..0x84`)
- **Spawn & Threat:** `Object JET` in `Level_NN`, activated by `0x4050F1`; adds `+10.0` to `enemy_remaining`.
- **States (`jet_state_0..0x10`, `0x40AAA5..`):**
  - `1..8`: inbound flight, banking turns (`0.08/0.92` smoothing on roll/pitch rates), turns back at `|x| > 25000` or `|z| > 25000` (`state 3`).
  - `9..0xB`: `state 9` has a branch `rand < 0x2000 && ammo (+0x6C) != 0 -> 10 -> 0xB` (`cmd = 2` every 4 ticks while decrementing `ammo`), **but** `+0x6C` is never written for Jets in `0x4051C8` (unlike APC2/3), so Jets do not drop ordnance unless `+0x6C` is set externally.
  - `0xC..0xD`: gun-attack pass; `0xC` dives/aims at `(0, 800, 0)` until `|pitch err| < 0.5`; `0xD` fires gun (`cmd = 1`) every 2nd tick (`(timer & 1) == 0`), pulling up at `< 6000` or `Y < 1800 -> 0xE`.
  - `0xE`: pull-up state (`pitch > 15.0` stops pitch rate; `Y > 2200.0` returns to `7`).
  - `0xF..0x10`: spiral crash; `0xF` sets random rates and enters `0x10`; `0x10` spawns `0x447D40` smoke with `(rand>>8)-64` (`-64..+63`) in X/Z and `(rand>>9)-32` (`-32..+31`) in Y, and at `Y < terrain + 100.0` calls `spawn_unit_shatter_20` (`0x4237F2`), deals `-5` `player_shield` if `|x| < 300 && |z| < 300`, `-10.0` `enemy_remaining`, increments `0x447900`, and plays `ExBig.wav` (`0x45FC18`).
- **Health / Damage (`0x4154B7`):** `4` HP initial, `ShapeData` **shape `2`** (2 parts, `< 670.0` bullet gate). Part `2` = `-1` HP, part `1` = `-2` HP (at `HP <= 0` enters crash `0xF`); part `0`, cannon shells, and missiles = instant shatter (`0x4232FA`, `-10.0` `enemy_remaining`, `ExFar.wav`).
- **Attack (`0x4154B7`):** `cmd == 1` fires bullet in `0x462260` (`-800.0 * Col 2` = `+800.0` forward, `-50.0 * Col 1` down, speed `500.0`, `-32..+31` aim jitter); `cmd == 2` drops bomb into `0x1F0..0x207` (24 slots, alternating `±40.0` lateral, no flame/smoke trail); `cmd == 3` triggers soldier-fire panic.
- **Sound:** Continuous `Jet.wav` (`0x45FB78`) when `max(|x|,|z|) < 30001`, volume `-(d >> 3)`.

## 2. Bomber (`0x85..0x8D`)
- **Spawn & Threat:** `Object BOMBER` in `Level_NN` or key `B` 9-slot raid (`65000 + 4*rand` out). **Counts `0.0` toward `enemy_remaining`**.
- **States (`bomber_state_0..5`, `0x40C782..`):** Flies across map, releases 4-bomb cadence (`T = 32, 24, 16, 8`, `cmd = 2` -> `0x1F0..0x207` ballistic bombs).
- **Health / Damage (`0x4154B7`):** `ShapeData` **shape `3`** (2 parts; `< 1100.0` bullet gate, `< 640.0` cannon gate); any hit sets `state = 0`, calls `0x4232FA`, plays `ExFar.wav` (`0x45FBE8`), does not change `enemy_remaining`.
- **Sound:** Continuous `Bomber.wav` (`0x45FB7C`) when `max(|x|,|z|) < 18001`, volume `-(d >> 2)`.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D2 spawn order alt, speed, lateral, distance, side; position by rotation `x = sin*dist + cos*lat`, `z = cos*dist - sin*lat` (`0x40AABD`); bomber rolls lateral before distance (`0x40C79A`); D7 turn-back after the move in the tail, 3 rolls incl. turn sign `rand > 0x4000` (`0x40C48C`), state 3 zeroes only the target rate, state 4 strict `< 25000` (`0x40B29E`).
- **Ported 2026-11-26 (wave 2a):** D2 air ring order and spawn-tick tail only, D7 turn-back after the move with held sign, strict `<25000` return; first lockstep divergences after that: seed 2 level without `Aggression` line (raw defaults 1/3/3/3, window off, we add 500), seeds 1/3/4/5 terrain probe (0x40C595: below Y 2240, look 4000 ahead, `8*cell + 200 > Y` -> state 14) vs our `gh+500` clamp. See `out/verify/wave2a.md`.
