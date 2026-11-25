# Object Dossier: Soldier (`BH2.exe`)
- Card: RD-22   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8`, `0x4154B7`, `0x424897`, `0x423D9D`, `0x40327F`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## Aspects
- **Slot ranges:** Soldiers `0x166..0x1C5` (96 slots); paratrooper carriers `0x126..0x165` (64 slots).
- **Spawn:** Released by `APC1..3`, `CH53` (6 soldiers), or `C130` paratrooper carriers (`0x126..0x165`, falling at `10.0`/tick and landing into `state 2`). Each soldier counts `1.0` toward `enemy_remaining`.
- **States (`0x4051C8`):**
  - `1`: parachuting (carried by `0x126..0x165`); transitions to ground `state 2` on landing.
  - `0x14` (20): walks toward player at speed **`4.0`**; when distance `>= 700.0` and frame `== 0x58`, randomly transitions to `0x15` (**Aim A** -> strafe `0x17` or run `0x19`), `0x16` (**Aim B** -> strafe `0x18` or run `0x1A`), `0x1D` (**standing** fire, frames `125..137`), `0x20` (**crouching** fire, frames `118..124`), or `0x23` (grenade throw).
  - `0x1E`, `0x21`, `0x26`, `0x28`: rifle fire states; at timer `== 15` (`0xF`), spawns muzzle flash in `0x477740[8..15]` (`0.3 x 0.3` at `y + 80` or `+100`; `0x21` increments `0x447850` instead of `muzzle_ring_cursor_8_to_15`), plays `Rifle.wav` (`0x45FBB0`, 4-buffer array), and if `rand > 24000` (`~26.8%` hit roll) deals `-1` `player_shield` + random impact sound (`Metalbig`/`Metalshort`/`Ricocht1..3`).
  - `0x23`, `0x29`: grenade throw; at frame `0x6B`, launches grenade into `pool_grenades_8x40B` (`0x462EE0`, 8 slots) from `y + 120` at speed **`40.0`** (`state 0x23`) or **`20.0 + (rand >> 11)` = `20.0..35.0`** (`state 0x29`).
  - `0x32..0x4A`: death animations; blast-reaction chains `0x34, 0x37, 0x3A` subtract `1.0` in `0x4051C8`, while gunshot deaths (`0x3C..0x42`) and blast-throw deaths (`0x46..0x4A`) subtract `1.0` in `0x4154B7`.
- **Health / Damage:**
  - **Ground (`state > 1 && state < 0x2A`)**: hit by `bullet_vs_soldier_ray_test` (`0x424897`) -> `state 0x3C`, `-1.0` `enemy_remaining`, spawns blood (`0x478F80`, `Animated 5`, 10 frames) + `Soldead1..4.wav` (even rolls `0,2,4,6` play, odd rolls silent = 50%).
  - **Parachutist (`state == 1`)**: `0x424897` skips `state == 1`; bullets and cannon shells test the carrier slot (`0x126..0x165`) via `segment_vs_shape_hit_test(slot, 7, ...)` (`0x4154B7`), subtracting `1.0` `enemy_remaining`.
- **Render:** `entity_set_mesh_color` sets `0xD7D7D7` (day) or `0x282828` (night) via `0x40327F`.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** paratroopers from the C130 get no offset rolls (local (0,-300,0) under the carrier, state 1, `0x40A164`); ground soldiers (state >= 0x11) sit at `8 * nearest cell`, no interpolation (`0x41403F`).
