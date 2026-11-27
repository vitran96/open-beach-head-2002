# Derived from BH2.exe, 2026-11-27: Sound playback & DirectSound hook specification (T2)

Source: `out/wine/game/BH2Game/BH2.exe` (sha256 `0860509cd088e66934a29ad730dc1a64fa92b7b2ab01b37291a603c224808768`), every address, calling convention, and constant verified with `objdump -d -M intel` and `objdump -s`. Behaviour is stated in our own words (ADR-0005).

---

## 1. Architecture: no central wrapper; direct COM vtable calls (`confirmed`)

- **`BH2.exe` has no central C sample-play wrapper.** Every sound trigger checks `sound_enabled_flag` (`WORD` at `0x43B07C == 1`), fetches an `IDirectSoundBuffer *` from the global pointer table `sound_dsbuffer_array` (`0x45FB20`, stride 4), and invokes COM `IDirectSoundBuffer::Play` directly (`call DWORD PTR [reg+0x30]`).
- **Sound init (`0x42AC3C..0x42D3BC`, `sound_init_and_load_wavs`)**, called once from `WinMain` at `0x401321` (after `0x429201` level load and before the tick loop):
  - Calls `DirectSoundCreate` (`IAT 0x47B198`, ordinal 1 of `DSOUND.dll`, via thunk `0x43012A` at `0x42ACE9`), storing `IDirectSound *` at `0x45FC44`.
  - Sets cooperative level `DSSCL_NORMAL` (`1`) at `0x42AD05` (`vtbl+0x18`).
  - Initializes `0x44` (`68`) `DSBUFFERDESC` structs at `0x478520` (stride `0x24`), but populates **67 slots (`0x00..0x42`)** at `0x45FB20..0x45FC28`: **29** primary buffers via `IDirectSound::CreateSoundBuffer` (`vtbl+0x0C`) and **38** polyphony aliases via `IDirectSound::DuplicateSoundBuffer` (`vtbl+0x14`). Slot `0x43` (`0x45FC2C`) is never populated or read.
  - All buffers are 8-bit mono PCM: format `0x476D20` = `22050 Hz` (`0x5622`), format `0x476D00` = `11025 Hz` (`0x2B11`).
- **Complete call inventory across `BH2.exe`:**
  - `IDirectSoundBuffer::Play` (`vtbl+0x30`): **102** call sites total (`95` one-shot with `dwFlags = 0`; `7` looping in `0x424AEF` with `dwFlags = 1`). All 102 load `this` from `0x45FB20..0x45FC28`.
  - `IDirectSoundBuffer::SetVolume` (`vtbl+0x3C`): **30** init calls (`0x42AE72..0x42D3B6`), **7** loop updates (`0x424BFD..0x425354`), and **4** aircraft-crash calls (`0x40A7AF`, `0x40C1DE`, `0x40E5F5`, `0x410380`).
  - `IDirectSoundBuffer::Stop` (`vtbl+0x48`): **14** pause/mute calls (`0x401707..0x40180D` on slots `0x14..0x1A`) and **7** out-of-range loop stops (`0x424BE4..0x425338`).
  - `IDirectSoundBuffer::GetStatus` (`vtbl+0x24`): **14** checks in `0x424AEF` (`0x424BC9..0x42531D`).
  - `IDirectSoundBuffer::SetPan` (`vtbl+0x40`) and `SetFrequency` (`vtbl+0x44`): **0** calls on any sound buffer (`0x402A35` `+0x44` is `0x47754C`, a display surface/renderer interface).
- **Front-end / music scope:** `BH2.exe` contains zero references to `sonidos.dat` or `.xm` modules; menu sounds and XM playback live in `BH2002.exe` (`spec/re/fmt-sonidos.md`).

---

## 2. Probe hook target, calling convention, and arguments (`confirmed`)

Because `sound_init_and_load_wavs` (`0x42AC3C`) populates `0x45FB20..0x45FC28` once at `0x401321` and every playback routes through COM `IDirectSoundBuffer`, hooking the COM vtable after `0x42AC3C` returns captures **100% of sound calls** (both one-shots and loops) with zero per-site binary patches:

- **Primary hook installation point:** patch the `CALL 0x42AC3C` instruction at `BH2.exe @ 0x401321` (`E8 16 99 02 00`, target `0x42AC3C`). Let `0x42AC3C` execute, then walk `((void **)0x45FB20)[0..66]`, collect each distinct COM vtable pointer `DWORD *vtbl = *(DWORD **)buf`, `VirtualProtect` the vtable, save original `vtbl[12]` (`Play`), `vtbl[15]` (`SetVolume`), `vtbl[18]` (`Stop`), and install `__stdcall` hook stubs.
- **Calling convention & stack layout (`__stdcall`, x86 Win32 COM):**
  - **`IDirectSoundBuffer::Play` (`vtbl[12]`, offset `+0x30`, callee cleans `0x10` bytes):**
    - `[esp+0x00]` = return address (`call` + 2 or 3 bytes, uniquely identifying the caller site)
    - `[esp+0x04]` = `IDirectSoundBuffer *this` -> reverse-lookup in `((void **)0x45FB20)[0..66]` gives **sample slot index `0..66` (`0x00..0x42`)**
    - `[esp+0x08]` = `DWORD dwReserved1` (always `0`)
    - `[esp+0x0C]` = `DWORD dwReserved2` (always `0`)
    - `[esp+0x10]` = `DWORD dwFlags` (`0` = one-shot, `1` = `DSBPLAY_LOOPING`)
  - **`IDirectSoundBuffer::SetVolume` (`vtbl[15]`, offset `+0x3C`, callee cleans `0x08` bytes):**
    - `[esp+0x00]` = return address
    - `[esp+0x04]` = `IDirectSoundBuffer *this` -> sample slot `0..66`
    - `[esp+0x08]` = `LONG lVolume` (hundredths of dB: `0` = full, `-10000` = -100 dB)
  - **`IDirectSoundBuffer::Stop` (`vtbl[18]`, offset `+0x48`, callee cleans `0x04` bytes):**
    - `[esp+0x00]` = return address
    - `[esp+0x04]` = `IDirectSoundBuffer *this` -> sample slot `0x14..0x1A`
  - **Pan:** not a parameter of `Play` and `SetPan` (`+0x40`) is never called (always centre-panned; log `0` if recording a pan column).

---

## 3. Sample index <-> `EV_SND_*` / loop mapping (`confirmed`)

Every slot in `sound_dsbuffer_array` (`0x45FB20..0x45FC28`), its `0x42AC3C` init volume, ring cursor global (`0x4478B0..0x4478D8`), `BH2.exe` `Play` call sites, and `src/` (`include/obh/game.h`, `src/engine/events.c`, `src/audio/audio.c`) event mapping:

| Slots | Count | `.wav` | Init `lVol` | Ring cursor | `BH2.exe` `Play` site(s) | `dwFlags` | Port `EV_SND_*` / loop (`arg`) |
|---|---|---|---|---|---|---|---|
| `0x00..0x09` (0..9) | 10 | `AntiAir.wav` | `0` | `0x4478B0` (0..9) | `0x41EFA0` | `0` | `EV_SND_MG` (`arg = 0`, Twin MG) |
| `0x0A..0x13` (10..19) | 10 | `MachineGun.wav` | `0` | `0x4478B4` (0..9) | `0x41F499`, `0x41F98B` | `0` | `EV_SND_MG` (`arg = 1`, AltGun / AltGun2) |
| `0x14` (20) | 1 | `Tank.wav` | `0` | — | `0x424C33` | `1` | Loop: Tank (`d < 6501`, `vol = -d`) |
| `0x15` (21) | 1 | `Truck.wav` | `0` | — | `0x424D75` | `1` | Loop: APC (`d < 6501`, `vol = -d`) |
| `0x16` (22) | 1 | `Jet.wav` | `0` | — | `0x424EAD` | `1` | Loop: Jet (`d < 30001`, `vol = (-d) >> 3`) |
| `0x17` (23) | 1 | `Bomber.wav` | `0` | — | `0x424FE3` | `1` | Loop: Bomber (`d < 18001`, `vol = -(d >> 2)`) |
| `0x18` (24) | 1 | `Cobra.wav` | `0` | — | `0x42511C` | `1` | Loop: Cobra (`d < 18001`, `vol = -(d >> 2)`) |
| `0x19` (25) | 1 | `CH53.wav` | `0` | — | `0x425254` | `1` | Loop: CH53 (`d < 18001`, `vol = -(d >> 2)`) |
| `0x1A` (26) | 1 | `C130.wav` | `0` | — | `0x42538A` | `1` | Loop: C130 (`d < 30001`, `vol = -(d >> 3)`) |
| `0x1B` (27) | 1 | `Prize.wav` | `0` | — | `0x416106..0x4161EF` (bullet), `0x418763..0x41884C` (shell) | `0` | `EV_SND_PRIZE` (`arg = 0..3`) |
| `0x1C` (28) | 1 | `Metalbig.wav` | `0` | — | `0x412122/3E`, `0x41250F/2C`, `0x412C72/8E`, `0x413010/2D`, `0x41640B/27` | `0` | `EV_SND_ARMOUR` (`arg = 0, 1`) |
| `0x1D` (29) | 1 | `Metalshort.wav` | `0` | — | `0x41215A/73`, `0x412549/66`, `0x412CAA/C3`, `0x41304A/67`, `0x416443/5C` | `0` | `EV_SND_ARMOUR` (`arg = 2, 3`) |
| `0x1E` (30) | 1 | `Ricocht1.wav` | `0` | — | `0x41218C`, `0x412580`, `0x412CDC`, `0x413081`, `0x416475` | `0` | `EV_SND_ARMOUR` (`arg = 4`) |
| `0x1F` (31) | 1 | `Ricocht2.wav` | `0` | — | `0x4121A5`, `0x41259A`, `0x412CF5`, `0x41309B`, `0x41648E` | `0` | `EV_SND_ARMOUR` (`arg = 5`) |
| `0x20` (32) | 1 | `Ricocht3.wav` | `0` | — | `0x4121BE`, `0x4125B4`, `0x412D0E`, `0x4130B5`, `0x4164A7` | `0` | `EV_SND_ARMOUR` (`arg = 6`) |
| `0x21` (33) | 1 | `Ricocht3.wav` | `0` | — | `0x4121D7`, `0x4125CE`, `0x412D27`, `0x4130CF`, `0x4164C0` | `0` | `EV_SND_ARMOUR` (`arg = 7`, `Ricocht4.wav` unused) |
| `0x22..0x23` (34..35) | 2 | `Pistol.wav` | `0` | `0x4478B8` (0..1) | `0x420103` | `0` | `EV_SND_PISTOL` |
| `0x24..0x27` (36..39) | 4 | `Rifle.wav` | `0` | `0x4478BC` (0..3) | `0x41208A`, `0x412475`, `0x412BD7`, `0x412F76` | `0` | `EV_SND_RIFLE` |
| `0x28..0x29` (40..41) | 2 | `Missile.wav` | `0` | `0x4478C0` (0..1) | `0x42036C` (missile), `0x4205B9` (flare) | `0` | `EV_SND_MISSILE`, `EV_SND_FLARE` |
| `0x2A..0x2B` (42..43) | 2 | `CannonClose.wav` | `0` | `0x4478C4` (0..1) | `0x41FC1B` | `0` | `EV_SND_CANNON` |
| `0x2C..0x2D` (44..45) | 2 | `CannonFar.wav` | `0` | `0x4478C8` (0..1) | `0x4208C9` (tank slots `0x3D..0x48`) | `0` | `EV_SND_CANNONFAR` |
| `0x2E..0x31` (46..49) | 4 | `ExClose.wav` | `0` | `0x4478CC` (0..3) | `0x41C326` (rocket), `0x41CD8F` (bomb) when `|z| <= 1000` | `0` | `EV_SND_EXCLOSE` |
| `0x32..0x35` (50..53) | 4 | `ExFar.wav` | `0` | `0x4478D0` (0..3) | `0x416E30..0x417A3C`, `0x4184C3`, `0x418C1C..0x419BC2`, `0x41ACBC..0x41B901` (unit/wreck kills); `0x41C3CB`, `0x41CE38` (`1000 < |z| < 4000`) | `0` | `EV_SND_EXFAR` |
| `0x36..0x3B` (54..59) | 6 | `ExMuffle.wav` | `0` | `0x4478D4` (0..5) | `0x417D9E` (gun shell ground), `0x41A55D` (player missile ground); `0x41C374`, `0x41CDDF` (`|z| >= 4000`) | `0` | `EV_SND_EXMUFFLE` |
| `0x3C..0x3D` (60..61) | 2 | `ExHit.wav` | `0` | `0x4478D8` (unused) | `0x4189AA` (enemy shell), `0x41C437` (rocket), `0x41CF20` (bomb), `0x41D0E7` (grenade) — always slot `0x3C` | `0` | `EV_SND_HITPLAYER` |
| `0x3E` (62) | 1 | `ExBig.wav` | `0` | — | `0x40A7C6` (C130), `0x40C1F5` (Jet), `0x40E60C` (Cobra), `0x410397` (CH53), preceded by `SetVolume((LONG)(-0.15 * |z|))` | `0` | `EV_SND_CRASH` |
| `0x3F` (63) | 1 | `Soldead1.wav` | `-1500` | — | `0x41666D` (`rand>>12 == 0`) | `0` | `EV_SND_SOLDEAD` (`arg = 0`) |
| `0x40` (64) | 1 | `Soldead2.wav` | `-500` | — | `0x416686` (`rand>>12 == 2`) | `0` | `EV_SND_SOLDEAD` (`arg = 1`) |
| `0x41` (65) | 1 | `Soldead3.wav` | `-1500` | — | `0x41669F` (`rand>>12 == 4`) | `0` | `EV_SND_SOLDEAD` (`arg = 2`) |
| `0x42` (66) | 1 | `Soldead4.wav` | `-500` | — | `0x4166B8` (`rand>>12 == 6`) | `0` | `EV_SND_SOLDEAD` (`arg = 3`) |

