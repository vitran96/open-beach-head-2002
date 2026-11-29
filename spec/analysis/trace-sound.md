# Sound Trace Comparison (`T2`)

- Hook: `BH2.exe @ 0x401321` (`CALL 0x42AC3C`) -> COM `IDirectSoundBuffer` vtable (`+0x30` Play, `+0x3C` SetVolume, `+0x48` Stop) logged to `sound.bin` (`BH2S` v1).
- Port: `EV_SND_*` events per tick via `ctl-client` (`events` command).

## Run summary

| Run | Level | Seed | Ticks | Orig one-shots | Ours `EV_SND_*` | Matched | Diffs |
|---|---|---|---|---|---|---|---|
| snd-l1-weapons | 1 | 1 | 160 | 5 | 5 | 5 | 0 |
| snd-l24-weapons | 24 | 1 | 100 | 6 | 6 | 6 | 0 |
| snd-l1-combat | 1 | 1 | 1500 | 41 | 41 | 41 | 0 |
| snd-l4-combat | 4 | 1 | 1000 | 35 | 35 | 35 | 0 |
| snd-l4-combat-muted | 4 | 1 | 1000 | 0 | 0 | 0 | 0 |
| snd-l1-s | 1 | 1 | 35 | 3 | 3 | 3 | 0 |
| snd-l1-sp | 1 | 1 | 39 | 3 | 3 | 3 | 0 |
| snd-l3-soldead | 3 | 2 | 1700 | 251 | 264 | 164 | 140 |
| lvl-55-s3 | 55 | 3 | 1185 | 123 | 148 | 51 | 117 |

## `AUD-01..15` status

| ID | Item | Trace result | Detail |
|---|---|---|---|
| AUD-01 | Front-end music (preludio.xm / Menu.xm) | not traced | BH2002.exe only (BH2.exe has 0 music refs) |
| AUD-02 | Menu.xm pattern loop 12..31 | not traced | BH2002.exe only |
| AUD-03 | Sound set and voice counts (slots 0..66) | traced (orig) | 54/67 slots observed (AntiAir 3/10, MachineGun 10/10, Ricocht3 2/2, Pistol 1/2, Rifle 4/4, Missile 2/2, CannonClose 1/2, CannonFar 2/2, ExClose 4/4, ExFar 4/4, ExMuffle 6/6, ExHit 1/2) |
| AUD-04 | Explosion sample by distance (ExClose/ExFar/ExMuffle) | match | snd_exclose 8/8 orig (8 ours); snd_exfar 8/8 orig (8 ours); snd_exmuffle 16/16 orig (16 ours) |
| AUD-05 | Engine loops with distance gain | traced (orig only) | Cobra.wav, Jet.wav, Truck.wav, Tank.wav, Bomber.wav, CH53.wav, C130.wav: 12 Play(loop), 9543 SetVol, 31 Stop (ours loops via eng_loops, no EV_SND_*) |
| AUD-06 | Kill sounds (ExFar instant kill, ExBig crash) | DIFF | snd_exfar 8/8 orig (8 ours); snd_crash 0/1 orig (1 ours) (vols: -184) |
| AUD-07 | Bullet on armour (ricochet pick) | DIFF | snd_armour 95/202 orig (225 ours) |
| AUD-08 | Soldier death variants & AltGun sample | DIFF | snd_mg 59/59 orig (59 ours); snd_soldead 0/2 orig (0 ours) (Soldead2:1/0, Soldead4:1/0) |
| AUD-09 | Weapon sounds (MG, cannon, pistol, missile, flare) | DIFF | snd_mg 59/59 orig (59 ours); snd_cannon 2/2 orig (2 ours); snd_pistol 1/1 orig (1 ours); snd_missile 2/2 orig (2 ours); snd_flare 1/1 orig (1 ours); snd_cannonfar 16/17 orig (19 ours); snd_rifle 88/134 orig (148 ours) |
| AUD-10 | Sound-gated armour & soldier death rolls | DIFF | snd-l4-combat-muted: 0 orig / 0 ours one-shots; rng diff (2521957590 vs 3422076290) |
| AUD-11 | S key / Fx option stops all sound | match | orig Stop x21 (0x4017a4..0x401810) and suppressed Play; ours matched 0/0 (0 EV_SND_* while muted) |
| AUD-12 | P pause freezes playing sounds | match | orig Stop x7 on loops 0x14..0x1A (0x40170a..0x401770); ours 3/3 |
| AUD-13 | Menu sounds (sonidos.dat 2/0/3) | not traced | BH2002.exe only |
| AUD-14 | Music during final card | not traced | BH2002.exe only |
| AUD-15 | Per-sample trim & master volume | traced (orig) | Tank[-6499..-430]x1728; Truck[-6495..-1112]x2949; Jet[-3734..-1]x1140; Cobra[-4484..-3]x2936; C130[-3745..-25]x790; ExBig[-184..-184]x1; Soldead(Soldead2=-500 Soldead4=-500) |

