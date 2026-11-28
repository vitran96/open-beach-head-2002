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
| snd-l1-s | 1 | 1 | 35 | 3 | 3 | 3 | 0 |

## `AUD-01..15` status

| ID | Item | Trace result | Detail |
|---|---|---|---|
| AUD-01 | Front-end music (preludio.xm / Menu.xm) | not traced | BH2002.exe only (BH2.exe has 0 music refs) |
| AUD-02 | Menu.xm pattern loop 12..31 | not traced | BH2002.exe only |
| AUD-03 | Sound set and voice counts (slots 0..66) | traced (orig) | 42 active slots observed in sound.bin; 67 COM slots hooked |
| AUD-04 | Explosion sample by distance (ExClose/ExFar/ExMuffle) | match | snd_exclose 3/3 orig (3 ours); snd_exfar 6/6 orig (6 ours); snd_exmuffle 8/8 orig (8 ours) |
| AUD-05 | Engine loops with distance gain | traced (orig only) | Cobra.wav, Jet.wav, Truck.wav, Tank.wav, Bomber.wav, CH53.wav, C130.wav: 6 Play(loop), 3783 SetVol, 8 Stop (ours loops via eng_loops, no EV_SND_*) |
| AUD-06 | Kill sounds (ExFar instant kill, ExBig crash) | match | snd_exfar 6/6 orig (6 ours); snd_crash 0/0 orig (0 ours) |
| AUD-07 | Bullet on armour (ricochet pick) | match | snd_armour 25/25 orig (25 ours) |
| AUD-08 | Soldier death variants & AltGun sample | match | snd_mg 8/8 orig (8 ours); snd_soldead 0/0 orig (0 ours) |
| AUD-09 | Weapon sounds (MG, cannon, pistol, missile, flare) | match | snd_mg 8/8 orig (8 ours); snd_cannon 2/2 orig (2 ours); snd_pistol 1/1 orig (1 ours); snd_missile 2/2 orig (2 ours); snd_flare 1/1 orig (1 ours); snd_cannonfar 8/8 orig (8 ours); snd_rifle 19/19 orig (19 ours) |
| AUD-10 | Sound-gated armour & soldier death rolls | not traced | requires sound-off combat run comparison |
| AUD-11 | S key / Fx option stops all sound | traced (orig) | orig Stop x7 (0x4017a4..0x401810) and suppressed Play; ours matched 3/3 (0 EV_SND_* while muted) |
| AUD-12 | P pause freezes playing sounds | not triggered | no P-key pause in run |
| AUD-13 | Menu sounds (sonidos.dat 2/0/3) | not traced | BH2002.exe only |
| AUD-14 | Music during final card | not traced | BH2002.exe only |
| AUD-15 | Per-sample trim & master volume | traced (orig) | Soldead vols logged: none; SetVol calls: 3783 |
