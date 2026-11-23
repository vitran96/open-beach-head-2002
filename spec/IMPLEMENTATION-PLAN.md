# Implementation plan (Phase F2: fix the gaps)
Written 2026-11-23 by the planner for a fresh session. Inputs: `spec/KNOWN-GAPS.md` (ranked gaps, S1/S2/S3), `spec/debug/*.md` (dev tools), ADR-0012 (fidelity first), ADR-0013 (dev tools), ADR-0014 (original defaults, comfort options). This file is the fix-card list that `spec/analysis/README.md` F-E2 called `fix-cards.md`.

## Rules for every card
- Read `CLAUDE.md` first. Ponytail `full`; run `ponytail:ponytail-review` on the diff before committing.
- No code without the spec ID named on the card. If the code disagrees with the spec in a way the card does not cover, stop and escalate to the planner.
- Build: `nix develop --offline -c node scripts/build.mjs` (cmake/raylib live in the nix shell; max 4 jobs). Test: `nix develop --offline -c ctest --test-dir out/build`. Before a package is closed also run `SANITIZE=1 nix develop --offline -c node scripts/build.mjs` and ctest in `out/build-asan`.
- Run ours: `node scripts/run.mjs [--level N] [--screenshot out/x.png TICKS]`; front-end screens `node scripts/run.mjs --ui-screen NAME --screenshot out/x.png`. After WP2: `--control`, MCP tools `obh_*`.
- Commit after each card with `jj commit <paths> -m ...` (shared working copy: name the paths), Conventional Commits, `Refs:` card + spec IDs. Never `jj workspace add` (breaks the nix flake). Never commit `out/`.
- Append `FX-NN done: <files>` to `out/session/STATE.md` after each card.
- Goldfish get a complete prompt: file paths, the spec text pasted, the exact acceptance command. Elephants own a package and review goldfish output.

## Order and dependencies
```
WP1 dev-tool base ─> WP2 control channel + cheats ─> WP3 S1 fixes ─> WP4 S2 fixes ─> WP5 S3 fixes ─> WP6 new capture
                                                      (FX-01 may start right after WP1: it is tiny and blocks no one)
WP7 resolution: IMPLEMENTED
WP8 playtest v0.5 (soldiers, ramps, far units): open, own step order in its section
```

## WP1 - Dev-tool base (elephant owns; parallel cards)
| Card | Tier | Goal | Files | Acceptance | Commit |
|---|---|---|---|---|---|
| DBG-01 | E | `OBH_DEV` CMake option, `--dev` and `--seed N` flags, `dev_action` table skeleton, cheat menu open/close/draw (Ctrl+Shift+D) | `CMakeLists.txt`, `src/game/game_dev.c/.h` (new), `src/engine/dev_overlay.c` (new), `src/main.c`, `scripts/package.mjs` | SPEC-DEBUG-001, 002, 004, 005 | `feat(engine): add dev action table and cheat menu skeleton` |
| CC-01 | G | JSON-lines parser/writer | `src/engine/jsonl.c/.h`, test in an existing ctest | SPEC-DEBUG-026 + card text in `control-channel.md` | `feat(engine): add JSON-lines parser for the control channel` |
| CC-02 | G | AF_UNIX socket shim | `include/obh/platform.h`, `src/platform/posix.c`, `win32.c`, `tests/platform` | SPEC-DEBUG-020..022 | `feat(platform): add control socket shim` |
| CC-03 | E | Input injection seam | `src/engine/input.c`, `src/engine/engine.h`, `src/ui/ui.c` (7 raylib reads) | no behaviour change without injection; one-frame `press` test | `refactor(engine): route input through an injection seam` |