## Mismatches in `snd-l3-soldead` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 1265 | snd_armour:Ricocht2.wav, snd_rifle:Rifle.wav | snd_rifle:Rifle.wav |
| 1272 | snd_armour:Metalbig.wav, snd_rifle:Rifle.wav | snd_rifle:Rifle.wav |
| 1274 | snd_rifle:Rifle.wav, snd_rifle:Rifle.wav | snd_armour:Ricocht1.wav, snd_rifle:Rifle.wav, snd_rifle:Rifle.wav |
| 1275 | snd_armour:Ricocht2.wav | - |
| 1279 | snd_armour:Metalbig.wav, snd_armour:Metalbig.wav | snd_armour:Ricocht2.wav |
| 1281 | snd_armour:Metalbig.wav, snd_armour:Metalbig.wav, snd_rifle:Rifle.wav | snd_armour:Ricocht1.wav, snd_rifle:Rifle.wav |
| 1283 | snd_armour:Metalbig.wav, snd_armour:Ricocht1.wav | snd_armour:Metalbig.wav |
| 1285 | snd_armour:Ricocht3.wav | snd_armour:Metalbig.wav |
| 1287 | snd_armour:Metalbig.wav | - |
| 1291 | snd_armour:Metalshort.wav | - |
| 1299 | snd_armour:Metalbig.wav | - |
| 1301 | - | snd_rifle:Rifle.wav |
| 1303 | - | snd_armour:Metalbig.wav |
| 1305 | snd_rifle:Rifle.wav | - |
| 1307 | snd_rifle:Rifle.wav | snd_armour:Ricocht3.wav |
| 1311 | - | snd_armour:Metalshort.wav |
| 1315 | - | snd_armour:Metalshort.wav |
| 1319 | - | snd_armour:Metalshort.wav |
| 1323 | - | snd_armour:Metalbig.wav |
| 1325 | snd_armour:Ricocht2.wav, snd_rifle:Rifle.wav | - |

## Mismatches in `lvl-55-s3` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 730 | snd_armour:Ricocht2.wav | snd_armour:Ricocht3.wav |
| 733 | snd_armour:Ricocht2.wav | snd_armour:Metalshort.wav |
| 734 | snd_armour:Ricocht3.wav | snd_armour:Metalshort.wav |
| 735 | snd_armour:Metalbig.wav | snd_armour:Ricocht3.wav |
| 737 | snd_armour:Metalbig.wav | snd_armour:Ricocht1.wav |
| 738 | snd_armour:Ricocht3.wav | snd_armour:Ricocht2.wav |
| 739 | snd_armour:Metalshort.wav | snd_armour:Metalbig.wav |
| 741 | snd_armour:Ricocht1.wav | snd_armour:Ricocht3.wav |
| 742 | snd_armour:Metalshort.wav | snd_armour:Ricocht2.wav |
| 745 | snd_armour:Metalbig.wav | snd_armour:Ricocht1.wav |
| 746 | snd_armour:Ricocht3.wav | snd_armour:Metalbig.wav |
| 748 | snd_armour:Metalshort.wav | snd_armour:Ricocht2.wav |
| 749 | snd_armour:Ricocht2.wav | snd_armour:Ricocht3.wav |
| 750 | snd_armour:Metalshort.wav | snd_armour:Ricocht3.wav |
| 752 | snd_armour:Metalbig.wav | snd_armour:Metalshort.wav |
| 753 | snd_armour:Metalshort.wav | snd_armour:Ricocht3.wav |
| 754 | snd_armour:Metalshort.wav | snd_armour:Metalbig.wav |
| 759 | snd_crash:ExBig.wav | - |
| 771 | - | snd_crash:ExBig.wav |
| 794 | snd_armour:Metalbig.wav | snd_armour:Ricocht3.wav |

