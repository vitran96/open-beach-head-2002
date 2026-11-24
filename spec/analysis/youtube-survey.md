# Third-party playthrough videos of the original: survey and plan (YT cards)
- Card: YT-00 (survey)   - Author tier: planner   - Date: 2026-11-24
- Sources: 36 local video files (35 maintainer-supplied in `out/youtube-video-all-level/`, plus `out/ref/youtube/L23-*.mkv`); inventory `out/analysis/yt/inventory.tsv` (ids `Y01..Y36`); sample sheets `out/analysis/yt/sheets/`; `out/re/P1-10/levels.tsv` (our `Level_NN` parse); `spec/re/exe-map.md` (frame wait 0x401E17..0x401E64). Decision record: ADR-0023 (proposed).
- Status: survey done; cards YT-01..YT-11 proposed. Nothing derived from the videos is committed (ADR-0002/0017); findings below are numbers and descriptions in our own words.
- Evidence format: `Yxx t=SSS.sss` (inventory id, seconds into the file).

## 1. Verdict
**Feasible and worth it.** The footage is clean full-screen gameplay of the original on real Windows hardware, about 30 distinct frames per second, HUD fully readable (SHIELD, ENEMY bar, `Level N`, AMMO, FLARES, weapon icons). It covers 86 of the 99 level files, including 9 night levels and the post-99 loop. It is the only source we have of the original at its native speed and of a long human play-through. It cannot replace the probe (ADR-0022) for internals (states, angles, slots, rand), but it is the oracle for "what a player of the original saw": rates, durations, sequences, level content and looks.

**Top finding (needs the maintainer, D-YT1):** on the uploader's Windows the game ran at **32 ticks/s, not 34.5**. The level-end banner "NEXT LEVEL..." (the 150-tick countdown, SPEC-UI-088 / shared message counter) lasts 4.63..4.70 s in all 6 instances measured (Y01 t=69.04..73.71 at 24 fps; Y05 t=182.3, 317.4, 509.9, 738.8, 914.6 at 30 fps, each 4.63..4.70 s). 150 ticks x 31.25 ms = 4.69 s. Cause, from the code: the wait loop accepts a tick when GetTickCount has advanced by more than 28 ms (0x401E2D). On NT-family Windows GetTickCount moves in 15.625 ms steps, so the first value above 28 is 31.25 ms: **one tick = two timer steps = 31.25 ms = 32 ticks/s**. Under Wine GetTickCount moves in 1 ms steps, so we measured 28.7 ms (rec1, 34.5/s). Both are the same code; the rate is a property of the OS timer. A frame that renders slower than 31.25 ms would drop the rate to 21.3/s (three steps), so the rate on real machines is quantised, not smooth.

