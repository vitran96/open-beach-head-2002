# Screenshot Pairs Analysis (S2-a / M2, 2026-12-05)

Rewritten from a full re-run with the current build (`out/build/obh`, `d1bdb66`). Pairs captured by `tools/trace/shotpair.mjs` (`orig`: `tools/bh2-probe` under Wine, `ours`: control channel); all PNGs stay under `out/trace/shot-*` (gitignored, ADR-0017). `diffPct` = fraction of pixels where any channel differs by more than 24 (`scripts/png.mjs`).

Commands (originals unchanged, so cached `orig.png` reused; no Wine run was needed):
- `node tools/trace/shotpair.mjs --batch scripts/trace/shot-pairs.json --reuse-orig --out out/trace/shot-s8-summary.json`
- Night: `node tools/trace/shotpair.mjs --level 22 --seed 1 --tick 120 --size 800x600 --reuse-orig --out out/trace/shot-night-l22`, same with `--level 24 --tick 60` for `shot-night-l24`.

## Result table (before = `out/trace/shot-b5-summary.json` of the previous run)

| Pair | Level / tick | Rows | before | now | Over 10 % | Label |
|---|---|---|---:|---:|---|---|
| b5-fire-altgun | L1 t14 | VIS-05/06/19/24 | 7.42 | 7.47 | no | real (casing missing, flash size/position) |
| b5-fire-altgun2 | L25 t14 | VIS-05/06/19 | 7.13 | 7.18 | no | same (not opened, same scene class) |
| b5-heli-shadow | L11 t180 (night) | VIS-07, NGT-03 | 24.69 | **1.07** | no | light mask shape only |
| b5-ground-shadow | L4 t120 | VIS-08/16/18 | 3.43 | 3.43 | no | not opened |
| b5-day-sea | L1 t60 | VIS-16/18 | 4.71 | 4.71 | no | not opened |
| b5-soldiers | L3 s2 t1600 | VIS-09/10 | 90.86 | **26.61** | yes | timing (soldier positions / count) |
| b5-ramp | L3 s2 t475 | VIS-11 | 87.66 | **14.05** | yes | rendering noise + gun offset (see below) |
| b5-explosion | L1 t26 | VIS-12/24 | 81.96 | **16.88** | yes | real difference (smoke) |
| b5-anim-tex | L1 t30 | VIS-24 | 82.06 | **18.12** | yes | real difference (smoke) |
| b5-shatter | L1 t125 | VIS-13/12 | 3.44 | 3.44 | no | clean |
| b5-hit-taken | L4 t325 | VIS-21 | 36.25 | **7.26** | no | timing (gun shake phase) |
| b5-banner-gameover | L13 s2 t1560 | VIS-22 | 7.18 | **4.85** | no | timing (soldier walk phase) |
| b5-banner-nextlevel | L1 t30 | VIS-22 | 3.38 | 3.38 | no | not opened |
| b5-night-soldiers | L23 t900 | NGT-05 | 47.69 | **4.54** | no | real (flare light mask shape) |
| shot-night-l22 | L22 t120 | NGT-06/08 | 1.02 | 1.02 | no | clean |
| shot-night-l24 | L24 t60 | NGT-07/08/09 | 0.75 | 0.75 | no | clean |

Opened with Read (orig and ours): soldiers, ramp, explosion, anim-tex, fire-altgun, hit-taken, night-soldiers, banner-gameover, shatter, heli-shadow. Not opened (all under 5 %, same scenes as above or unchanged numbers): fire-altgun2, ground-shadow, day-sea, banner-nextlevel, night-l22, night-l24. Mean diff over the 14 b5 pairs fell from 40.4 % to 7.3 %.

## What each over-10 % pair shows