## AUD-15 trim comparison (Part B M6-c)

Original values come from the `SetVolume` (op 2) and `Play` (op 1) records of every `sound.bin` under `out/trace/*/` (every run folder with a sound.bin, read-only aggregation script `out/ws/lane-V/out/aud15-agg.mjs`). Units are DirectSound hundredths of dB; linear gain is `10^(v/2000)`. Our `DEF[]` trim is in dB (linear `10^(dB/20)`), so `-5 dB` equals `-500` hundredths.

Observed original values are not one fixed trim per sound. For the engine loops they are distance attenuations that ramp across the loop's life. For the one-shots the only non-zero values are ExBig and two Soldead variants.

| Sound (slot) | Original values (hundredths dB) | Original linear | Our value | Match |
|---|---|---|---|---|
| AntiAir, MachineGun, Ricocht1..3, Metalbig, Metalshort, Pistol, Rifle, Missile, Cannon*, ExClose, ExFar, ExMuffle, ExHit, Prize (observed slots) | Play 0, SetVol none | 1.000 | 0 dB, `src/audio/audio.c:11-19` | yes |
| ExBig (0x3e) | Play -184 (n=1), SetVol -184 (n=1) | 0.809 | 0 dB, `src/audio/audio.c:19` | **no** |
| Soldead2 (0x40) | Play -500 (n=1) | 0.562 | -5 dB = -500, `src/audio/audio.c:20` | yes |
| Soldead4 (0x42) | Play -500 (n=1) | 0.562 | -5 dB = -500, `src/audio/audio.c:21` | yes |
| Soldead1 (0x3f), Soldead3 (0x41) | not observed in any run | unknown | -15 dB = -1500, `src/audio/audio.c:20-21` | unknown |
| Tank (0x14) loop | Play -6481..-6500; SetVol -6500..-67 (ramped) | 0.00056 .. 0.93 | distance gain, `src/audio/audio_logic.c:6,10-13`; trim 0 dB at `src/audio/audio.c:11`; applied `src/audio/audio.c:99-101` | unknown (limit matches: cut-off 6501 vs max seen 6500; exact d mapping not traced) |
| Truck (0x15) loop | Play -6481..-6500; SetVol -6500..-48 (ramped) | 0.00056 .. 0.94 | same as Tank (LOOP shift 0, limit 6501) | unknown (same as Tank) |
| Jet (0x16) loop | Play -3729..-3750; SetVol -3750..0 | 0.0133 .. 1.0 | distance gain, shift 3, limit 30001 (max attenuation 3750), `src/audio/audio_logic.c:6,10-13` | unknown (max attenuation matches exactly; mapping not traced) |
| Bomber (0x17) loop | SetVol -4492..-9 (Play not observed) | 0.00562 .. 0.998 | distance gain, shift 2, limit 18001 (max 4500), `src/audio/audio_logic.c:6` | unknown (limit consistent) |
| Cobra (0x18) loop | Play -4466..-4490; SetVol -4490..0 | 0.0056 .. 1.0 | distance gain, shift 2, limit 18001 (max 4500), `src/audio/audio_logic.c:6` | unknown (limit consistent) |
| CH53 (0x19) loop | Play -4466..-4494; SetVol -4496..-10 | 0.0056 .. 0.995 | distance gain, shift 2, limit 18001 (max 4500), `src/audio/audio_logic.c:6` | unknown (limit consistent) |
| C130 (0x1a) loop | Play -3142..-3749; SetVol -3749..-25 | 0.0133 .. 0.944 | distance gain, shift 3, limit 30001 (max 3750), `src/audio/audio_logic.c:6` | unknown (max attenuation matches exactly) |
| Master volume (primary buffer) | not captured (hook is on the secondary buffer vtable only) | unknown | `audio_master` never called; SDL/raylib default 1.0, `src/audio/audio.c:122` | unknown |

Mismatches:

- lane-N follow-up: ExBig, expected -184 hundredths dB (linear 0.809, about -1.84 dB) on Play and SetVolume, actual 0 dB (linear 1.0) at `src/audio/audio.c:19`.

Cells marked unknown: Soldead1 and Soldead3 (no trace), every loop's exact distance-to-attenuation mapping (only the limits and ranges can be checked from traces, not the per-frame `d`), and the master volume (the trace never hooks the primary buffer). The loop attenuation formula itself is documented at `spec/audio/audio.md` SPEC-AUDIO-005.