## WP2 - Control channel and cheat actions (elephant owns)
Order: CC-04 -> (CC-05, CC-06, CC-07, DBG-02..07, DBG-09..11 in parallel; DBG-08 elephant) -> CC-08 -> CC-09, CC-10. DBG-12 (hitboxes, free-fly) is useful for FX-02/FX-06 but not blocking: run it in parallel with WP3. Card details: `spec/debug/control-channel.md`, `spec/debug/cheat-menu.md`.
- **Exit check**: `node tools/obh-mcp/selftest.mjs` exits 0 (SPEC-DEBUG-047, 048); `claude mcp list` shows `obh`. Commit each card (`feat(engine)`, `feat(tools)`, `test(tools)`).
- From here on every visual acceptance is a control-channel screenshot: `obh_launch {level, seed}` -> `obh_pause` -> `obh_cheat`/`obh_input` -> `obh_step` -> `obh_screenshot`, saved under `out/verify/<card>/`.

## WP3 - S1 fixes (elephant owns; FX-02 and FX-03 share `game.c`/`ai.c`: run them one after the other)
| Card | Tier | Goal | Files | Acceptance | Commit |
|---|---|---|---|---|---|
| FX-01 | G (elephant reviews) | Esc ends the run at once (end state 1) at any time; drop our pause dialog; `P` pause without text; remove Backspace recentre | `src/main.c` (lines 80, 131-136, 172-179: stop zeroing `quit`, `GS_END_QUIT` already reaches the `G.state >= GS_END_LOST` branch at line 154, but that branch passes `died = !won` and would offer a score: pass `died = G.state == GS_END_LOST`, remove `ui_pause*` calls and the PAUSED banner), `src/game/game.c:439-441` (check `quit` before the pause return), `src/engine/input.c:19`, `src/ui/ui.c`, `ui_flow.c/.h` (delete `US_PAUSE`, `B_RESUME`, `B_QUIT_GAME`, `ui_pause`, `ui_pause_frame`), `tests/ui/test_ui.c` (its flow test drives play -> pause: change to play -> Esc), `tests/game` | sim test: `quit` in GS_PLAY, while paused and in GS_LOST_COUNT each gives GS_END_QUIT with end_state 1 next tick; ui test: quit lands on US_MAIN with the FILE pull-down (after FX-04) and no score; control channel: `obh_key ESCAPE press` in play reaches the front-end within 2 frames | `fix(engine): make Esc end the run as in the original` Refs FX-01, SPEC-GAME-061, ADR-0014 |
| FX-02 | E + G tests | Damage matrix: bullets never hurt tanks/APCs (consume + spark event); shells/missiles kill them on any polygon; aircraft part rules; bomber hit by bullets: destroyed, no ENEMY; bomb impact within 300 horizontal hurts the player -5 + shake 2.0 | `src/game/game.c` (bullet loop 414-419, `apply_hit`, `bomb_blast` 310), `tests/game/test_game.c` | one table-driven sim test: every row of `behaviour-damage.md` section 2 (projectile x target -> state, HP, ENEMY delta); level 1 bot still wins with cannon + missiles | `fix(game): apply the original damage matrix` Refs FX-02, SPEC-GAME-015, SPEC-GAME-060 |
| FX-03 | E | APC stop/brake/ramp/deploy line/90-tick wait; APC1 parks (state 0), APC2/3 resume driving; soldier deploy positions along the axis | `src/game/ai.c` (APC block 120-185, `deploy_soldiers` 85), `src/engine/events.c` (ramp angle to the model child if the model has one), `tests/game` | sim test per SPEC-GAME-016 acceptance (halt < 2800 or lifetime, 60-tick ramp, 6 soldiers at 110..-190 along the axis, 90 ticks, APC1 state 0 forever, APC2 drives again); screenshot of a deploying APC | `fix(game): deploy APC soldiers as the original` Refs FX-03, SPEC-GAME-016, SPEC-GAME-051 |
| FX-04 | E | Game-over return: FILE pull-down open with 0.7 s text fade, nothing highlighted; score-chart exception kept; reproduce the maintainer's "empty screen" | `src/ui/ui_flow.c:324-330` (`after_title(f, DD_FILE, ...)`), `src/ui/ui.c` (sheet alpha ramp), `tests/ui/test_ui.c` | SPEC-UI-088 acceptance (ui test + control-channel: `obh_cheat force_game_over`, step 150, screenshot after the entrance shows the five FILE rows; also after Esc); if the empty screen reproduces, fix its root cause in the same card | `fix(ui): return to the FILE pull-down after a run` Refs FX-04, SPEC-UI-088 |
- **WP3 exit**: ctest + ASAN green; maintainer plays level 1-2 once and confirms Esc, P, game over, APC behaviour.