## 2. Inventory (`out/analysis/yt/inventory.tsv`)
| Item | Fact |
|---|---|
| Files | 35 mp4 (3.1 GB, 4 h 35 min) + 1 mkv (2 min 20 s). H.264, AAC stereo 44.1 kHz. |
| Picture | 1280x718 (Y05, Y07..Y36) or 1280x720 (Y01..Y04); Y06 (other uploader) 1920x1080 at 12.8 fps. The game is 800x600 stretched to 16:9 (HUD box 172x26 px = 108x22 x 1.6/1.2). Measure horizontal sizes /1.6, vertical /1.2. |
| Frame rate | 30 fps; Y01, Y02 24 fps, Y03 25 fps (re-encoded: at 24 fps only ~21 distinct frames/s). At 30 fps every frame is distinct (mpdecimate, 30 s samples of Y04, Y05, Y27), so the game rendered at >= 30 fps: one video frame = 1.07 ticks at 32/s. |
| Levels | Files claim 1-35, 37-50, 55-65, 70-80, 85-94, 100-103, 108. Post-99 files show the HUD as `Level 100` etc. and play `Level_91 + n % 10` (Y32 `Level 100` is the tank-heavy Level_91). Net level files covered: 1-35, 37-50, 55-65, 70-80, 85-94, 99 = 86. |
| Missing | Level files 36, 51-54, 66-69, 81-84, 95-98 (17). All 17 are **night levels** (night set: 11, 12, 21-24, 36-39, 51-54, 66-69, 81-84, 95-98), so the uploader probably published night levels elsewhere. Night levels we do have: 11, 12, 21-24, 37-39 (+ Y06, level 23 from another uploader at 12.8 fps). |
| Duplicates | Y33/Y34 (101-102) byte-identical. "Level 94 (1)" (Y31) is **mislabelled**: its HUD shows `Level 99` (t=150) -> it is the only copy of level 99. |
| Overlays | Channel intro (white "SUBSCRIBED" card, ~5 s), the front-end before play (Infogrames logo, title, PLAY), outro cards ("SUBSCRIBE", "THANKS FOR WATCHING", a video-cutter logo). No webcam or on-screen overlay seen during play. |
| Editing | The outro shows the files were cut with a video editor: **cuts inside a level are possible** (Y09 is 7 min for one level with no 4.6 s level-end banner in the file). Any duration spanning a cut is invalid; YT-02 detects cuts. |
| Audio | Game audio track present; commentary and music overlay not checked (YT-01). |
| Version | Infogrames-published retail build (logo at start). Same HUD and levels as our copy so far; YT-04 confirms per level. |

## 3. What the footage can answer
"Settle" = enough to write a spec number or verdict. "Corroborate" = supports or contradicts a value that the probe or REA must still fix. "Cannot" = not visible.

| Question | KNOWN-GAPS / card | Video | How |
|---|---|---|---|
| Real tick rate on Windows | row 15 (SPEC-GAME-048, spawning.md "34.5") | **settle** | 150-tick banner (done: 32/s); YT-03 adds >= 20 banners and two other fixed-tick periods |
| Level content per level: kinds present, day/night, spotlight, flares, which gun (AltGun/AltGun2/none), ammo start | row 22, FT-28 (look part), fmt-level.md | **settle** | per-level contact sheets vs `levels.tsv` (YT-04) |
| Post-99 loop (`Level_91 + n % 10`) | carried-over item | **settle** | Y32..Y36 content vs Level_91..99 (YT-04) |
| Night look: spotlight cone, darkness, flare light radius and life, which units are lit | rows 22, 33, FT-26 (look part) | **settle** (look), cannot (mask 0x462240 meaning) | YT-08 |
| Fire rate per gun, cannon cooldown, ammo per shot (HUD AMMO), flash frames, banner lengths | row 23, FT-20, weapons-esc-rec2 "Differs" and "rifle identity" | **settle** at +-1 tick over long bursts | YT-05 (flash periodicity on a fixed crop, many shots) |
| Prize crates under parachutes and what each gives (shield/ammo/missiles/flares jump in the HUD) | `hdrop/adrop/pdrop/mdrop` meaning is a guess in fmt-level.md | **settle** (effect), corroborate (which keyword) | YT-06 |
| Paratrooper fall time and landing | row 32, FT-25 (fall part) | **settle** (large against the sky) | YT-07 |
| Hanging parachutist hit by gunfire | row 34, FT-25 (rule part) | corroborate | YT-07 notes kills of hanging troops |
| Spawn order and approach side per level (`Delay`, North/South/...) | FT-28, SPEC-GAME spawning | corroborate | first-seen order and screen side; visibility hides exact ticks (YT-04) |
| ENEMY bar progression, shield loss per hit | rows 17, F-B2 | corroborate | HUD crops at events (YT-04 notes; no own card) |
| APC exit queue spacing, ramp sign | rows 28, 29, FT-21, FT-22 | corroborate at best | needs a close APC; YT-09 timeboxed hunt |
| Soldier run/strafe, aim pose, grenade end | rows 30, 31, 35, FT-23, FT-24 | corroborate at best | soldiers 10..25 px when close; YT-09 |
| States 0x32..0x34 meaning | FT-27 | cannot | internals |
| Flare mask word 0x462240 | row 33 (meaning part) | cannot | internals |
| Resolution hand checks | row 36, FT-29 | cannot | ours only |
| Game-over banner timing | SPEC-UI-088 | maybe | none found yet (Y09 scan); uploader may have cut deaths |
| Surprises not in our specs | - | **settle** (existence) | every YT-04 goldfish lists anything not in its level row (seen so far: twin side-mounted AA guns, a rotary gun, crates on parachutes, black smoke columns) |

