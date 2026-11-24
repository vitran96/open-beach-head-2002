# Tick rate of the original, measured from the playthrough videos
- Card: YT-03 (tick rate from video)   - Author tier: goldfish   - Date: 2026-11-24
- Sources: per-frame scan TSVs `out/analysis/yt/scan/Yxx.tsv` (script `scripts/yt/scan.mjs`, functions `runs`, `bannerOn`, `parseTsv`); inventory `out/analysis/yt/inventory.tsv` (fps per file); code facts `spec/re/exe-map.md` (frame wait 0x401E2D..0x401E64); win and countdown `spec/game/spawning.md`; survey `spec/analysis/youtube-survey.md` section 1.
- Status: measured, first pass. One uploader's footage. Resolution is one frame: 33.3 ms at 30 fps (41.7 ms at 24 fps, 40 ms at 25 fps, 78 ms at 12.78 fps). Nothing from the videos is committed beyond the numbers below (ADR-0002, ADR-0017).
- Method: banner rule `banner_ymin < 60 and banner_ymax > 200` (crop `160:16:560:352`, the NEXT LEVEL box). A run is a maximal block of banner frames; its length is the start of the first off frame minus the start of the first on frame. Only 30 fps files feed the statistics; the 24/25 fps files and the 12.78 fps file are reported apart.

## Verdict
**Evidence favours 32 ticks/s (31.25 ms per tick) over 34.5 ticks/s (29 ms).** Forty-two unique 30 fps banner runs of 4.4..5.0 s give a median of 4667 ms and a mean of 4695 ms for the 150-tick countdown. That is 31.1 ms and 31.3 ms per tick, 31.95 ticks/s from the mean. A 34.5 ticks/s game would show about 4348 ms; no run in the set is shorter than 4633 ms. Limits are in Open.

## 1. Banner-like runs

### 1a. 4.4..5.0 s runs, 30 fps (the measurement set, n = 43)
Format `Yxx t=SSS.sss len=N ms` (t = seconds into the file). Lengths are whole frames (139..141 frames mostly).
- Y04 t=298.067 len=4700; t=460.367 len=4666; t=631.9 len=5000; t=770.5 len=4667; t=878.267 len=4900
- Y05 t=182.3 len=4633; t=317.367 len=4700; t=509.9 len=4700; t=738.833 len=4700; t=914.6 len=4633
- Y07 t=241.733 len=4734; t=326.167 len=4700; t=401.767 len=4700
- Y08 t=174.567 len=4666; t=268.167 len=4700
- Y10 t=206.967 len=4666; t=217.3 len=4700; t=387.067 len=4666; t=514.433 len=4800
- Y11 t=562.167 len=4666
- Y12 t=135.267 len=4700; t=292.4 len=4667; t=662.567 len=4666
- Y13 t=170.467 len=4666
- Y14 t=135.7 len=4667; t=219.067 len=4666
- Y15 t=140.267 len=4666
- Y16 t=161.067 len=4733; t=284.8 len=4667
- Y17 t=57.467 len=4666
- Y20 t=218.667 len=4700
- Y21 t=118.8 len=4667
- Y22 t=193.867 len=4666
- Y23 t=161.2 len=4700
- Y24 t=138.933 len=4700
- Y25 t=425.7 len=4700
- Y26 t=105.3 len=4667; t=231.833 len=4700; t=353 len=4667
- Y28 t=93.667 len=4666
- Y33 t=115.767 len=4666; Y34 t=115.767 len=4666 (Y34 is a byte-identical copy of Y33, count once: see 2a)
- Y36 t=221.033 len=4634

Note: Y33 and Y34 are the same recording (inventory `dup_of`). Count them once. Without Y34 the set is 42.

Histogram (ms: runs, Y34 included as a copy of Y33): 4633:2, 4634:1, 4666:14, 4667:7, 4700:14, 4733:1, 4734:1, 4800:1, 4900:1, 5000:1. Statistics in 2a use 42 unique runs (Y34 dropped).

