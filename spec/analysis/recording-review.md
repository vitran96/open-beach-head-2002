# Recording review (rec1): HUD, weapons, enemies, flow vs our build
- Cards: F-A0..A20, F-A18, F-A19, F-C4, F-D2   - Author tier: elephant   - Date: 2026-11-23
- Sources: `out/ref/rec-2026-11-22T17-36-09-144Z/` (rec1), our shots `out/analysis/ours/`, scratch tables `out/analysis/rec1/` (`timeline.tsv` = 466 game frames, `hud-bars.tsv` = pixel-measured HUD bars, `menu.tsv`, `files.txt`), sheets `out/ref/sxs-*.png` (nothing here is committed).
- Status: findings. Rules: ADR-0012 (rec1 outranks guesses), ADR-0005 (own words). Frame refs are `rec1 fNNNNN` (game window) or `rec1 menu fNN`.

## How the data was made
Goldfish read the 466 game frames by eye into `timeline.tsv`; **their bar percentages, "kill" events and shadow column proved unreliable**, so HUD bars were re-measured by scanning pixels (`hud-bars.tsv`) and the shadow/flash/gun findings below were checked by looking at the frames myself. Text columns (enemy kinds, fx, ammo digits) are eyeball-grade. Frames are ~442 ms apart (mean), with one 3.1 s gap between f329 and f330 (level load).

## Matches (our build already agrees)
- **Screen layout and HUD geometry** (rec1 f00100 vs ours L01-t0300). SHIELD box x4..112, y4..26, bar fill x8..107 (100 px = 100 %), ENEMY box mirrored at the right edge, AMMO bottom-left, "Level N" centre top, weapon strip bottom centre. Ours has the same boxes. Confirms SPEC-ENGINE HUD items and `behaviour-player.md` bar rule.
- **Bar colours** measured on all frames: fill colour green (0,130,0) when the value is above 50, olive/amber (156,146,0) for 26..50, red for 25 and below (`hud-bars.tsv`: green 51..114 px, amber 26..50, red 4..25). Exactly the `behaviour-player.md` rule. The same colour rule applies to the AMMO bar.
- **Shield 100 at every level start**: f331 (start of level 2) shield 100 after ending level 1 at 19. Confirms `behaviour-level-flow.md`.
- **Gun model and crosshair placement**: machine-gun barrel tip at about (0.62 W, 0.60 H) in both; reddish ring with four short ticks, centre (512,385) at 1024x768. Ring is about 60 px across in rec1 (5.9 % of width), about 55 px in ours at 800 (6.9 %): close enough.
- **Lose path**: GAME OVER banner appears when the shield hits 0; see `game-over-flow-rec1.md`.
- **Level 1 content** = 3 APC + 2 cobra (spawning.md acceptance): ENEMY bar steps 100 -> 87 -> 69 -> 53 (three APC kills at f34, f50, f68) -> 27 (cobra, f172) -> 0 (cobra, f324). Ammo of the tube weapon drops 5 -> 4 -> 3 at the two kills: Level_01 gives 5 shells, so the tube is the **cannon** and its AMMO is shells (planner 2026-11-23; missiles show only as HUD pips).

