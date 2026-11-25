# Object Dossier: CH53 (`BH2.exe`)
- Card: RD-25   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8` (`0x40ECF8..` last entry `0x40FF43`), `0x4050F1`, `0x4154B7`, `0x423D9D`, `0x424AEF`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## Aspects
- **Slot range:** Body `0xB2..0xB9` (8 slots); children: `+0x08` (`Ramp` `0xBA..0xC1`), `+0x10` (`Rotor`), `+0x18` (`Prop`).
- **Spawn & Threat:** `Object CH53` in `Level_NN`, activated by `0x4050F1`; adds **+6.0** to `enemy_remaining`.
- **States (`ch53_state_0..0xE`, `0x40ECF8..`):**
  - `0..5`: inbound flight toward landing zone.
  - `6`: descends to `terrain + 338` and enters `7` (ramp still closed).
  - `7`: opens `Ramp` (`+2/tick` to `35.0`), then releases **6 soldiers** into `0x166..0x1C5` and enters `8`.
  - `8`: waits `90` ticks.
  - `9`: closes `Ramp` (`-2/tick` to `0`), lifts off, turns around and flies out (`0xA..0xC`).
  - `0xD..0xE`: crash sequence when shot down; calls `spawn_unit_shatter_20` (`0x4237F2`) and plays `ExBig.wav` (`0x45FC18`), with no `-5` shield and no `enemy_remaining` decrement at ground impact (`0x4051C8`).
- **Health / Damage & `ENEMY` Weight (`0x4154B7`):**
  - `8` HP, `ShapeData` **shape `5`** (`3` parts). Hit by player bullets, cannon shells, and missiles.
  - If killed while **`state < 8`** (before releasing its 6 soldiers in state 7): subtracts **6.0** from `enemy_remaining`.
  - Once `state >= 8` (soldiers released): killing the CH53 subtracts **0.0**; each released soldier subtracts **1.0** on death.
- **Sound:** Continuous `CH53.wav` (`0x45FB84`) when `max(|x|,|z|) < 18001`, volume `-(d >> 2)`.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D2 spawn: speed/max 140, alt `2500+(rand>>6)`, lateral, distance, side (word `0x45FC36`), rotation formula (`0x40ED52`); goal rolled in state 2 (`0x40F01D`); D3 same hover wobble as the Cobra with pitch factor 1.0, skipped in states 7..9 (`0x4105A2`).
- **Ported 2026-11-26 (wave 2a):** D2 spawn order, speed/max 140 (nothing raises the max, 0x40EE15 is its only write), D3 wobble with pitch factor 1.0, skipped while the ramp works. Decel -4 / accel +3 per tick of our states are still ours (original +-2, states 3..6 and 10 not yet traced).