## 4. Segmenting a long video cheaply (no OCR installed: no tesseract, gocr, ocrad, OpenCV)
One ffmpeg pass per file at full rate over three tiny crops, `signalstats` per frame, written as numbers; no frames saved. Cost measured: 65 s CPU for a 17-min file; all 4 h 35 min in about 6 min with 4 files in parallel (cap 4, rule 4).
1. **Banner box** (crop 160x16 at 560,352 of 1280x718): `YMIN < 60 and YMAX > 200` = dark box with white text. A run of 4.5..4.8 s is "NEXT LEVEL..."; shorter runs are false hits (explosions, night). Other lengths are kept as candidates (GAME OVER) and checked by eye once.
2. **HUD present** (crop of the SHIELD box border, top left): absent = intro, front-end, outro, editor cards.
3. **Level box** (crop 200x34 at 540,0): a tiny grey thumbnail hash per frame; a change of hash with the HUD present = new level number. No OCR: levels are numbered by counting from the file's claimed range, then **one montage of all level-box crops per file** (one image) is read by a goldfish to confirm the numbers (that is how Y31 = level 99 was found).
4. **Cuts**: a full-frame difference spike plus a jump in the AMMO/ENEMY boxes without a banner = editor cut; segment boundaries are kept, durations across a cut are dropped.
Output: `segments.tsv` (file, level, start, end, kind = intro|menu|play|banner|outro|cut, notes).

**Frame budget for agents** (images cost context; numbers are cheap):
- Numbers first: every timing question is answered from signalstats/diff series on a fixed crop, not by looking at frames.
- Looking: contact sheets only, 6x6 tiles at 320 px (one 1920x1080 image) or native-size crops of <= 400x200. At most 8 images per goldfish, 1 sheet per level, 1 montage per file for labels.
- Never read raw frame sequences. Every image an agent reads is written under `out/analysis/yt/` so a reviewer can re-open it.

## 5. How this combines with Phase T (ADR-0022, `spec/ROADMAP-FIDELITY.md`)
- **Two oracles, two jobs.** The probe trace gives exact internals at a fixed 29 ms fake tick (tick numbers are independent of the rate). The videos give the native behaviour in wall-clock time; divide by 31.25 ms to get ticks. Every timing value in the video must equal the trace value in ticks: that cross-check validates the probe (e.g. banner 150 ticks in the trace = 4.69 s in Y05).
- **Validates ours** without the original running: our sim is tick-based, so a YT timing in ticks is a direct acceptance value for a play test (fire period, flash ticks, paratrooper fall ticks, banner ticks).
- **Changes to Phase T cards:**
  - FT-20 part 1 ("re-read rec2 with H1 at 34.5") is **replaced** by YT-03/YT-05 (native rate, many shots). FT-20 part 2 (trace) stays.
  - FT-28 look part and FT-26 "Xvfb shot pair" are **replaced** by YT-04/YT-08 (night under Xvfb never rendered level 23 anyway, STATE.md). FT-28 shrinks to the trace numbers (tank brake/fire ticks).
  - FT-25 fall part can close on video (YT-07); the hit rule stays REA + trace.
  - FT-21, FT-22, FT-23, FT-24, FT-27, T4: **unchanged** (video only corroborates). FT-29: unrelated.
  - T1/T2 harness cards: unchanged; the video work needs none of them and runs in parallel.
