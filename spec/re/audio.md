# Audio System & Sound Triggers (`BH2.exe`)
- Card: RD-17   - Author tier: coordinator   - Date: 2026-11-25
- Sources: `BH2.exe @ 0x42AC3C`, `0x424AEF`, `0x4051C8`, `0x4154B7`; `spec/re/fmt-audio.md`, `spec/engine/audio.md`
- Status: proofread (Pass-4 SOUND, 2026-11-25; normative requirements remain in `spec/engine/audio.md`)

## 1. DirectSound7 Architecture (`0x42AC3C`, `static-only`)
- Creates `IDirectSound` (`0x45FC44`), sets cooperative level (`DSSCL_NORMAL` = 1), allocates 68 (`0x44`) secondary buffer pointers in `sound_dsbuffer_array` (`0x45FB20..0x45FC2C`).
- Two PCM formats: 8-bit mono **22050 Hz** (`0x5622`) and 8-bit mono **11025 Hz** (`0x2B11`, used for `Ricocht1..3` in slots `0x1E..0x21` and `Soldead1..4`; `Bomber.wav` in slot `0x17` reads `0x2D` header bytes instead of `0x2C`).
- Fast-fire sounds use `DuplicateSoundBuffer` (`vtable + 0x14`) for polyphony.

## 2. Sample Table (`0x42AC3C` + `spec/re/fmt-audio.md`)
| Slots | Count | File | Rate (Hz) | Data Bytes | Base Vol |
|---|---|---|---|---|---|
| `0x00..0x09` | 10 | `AntiAir.wav` | 22050 | `0x2A70` | 0 |
| `0x0A..0x13` | 10 | `MachineGun.wav` | 22050 | `0x2060` | 0 |
| `0x14` | 1 | `Tank.wav` | 22050 | `0xE722` | loop |
| `0x15` | 1 | `Truck.wav` | 22050 | `0x28100` | loop |
| `0x16` | 1 | `Jet.wav` | 22050 | `0x21A3C` | loop |
| `0x17` | 1 | `Bomber.wav` | 22050 | `0x5199` | loop |
| `0x18` | 1 | `Cobra.wav` | 22050 | `0xE2D4` | loop |
| `0x19` | 1 | `CH53.wav` | 22050 | `0xB180` | loop |
| `0x1A` | 1 | `C130.wav` | 22050 | `0x27630` | loop |
| `0x1B` | 1 | `Prize.wav` | 22050 | `0x4580` | 0 |
| `0x1C` | 1 | `Metalbig.wav` | 22050 | `0x1D60` | 0 |
| `0x1D` | 1 | `Metalshort.wav` | 22050 | `0x1316` | 0 |
| `0x1E` | 1 | `Ricocht1.wav` | 11025 (header 22050) | `0x3560` | 0 |
| `0x1F` | 1 | `Ricocht2.wav` | 11025 (header 22050) | `0x118C` | 0 |
| `0x20` | 1 | `Ricocht3.wav` | 11025 | `0x2000` | 0 |
| `0x21` | 1 | `Ricocht3.wav` (`Ricocht4.wav` never opened) | 11025 | `0x1880` | 0 |
| `0x22..0x23` | 2 | `Pistol.wav` | 22050 | `0x1FA0` | 0 |
| `0x24..0x27` | 4 | `Rifle.wav` | 22050 | `0x3640` | 0 |
| `0x28..0x29` | 2 | `Missile.wav` | 22050 | `0x8B40` | 0 |
| `0x2A..0x2B` | 2 | `CannonClose.wav` | 22050 | `0x7580` | 0 |
| `0x2C..0x2D` | 2 | `CannonFar.wav` | 22050 | `0x79C0` | 0 |
| `0x2E..0x31` | 4 | `ExClose.wav` | 22050 | `0xA440` | 0 |
| `0x32..0x35` | 4 | `ExFar.wav` | 22050 | `0x9980` | 0 |
| `0x36..0x3B` | 6 | `ExMuffle.wav` | 22050 | `0x9980` | 0 |
| `0x3C..0x3D` | 2 | `ExHit.wav` | 22050 | `0x4EC8` | 0 |
| `0x3E` | 1 | `ExBig.wav` | 22050 | `0xA680` | 0 |
| `0x3F` | 1 | `Soldead1.wav` | 11025 | `0x421E` | `-1500` (`0xFFFFFA24`) |
| `0x40` | 1 | `Soldead2.wav` | 11025 | `0x2C34` | `-500` (`0xFFFFFE0C`) |
| `0x41` | 1 | `Soldead3.wav` | 11025 | `0x2992` | `-1500` (`0xFFFFFA24`) |
| `0x42` | 1 | `Soldead4.wav` | 11025 | `0x16EC` | `-500` (`0xFFFFFE0C`) |

