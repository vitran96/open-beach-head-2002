# Sound Trace Comparison (`T2`)

- Hook: `BH2.exe @ 0x401321` (`CALL 0x42AC3C`) -> COM `IDirectSoundBuffer` vtable (`+0x30` Play, `+0x3C` SetVolume, `+0x48` Stop) logged to `sound.bin` (`BH2S` v1).
- Port: `EV_SND_*` events per tick via `ctl-client` (`events` command).

## Run summary

| Run | Level | Seed | Ticks | Orig one-shots | Ours `EV_SND_*` | Matched | Diffs |
|---|---|---|---|---|---|---|---|
| snd-l1-weapons | 1 | 1 | 160 | 5 | 7 | 4 | 4 |
| snd-l24-weapons | 24 | 1 | 100 | 6 | 8 | 2 | 10 |
| snd-l1-combat | 1 | 1 | 1500 | 41 | 41 | 41 | 0 |
| snd-l4-combat | 4 | 1 | 1000 | 35 | 35 | 33 | 3 |
| snd-l1-s | 1 | 1 | 35 | 3 | 6 | 2 | 5 |

## `AUD-01..15` status

| ID | Item | Trace result | Detail |
|---|---|---|---|
| AUD-01 | Front-end music (preludio.xm / Menu.xm) | not traced | BH2002.exe only (BH2.exe has 0 music refs) |
| AUD-02 | Menu.xm pattern loop 12..31 | not traced | BH2002.exe only |
| AUD-03 | Sound set and voice counts (slots 0..66) | traced (orig) | 42 active slots observed in sound.bin; 67 COM slots hooked |
| AUD-04 | Explosion sample by distance (ExClose/ExFar/ExMuffle) | DIFF | snd_exclose 3/3 orig (6 ours); snd_exfar 6/6 orig (8 ours); snd_exmuffle 7/8 orig (7 ours) |
| AUD-05 | Engine loops with distance gain | traced (orig only) | Cobra.wav, Jet.wav, Truck.wav, Tank.wav, Bomber.wav, CH53.wav, C130.wav: 6 Play(loop), 3783 SetVol, 8 Stop (ours loops via eng_loops, no EV_SND_*) |
| AUD-06 | Kill sounds (ExFar instant kill, ExBig crash) | DIFF | snd_exfar 6/6 orig (8 ours); snd_crash 0/0 orig (0 ours) |
| AUD-07 | Bullet on armour (ricochet pick) | match | snd_armour 25/25 orig (25 ours) |
| AUD-08 | Soldier death variants & AltGun sample | DIFF | snd_mg 4/8 orig (11 ours); snd_soldead 0/0 orig (0 ours) |
| AUD-09 | Weapon sounds (MG, cannon, pistol, missile, flare) | DIFF | snd_mg 4/8 orig (11 ours); snd_cannon 0/2 orig (2 ours); snd_pistol 1/1 orig (1 ours); snd_missile 2/2 orig (2 ours); snd_flare 1/1 orig (1 ours); snd_cannonfar 8/8 orig (8 ours); snd_rifle 19/19 orig (19 ours) |
| AUD-10 | Sound-gated armour & soldier death rolls | not traced | requires sound-off combat run comparison |
| AUD-11 | S key / Fx option stops all sound | DIFF | orig Stop x7 (0x4017a4..0x401810) and suppressed Play; ours still emitted 6 EV_SND_* (3 orig) |
| AUD-12 | P pause freezes playing sounds | not triggered | no P-key pause in run |
| AUD-13 | Menu sounds (sonidos.dat 2/0/3) | not traced | BH2002.exe only |
| AUD-14 | Music during final card | not traced | BH2002.exe only |
| AUD-15 | Per-sample trim & master volume | traced (orig) | Soldead vols logged: none; SetVol calls: 3783 |

## Mismatches in `snd-l1-weapons` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 20 | snd_cannon:CannonClose.wav | - |
| 21 | - | snd_cannon:CannonClose.wav |
| 26 | - | snd_exfar:ExFar.wav |
| 46 | - | snd_exfar:ExFar.wav |