## Differs (original does X, ours does Y)
| # | Original (evidence) | Ours | Sev | Spec |
|---|---|---|---|---|
| 1 | **Game runs at 1024x768 in rec1**: `BeachheadIn` width 1024 (ini Resolution=2); the window is 1024x768 (rec1 f00100, 1023x767 non-black). The HUD is **not scaled**: boxes keep their 108x22 px size at 1024. | Default 800x600; HUD scales by H/600 (so 1.28x at 768). | S2 | SPEC-ENGINE-006 (settled 2026-11-23: HUD never scaled; window size follows the video setting, SPEC-UI-070; resolution work stays pending) |
| 2 | **Muzzle flash is large and bright, but compact**: core about 105-130 px wide x 110-140 px high (14-18 % of 768 px height) of yellow-white, soft yellow glow out to about 200 px, centred just in front of and slightly below the barrel tip (about (580,480) at 1024x768), plus brass casings flying out to the right. Seen in 76 of 466 frames (16 %), in bursts (f13-26, f59-69, f389-426) while firing. | Fallback flash <= 5 % of height (playtest item 3). | S2 | SPEC-ENGINE-072: the original is **bigger** than the fallback; the maintainer's "too big" is not what the original does. See `weapons-render-rec1.md` |
| 3 | **Aircraft do have a ground shadow**: dark translucent flattened silhouette of the helicopter on the terrain, a little brown, smaller than the aircraft (rec1 f00064, f00296). The goldfish column said "none": wrong. Ground units (APC, soldiers) show no distinct shadow quad. | Large black rectangular quads under APC and soldiers (ours L01-t0900, L02-t0300), shadow quad at near range is far bigger than the unit. | S2 | SPEC-ENGINE-073 right for aircraft, wrong for ground units; see `shadows-rec1.md` |
| 4 | **HUD label font**: plain solid light-grey bold bitmap font (about 10 px caps), label starts at x~35 inside the box; box also holds the bar. | Thin outlined techno font, semi-transparent, centred. | S3 | HUD font (KNOWN-GAPS "HUD font face") |
| 5 | **ENEMY bar = remaining enemy strength**, weights APC about 13-16 %, cobra about 26 %, soldier about 2 %, level-2 APC about 12 % (steps of `hud-bars.tsv`). The bar empties only when the last strength is gone; level ends 2.5 s after (f324 empty, NEXT LEVEL f326, load gap f329-330). | Not verified by us; if our ENEMY is a unit count the steps differ. | S2 | `behaviour-player.md` ENEMY rule; ask B-cards (damage/spawn) to confirm weights |
| 6 | **Soldiers walk, in loose groups, around the APC** (rec1 f420, soldier x12 at f390-440); camera from the original shows soldiers as photo-like sprites at roughly 1/12 screen height at 300-600 units. | Soldiers in ours run in tight packs (L02-t0900). | S2 | SPEC-GAME-016/019/059: REA says 4.0 per tick and a deploy line along the APC axis; our tight packs come from the +-200 random scatter |
| 7 | **Ammo bar scale**: MG bar = rounds / 5 px (400 rounds = 80 px, so max bar 500); tube (cannon) bar = 5 px per shell (20 max). AMMO bar red below 26 %. | Our code computes bullets*100/500 = 80 px at 400; the 68 px measured on ours is unexplained (re-measure). | S3 | SPEC-ENGINE-006 already says this; no new spec (SPEC-GAME-062 not created) |
| 8 | **Level-1 start frame**: horizon and mountains fill the upper third; sea strip at the far left only (f00100). | Sea strip along the whole horizon right half in ours L01-t0300; mountains lower. | S3 | SPEC-ENGINE-050 (start pitch) - verify with a matching camera, not just tick count |
| 9 | **Game over keeps the world running** for the 150-tick countdown, then exits (see `game-over-flow-rec1.md`). | Already close (GS_LOST_COUNT); playtest item 1 says "stops completely", wording to fix. | S2 | SPEC-UI-088 |
| 10 | After EXIT GAME in the menu a **closing movie** (Digital Fusion / FUSIONGAMES.com logo) plays at least 5 s: first in a widening panel inside the menu frame, then full 640x480, until the processes close. | Not in the spec (intro only, SPEC-UI-081). | S3 | covered by SPEC-UI-082/084a (`final.tga` card 3 s, not a video); SPEC-UI-091 not created |

## Enemy kinds seen per level (to compare with `Level_01`/`Level_02`)
- **Level 1 (f0-f329)**: APC x3 (killed f34, f50, f68; the first two by cannon shells, the "launcher" tube), cobra x2 (f64-f322; killed f172 and f324; the "heli" frames f120-149 are the same cobras at distance), one jet-like silhouette at f107/f294 (unconfirmed). No tank, soldier or crate was seen. The goldfish "soldier" rows in level 1 are small figures near the APCs.
- **Level 2 (f331-f465)**: C130 pass overhead (f368-373), APC with soldiers (f376+), parachutists (f385-389), up to 12 soldiers; no tank, jet, bomber or CH53 seen. Player died here (f456).
- Wire-level check: `Level_02` content not compared (REA elephant owns it).

## Not observable from rec1
- Durations under ~1 s (flash, hit flash, shake), tracer lines (none seen at 442 ms sampling; 8 weak tracer guesses, treat as none), exact shield loss per hit (only per-sample deltas, 1..8 points), audio, input.
- Hit-taken screen flash/shake: none visible in any frame, which only says it lasts under 440 ms or is subtle.
- The 3 APC kills' damage source split between MG and launcher: evidence only that **MG fire at an APC (f13-f26, bar stayed 100) did not move the ENEMY bar until the launcher hit (f34)**, which supports SPEC-GAME-060 (gun does no damage to an APC) but does not prove it (flash frames sampled sparsely).

## Open
- Check whether our ENEMY bar uses strength weights (differs row 5).
- Re-shoot ours with matching camera pitch for a fair side-by-side (needs control channel).

## REA pass 2 notes (2026-11-23)
- Row 2 (flash): consistent with the code, see `weapons-render-rec1.md` REA section (30-unit quad 80..220 units from the eye).
- Row 3 (shadows): "aircraft" = helicopters; jets, bombers and C130 have no shadow in code or data; ground vehicles do have a multiply-blended hull-shaped patch (not a black quad).
- Row 5 (ENEMY bar): confirmed exactly: bar = 100 * ENEMY / TOTAL px with the weights tank 10, APC1 6, APC2/3 11, jet 10, cobra 10, CH53 6, soldier 1, C130 troops; level 1 total 38 reproduces 15.8 / 26.3 / 2.6 % (`spec/game/spawning.md` REA pass 2). Level end is 150 ticks (about 4.3 s) after ENEMY reaches 0, not 2.5 s.
- Row 10 (closing movie): it is the still `final.tga` card (Digital Fusion logo and FUSIONGAMES.com banner) between door/frame animations; no video exists.
