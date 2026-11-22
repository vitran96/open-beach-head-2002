# Audio: WAV sound effects and XM music
- Card: P1-12   - Author tier: elephant   - Date: 2026-11-22
- Sources: `scripts/re/wav_info.mjs` over `BH2Game/*.wav` and `Fichas/sfx/*.xm`
- Status: draft
- Note: `Fichas/sfx/sonidos.dat` is covered by P1-13 (append its section here or in `fmt-sonidos.md`).

## WAV (confirmed)
All 31 files are standard RIFF/WAVE, **PCM (format tag 1), mono, 8-bit unsigned**, at 22050 Hz (25 files) or 11025 Hz (6 files: `Ricocht3`, `Ricocht4`, `Soldead1..4`). raylib `LoadWave`/`LoadSound` loads all of them natively; no conversion needed. Total about 1.1 MB.

| File | Format | Rate | Bits | Channels | Length |
|------|--------|------|------|----------|--------|
| AntiAir.wav | PCM | 22050 Hz | 8 | 1 | 0.49 s |
| Bomber.wav | PCM | 22050 Hz | 8 | 1 | 0.95 s |
| C130.wav | PCM | 22050 Hz | 8 | 1 | 7.32 s |
| CH53.wav | PCM | 22050 Hz | 8 | 1 | 2.06 s |
| CannonClose.wav | PCM | 22050 Hz | 8 | 1 | 1.36 s |
| CannonFar.wav | PCM | 22050 Hz | 8 | 1 | 1.41 s |
| Cobra.wav | PCM | 22050 Hz | 8 | 1 | 2.63 s |
| ExBig.wav | PCM | 22050 Hz | 8 | 1 | 1.93 s |
| ExClose.wav | PCM | 22050 Hz | 8 | 1 | 1.91 s |
| ExFar.wav | PCM | 22050 Hz | 8 | 1 | 1.78 s |
| ExHit.wav | PCM | 22050 Hz | 8 | 1 | 0.91 s |
| ExMuffle.wav | PCM | 22050 Hz | 8 | 1 | 0.80 s |
| HeliAttack.wav | PCM | 22050 Hz | 8 | 1 | 2.63 s |
| Jet.wav | PCM | 22050 Hz | 8 | 1 | 6.25 s |
| MachineGun.wav | PCM | 22050 Hz | 8 | 1 | 0.38 s |
| Metalbig.wav | PCM | 22050 Hz | 8 | 1 | 0.34 s |
| Metalshort.wav | PCM | 22050 Hz | 8 | 1 | 0.22 s |
| Missile.wav | PCM | 22050 Hz | 8 | 1 | 1.62 s |
| Pistol.wav | PCM | 22050 Hz | 8 | 1 | 0.37 s |
| Prize.wav | PCM | 22050 Hz | 8 | 1 | 0.81 s |
| Ricocht1.wav | PCM | 22050 Hz | 8 | 1 | 0.62 s |
| Ricocht2.wav | PCM | 22050 Hz | 8 | 1 | 0.20 s |
| Ricocht3.wav | PCM | 11025 Hz | 8 | 1 | 0.74 s |
| Ricocht4.wav | PCM | 11025 Hz | 8 | 1 | 0.57 s |
| Rifle.wav | PCM | 22050 Hz | 8 | 1 | 0.63 s |
| Soldead1.wav | PCM | 11025 Hz | 8 | 1 | 1.54 s |
| Soldead2.wav | PCM | 11025 Hz | 8 | 1 | 1.03 s |
| Soldead3.wav | PCM | 11025 Hz | 8 | 1 | 0.97 s |
| Soldead4.wav | PCM | 11025 Hz | 8 | 1 | 0.53 s |
| Tank.wav | PCM | 22050 Hz | 8 | 1 | 2.68 s |
| Truck.wav | PCM | 22050 Hz | 8 | 1 | 7.44 s |

## Grouping (by name, likely)
- Distance variants of one event, chosen by listener distance or occlusion: explosions `ExClose` / `ExFar` / `ExMuffle` / `ExBig` / `ExHit` (hit on player/target); cannon `CannonClose` / `CannonFar`.
- Ricochet random pick: `Ricocht1..4` (the last two at the lower 11025 Hz rate). Metal impacts: `Metalshort`, `Metalbig`.
- Soldier death random pick: `Soldead1..4` (11025 Hz).
- Weapons: `Pistol`, `Rifle`, `MachineGun`, `Missile`, `AntiAir`.
- Vehicle/aircraft engine or attack loops: `Tank`, `Truck`, `C130` (7.3 s), `Jet` (6.3 s), `CH53`, `Cobra`, `HeliAttack`, `Bomber`. Long ones are probably looped.
- UI/pickup: `Prize`.
`Cobra.wav` and `HeliAttack.wav` have identical length (58067 bytes); possibly the same sample. guess.

## XM music (confirmed: both parse as XM 1.04)
| File | Version | Channels | Patterns | Instruments | Song length (orders) | Size |
|------|---------|----------|----------|-------------|----------------------|------|
| `Fichas/sfx/Menu.xm` | 0x0104 | 32 | 40 | 28 | 32 | 1.8 MB |
| `Fichas/sfx/preludio.xm` | 0x0104 | 32 | 1 | 59 | 1 | 1.2 MB |

Module name field is empty in both. Both use 32 channels, which is the practical maximum of raylib's XM player (jar_xm); `LoadMusicStream` is expected to play them. Not verified by running (risk). `preludio.xm` (prelude/intro jingle) has a single pattern, so it is short; `Menu.xm` is the menu loop. The front-end loads exactly these two (see fmt-misc `bh2.ews`). No in-game music file exists besides these on the ISO.

## Open questions
- Which WAVs loop, and the distance thresholds picking Close/Far/Muffle (P1-16).
- Verify XM playback in raylib on the host once the audio spec is implemented.
