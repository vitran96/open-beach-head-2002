# Object Dossier: Tank (`BH2.exe`)
- Card: RD-20   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x4051C8` (`0x405230..` last state entry `0x4061EE`), `0x4050F1`, `0x4154B7`, `0x423D9D`, `0x424AEF`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## Aspects
- **Spawn:** `Object TANK` in `Level_NN` (`0x429201`), slots `0x25..0x30` (12 slots), turret `+0x0C` (`0x31..0x3C`), gun `+0x18` (`0x3D..0x48`). Activated by `0x4050F1` when `State.delay (+0x74)` reaches `0`; `state 1` activates children. Adds `+10.0` to `enemy_remaining`.
- **States (`tank_state_0..0xB`, `0x405230..` last entry `0x4061EE`):**
  - `1`: initializes heading/max speed (`State+0x20 = 20.0`, current speed `State+0x18` starts at `0.0`) on spawn ring (`level_tank_side`), always enters `2`.
  - `2`/`3`: approaches player along terrain; wander timer `((int)rand >> 9) + 30` = **30..93 ticks**; aims at `(0, 860.0, 0)` (`0x44570000`).
  - `4..5`: steers toward an out-of-bounds return goal.
  - `6`: wander turn.
  - `7..0xB`: aims turret (`+0x0C`) and gun (`+0x18`) toward player and fires (`cmd = 1` on gun slot `0x3D..0x48`).
  - `0xC` (out-of-switch collision-avoidance override): steers around other Tanks/APCs (`0x25..0x54`) within `1500` units (`dot > 0.95`) and 4 obstacle points `(±200, ±200)` around the player (`dot > 0.9`).
- **Movement:** `yaw_deg` wrapped to `[-180, +180]`; speed clamped to `[0, 20.0]`; terrain height sampled from `1501x1501` `.hmap` (`0x44A9C0`); pitch/roll follow terrain slope.
- **Health / Damage (`0x4154B7`):** `ShapeData` **shape `0`** (`0x423D9D` arg 2 = `0`). Immune to player MG bullets (`< 750.0` range check spawns spark only); destroyed on any polygon by cannon shells (`0x476E00`) and missiles (`0x1D6..0x1D7`). On kill, turret blows off and hull remains as an inert braking wreck (no `spawn_unit_shatter_40`); subtracts `10.0` from `enemy_remaining`. Hitting an already-dead Tank (`state == 0`) with a shell or missile still sparks and plays `ExFar.wav`.
- **Attack (`0x4154B7`):** Gun slot (`0x3D..0x48`) with `cmd == 1` spawns an enemy shell in `0x476E00` at barrel tip (`-240.0 * Col 2` = `+240.0` forward) with speed `500.0` (`-0.16`/tick Y gravity), muzzle flash in `0x477740[8..15]` (`2.0 x 2.0`), and plays `CannonFar.wav` (`0x45FBD0`).
- **Sound:** Continuous `Tank.wav` (`0x45FB70`) when `state != 0` and `max(|x|,|z|) < 6501`, volume `-d`; `CannonFar.wav` on fire; **`ExFar.wav` (`0x45FBE8`)** on kill.
- **Render / Effects:** `light_mask` bit `0` (`= 1`) in day (`0x40327F`), bits `2..5` under flares and bit `1` under Spotlight (`0x4154B7`).
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D1 height = mean of 4 corner samples at local (+-100 side, +-150 ahead), pitch atan2(front-back, 300), roll atan2(right-left, 200) (`0x414344`); D6 wander roll order = rate `(rand>>11)-7.5` then timer `(rand>>9)+30` (`0x40554E`).
- **Ported wave 2b (2026-11-26, `SPEC-GAME-091/092`):** corner placement, wander roll order, same-tick turn and T-tick length, yaw from the pre-acceleration speed, start-of-tick position tests; lockstep tank seeds 1..5 300/300. Confidence: confirmed.
