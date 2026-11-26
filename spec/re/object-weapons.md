# Object Dossier: Player Weapons (`BH2.exe`)
- Card: RD-27, RD-28   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x40101D`, `0x4154B7`, `0x402A1C`, `0x423D9D`
- Status: proofread (Pass-4 SOUND, 2026-11-25)

## 1. Weapon Modes (`weapon_mode_bit4_is_pause`, `0x4478F0`)
`WinMain` (`0x40101D`) tests `< 4` for unpaused and dispatches on exact values `0, 1, 2, 3` (no `& 3` mask; `3` is a dead/Space-unreachable flare branch setting `0x463F50 = 1`):
- **`0`: Machine Gun** (`altgun_mode` `0x45FC34`):
  - `0` = **Twin** alternating left/right barrels (`0x15`/`0x16`), plays `AntiAir.wav` (`0x45FB20`, 10-slot ring).
  - `1` = **`AltGun`** (`M60` single barrel), plays `MachineGun.wav` (`0x45FB48`, 10-slot ring), ejects brass (`0x1D..0x22`).
  - `2` = **`AltGun2`** (`Mortor` single barrel), plays `MachineGun.wav` (`0x45FB48`), ejects brass (`0x1D..0x22`).
  - All three fire bullets into `0x462260` (`pool_bullets_80x40B`, size `1.5 x 1.5`) at speed **`500.0`** units/tick, spawn a muzzle flash (4 active ticks) in `0x477740[8..15]`, and decrement `ammo_bullets` (clamped at 0, cap 500; bypassed when `0x4478F4 != 0`).
- **`1`: Cannon**:
  - Uses `ammo_shells` (cap 20). Fires shell into `0x476E00` at speed **`400.0`** (`-0.16`/tick Y gravity), spawns muzzle flash, plays `CannonClose.wav` (`0x45FBC8`), sets barrel recoil & reload timer.
- **`2`: Pistol**:
  - Uses `ammo_pistol_clip` (starts at `15` in `0x429201`, decrements even if `0x4478F4 != 0`, and `0x43B050` clamps to `0x24` on increment). Spawns bullet in `0x462260` at speed **`400.0`**, muzzle flash `0.25 x 0.25`, spawns brass casing in entity slots **`0x23..0x24`**, plays `Pistol.wav` (`0x45FBA8`).
- **Missiles (`0x1D6..0x1D7`)**:
  - Spawns at `Entity[0x1D6].pos` (`0x459E94..9C`) and `Entity[0x1D7].pos` (`0x459F18..20`) at `-100.0`/`+100.0` along Mount right axis, `hp = 0x82`, speed **`280.0`/tick**, decrements `ammo_missiles` (cap 20), plays `Missile.wav` (`0x45FBC0`).
  - Emits `0x449700` smoke (60 ticks); when `hp < 0x78 && y > 800.0`, locks onto target (`0x75..0xDA`, skipping `0x9A..0xB1` and `0xBA..0xD1`) with `dot >= 0.8`, steering pitch/yaw up to `±5.0°/tick`. At `Y >= 800.0`, `< 300.0` sphere kills air targets `0x75..0xDA` (`spawn_unit_shatter_40` + `ExFar.wav`). At `Y < 800`, tests Tanks/APCs (`< 500`) and CH53 (`< 900`) via `0x423D9D` plus `400`-unit soldier terrain blast.
- **Flares (`pool_flares_4x40B`, `0x477480`)**:
  - Decrements `ammo_flares`, plays `Missile.wav` (`0x45FBC0`), illuminates night targets via light slots `0x02..0x05`.
- **Bomber Raid (`key B`, `0x401680`)**:
  - Available when `Bombers` keyword was set in `Level_NN`.
- **Per-tick clamping (`0x4154B7`)**: `player_shield` <= 100, `ammo_bullets` <= 500, `ammo_shells` <= 20, `ammo_missiles` <= 20.
- **Derived 2026-11-26 (`derived-2026-11-26.md`):** D4 cannon recoil: fire sets `0x463D04 = 8`; per tick cannon model z +36 (ticks 8,7) then -12 (6..1): offsets 36,72,60,48,36,24,12,0 (`0x4155A0`). MG barrel roll -30/tick while its counter (2) runs; missile pod pitch 2/3/2/0 and z 8/12/8/0.
- **Ported wave 2b (2026-11-26, `SPEC-ENGINE-077`):** the cannon offset table is `game_cannon_recoil()`; numbers confirmed, the direction (+Z toward the player) likely (one screenshot pair). MG barrel spin and missile pod animation are not ported.