## WP4 - S2 fixes (elephant per card; parallel except FX-05/FX-06 both touch `gfx.c`)
| Card | Tier | Goal | Files | Acceptance | Commit |
|---|---|---|---|---|---|
| FX-05 | E | Player muzzle flash per weapon (size, position, 5 ticks, screen blend) + AltGun brass casings; keep the 400 flash for tank guns only, soldiers use their tracer flash | `src/game/game.c:242` (event carries weapon/position), `src/game/ai.c:113,228`, `src/engine/events.c:52`, `src/engine/gfx.c` (casing model = Geometry objects 0x1D..0x24, entity index = object) | SPEC-ENGINE-072 acceptance (screenshot core 14..23 % of the height on level 1; gone after 5 ticks; casing to the right) | `fix(gfx): size and place the muzzle flash as the original` |
| FX-06 | E | Draped shadow meshes (objects 250..293, terrain + 12 per vertex, multiply, textures 15/16), only tank/APC/cobra/CH53; delete the 520 quad (`T_SHADOW_SIZE`) and the `--static` quad | `src/engine/gfx.c:452`, `src/engine/events.c:130,133`, `src/engine/tune.h:26`, `src/main.c:71` | SPEC-ENGINE-073 acceptance; one unit test for the drape (vertex Y = ground + 12) in the nearest existing ctest | `fix(gfx): draw draped multiply shadows from the shadow meshes` |
| FX-07 | G | Title background `ini01..04.tga` (RGB, alpha ignored), 2x2 at 512x512 stretched to the canvas, behind title and entrance | `src/ui/ui.c` (title draw, near `US_TITLE`) | SPEC-UI-082a/b: `--ui-screen title` next to the reference frame in `out/ref/` shows the trench scene; no extra icon sprites at rest | `fix(ui): draw the title screen background` |
| FX-08 | G | HUD never scaled | `src/engine/hud.c:37` (k = 1) | screenshot at 1024x768: SHIELD box 108x22 at (4,4), ENEMY box at (912,4), AMMO at (4,742) | `fix(engine): draw the HUD unscaled as the original` |
| FX-09 | E (REA) | Decode the soldier state -> frame table at `0x476FA0` into our own table in SPEC-ENGINE-010, then use it in `eng_soldier_frame` | REA on `out/wine/game/BH2Game/BH2.exe`; `spec/engine/renderer.md`, `src/engine/events.c` | table covers states 0x11..0x4A; screenshot of walking/aiming/dying soldiers next to rec1 f390-440 | `re(exe): decode soldier frame table` then `fix(gfx): ...` |
| FX-10 | E | Tank kill: turret blown off as debris, hull stays as an inert braking wreck (keeps being drawn, no AI, not a target) | `src/game/game.c:145-157` (`destroy`), `src/engine/events.c` | sim test: after a shell hit the tank slot holds a wreck that decelerates to 0 and is not hit again; screenshot | `fix(game): leave tank wrecks as the original` |
| FX-11 | E + G | REA pass 2 AI values: bomber raid 9 at once and 65000..196000; cobra rocket window 50..53; C130 speed 140, `far` lanes, troops2 second wave; CH53 ramp -> release -> 90-tick wait | `src/game/game.c:271`, `src/game/ai.c:355,434-447,479,516` | one sim test per item (goldfish each); bot still wins level 1 and the level sweep test passes | `fix(game): apply REA pass 2 AI corrections` |
- **WP4 exit**: side-by-side sheets (`magick montage`) of ours vs rec1 for flash, shadows, title, HUD, soldiers in `out/verify/`; maintainer looks at them.

