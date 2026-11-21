# Engine: sound events, buffers, volume (FU-7)
- Work package F   - Tier: elephant   - Date: 2026-11-22
- Evidence: `BH2.exe` 0x42AC3C (DirectSound init + loader), 0x424AEF (looping emitter updater), call sites in 0x4051C8 / 0x4154B7. Static (ADR-0008). Sound files: `BH2Game/*.wav` (see `spec/re/fmt-audio.md`).

**SPEC-ENGINE-030 - Sound set (confirmed).** The game loads exactly these samples as **mono 8-bit PCM** (the `.wav` header is skipped; the engine assumes 22050 Hz except where noted): AntiAir, MachineGun, Tank, Truck, Jet, Bomber, Cobra, CH53, C130, Prize, Metalbig, Metalshort, Ricocht1/2/3 (11025 Hz), Pistol, Rifle, Missile, CannonClose, CannonFar, ExClose, ExFar, ExMuffle, ExHit, ExBig, Soldead1..4 (11025 Hz). Files must be read by name from the asset dir; the byte counts are fixed in code (a port should read the real `data` chunk instead).
**SPEC-ENGINE-031 - Polyphony (confirmed).** Buffers per sound (round-robin voices; start the next free copy): AntiAir 10, MachineGun 10, Pistol 2, Rifle 4, Missile 2, CannonClose 2, CannonFar 2, ExClose 4, ExFar 4, ExMuffle 6, ExHit 2, all others 1.
**SPEC-ENGINE-032 - Mix (confirmed).** Every sample plays at full volume except Soldead1 and Soldead3 at -15 dB and Soldead2 and Soldead4 at -5 dB. **No pan, no pitch change and no 3D positioning anywhere** (mono output centre-panned). `S` toggles all sound. Raylib: `SetSoundVolume` = 10^(dB/20), no pan.
**SPEC-ENGINE-033 - Looping emitter loops (confirmed).** Each tick (when sound is on) for each group below, take `d` = the smallest over *active* members of the Chebyshev distance `max(|X|,|Z|)` (units, relative to the player at the origin; Y ignored). If `d` < threshold: set the loop volume to `-atten` dB/100 (DirectSound hundredths-of-dB, so `-d` hundredths = d/100 dB) and start the loop if not playing; otherwise stop it. Tank and truck groups additionally require the unit's state value != 0 (alive/moving).
| Group (slots) | Sample (loop) | Attenuation (hundredths dB) | Threshold d < |
|---|---|---|---|
| TANK 0x25-0x30 | Tank | d | 6501 |
| APC 0x49-0x54 | Truck | d | 6501 |
| JET 0x75-0x84 | Jet | d >> 3 | 30001 |
| BOMBER 0x85-0x8D | Bomber | d >> 2 | 18001 |
| COBRA 0x8E-0x99 | Cobra | d >> 2 | 18001 |
| CH53 0xB2-0xB9 | CH53 | d >> 2 | 18001 |
| C130 0xD2-0xD9 | C130 | d >> 3 | 30001 |
Acceptance: a tank 3000 units away is audible at -30 dB, at 6500 about -65 dB, beyond silent; a jet fades over about 30000 units. (Chebyshev, not Euclidean, is deliberate.)
**SPEC-ENGINE-034 - One-shot events (likely; sample choice by caller is inferred from which sound-object each code region touches).**
| Event | Sample |
|---|---|
| Player machine gun shot (round-robin copy, throttled: one play per 6-shot ring wrap) | MachineGun (AltGun variants: AntiAir, guess) |
| Player pistol | Pistol |
| Player cannon | CannonClose / CannonFar |
| Missile launch | Missile |
| Soldier rifle shot (every 16th/80th ring wrap, 4-voice rotation) | Rifle |
| Enemy projectile hits ground (every 8th impact) | ExMuffle (6 voices) |
| Ground target killed (tank, APC, CH53) and most kills | ExFar (4 voices); explosion sprites by distance: |Z| of the explosion < 1001 -> ExClose, 1001..3999 -> ExFar, >= 4000 -> ExMuffle |
| Hit on the player (bullet/rocket in the 300 sphere) | ExHit |
| Aircraft crash (jet, cobra, CH53, C130) | ExBig |
| Soldier death | Soldead1..4 (by pose chain; -15/-5 dB) |
| Prize pickup | Prize |
| Bullet impacts on metal/armour | Metalbig, Metalshort, Ricocht1-3 (selection by hit type: guess) |
Several one-shot sites were not decoded to the Play call; the sample mapping for Metal*/Ricocht*/Bomber one-shot is a guess. Acceptance: a playable port needs at least: guns, explosions by distance, hit-on-player, crash, prize, soldier death, the seven loops.

## Open questions
- Exact index each one-shot site passes (the sound-object tables are per-pool; Play arguments were zero in all sites seen).
- Whether looping buffers are paused with the `P` key.