---

## 4. Notable original quirks found during verification (`confirmed`)

1. **Shell & player-missile terrain hits always play `ExMuffle.wav`:** `0x417D9E` (gun-shell pool `0x476E00` ground hit inside `|x|,|z| < 15000`) and `0x41A55D` (player missile `0x1D6..0x1D7` ground hit) play `0x45FBF8` (`ExMuffle`, slots `0x36..0x3B`) **unconditionally** with no `|z|` distance branch. Only enemy rockets (`0x41C27D..0x41C3ED`) and bomber bombs (`0x41CD40..0x41CE5A`) branch on `|z|` (`<= 1000` `ExClose`, `1001..3999` `ExFar`, `>= 4000` `ExMuffle`). *(Earlier `SPEC-ENGINE-034` assumed all ground impacts used the `|z|` branch.)*
2. **Aircraft crash `ExBig.wav` volume attenuation (`SetVolume`):** all four crash blocks (`0x40A70A..0x40A7C6`, `0x40C139..0x40C1F5`, `0x40E550..0x40E60C`, `0x4102DB..0x410397`) read `ENT[slot].z` (`+0x44AC44`) twice, compute `|z| * -0.15` (`0x43A228` IEEE-754 double `-0.15`), convert via `_ftol` (`0x430340`), and call `ExBig->SetVolume(lVol)` (`vtbl+0x3C`) immediately before `ExBig->Play(0,0,0)`.
3. **`ExHit` second voice (`0x3D`) is unreachable:** all four `ExHit` callers (`0x4189AA`, `0x41C437`, `0x41CF20`, `0x41D0E7`) increment and wrap `0x4478D8` (`0..1`), yet load `ds:0x45FC10` (slot `0x3C`) directly without indexing by `0x4478D8`.
4. **Loop distance `|z|` vs `max(|x|,|z|)`:** `0x424AEF` computes `max(|x|, |z|)` (`0x44AC3C`, `0x44AC44`) for all 7 loops (`0x14..0x1A`); notice Jet (`0x424E63`) does `(-d) >> 3` (`neg` then `sar 3`), while Bomber/Cobra/CH53/C130 (`0x424F99..0x425343`) do `-(d >> shift)` (`sar` then `neg`). One-shot distance bins (`0x41C28D`, `0x41CD40`) read `0x44AC44` (`z`) twice, so their `max` collapses to `|z|`.
