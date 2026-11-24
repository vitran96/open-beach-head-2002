# 0023. Third-party playthrough videos as the native-rate oracle; tick rate follows the OS timer
- Status: accepted (maintainer, 2026-11-24). Videos, frames and crops stay local under `out/` and are never committed or shared; only facts in our own words go into `spec/`. Port tick rate: 32/s accepted, to be implemented after YT-03 has confirmed the 32/s measurement.
- Date: 2026-11-24
## Context
The maintainer supplied 35 third-party playthrough videos of the original (levels 1-108 with gaps, real Windows hardware, ~30 distinct fps). Our own recordings run under Wine at 11..28 fps and the original has no catch-up (ADR-0022 H1), so they cannot time anything. The probe (ADR-0022) gives exact internals but at a fake 29 ms tick.

A sample measurement (`spec/analysis/youtube-survey.md` section 1) shows the 150-tick level-end banner lasting 4.63..4.70 s in 6 of 6 cases: 31.25 ms per tick, 32 ticks/s. The wait loop (0x401E2D) accepts a tick when GetTickCount has advanced by more than 28 ms; GetTickCount moves in 15.625 ms steps on NT-family Windows and in 1 ms steps under Wine. So the tick rate is a property of the OS timer: 32/s on Windows, 34.5/s under Wine.
## Decision
- The videos are the **oracle for native-rate behaviour** (rates, durations, sequences, level content, looks). Times convert to ticks at 31.25 ms. The probe stays the oracle for internals; each timing appears in both and must agree in ticks.
- Analysis is numbers-first (ffmpeg `signalstats` on fixed crops, no OCR), contact sheets only for looking; scripts in `scripts/yt/` (Node built-ins + installed ffmpeg/magick).
- Video files, frames, crops and derived tables stay under `out/` and are never committed or redistributed (ADR-0002/0017). Specs record facts in our own words with `Yxx t=` pointers.
- The port's tick rate is a maintainer decision (D-YT1); recommended: 32 ticks/s to match what players of the original saw on Windows.
## Consequences
- FT-20 part 1, the look parts of FT-26/FT-28 and the fall part of FT-25 move to YT cards; FT-21..24, FT-27 and T4 stay as planned.
- If D-YT1 picks 32/s: `T_TICK_HZ`, SPEC-GAME-048, `spawning.md` and every ms value derived from 34.5/s change; tick counts do not.
- ADR-0020's and ADR-0022's "34.5 ticks/s" become "34.5 under Wine, 32 on Windows".
- Risk: the uploader's footage may be edited (cuts); durations crossing a detected cut are discarded.
