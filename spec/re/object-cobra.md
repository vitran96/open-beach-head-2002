# Object Dossier: Cobra (`BH2.exe`)
- Card: RD-24   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8` (`0x40CDDB..` last entry `0x40E15E`), `0x4050F1`, `0x4154B7`, `0x423D9D`, `0x424AEF`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## Aspects
- **Spawn & Threat:** `Object COBRA` in `Level_NN` (`0x8E..0x99`, 12 slots; rotor/turret children `+0x0C`/`+0x18`), activated by `0x4050F1`; adds `+10.0` to `enemy_remaining`.
- **States (`cobra_state_0..0xF`, `0x40CDDB..`):**
  - `0..9`: inbound approach and passes; `state 2` turns back (`state 3`) at `|x| > 20000` or `|z| > 20000`.
  - `0xA`: **rocket volley pass** (`timer = 34`, `cmd = 2` at `T = 32, 24, 16, 8`) until `timer == 0 -> state 2`.
  - `0xB`: turns toward player by `0.0625 * delta` while `0.5 <= |delta| < 32.0` (turns at `±2.0` for `|delta| >= 32.0`); snaps yaw and enters `0xC` only when `|delta| < 0.5`, with timer `((int)rand >> 9) + 60` (**60..123 ticks**).
  - `0xC`: waits timer (does not fire), then picks random hover target `(rand >> 7) - 128, (rand >> 7) + 672, (rand >> 7) - 128`, sets timer `(rand >> 10) + 16`, enters `0xD`.
  - `0xD`: hovers and fires gun (`(timer & 3) == 0` sets `cmd = 1`), then climbs/returns (`state 8`).
  - `0xE..0xF`: spin-out crash (`0xF` spawns smoke in `0x447D40` with `-64..+63` X/Z jitter and `-32..+31` Y jitter `(rand>>9)-32`, slows rotor, falls with `vy -= 1.0/tick`), explodes on terrain (`y < terrain + 200.0`), calls `spawn_unit_shatter_20` (`0x4237F2`), deals `-5` `player_shield` if `|x| < 300 && |z| < 300`, `-10.0` `enemy_remaining`, plays `ExBig.wav` (`0x45FC18`).
- **Movement:** `0.05/0.95` smoothing on turn/pitch rates; when speed `< 30.0` applies 4-axis sinusoidal hover wobble.
- **Health / Damage (`0x4154B7`):** `8` HP, `ShapeData` **shape `4`** (`< 590.0`, bullet `Y >= 750.0`). Part `2` = `-1` HP, part `1` = `-2` HP (`<= 0` enters crash `0xE`); part `0`, cannon shells, and missiles = instant shatter (`0x4232FA`), `-10.0` `enemy_remaining`, `ExFar.wav`.
- **Attack (`0x4154B7`):**
  - `cmd == 1`: spawns bullet in `0x462260` (`-600.0 * Col 2` plus the `-1.0 * Col 2` term at `0x421438..0x42156c` = `+601.0` forward (SPEC-GAME-126), `-190.0 * Col 1` down, speed `500.0`, `-64..+63` aim jitter).
  - `cmd == 2`: spawns rocket into **12-slot ring `0x1E0..0x1EB`** (`hp = 100`, speed `280.0`), alternating left/right pod (`±105.0 * Col 0` lateral, `-165.0 * Col 1` local down).
- **Sound:** Continuous `Cobra.wav` (`0x45FB80`) when `max(|x|,|z|) < 18001`, volume `-(d >> 2)`.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D2 spawn order alt `1500+(rand>>5)`, lateral, distance, side (word `0x476C38`), rotation formula (`0x40CE1F`); D3 hover wobble below speed 30 from 4 global phases (+4.1/6.0/9.5/12.2 deg per tick), `k = 1/(speed+1)`: roll (s2+s3)2k, pitch (s0+s1+s2)1.5k, y (s0+s1)2k, x (s0+s2)2k, z (s1+s2)2k (`0x40E81F`).
- **Ported 2026-11-26 (wave 2a):** D2 spawn order and D3 wobble (SPEC-GAME-088/089); the invented `sin(tick*0.1)` is removed.
