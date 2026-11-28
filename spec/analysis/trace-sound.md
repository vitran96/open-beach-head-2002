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
