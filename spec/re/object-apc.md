# Object Dossier: APC1 / APC2 / APC3 (`BH2.exe`)
- Card: RD-21   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8` (`0x406605..` `apc_state_12` at `0x407C78`, `apc_state_11` at `0x407CEF`), `0x4050F1`, `0x4154B7`, `0x423D9D`, `0x424AEF`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## Aspects
- **Slot ranges:** `APC1` `0x49..0x4C` (4 slots), `APC2` `0x4D..0x50` (4 slots), `APC3` `0x51..0x54` (4 slots). Children: `ARamp` (`0x55..0x60`), Turret `+0x14` (`0x61..0x68`: `AGunTurret`/`AMissileTurret`/`ATurret`), Gun/Launcher `+0x1C` (`0x69..0x70`: `APCGun`/`Launcher`), `Radar` `+0x20` (`0x71..0x74`).
- **Spawn & Threat:** `Object APC1|APC2|APC3` in `Level_NN` (`0x429201`), activated by `0x4050F1`; `state 1` activates children. `APC1` adds **`+6.0`** (`-6.0` on kill only while soldiers are aboard); `APC2`/`APC3` add **`+11.0`** (`-5.0` always on kill, plus `-6.0` if killed before deploying soldiers).
- **Movement & States (`apc_state_0..0x12`, `0x406605..`):**
  - Approaches player along terrain; `APC2` aims at `(0, 860.0, 0)`, `APC3` aims at `(0, 840.0, 0)` (`0x44520000`).
  - Wander turn (`state 6`) checks `(rand >> 6) == 0x140 || 0x141` (`320 | 321`); `APC3` aim roll checks `0x9F < (rand >> 6) < 0xA4` (**`160..163`** -> `state 0xC`).
  - Deploys rear ramp (`ARamp` `0x55..0x60`, rotation order `Z -> X -> Y` via `0x40347E`) and releases 6 soldiers into `0x166..0x1C5` in a rear queue.
- **Health / Damage (`0x4154B7`):** `ShapeData` **shape `1`** (1 part). Immune to player MG bullets (spark only); killed by cannon/missile (`ExFar.wav` `0x45FBE8`).
- **Attack (`0x4154B7`):**
  - `APC2` (`0x69..0x6C`, `cmd == 1`): spawns bullet in `0x462260` at `-200.0 * Col 2` (`+200.0` forward), speed `500.0`.
  - `APC3` (`0x6D..0x70`, `cmd == 1`): launches rocket into `0x1D8..0x1DF` (`hp = 0x82`), alternating left/right pod (`±48.0 * Col 0` lateral, `+65.0 * Col 2` = `-65.0` forward).
- **Sound:** Continuous `Truck.wav` (`0x45FB74`) when `state != 0` and `max(|x|,|z|) < 6501`, volume `-d`.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D1 same corner ground align as the Tank (`0x414344`); D6 state 3 keeps target rate 0 (no homing on the player), out of `|x|,|z| > 10000` -> goal `(rand>>3)-2048`, turn +-24 until dot > 0.99 (`0x406B76..0x407171`); wander roll order rate then timer (`0x406B9B`).
- **Ported wave 2b (2026-11-26, `SPEC-GAME-091/092`):** corner placement, body-before-tail, wander (rate, then timer, same-tick turn, T ticks), no homing, states 3/4/5 (+-24 turn, wait for the box), halt after the dice roll on the start-of-tick position through state 7 (brake) and 8 (wait); lockstep apc1 seeds 1..5 300/300. Confidence: confirmed (code and traces); the box-exit path has no lockstep scenario (likely).