- **Tick rate decision (D-YT1)** touches `T_TICK_HZ`, SPEC-GAME-048 and every "ms" value in the specs; it is the only code-relevant output that can land before Phase T.

## 6. Cards
Tiers: G goldfish, E elephant, P planner. Every card: ponytail full, `ponytail:ponytail-review`, `jj commit` of the committed outputs only, a STATE.md line. Inputs listed are complete; outputs under `out/` are never committed. Scripts are Node `.mjs`, built-ins only, calling the installed `ffmpeg`/`magick`.

| ID | Tier | Goal | Inputs | Output | Acceptance | Par. / depends |
|---|---|---|---|---|---|---|
| YT-01 | G | Event scan script: per file, per frame, the 3 crop stats of section 4 plus full-frame difference; also audio check (silence/music/voice by ear is not possible: report `volumedetect` mean per minute only) | inventory.tsv, section 4 crops, ffmpeg | `scripts/yt/scan.mjs` (committed) -> `out/analysis/yt/scan/<id>.tsv` | runs on Y05 and reproduces the 5 banner runs listed in section 1 (+-1 frame); all 36 files scanned with <= 4 ffmpeg at once | first |
| YT-02 | G | Segmenter + label montage | YT-01 output | `scripts/yt/segments.mjs` (committed, with `segments.test.mjs` on a synthetic tsv) -> `out/analysis/yt/segments.tsv`, `out/analysis/yt/labels/<id>.png` (montage of level-box crops, one per segment) | `node --test scripts/yt/` green; every level in inventory has >= 1 `play` segment or is listed as missing; a goldfish reads each montage and the labels agree (mismatches listed) | after YT-01 |
| YT-03 | G | Tick rate: distribution of all NEXT LEVEL banner lengths (30 fps files only) + two other fixed periods (cannon reload = 30 ticks from flash periodicity; rotor blade phase if visible) | segments.tsv, scan tsvs, `spec/re/exe-map.md` wait loop | `spec/analysis/yt-tick-rate.md` (Matches/Differs/Open, own words) | >= 20 banners: median, min, max in ms and ticks at 31.25 ms; verdict 32 vs 34.5 with the GetTickCount-step explanation; any outlier explained (cut, slow frame) | after YT-02; `||` YT-04 |
| YT-04 | G x ~34 `||` + E | Level content: per level one 6x6 sheet of its play segment(s) + its `levels.tsv` row -> kinds seen, day/night, spotlight, flares counter, gun model, crates, first-seen order and side, anything unexpected | segments.tsv, levels.tsv row (paste into the prompt), kind look-up sheet (one image of each enemy kind from Y01/Y05, made by the elephant first) | `out/analysis/yt/levels/LNN.tsv`; elephant merges into `spec/analysis/yt-levels.md` | every covered level has a row; each `levels.tsv` field is `match`/`differs`/`not seen`; surprises listed with `Yxx t=` | after YT-02 |
| YT-05 | G `||` | Weapons at native rate: fire period per gun model (flash brightness periodicity in a fixed crop), flash length in frames, AMMO decrement per shot, which gun model belongs to `AltGun`/`AltGun2`/none | YT-04 gun column, `spec/analysis/weapons-esc-rec2.md`, `spec/re/behaviour-weapons.md` | `spec/analysis/yt-weapons.md` | each rec2 "Differs" closed or confirmed in ticks; rifle identity answered | after YT-04 |
| YT-06 | G `||` | Prize crates: every crate pickup -> which HUD value jumps and by how much | YT-04 crate notes, fmt-level.md C130 keywords | `spec/analysis/yt-crates.md` | each crate look mapped to an effect; proposal which of `hdrop/adrop/pdrop/mdrop` it is (marked "corroborate", REA to confirm) | after YT-04 |
| YT-07 | G `||` | Paratroopers: drop -> landing in frames and ticks, number per pass, hanging troops shot or not | YT-04 C130 notes | `spec/analysis/yt-paratroopers.md` | >= 5 drops measured; SPEC-GAME-082 fall time confirmed or amended | after YT-04 |
| YT-08 | G `||` | Night look: spotlight cone, flare light radius and duration (ticks), units lit/unlit; side-by-side with ours (`node scripts/run.mjs --level 21 --screenshot ...`) | night segments (11, 12, 21-24, 37-39), SPEC-ENGINE-007/074 | `spec/analysis/yt-night.md`, sheets in `out/analysis/yt/night/` | flare duration in ticks; each SPEC-ENGINE-007/074 look item marked match/differs | after YT-04 |
| YT-09 | G | Close-up hunt, timeboxed (8 images): APC/CH53 rear in view, soldiers > 15 px, grenade landing | YT-04 notes "close APC/soldiers at t=" | notes appended to `spec/analysis/soldiers-rec2.md` "YouTube" section | each of rows 28, 29, 30, 31, 35: `corroborated`/`contradicted`/`not seen` with `Yxx t=` | after YT-04 |
| YT-10 | E | Consolidate: KNOWN-GAPS rows 15, 22, 23, 32, 33 updated; list of proposed FX cards | YT-03..09 outputs | `spec/KNOWN-GAPS.md`, list in the reply to the planner | every row touched names its YT evidence | after YT-03..09 |
| YT-11 | P | Decide FX cards and Phase T edits (section 5) after D-YT1 | YT-10 | `spec/ROADMAP-FIDELITY.md`, `spec/IMPLEMENTATION-PLAN.md` | each FT card marked kept/shrunk/replaced | after YT-10 |