### 1b. 2.8..3.2 s runs, 30 fps (probably fixed-length cards, not used)
37 runs. Almost all are exactly 3000 ms (90 frames): Y07 t=647.1; Y08 t=416.367; Y09 t=460.333; Y10 t=700.367; Y11 t=573.533; Y12 t=778.033; Y13 t=570.767; Y14 t=338.4; Y15 t=346.233; Y16 t=414.167; Y17 t=206.167; Y18 t=356.233; Y19 t=210.933; Y20 t=360.9; Y21 t=205; Y22 t=421.9; Y23 t=301.167; Y24 t=293.3; Y25 t=437.633; Y26 t=461.9; Y27 t=546.533; Y28 t=231.867; Y29 t=268.733; Y30 t=290.233; Y31 t=290.333; Y32 t=174.467; Y33 and Y34 t=396.567; Y35 t=308.333; Y36 t=232.1; Y05 t=1006.133. Other lengths in range: Y04 t=18.767 len=3033, t=908.333 len=2967; Y05 t=63 len=2867; Y11 t=250.2 len=3067; Y25 t=194.6 len=3100; Y30 t=280.7 len=3167.
Each one sits about 9..11 s after a 4.6..4.7 s run in the same file, which is consistent with an outro card. Not verified.

### 1c. Other runs of 3..7 s, and runs outside both bands
- 30 fps, 3..7 s (not 4.4..5.0): Y04 t=873.667 len=3800, t=895.367 len=4266; Y05 t=996.4 len=3333; Y07 t=636.767 len=3933; Y08 t=406.667 len=3300; Y09 t=450.5 len=3433; Y10 t=419.733 len=2734 (below 3), t=690.233 len=3734; Y11 t=444.067 len=3833; Y12 t=766.2 len=5433; Y13 t=560.367 len=4066; Y14 t=328.367 len=3633; Y15 t=332.967 len=4133; Y16 t=403.633 len=4134; Y17 t=195.867 len=3900; Y18 t=68.967 len=3600, t=346.433 len=3400; Y19 t=201.067 len=3533; Y20 t=350.9 len=3600; Y21 t=195.2 len=3400; Y22 t=137.967 len=4066, t=411.567 len=3933; Y23 t=291.033 len=3234; Y24 t=280.433 len=6500; Y26 t=451.933 len=3567; Y27 t=536.633 len=3534; Y28 t=221.933 len=3567; Y29 t=258.767 len=3600; Y31 t=279.667 len=4300; Y32 t=164.5 len=3600; Y33 and Y34 t=386.2 len=4000; Y35 t=298.667 len=3266.
- 24 fps (Y01, Y02): Y01 t=69.042 len=4666, t=122.333 len=4667, t=258.208 len=4667, t=355.958 len=4667 (these are the banner set for Y01, see 2b); Y01 t=472.75 len=3000; Y02 t=140.333 len=4167; Y02 t=235.042 len=4708; Y02 t=331.958 len=3000.
- 25 fps (Y03): t=149.24 len=4720; t=341.04 len=4680; t=467.52 len=4680; t=192.6 len=3960; t=580.72 len=3920; t=590.92 len=3000.
- 12.78 fps (Y06, other uploader, 1920x1080 night): t=60.322 len=2817; t=116.42 len=2816. No run of 4.4..5.0 s was found in Y06.
- Not counted as outliers: Y04 t=631.9 len=5000 and Y24 t=280.433 len=6500 may merge two banners; Y12 t=766.2 len=5433 is past the band. These are listed, not used.

## 2. Statistics

### 2a. 30 fps, 4.4..5.0 s (the set above, Y33 and Y34 counted once)
| Stat | Run length (ms) | ms per tick (150 ticks) |
|---|---|---|
| count | 42 | |
| min | 4633 | 30.89 |
| median | 4667 | 31.11 |
| mean | 4695 | 31.30 (31.95 ticks/s) |
| max | 5000 | 33.33 |

With the Y33/Y34 duplicate kept, n = 43, mean 4694.4 ms, median 4667 ms, min 4633 ms, max 5000 ms. The duplicate changes nothing material.
Predictions for 150 ticks: 32 ticks/s = 4688 ms (31.25 ms per tick); 34.5 ticks/s = 4348 ms (29 ms per tick). The 32/s value lies within one frame (33 ms) of the median and mean; the 34.5/s value is 10 frames short of the shortest run.