## Mismatches in `snd-l24-weapons` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 6 | - | snd_mg:AntiAir.wav |
| 7 | snd_mg:AntiAir.wav | - |
| 9 | - | snd_mg:AntiAir.wav |
| 10 | snd_mg:AntiAir.wav | - |
| 13 | - | snd_mg:AntiAir.wav |
| 14 | snd_mg:AntiAir.wav | - |
| 35 | snd_cannon:CannonClose.wav | - |
| 36 | - | snd_cannon:CannonClose.wav |
| 37 | - | snd_exclose:ExClose.wav |
| 47 | - | snd_exclose:ExClose.wav |

## Mismatches in `snd-l4-combat` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 464 | snd_exmuffle:ExMuffle.wav | snd_exclose:ExClose.wav |
| 980 | - | snd_hitplayer:ExHit.wav |
| 981 | snd_hitplayer:ExHit.wav | - |

## Mismatches in `snd-l1-s` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 16 | - | snd_mg:MachineGun.wav |
| 19 | - | snd_mg:MachineGun.wav |
| 29 | - | snd_mg:MachineGun.wav |
| 30 | snd_mg:MachineGun.wav | - |
| 32 | - | snd_mg:MachineGun.wav |

## Observed findings (`confirmed`)

1. **Level 1 idle combat (`snd-l1-combat`, 1500 ticks)**: 41/41 one-shot sounds match tick-for-tick and sample-for-sample (`snd_exclose` 3/3, `snd_exfar` 6/6, `snd_exmuffle` 7/7, `snd_armour` 20/20 across `Metalbig`/`Metalshort`/`Ricocht1..3`, `snd_rifle` 5/5).
2. **Level 4 idle combat (`snd-l4-combat`, 1000 ticks)**: `snd_cannonfar` 8/8, `snd_rifle` 14/14, `snd_armour` 5/5 match; 2 diffs caught:
   - Tick 464: `orig` plays `ExMuffle.wav` (`0x417da1`, gun-shell terrain hit plays `ExMuffle` unconditionally per `spec/re/derived-2026-11-27-sound.md` §4.1), while `ours` emits `EV_SND_EXCLOSE`.
   - Tick 980 vs 981: `snd_hitplayer:ExHit.wav` (`0x4189ad`) arrives 1 tick earlier in `ours`.
3. **Weapon & flare triggers (`snd-l1-weapons`, `snd-l24-weapons`)**: all 7 player/enemy weapon sounds captured with exact callers (`0x41efa3` `AntiAir.wav`, `0x41f49c` `MachineGun.wav`, `0x41fc1e` `CannonClose.wav`, `0x4208cc` `CannonFar.wav`, `0x420106` `Pistol.wav`, `0x42036f` `Missile.wav`, `0x4205bc` `Missile.wav` flare). Differences in those scripted runs: `BH2.exe` triggers `Cannon` inside `WM_LBUTTONDOWN` (1 tick earlier than `ours`), Twin MG fires 1 tick later (`7, 10, 14` vs `6, 9, 13`), and `BH2.exe` default aim `(yaw=0, pitch=0)` shoots out to sea (`|z| >= 15000`) while `ours` `(yaw=180, pitch=-12)` hits terrain (causing `ours`-only `ExFar`/`ExClose` at ticks 26/46 and 37/47).
4. **Mute (`S`) and Pause (`P`) (`snd-l1-s`, `snd-l1-sp`)**: pressing `S` (`0x4017a4..0x401810`) calls `IDirectSoundBuffer::Stop` on loop slots `20..26` (`0x14..0x1A`) and suppresses `Play`; `ours` mutes in `audio_fx()` while `game.c` still emits `EV_SND_MG`. Pressing `P` (`snd-l1-sp` partial run before pause halted the tick loop at tick 38) calls `Stop` on loop slots `20..26` at `0x40170a..0x401770`.
5. **Not triggered in these runs**: `AUD-06` (`ExBig.wav` aircraft crash), `AUD-08`/`AUD-15` (`Soldead1..4` kills and `-1500`/`-500` dB trim), `AUD-10` (sound-off combat run comparing `armour`/`soldead` rand rolls), and `AUD-01/02/13/14` (`BH2002.exe` front-end).