Order: YT-01 -> YT-02 -> (YT-03 || YT-04) -> (YT-05 || YT-06 || YT-07 || YT-08 || YT-09) -> YT-10 -> YT-11. All of it runs in parallel with Phase T1/T2. Skipped on purpose: per-level side-by-side of ours vs the video (level length depends on the player), audio analysis beyond loudness, the 12.8 fps Y06 (only as a second night sample).

## 7. Maintainer decisions and asks
- **D-YT1 tick rate of the port.** (a) 32 ticks/s, what players on Windows XP..11 saw (31.25 ms, recommended, matches the videos), or (b) keep 34.5/s (the code's minimum wait, what Wine shows), or (c) an option. Sim logic is per tick either way; only the wall clock and the spec's ms values change. Decide after YT-03 confirms.
- **D-YT2** Accept ADR-0023 (videos as the native-rate oracle; rules in section 8).
- **Ask 1** If you have, or can find, the missing night levels 36, 51-54, 66-69, 81-84, 95-98 from the same uploader, put them in the same folder; YT-01 picks them up. Not required.
- **Ask 2** Occasionally a goldfish will mark something `?` (unreadable, e.g. a small icon). A person glancing at one crop settles it; expect fewer than 10 such crops in total.

## 8. Legal and rule check
- The videos are third-party recordings of the original game. We use them like watching gameplay: local analysis for interoperability and fidelity facts. Not legal advice; whether downloading them was allowed by the hosting site's terms is the maintainer's responsibility.
- **Nothing from them is committed or redistributed**: no video, frame, crop, sheet, audio, or transcription; they stay under `out/` (gitignored), like game assets (ADR-0002, ADR-0017; `scripts/check-no-assets.mjs` stays green). Never upload frames to external services.
- Specs get facts in our own words: numbers (ms, frames, ticks), counts, sequences, short descriptions, with `Yxx t=` evidence pointers. No uploader names or URLs in `spec/` beyond the local file id.
- The committed scripts (`scripts/yt/*.mjs`) contain only our logic and crop coordinates.
