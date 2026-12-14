# Object Dossier: C130, Drops, Crates & Paratroopers (`BH2.exe`)
- Card: RD-26   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8` (`0x409452..` last entry `0x40A392`), `0x429201`, `0x4154B7`, `0x423D9D`, `0x424AEF`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## Aspects
- **Slot ranges:** `C130` `0xD2..0xD9` (8 slots); paratrooper carriers `0x126..0x165` (64 slots); crates `0x1C6..0x1D5` (`0x1C6..0x1C9` hdrop, `0x1CA..0x1CD` adrop, `0x1CE..0x1D1` pdrop, `0x1D2..0x1D5` mdrop ring; no cap on drops, each kind has a ring of 4 slots and a new drop overwrites the oldest, `BH2.exe @ 0x40A059..0x40A13A, 0x409E0D`; `BH2.exe @ 0x4161a3..0x4161f2` & `0x418803..0x41884f`: `cmp [ebp-0x7c], 0x1d5; jge` skips `+2` missiles, `countdown = 150` (`0x447d24`), AND `Prize.wav` (`0x45fb8c`); slot mapping `likely`). Crates despawn immediately on ground contact (`0x410b51`), and no ground enemy interacts with crates (`0x1c6..0x1d5`) or caps.
- **Spawn & Level Grammar (`0x429201`):**
  - `Object C130` configures `c130_drop_records_8x15B[slot - 0xD2]` (`0x478F00`, 15B stride): `passes`, `troops1`, `troops2`, `alternate`, `far`, and drop types:
    - `hdrop`: Health crate (`0x1C6..0x1C9`) -> **`+15` `player_shield`** (capped at 100).
    - `adrop`: Ammo crate (`0x1CA..0x1CD`) -> **`+50` `ammo_bullets`** (capped at 500).
    - `pdrop`: Cannon shells crate (`0x1CE..0x1D1`) -> **`+4` `ammo_shells`** (capped at 20).
    - `mdrop`: Missiles crate (`0x1D2..0x1D4` pay out `+2` `ammo_missiles` capped at 20, `countdown = 150`, and `Prize.wav`; `0x1D5` skips all three via `cmp [ebp-0x7c], 0x1d5; jge` at `0x4161ac`/`0x41880c`).
  - `enemy_remaining` adds `troops1 + troops2` on load.
- **States (`c130_state_0..6`, `0x409452..`):** Flies across the drop zone, spawns paratrooper carriers (`0x126..0x165`) and/or supply crates (`0x1C6..0x1D5`) on each pass (`passes`), then exits. `state 5 -> 6` handles crash (`terrain + 100.0`, `spawn_unit_shatter_20` `0x4237F2`, `-troops`, `ExBig.wav`).
- **Health / Damage (`0x4154B7`):**
  - Tested via `ShapeData` **shape `6`** (`< 1270.0` bullet gate).
  - Bullet part `2` = `-1` HP, part `1` = `-2` HP (`<= 0` enters crash `state 5`); bullet part `0` and cannon shells clear 4 engine/propeller children (`+8/+0x10/+0x18/+0x20`) and subtract remaining `troops1 + troops2` (missiles `< 300` sphere also clear C130 `active`).
- **Crates & Paratroopers (`0x4154B7`):**
  - Both player bullets (`0x4161a3..0x4161f2`) and cannon shells (`0x418803..0x41884f`) collect crates by hitting the **parachute carrier (`0x126..0x165`)** via `segment_vs_shape_hit_test(carrier, 7, ...)` (`Parachute` shape `7`) and play `Prize.wav` (`0x45FB8C`) and set `countdown = 150` (`0x447d24`) on every valid crate pickup (`0x1C6..0x1D4`; `0x1D5` skips `+2` missiles, `countdown = 150`, and `Prize.wav`). Crates despawn immediately on ground contact (`0x410b51`), and no ground enemy interacts with crates (`0x1c6..0x1d5`) or caps.
  - Carrier hits on hanging soldiers subtract `1.0` `enemy_remaining` (bullets also spawn blood `0x478F80`).
- **Sound:** Continuous `C130.wav` (`0x45FB88`) when `max(|x|,|z|) < 30001`, volume `-(d >> 3)`.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D5 box test before the move, strict `< 5000/9000`, sets timer 1; drop next tick when `timer <= 0 && d > 800`, then every 8; one rand per drop (`rand>>12`, min 4), fallback troops, h, a, p, m; soldier at carrier-local (0,-300,0), no jitter rolls (`0x409809..0x40A296`).
- **Ported wave 2b (2026-11-26, `SPEC-GAME-093`):** pre-move strict box test, arm with timer 1, first drop one tick later then every 8, one roll per drop, fallback troops/h/a/p/m, all-empty -> troops2 to troops1 and state 4, trooper at (0,-300,0) without rolls; lockstep c130 seeds 1..3 300/300 and squad rng 300/300. Confidence: confirmed.