## 3. Continuous Vehicle Loops (`0x424AEF`, `static-only`)
Called every tick if `sound_enabled_flag` (`0x43B07C`) == 1. For each vehicle kind, finds the minimum `d = max(|x|, |z|)` over active slots (with `state != 0` for Tank and APC):
- **Tank (`0x25..0x30`, `state != 0`, slot `0x14`)**: looped if `d < 6501` (`0x1964`, `jle`), volume = `-d` (mB).
- **Truck/APC (`0x49..0x54`, `state != 0`, slot `0x15`)**: looped if `d < 6501`, volume = `-d`.
- **Jet (`0x75..0x84`, slot `0x16`)**: looped if `d < 30001` (`0x7530`, `jle`), volume = `-(d >> 3)`.
- **Bomber (`0x85..0x8D`, slot `0x17`)**: looped if `d < 18001` (`0x4650`, `jle`), volume = `-(d >> 2)`.
- **Cobra (`0x8E..0x99`, slot `0x18`)**: looped if `d < 18001`, volume = `-(d >> 2)`.
- **CH53 (`0xB2..0xB9`, slot `0x19`)**: looped if `d < 18001`, volume = `-(d >> 2)`.
- **C130 (`0xD2..0xD9`, slot `0x1A`)**: looped if `d < 30001`, volume = `-(d >> 3)`.

## 4. Event Triggers (`0x4051C8` & `0x4154B7`, `spec/engine/audio.md`)
- Player MG: Twin mode (`altgun_mode == 0`) plays `AntiAir.wav` (`0x45FB20`, 10-slot ring); `AltGun` / `AltGun2` play `MachineGun.wav` (`0x45FB48`, 10-slot ring).
- Player Cannon / Pistol / Missile / Flare: `CannonClose` (`0x2A..0x2B`), `Pistol` (`0x22..0x23`), `Missile` (`0x28..0x29`, also flares).
- Enemy Tank cannon: `CannonFar` (`0x2C..0x2D`).
- Soldier rifle: `Rifle` (`0x24..0x27`).
- Player hit (by soldier rifle or enemy `0x462260` bullet): random 0..7 -> `Metalbig` (0,1), `Metalshort` (2,3), `Ricocht1..3` (4..6, slot `0x21` at `0x45FBA4` = `Ricocht3.wav` on 7).
- Soldier death: direct bullet kills (sound switch `BH2.exe @ 0x41661A..0x4166B0` in the `0x4154B7` routine, jump table 0x4232DE) roll `0..7` -> even values `0,2,4,6` play `Soldead1..4`; odd values (`1,3,5,7`) are silent (50% rate). Blasts and carrier hits (`0x4154B7`) do not play `Soldead1..4`.
- Crate pickup: `Prize.wav` (`0x45FB8C`) is played on every crate pickup for both bullets and cannon shells (`0x4154B7`).
- Explosions: `ExBig` (`0x3E`, `0x45FC18`) on the 4 aircraft crashes (`C130`, `Jet`, `Cobra`, `CH53`); ground vehicle kills (Tank/APC), Bomber kills, and aircraft instant-shatter play `ExFar` (`0x45FBE8`); `ExHit` (`0x45FC10`) plays on player hit by enemy rocket/bomb/shell/grenade; every cannon/bomb/rocket terrain impact calls `ExClose`/`ExFar`/`ExMuffle` (note conflict with `spec/engine/audio.md` `"every 8th impact"`).
