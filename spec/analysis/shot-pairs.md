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

## S2-c fixes (2026-12-05, after the ranked list)

Run: `node tools/trace/shotpair.mjs --batch scripts/trace/shot-pairs.json --reuse-orig --out out/trace/s2c-all.json` (no Wine run, originals cached). Before images: `out/trace/s2c-before/<pair>-ours.png`.

| Rank | Pair | before | after | Spec | Status |
|---|---|---:|---:|---|---|
| 1 | b5-explosion | 16.88 | 13.30 | SPEC-ENGINE-080 | done (black smoke); rest = gun pose + ExplodeV streak height |
| 1 | b5-anim-tex | 18.12 | 14.17 | SPEC-ENGINE-080 | done, same cause |
| 4 | b5-fire-altgun | 7.47 | 3.30 | SPEC-ENGINE-081 | done (flash placement, casing launch: casing matches to the pixel) |
| 4 | b5-fire-altgun2 | 7.18 | 3.95 | SPEC-ENGINE-081 | done |
| 5 | b5-night-soldiers | 4.54 | 3.58 | SPEC-ENGINE-082 | done (per-vertex light) |
| 5 | b5-heli-shadow | 1.07 | 0.94 | SPEC-ENGINE-082 | done |
| 3 | b5-hit-taken | 7.26 | 7.27 | none | not done: see below |
| 2 | b5-soldiers | 26.61 | 26.61 | none | not done: AI timing, not rendering |
| 6 | b5-ramp | 14.05 | 14.05 | none | not done: needs an orig capture (Wine) |
| 7 | b5-ramp / b5-day-sea | 14.05 / 4.71 | same | none | not done |
| rest | b5-ground-shadow, b5-shatter, b5-banner-* | unchanged | unchanged | | |

Mean over the 14 pairs of the batch: 8.79 -> 7.64 % (`out/trace/shot-s8-summary.json` vs `out/trace/s2c-all.json`).

Not done, with the finding:
- **hit-taken (VIS-21): fixed in S4 card C (SPEC-ENGINE-083).** The 28 px (= tan 2 degrees x 800) is the hit shake: the camera is shaken, the Mount (gun and crosshair) keeps the unshaken yaw, so for the decay of the shake the gun sits at the shake angle relative to the view (the original's Mount view-space matrix in `out/trace/lvl-4-s1/ticks.bin` is a 2.0 / -1.7 / 1.4 degree turn at ticks 325 / 326 / 327, identity otherwise). Pair 7.27 -> 3.47 %, crosshair centre x 372.3 against the original's 372.0. The ramp pair (t=475) does not shake in either image and stays 14.05 %; its 10 px MG offset is still unexplained.
- **soldiers (VIS-09/10, rank 2)**: the soldier sprites in ours are 1.7 x taller than the original's at the same feet position, and the count is 3 against 4. L3 diverges from the original at t=1213 (tank wander, S1-b), so this pair compares different soldiers; the sprite height needs a pair with equal soldier positions (e.g. one soldier at a fixed place after the L3 fix). Not a renderer card yet.
- **ramp (VIS-11)**: at t=475 the open APC (slot 75, ramp 120) is the one at the left rear, off screen, so the pair cannot show it; a new pair needs a Wine capture at a tick and heading where the ramp is visible (ours: APC 74 ramp opens from t=465 at (-308, 438, 1112)).
- **terrain texture (VIS-16)**: the original shows stair-stepped texel rows in the distance and 15 % more mean gradient in the foreground; ours is smoother (bilinear, no mipmaps). A point-filter experiment did not change the image (the env switch was not reaching the game), so the filter state of the original device is still unknown.

Unverified in this run: the muzzle flash and puff first-update tick (see SPEC-ENGINE-080/081), the smoke alpha path (`0x42FFEC` vertex colour copy), the bush / soldier light mask at night.

## W3 pairs (2026-12-06): the thing each row names is on screen

Picked by scanning the cached original traces (`out/trace/lvl-*-s*/ticks.bin`) for the entity state, then checked that our entity is in the same state at the same tick. Batch: `node tools/trace/shotpair.mjs --batch <the four w3 entries> --out out/trace/w3-all.json` (Wine, no `--reuse-orig`). Side-by-sides (orig left, ours right): `out/verify/w3-<name>.png`. View aim in these inputs is loose mode (rate = X^2/10000 deg per tick, SPEC-GAME-041); `dy` is held through the capture tick so the pitch stays.

| Pair | Level / seed / tick | On screen | Diff % | Rows |
|---|---|---|---:|---|
| w3-death-l22 | L22 s1 t1392 | soldier slot 371 in death pose 0x42 (orig counter about 261, ours SO_DYING sub 5, timer 8), night, right of the crosshair | 0.87 | VIS-09 |
| w3-ramp-open | L4 s2 t760 | APC slot 73 side-on, ramp open (ours state 10, ramp 120), two more APCs with open ramps at the screen edges, soldiers leaving | 4.57 | VIS-11 |
| w3-grenade | L4 s2 t1286 | one grenade billboard in flight at about (-164, 743, 569), upper right of the crosshair, plus a squad | 5.04 | VIS-10 |
| w3-shatter | L3 s3 t785 | APC slot 75 destroyed at t772: 14 flying pieces (orig slots 0x218..) | 12.28 | VIS-13 |

Findings: the orig shows black polygon pieces (up to about 200 px, spinning) and a large orange fireball at the wreck; ours shows only specks plus the intact distant tank where the fireball covers it in the orig (VIS-13 and VIS-12 both open). Ours is not deterministic across runs at this tick (three captures differ by 0.2 to 1.4 %, pieces move).

## W4 pairs (2026-12-06): original recorded, ours pending

| Pair | Level / seed / tick | On screen (orig) | Rows |
|---|---|---|---|
| w4-ch53-ramp | L40 s2 t490 (day) | CH53 slot 179 (state 8, ramp open, hull at 3320, 602, 2665) grounded right of the crosshair, nose right, rear ramp toward the camera side; two more helicopters in the sky | VIS-11 |
| w4-death-day | L45 s1 t1250 (day) | soldier slot 380 in death pose 0x41 (state 65, 5 ticks in, strafe-A death) left of the crosshair with spark flecks; riflemen behind | VIS-09 |

The only day 0x40/0x41 death in the cached traces is L45 s1 slot 380 (t1245..1261); no day 0x3D death in view. Orig only so far: `--reuse-orig` skips the Wine run. Aim of the ch53 pair: loose mode, dx 180 for 11 ticks is about 50 degrees to the left.
