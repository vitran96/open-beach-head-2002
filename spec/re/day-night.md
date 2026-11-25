# Day / Night System & Lighting (`BH2.exe`)
- Card: RD-15   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x40327F`, `0x429201`, `0x4154B7`, `0x4021C4`, `0x402A1C`, `0x425391`; `out/re/P1-08/entries.tsv`, `out/re/F/fn_4154b7.f.c`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## 1. Day vs Night Mode Selection (`0x429201`, `static-only`)
- Global `daytime_flag` (`0x462240`): reset to `0` (night) at the start of `level_loader` (`0x429201`).
- Keyword `Daytime` in `Level_NN` sets `daytime_flag = 1`.
- Keyword `Spotlight` in `Level_NN` sets entity slot `1` (`active = 1`) **only if `daytime_flag == 0`** (`BH2.exe @ 0x429F10..0x429F1B` tests the daytime WORD at 0x462240; there is no order dependence: if `Spotlight` comes first the day branch at 0x40327F clears it again at 0x4032B1, so the spotlight only lights on night levels).

## 2. Light Entity Slots (`0x00..0x07`)
Defined in `Geometry.3D`:
- **Slot `0x00`**: Main daylight directional light (`active = 1` when `daytime_flag == 1`, `0` at night).
- **Slot `0x01`**: Player searchlight (`Spotlight`, `active = 1` at night when `Spotlight` was parsed AND `player_shield >= 26`; `0x4021C4` turns slot `1` off when `player_shield < 26`).
- **Slots `0x02..0x05`**: Four dynamic flare point lights, paired 1:1 with `pool_flares_4x40B[0..3]` (`0x477480`).
- **Slots `0x06..0x07`**: Invisible `LightPoint` stubs in `Geometry.3D` (`entries.tsv:8-9`).

## 3. `apply_day_night_lighting_and_tints` (`0x40327F`, `static-only`)
Called at level start (`0x429201`):
- **Day (`daytime_flag == 1`)**:
  - Slot `0x00` active = `1`, slot `0x01` active = `0`.
  - Sets `light_mask` (`entity + 0x80`) = `1` (bit `0`) on slots `10..18`, `0x25..0xD9`, `0x126..0x165`, `0x1C6..0x1D5`, `0x1D6..0x1DF`.
  - Calls `entity_set_mesh_color(slot, 0xD7D7D7)` for soldier slots `0x166..0x1C5`.
  - Calls `entity_set_mesh_color(0x213, 0xFFFFFF)` (`Grenades` slot `531` per `entries.tsv:533`).
- **Night (`daytime_flag == 0`)**:
  - Slot `0x00` active = `0`, switches `SkyDay`/`SkyNight` (`8`/`9`), `FoliageDay`/`FoliageNight` (`0x215`/`0x216`), and never touches slot `0x01` (`0x44AC64`; slot `0x01` is activated only by `Spotlight` in `0x429201` when `daytime_flag == 0`).
  - Calls `entity_set_mesh_color(slot, 0x282828)` for soldier slots `0x166..0x1C5`.
  - Calls `entity_set_mesh_color(0x213, 0x404040)` (`Grenades`).

## 4. Flares & Dynamic Light Mask (`0x4154B7`)
- **Launch (`0x4154B7`)**:
  - `pool_flares_4x40B` (`0x477480`, 4 slots of 40B) spawns at player camera position (`0x44B5E4..0x44B5EC`).
  - Speed = `200.0` units/tick when `|player_pitch_deg| < 60.0`; otherwise `(80.0 - |player_pitch_deg|) * 10.0`.
  - Decrements `ammo_flares` (unless god/infinite mode `0x4478F4 != 0`).
- **Flight & Illumination (`0x4154B7`)**:
  - While `vy >= 0`, `vy -= 2.0` per tick.
  - Once `age > 20` ticks (`0x14`) and `vy < 0`: sprite scale becomes `15.0` (`450x450` world units on `30x30` quad), horizontal velocity zeroes (`vx = vz = 0`), descent rate becomes `vy = -7.5` (or `-20.0` if `y > 4000.0`), and **light slot `i + 2` (`0x02..0x05`) is activated** at the flare's `(x, y, z)`.
  - Deactivates both flare and light slot `i + 2` when `y < terrain_height` (or `y < 0` outside `±15000`).
- **Light Mask Bits (`0x4154B7`)**:
  - At night (`daytime_flag == 0`), `0x4154B7` clears `light_mask` (`entity + 0x80`), then loops flare slots `2..5` setting **bits `2..5` (`| 4, 8, 16, 32`)** for entities within each flare's range; **bit `1` (`| 2`)** is OR'd when `Entity[1].active == 1` (`Spotlight`).
- **Smoke & Dirt Alpha**: Only missile smoke (`0x449700`) starts at `0.25` alpha at night (`1.0` day) and fades at `0.016/tick` in day vs `0.004/tick` at night (`0x4154B7`). `DirtHit` (`0x4495A0`) starts alpha (`0x4495C4`) at `0.5` in day (`0.25` night) and steps `Animated 4` frames `0..9` (10 ticks) without fading alpha; `pool_effects_156x40B` (`0x447D40`) always starts at `1.0` and fades `0.016`/`0.02`.
- **HUD**: `FLARES %d` is drawn by `hud_text` (`0x402A1C`, `static-only`) only when `daytime_flag == 0 && ammo_flares > 0`.