### 2b. Other fps (reported apart, not in 2a)
- Y01 (24 fps, frame 41.7 ms): 4666, 4667, 4667, 4667 ms. Implied 31.1 ms per tick.
- Y02 (24 fps): 4708 ms (one run); 4167 ms (t=140.333) is too short to be the countdown and is not used.
- Y03 (25 fps, frame 40 ms): 4720, 4680, 4680 ms. Implied 31.2 ms per tick.
- Y06 (12.78 fps, other uploader): no run in the band. Its two 2.8 s runs are the card in 1b. Frame size 78 ms, so this file cannot resolve the countdown well.

The 24/25 fps numbers agree with the 30 fps set. They add 8 runs, all between 4666 and 4720 ms.

## 3. Second, independent period
**Not done.** A cannon-reload check needs the cannon muzzle-flash location in a fixed crop, and that location is not in our scan data. Finding it needs frame views, and the task limit on images is 8. The cannon interval in rec2 is 1.0..1.1 s (spec/analysis/weapons-esc-rec2.md, Differs), not the 30-tick cooldown of about 0.9 s in spec/re/behaviour-weapons.md, so a 30-tick reload would not separate 32/s (937 ms) from 34.5/s (870 ms) without a settled cooldown model. Rotor phase was not checked. No number from this check is claimed.

## 4. Matches / Differs / Open

### Matches
- The 150-tick banner lasts 4.63..5.00 s in 42 of 42 unique 30 fps runs of that length, median 4667 ms. This fits 31.25 ms per tick (32 ticks/s) and rules out 29 ms (34.5 ticks/s) for this footage.
- The 24/25 fps files give the same length, 4666..4720 ms (Y01, Y02, Y03), so the result does not depend on the frame rate of the file.
- The wait (GetTickCount in 15.625 ms steps, accept when the difference is above 28 ms; exe-map 0x401E2D) predicts exactly two steps = 31.25 ms per tick when a frame takes less than 31 ms. That is the 32/s result. Predicted, not run on Windows here.

### Differs
- `spec/game/spawning.md` (win condition, tick rate note) and `spec/re/exe-map.md` both use 34.5 ticks/s from the Wine recording (rec1 4309 ms for 150 ticks). This footage gives 4.67 s, so for the uploader's machine those notes are wrong. Not edited here (see D-YT1 in the survey).
- `spec/analysis/weapons-esc-rec2.md` measured the game-over banner at 5.6 s, not 4.3 s. The videos give 4.67 s for the banner. The rec2 value may include the death animation (its own caveat); not resolved here.

### Open
- **One uploader or several?** The 35 maintainer files come from one source; the other uploader (Y06) has no 4.4..5.0 s run at 12.78 fps, so it adds nothing. Two machines cannot be told apart from these files.
- **Is the banner the 150-tick countdown?** The result assumes the banner is shown for exactly the countdown. If the banner timer is wall-clock, the 32/s result says nothing about ticks. Check by the tick-counting probe (ADR-0022), not by video.
- **Timer changes.** The executable does not import WINMM (its import table lists only KERNEL32, USER32, GDI32, DDRAW and DSOUND), so it does not call `timeBeginPeriod` through an import; a LoadLibrary at run time is not ruled out. The 31.25 ms prediction (two 15.625 ms steps) holds while one frame of work takes under about 31.25 ms.
- **Frame time above 31 ms.** On a slow machine a tick could take three steps (46.9 ms, 21.3 ticks/s). The footage shows no such run, but the sample is short.
- **Cannon or rotor period** (section 3): not measured.
- **Outliers** 4900..6500 ms (Y04 t=631.9, t=878.267; Y12 t=766.2; Y24 t=280.433) and the 4167 ms run in Y02: not checked by frame.
- Scan crops are the 1280x718 reference frame. The 1280x720 files are scaled, so the crop offsets are approximate (survey section 4).

Files: `out/analysis/yt/scan/*.tsv` (input, not committed); `out/analysis/yt/inventory.tsv` (input); the run list and summary are in the scratchpad, not in the repo.