- **b5-soldiers (26.6 %)**: camera, terrain, APC, HUD, soldier models and shading are the same. The original shows four soldiers (one extra at x~380 and one at the far right); ours shows three, bunched at x 440..800 and slightly nearer. Soldier landing / walk phase and count at t=1600 differ. L3 is a clean level in the batch (spawns and states match), so the cause is the walk phase after landing (AI-14 / AI-15 fractions, Z3 card) and the single soldier near the crosshair. Label: timing.
- **b5-ramp (14.1 %)**: scenes agree to the pixel on geometry (APC, horizon, bushes, crosshair, HUD). Difference is spread terrain texture shading (ours has a slightly different texture blur and a vertical green seam line at x~372 that the original also shows faintly) and the MG sits about 10 px further left in ours. Neither shows an open ramp at t=475, so VIS-11 is not decided by this pair. Label: rendering (texture filtering), minor timing (gun sway phase).
- **b5-explosion (16.9 %) and b5-anim-tex (18.1 %)**: missile hits near the same spot at the same tick. The original shows a large black billowing smoke cloud (round puffs, opaque centre, tall plume with a second puff at the horizon, orange streaks above) already at t=26 and much larger at t=30. Ours shows a thin brown spiky dust column of about a third of the size and no black puffs at either tick. Label: real difference (VIS-12 smoke / explosion sprite colour, size, puff count and growth; also possibly a smoke start-tick offset). The two rows share one cause.
- **b5-hit-taken (7.3 %, under threshold)**: terrain and tanks identical; the MG is displaced about 25 px in the original (shake frame) and at rest in ours. Label: timing of the shake decay (VIS-21).
- **b5-fire-altgun (7.5 %, under threshold)**: the original muzzle flash is larger, lower-left of the barrel tip and a brass casing is in flight at the right edge; ours has a smaller flash further up and no casing. Label: real (VIS-06 casing absent at this tick, VIS-05 flash size and offset).
- **b5-night-soldiers (4.5 %)** and **b5-heli-shadow (1.1 %)**: the lit region is a hard-edged near-circle in ours and a soft irregular ellipse with a flat top edge in the original; soldier silhouette at the right edge is the same. Label: real, small (NGT-03 light mask falloff).

## Ranked list (biggest pixel gain first)

| # | Card | Pair(s) | Gain (diff points) | Label | Rows | Proposed status (not applied) |
|---|---|---|---:|---|---|---|
| 1 | Explosion smoke: black round puffs, size and growth over 30 ticks, start tick check | b5-explosion, b5-anim-tex | about 10 to 12 each | real | VIS-12 (stays partial), VIS-24 (unchecked -> partial: the pairs show the film smoke is animated and ours differs) | VIS-12 partial, VIS-24 partial |
| 2 | Soldier landing / walk phase at t=1600 (4 vs 3 soldiers) | b5-soldiers | about 15 to 20 | timing (AI) | VIS-09, VIS-10 (models match; keep partial until pose frames checked), AI-14 / AI-15 | VIS-09 partial, VIS-10 partial; model rows could move to match once a pair with equal soldier positions exists |
| 3 | Gun position under shake / sway phase (hit-taken 25 px, ramp 10 px) | b5-hit-taken, b5-ramp | about 3 to 5 | timing | VIS-21, VIS-17 | VIS-21 0.75 -> 1.0 only after a pair with equal shake phase |
| 4 | Muzzle flash size and offset, casing at t14 | b5-fire-altgun(2) | about 3 | real | VIS-05 (match is generous), VIS-06 | VIS-05 partial, VIS-06 partial |
| 5 | Night light mask edge and shape | b5-night-soldiers, b5-heli-shadow | about 2 to 4 | real | NGT-03, NGT-05 (unchecked -> partial: tint seen but mask differs) | NGT-03 partial, NGT-05 partial |
| 6 | Ramp opening on a pair that actually shows it | b5-ramp | n/a | needs a better pair (APC exits open ramp later than t=475) | VIS-11 | partial |
| 7 | Terrain texture filtering seam and blur | b5-ramp, b5-day-sea | about 3 | rendering | VIS-16 (unchecked -> partial) | VIS-16 partial |

Clean pairs and their rows: b5-shatter (VIS-13 no unit shatter in the frame at t=125, so VIS-13 stays partial), night L22 and L24 (NGT-06/07/08/09 stay match), b5-banner-nextlevel and gameover (VIS-22 stays match, soldier walk phase is the only residual).

## Not verified
- The pixel-gain figures in the ranked list are estimates from the images, not measured by masking.
- fire-altgun2, ground-shadow, day-sea, banner-nextlevel, night-l22 and night-l24 images were not opened this run.
- Smoke start-tick offset in b5-explosion could not be separated from smoke growth (needs a tick sweep, for example t=22..34 in steps of 2).
- Original images are the cached `orig.png` from the earlier Wine run, not re-captured today.
