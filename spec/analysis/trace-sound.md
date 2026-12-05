# Sound Trace Comparison (`T2`, part 7 batch `S4-a`)

- Hook: `BH2.exe @ 0x401321` (`CALL 0x42AC3C`) -> COM `IDirectSoundBuffer` vtable (`+0x30` Play, `+0x3C` SetVolume, `+0x48` Stop) logged to `sound.bin` (`BH2S` v1).
- Port: `EV_SND_*` events per tick via `ctl-client` (`events` command).
- Command: `node tools/trace/sound.mjs --batch --out out/trace/sound-p7.md` (9 runs, the default suite). Raw report: `out/trace/sound-p7.md`; previous: `out/trace/sound-p6b.md`.

## Run summary (part 7)

| Run | Level | Seed | Ticks | Orig one-shots | Ours | Matched | Diffs |
|---|---|---|---|---|---|---|---|
| snd-l1-weapons | 1 | 1 | 160 | 5 | 5 | 5 | 0 |
| snd-l24-weapons | 24 | 1 | 100 | 6 | 6 | 6 | 0 |
| snd-l1-combat | 1 | 1 | 1500 | 41 | 41 | 41 | 0 |
| snd-l4-combat | 4 | 1 | 1000 | 35 | 35 | 35 | 0 |
| snd-l4-combat-muted | 4 | 1 | 1000 | 0 | 0 | 0 | 0 |
| snd-l1-s | 1 | 1 | 35 | 3 | 3 | 3 | 0 |
| snd-l1-sp | 1 | 1 | 39 | 3 | 3 | 3 | 0 |
| snd-l3-soldead | 3 | 2 | 1700 | 251 | 257 | 219 | 47 |
| lvl-55-s3 | 55 | 3 | 1185 | 123 | 123 | 123 | 0 |

Eight of nine runs match to the tick. The only dirty run is `snd-l3-soldead` (a soldier crowd under sustained MG fire from tick 1550); everything before tick 1563 matches.

## Rows AUD-03 / 05 / 07 / 08 / 09 / 10 (part 7)

| Row | Counts matched (orig / ours) | First diff | Status |
|---|---|---|---|
| AUD-03 sound set and voice counts | 54 of 67 slots observed in the original (AntiAir 3/10, MachineGun 10/10, Ricocht3 2/2, Pistol 1/2, Rifle 4/4, Missile 2/2, CannonClose 1/2, CannonFar 2/2, ExClose 4/4, ExFar 4/4, ExMuffle 6/6, ExHit 1/2); a trace-only row, no ours side | none (a coverage row; the unseen slots are voices the suite never needs, e.g. AntiAir voices 3..9, Soldead1/3, Prize) | traced |
| AUD-05 engine loops | orig only: 12 Play(loop), 9543 SetVol, 31 Stop over 7 loops; ours loops go through `eng_loops`, no `EV_SND_*`, so no per-tick comparison | not comparable (the distance-gain mapping is unverified, see the AUD-15 section) | traced (orig only) |
| AUD-07 armour ricochet pick | `snd_armour` 188 of 202 orig matched (ours 206); lvl-55-s3 armour all matched | `snd-l3-soldead` tick 1563: orig Metalbig, ours Ricocht2 | DIFF, 14 orig events unmatched, all in one run |
| AUD-08 soldier death variants | `snd_mg` 59/59; `snd_soldead` 0 of 2 matched (orig Soldead2 + Soldead4, ours Soldead2 x2) | tick 1598 orig Soldead2 (ours none, ours has Soldead2 only at 1613); tick 1613 orig Soldead4, ours Soldead2 | DIFF |
| AUD-09 weapon sounds | `snd_mg` 59/59, `snd_cannon` 2/2, `snd_pistol` 1/1, `snd_missile` 2/2, `snd_flare` 1/1, `snd_cannonfar` 17/17, `snd_rifle` 119 of 134 (ours 137) | `snd-l3-soldead` tick 1573: ours Rifle, orig none (ours emits 137 Rifle against 134, 15 orig Rifle events unmatched) | DIFF, rifle only |
| AUD-10 sound-gated rolls | `snd-l4-combat-muted` 0/0 one-shots, RNG state equal at the end (was DIFF with different RNG in p6b) | none | match |

Also changed to match since p6b: AUD-06 (`snd_crash` 1/1, was 0/1).

## What changed since the previous batch (`sound-p6b.md`)

- AUD-10: DIFF -> match (muted run rng now equal).
- AUD-06: DIFF -> match (`snd_crash` 1/1 instead of 0/1; the ExBig sound is no longer missing).
- AUD-07: 188/202 both times; ours 209 -> 206 (fewer extra armour sounds).
- AUD-08: ours Soldead 1 -> 2 events; Soldead1 spurious event gone, now Soldead2 twice (orig Soldead2 + Soldead4).
- AUD-09: rifle 120 -> 119 of 134 (ours 137 both times); every other weapon event still 100 percent.
- `snd-l3-soldead`: 259 ours / 220 matched / 46 diffs -> 257 / 219 / 47. Net unchanged; only the first-20 table moved (tick 1598 and 1613).
- `lvl-55-s3`: 123/123 in both (it was 51/123 in part 6a).

## Mismatch cause (all from one run)

The table below (first 20 of `snd-l3-soldead`) shows a desync, not a wrong lookup table. From tick 1563 the original and ours hit armour on different ticks (ours lags or leads by 1..2 ticks), ours fires 3 extra Rifle events at ticks 1573, 1579, 1586, and the two death variants end up swapped. The armour pick itself is proven correct by `lvl-55-s3` (123/123) and by 188 of 202 events in this run, so the first mismatch at 1563 is a different RNG draw order or hit tick inside the soldier crowd, upstream of the sound call.