## WP5 - S3 fixes and verification
| Card | Tier | Goal | Files | Acceptance | Commit |
|---|---|---|---|---|---|
| FX-12 | G | HUD labels: light-grey bold, caps about 10 px, centred (measure colour and size on a rec1 f100 crop first) | `src/engine/hud.c:22-27` | crop of ours at 1024 next to rec1 f100: same size and colour within a few px/levels | `fix(engine): match the HUD label font` |
| FX-13 | G | Tick 34.5/s; prize pickup resets a running level-end countdown to 150 (one shared counter) | `src/engine/tune.h:9`, `src/game/game.c:174, 458-467` | sim test: prize during GS_WON_COUNT restarts it at 150 | `fix(game): share the message counter and use 34.5 ticks/s` |
| FX-14 | E | Comfort keys `[COMFORT]` SoldierSpeed, GroundMinDist, FlashScale | `src/ui/ui_data.c/.h`, `src/game/ai.c`, `src/engine/events.c`, `tests/ui` | SPEC-GAME-070..072 acceptance | `feat(game): add optional comfort settings` |
| FX-15 | G (one per check) | Verify with the control channel and record pass/fail: ENEMY steps on level 1 (38 total), ammo bar px, cannon view and AMMO = shells, tracers, hit feedback, EXIT GAME card sequence, Space cycle | MCP tools only; findings appended to `spec/analysis/verify-ours.md` (new, one row per check) | each check: value seen vs spec value; every mismatch becomes a new KNOWN-GAPS row with a card | `spec(analysis): verify ours against the original values` |

## WP6 - New evidence (maintainer + elephant)
| Card | Tier | Goal | How | Output |
|---|---|---|---|---|
| FX-16 | maintainer plays, E analyses | Record the original on a night (`Spotlight`) level, a tank level, a firing burst, Esc during play and during GAME OVER | `node scripts/wine-setup.mjs` (once), `node scripts/wine-play.mjs`, `node tools/wine-ref/record.mjs [seconds]` (stop: `touch out/ref/STOP`); set the level in `out/wine/game/BeachheadIn` or by the menu | `spec/analysis/<topic>-rec2.md`; KNOWN-GAPS rows 22, 23 closed or re-ranked |

