# Original front-end door timing under Wine (card U1, UI-03; SPEC-UI-084a/084b)

Method (`tools/wine-ref/entrance-timing.mjs`, original only, 640x480 Xvfb, Wine, software GL): fresh copy of the game per run, skip the intro, wait for the title, start `ffmpeg x11grab` at 60 fps into a PNG sequence with `showinfo` wall-clock times, click, keep recording 3.5 s (`--mode entrance`: LOAD GAME on the title) or click OPTIONS > Video row, hold, EXIT (`--mode sub`). A frame counts as a change when at least 100 pixels differ by more than 24 per channel from the previous frame. Output: `out/ref/entrance-timing/{entrance,sub}/runK/` (frames, `frames.json`) and `summary.json`. The click time is the node clock at the first captured frame, so it is only good to about 0.1 s; durations below are first change to last change (+-17 ms, the 60 Hz sampling grid).

## Title -> main entrance (5 runs)
| run | changed frames | first -> last change | median gap |
|---|---|---|---|
| 1 | 24 | 1.15 s | 49 ms |
| 2 | 18 (capture dropped frames) | 1.13 s | 59 ms |
| 3 | 16 (capture starved, 171 frames only) | 1.63 s | 88 ms |
| 4 | 19 (dropped frames) | 1.24 s | 51 ms |
| 5 | 24 | 1.15 s | 49 ms |

Median 1.15 s (click -> last change 1.11 s, +-0.1). Clean runs (1, 5, no dropped frame) show exactly **24 distinct pictures**, 8 of frame slide plus 16 of doors (spec: 7 + 17 passes; the split is off by one picture, the total is not). In both, the gaps between changes alternate 33 / 50 ms on the 16.7 ms sampling grid: one new picture every 41.7 ms on average, i.e. the 41 ms pass of SPEC-UI-084b (a pass at 60 fps would show 17 ms gaps; passes ending at 17 ms steps would not alternate). The door pictures of run 1 and 5 are pixel-identical in diff counts (5382, 37412, 77261, 109918, 143367, 178451, 205383, 219669, 220839, 221797, 220142, 210942, 197053, 190896, 107027 changed bytes), so the 15 visible door steps are deterministic. Two pauses sit inside the sequence in both clean runs: about 170-190 ms before the first change (click handling plus first draw of the main art) and about 115 ms between the last slide picture and the first door picture (about 3 passes with no visible change, or one slow pass). They add about 0.15-0.2 s: pure 24 x 41 ms = 0.984 s plus those two stalls = 1.15 s. The Wine render cost makes 0.984 s a lower bound, as SPEC-UI-084b says; native cost of the two pauses is unknown.

## Main -> sub-screen doors (4 runs, OPTIONS > Video)
Opening (1/s, spec 0.5 s): 0.58 s and 0.53 s first -> last change in runs 1 and 2 (8-9 pictures, median gap 54-60 ms); runs 3 and 4 show a later change of the Video page itself at 2.7 s, unrelated to the doors, so the window is unusable there. Closing (EXIT): 0.62, 0.58, 0.64, 0.67 s (median 0.63 s, 5-12 pictures, capture drops some). Consistent with 0.5 s of door motion plus pass quantisation (41 ms) and one capture frame, so SPEC-UI-084a's 1/s holds as a lower bound.

## Verdict
UI-03: the pass pacing (41 ms) and the 24-picture count are confirmed; the original under Wine takes 1.13-1.15 s in clean runs against our 0.984 s because of two render stalls that our fixed pass clock does not have. The pass rule is match; the wall-clock is a +0.15 s Wine-cost difference, not a rule difference.