## Ranked card list (audio)

1. **A-1 soldier crowd hit order / RNG draws under MG fire (fixes AUD-07, 08, 09 together).** Compare per-tick RNG state and soldier states of `snd-l3-soldead` (level 3, seed 2, aim script from `DEFAULT_SUITE`) from tick 1550 with `tools/trace/levels.mjs` / lockstep, find the first tick where our draw count differs from the original (first sound diff: 1563). Spec: SPEC-GAME soldier hit and death rolls (see SPEC-GAME-096b, SPEC-AUDIO-003 for the variants); bytes: soldier hit routine `0x4249e9` and `0x41652f` (F7-h), armour roll site of `snd_armour`, death-variant roll site of `snd_soldead`.
2. **A-2 extra Rifle events (AUD-09).** Ours emits 3 more Rifle events than the original from tick 1573 (rifleman fire timer). Probably the same desync as A-1; check after A-1, otherwise the rifleman fire timer / line-of-sight gate.
3. **A-3 ExBig trim (AUD-15).** Original Play and SetVolume are -184 hundredths dB (linear 0.809) for ExBig; our `src/audio/audio.c` DEF entry was 0 dB when last checked. Re-check; this is a one-line trim, SPEC-AUDIO-015.
4. **A-4 menu and music rows (AUD-01/02/13/14).** Not traceable with `sound.mjs`: the hook is on `BH2.exe`, menu sounds are in `BH2002.exe` (see the AUD-13 note in `spec/analysis/trace-ui.md` if present, or the S3-a report).

## Mismatches in `snd-l3-soldead` (first 20)

| Tick | Orig (`event:wav`) | Ours (`event:wav`) |
|---|---|---|
| 1563 | snd_armour:Metalbig.wav, snd_mg:MachineGun.wav | snd_armour:Ricocht2.wav, snd_mg:MachineGun.wav |
| 1565 | snd_armour:Ricocht3.wav, snd_rifle:Rifle.wav | snd_armour:Ricocht1.wav, snd_rifle:Rifle.wav |
| 1567 | snd_armour:Metalshort.wav | snd_armour:Ricocht3.wav |
| 1569 | snd_armour:Ricocht1.wav, snd_mg:MachineGun.wav | snd_armour:Metalshort.wav, snd_mg:MachineGun.wav |
| 1573 | - | snd_rifle:Rifle.wav |
| 1579 | - | snd_rifle:Rifle.wav |
| 1580 | snd_rifle:Rifle.wav | - |
| 1584 | snd_mg:MachineGun.wav | snd_armour:Metalbig.wav, snd_mg:MachineGun.wav, snd_rifle:Rifle.wav |
| 1586 | - | snd_rifle:Rifle.wav |
| 1593 | snd_mg:MachineGun.wav | snd_mg:MachineGun.wav, snd_rifle:Rifle.wav |
| 1594 | snd_armour:Metalshort.wav | snd_armour:Metalbig.wav |
| 1596 | snd_armour:Metalshort.wav, snd_armour:Ricocht1.wav, snd_mg:MachineGun.wav, snd_rifle:Rifle.wav | snd_armour:Ricocht2.wav, snd_mg:MachineGun.wav |
| 1598 | snd_armour:Metalshort.wav, snd_soldead:Soldead2.wav | snd_armour:Ricocht3.wav |
| 1599 | snd_mg:MachineGun.wav, snd_rifle:Rifle.wav | snd_mg:MachineGun.wav |
| 1600 | snd_armour:Metalbig.wav | snd_armour:Ricocht2.wav |
| 1602 | snd_mg:MachineGun.wav, snd_rifle:Rifle.wav | snd_mg:MachineGun.wav |
| 1606 | snd_hitplayer:ExHit.wav | - |
| 1607 | snd_rifle:Rifle.wav | - |
| 1608 | snd_mg:MachineGun.wav | snd_mg:MachineGun.wav, snd_rifle:Rifle.wav |
| 1613 | snd_soldead:Soldead4.wav | snd_soldead:Soldead2.wav |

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

## S4 card B result (2026-12-05, `out/trace/sound-s4-before.md` -> `out/trace/sound-s4-after.md`)

Before the card (current tree, cached original traces): `snd-l3-soldead` 251 orig / 252 ours / 250 matched / 2 diffs (tick 1598: orig Metalshort + Soldead2, ours no Soldead2; tick 1700: ours two events the original never ran). After SPEC-GAME-124 (80-row bullet ring walked in row order, soldier state `0x21` advances the cursor): 251 / 253 / 251 matched, one diff at tick 1700 only, which is our step labelled `ticks` (the original ran frames 0..1699); `diffSoundEvents` now bounds our side to `ticks`, so the run is 0 diffs. Every other run in the suite stays 0 (`snd-l1-combat`, `snd-l4-combat`, `snd-l4-combat-muted`, `snd-l1-weapons`, `snd-l24-weapons`, `snd-l1-s`, `snd-l1-sp`, `lvl-55-s3`). Lockstep ours-only seeds 1, 2 over every row of `lockstep-baselines.tsv` (56 rows): 0 regressions, 0 gains; levels 3, 4, 32, 79, 95 (seed 1) and 70 (seeds 1..3) match whole (`out/trace/s4-levels-a.md`, `-b.md`).