## WP8 - Playtest v0.5 fixes (cards FX-18..FX-26; research `spec/re/behaviour-enemies.md` "Playtest v0.5 research", requirements SPEC-GAME-080..087, SPEC-ENGINE-074..076; gaps KNOWN-GAPS 26..33; re-checked by the planner 2026-11-23)
**File-ownership rule**: the working copy is shared and `jj commit <paths>` takes whole files, so two cards that touch the same file never run at the same time. `src/engine/events.c` (draw list and `eng_soldier_frame`) and `src/game/ai.c` are the contended files.
**Order** (`->` = after, `||` = in parallel):
```
Step 1:  FX-22 (G) -> FX-26 (G)          || FX-21 (G)          || FX-25 (maintainer, any time, non-blocking)
Step 2:  FX-18 (E)                       needs step 1 done (events.c, test_game.c)
Step 3:  FX-24 (G)  -> FX-19a (E) -> FX-19b (E) -> FX-20 (E)     (all ai.c + eng_soldier_frame)
Step 4:  FX-23 (E)                       after FX-20 (ai.c ramp angles, events.c, gfx.c); sign from FX-25 if it exists, else chosen on screen
```
Every card: inputs = the named spec IDs (read the whole requirement, its acceptance is the card's acceptance), `CLAUDE.md`, this file's rules; build/test as in "Rules for every card"; play tests run with `node --test --test-concurrency=1 tests/play/<name>.test.mjs` (OBH_DEV build). New sim tests go in `tests/game/test_game.c` (ctest `game`) or `tests/engine/` as named. A play case that only saves screenshots for review must still assert its numeric part.

| Card | Tier | Goal | Inputs | Output files | Acceptance | Commit |
|---|---|---|---|---|---|---|
| FX-22 | G | Remove the per-class draw cull: `eng_scene` draws every active entity (far clip 32700 stays); delete `eng_draw_limit` and its dev-overlay print | SPEC-ENGINE-074 | `src/engine/events.c`, `src/engine/engine.h`, `src/engine/dev_overlay.c` (drop the limit print only), `tests/engine/` (`test_scene_far`), `tests/play/far-units-drawn.mjs` | ctest green incl. `test_scene_far`; play `far-units-drawn.mjs` and `aircraft-pass.mjs` pass | `fix(engine): draw units at any distance, drop the flare-range cull` |
| FX-26 | G | Draw the grenade quad camera-facing like the soldier sprites | SPEC-ENGINE-076 | `src/engine/events.c` (grenade draw item only), `tests/engine/` (`test_grenade_billboard`) | ctest `test_grenade_billboard`; screenshot of a spawned `grenade` from the side shows a quad, not a line (saved to `out/verify/FX-26/`) | `fix(engine): draw grenades facing the camera` |
| FX-21 | G | Bullet vs soldier = the box test in the bullet frame, state >= 2, first match only; no sphere for soldiers | SPEC-GAME-086 | `src/game/game.c` (one `soldier_hit()` used by every player-bullet path), `tests/game/test_game.c` (`test_soldier_hit_box`), `tests/play/soldier-hit-line.mjs` | ctest `game`; play `soldier-hit-line.mjs` | `fix(game): bullets only hit the soldier on their line` |
| FX-18 | E | Exit queue for APC and CH53: offsets behind, reversed heading, speed 6, new exit state with the wait value, sink 2.4 / 2.6, land into *choose* with counter 87; exit soldiers are bullet targets; frame 87 while exiting | SPEC-GAME-080, 081, 016 (deploy line), 030 | `src/game/ai.c` (deploy + CH53 release + soldier exit state), `include/obh/game.h` (state), `src/engine/events.c` (`eng_soldier_frame` only), `tests/game/test_game.c` (`test_apc_exit_queue`, `test_ch53_exit_queue`), `tests/play/apc-exit-queue.mjs`, `tests/play/ch53-exit-queue.mjs`; update `tests/play/apc-deploy.mjs` if its count check races the queue | ctest; the two play cases and `apc-deploy.mjs` pass | `feat(game): soldiers leave APCs and CH53s one by one at the rear` |
| FX-24 | G | Paratroopers: carrier falls 10 per tick, soldier hangs 300 below at frame 230 (not hit by the soldier box test; keep the existing way to shoot a parachutist, SPEC-GAME-082 OPEN), lands on the terrain when the carrier is within 300, frames 231..239, then *choose* | SPEC-GAME-082 | `src/game/ai.c` (C130 drop + hang/land states), `src/engine/events.c` (`eng_soldier_frame` only), `tests/game/test_game.c` (`test_paratrooper_fall`), `tests/play/paratroop-drop.mjs` | ctest; play `paratroop-drop.mjs` | `fix(game): paratroopers fall with their carrier and land with an animation` |
| FX-19a | E | Walking machine: choose / far / walk / near / settled with the box tests, goal re-roll, roll only at counter 88, near keeps walking to radial 700, temporary fire poses end in *choose*; settled = speed 0 (roles come in FX-20, until then settled soldiers use the existing rifle loop) | SPEC-GAME-083, 087, 070 | `src/game/ai.c` (soldier AI), `src/engine/events.c` (`eng_soldier_frame`), `tests/game/test_game.c` (`test_soldier_choose`, `test_soldier_roll_rate`, `test_soldier_settle`, `test_squad_phases`), `tests/play/soldier-spread.mjs` | ctest; play `soldier-spread.mjs` (mean lateral sd > 150 over seeds 1..10) | `feat(game): soldiers re-roll goals and walk on to 700` |
| FX-19b | E | Aim A/B raise, strafe (4.0) and run (8.0) loops moving tangentially in opposite senses, end rolls, fire-and-recover pose, back to *choose*; `SoldierSpeed` scales all three | SPEC-GAME-084, 070 | `src/game/ai.c`, `src/engine/events.c` (`eng_soldier_frame`), `tests/game/test_game.c` (`test_soldier_strafe_run`, `test_soldier_run_stats`) | ctest; `soldier-spread.mjs` still passes; recording saved to `out/verify/FX-19b/` | `feat(game): soldiers strafe and run sideways around the gun` |
| FX-20 | E | Settled roles (rifleman 0, crouch 1/2, grenadier 3, permanent), grenadier 114-tick cycle, near throw (roll 13), grenade launch/target/speed, flight integrator and 200-unit hit; frames 93..117 | SPEC-GAME-085, 021b | `src/game/ai.c`, `src/game/game.c` (grenade flight), `src/engine/events.c` (`eng_soldier_frame` only), `tests/game/test_game.c` (`test_grenadier_cycle`, `test_settled_roles`, `test_grenade_flight`), `tests/play/grenade-throw.mjs` | ctest; play `grenade-throw.mjs` | `feat(game): settled soldiers take roles and grenadiers throw` |
| FX-23 | E | Child hinge posing: ramp children pitch about X at their hinge (APC 0..120, CH53 0..35), turrets/guns yaw only; APC1/2/3 and CH53 feed their own ramp angle; APC2/3 and CH53 close it | SPEC-ENGINE-075, SPEC-GAME-016, 030 | `src/engine/gfx.c` (child transform), `src/engine/engine.h` (per-child angles in `EngModel`), `src/engine/events.c`, `src/game/ai.c` (ramp angle field, not the turret yaw), `tests/engine/` (`test_ramp_hinge`), `tests/play/apc-ramp.mjs` | ctest `test_ramp_hinge`; play `apc-ramp.mjs`; the chosen sign written in the commit body | `feat(engine): hinge the APC and CH53 ramps` |
| FX-25 | maintainer plays, E analyses | Capture of the original at >= 25 fps: an APC unloading seen obliquely (ramp angle over time, door queue, where soldiers appear), a CH53 offload, a squad arriving (strafes/runs sideways, settling at 700, grenadiers), a grenade hitting the ground, a jet leaving past 6000, one night level with a flare | `tools/wine-ref/record.mjs` (440 ms frames are too slow; needs a screen-cast at 25..30 fps: asks the maintainer before installing anything) | `spec/analysis/soldiers-rec2.md`: ramp sign, exit spacing 10 +-1 ticks, run vs strafe look, grenade terrain end, flare mask; KNOWN-GAPS 26..33 re-ranked; the review-only screenshots of FX-18/19b/23/26 get baselines | `spec(analysis): original soldier exits and grenades at 30 fps` |

## WP7 - Resolution / upscaling: IMPLEMENTED
ADR-0011, `spec/engine/resolution.md`, cards R-01..R-08 in `spec/engine/resolution-tasks.md`. Done after Phase F (ADR-0012).

## Decisions needed from the maintainer (before WP3)
1. Accept the `CHANGED BY ORIGINAL` items in `spec/game/playtest-fixes.md`: SPEC-GAME-057 (2800), 058 (no clamp), 059 (4.0/tick), SPEC-ENGINE-072 (bigger flash), 073 (no jet shadows), SPEC-UI-088 (world runs during the countdown), SPEC-GAME-061 (Esc quits at once, pause dialog removed).
2. Accept ADR-0014 (comfort keys, deliberate deviations). Without a yes, FX-14 is skipped and FX-01 keeps the decision as written.
3. FX-16 needs you to play the original; Wine capture cannot inject input.

## Decisions (maintainer, 2026-11-23)
1. The CHANGED BY ORIGINAL list is accepted: the original wins on every conflict.
2. ADR-0014 accepted (original defaults, comfort options off by default).
3. No new recording for now (nobody is free); FX-16 stays open and is not blocking.
4. After level 99 do as the original: replay levels 91-99; remove our invented END screen (add to FX-12..15 scope, SPEC-UI-086).
