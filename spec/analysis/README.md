# Phase F: original vs ours (analysis cards F-*)

Decision: ADR-0012 (fidelity first; source precedence recording > REA > playtest requests > guesses). Rules: ADR-0005 (own words, no decompiler dumps, constants only with evidence `BH2.exe @ 0x...` or `rec1 f00123`), ADR-0002 (no frames, images or game files committed). Every card: ponytail full, `ponytail:ponytail-review` before commit, then `jj commit` (types `re`/`spec`/`docs`), then a line in `out/session/STATE.md` card log.

## Evidence
- **rec1** = `out/ref/rec-2026-11-22T17-36-09-144Z/` (original under Wine, maintainer playing). Folders per window: `bh2.exe-13/` (game, 466 changed frames over ~205 s; `frames.log` = frame index, ms since recording start), `bh2.ews-14/` (menu after the game, 14 frames), `bh2002.exe-11/` (launcher, 1 frame), `events.log` (window open/close, ms). Frames are 1920x1080 with the game at the top-left (game 800x600, menu 640x480). The `.mp4` files are the same frames at 8 fps: no extra information. Frames are ~440 ms apart, so **durations under ~1 s (muzzle flash, hit flash) cannot be measured from rec1**; sizes, colours, positions and kinds can.
- Known from rec1 already: the menu window opened at 205903 ms, 1.3 s **before** the game window closed (207175); `out/wine/game/BH2Game/BeachheadOut` after the run reads end state 0 (died), level 2. So rec1 covers levels 1-2 and a death.
- **Original files**: `out/wine/game/` (`BH2Game/BH2.exe`, `bh2.ews`, `BH2002.exe`). Prior RE: `spec/re/exe-map.md`, `spec/re/exe-names.tsv`, `spec/re/behaviour-*.md`, `spec/game/*.md`.
- **Ours**: `node scripts/run.mjs --level N --screenshot out/analysis/ours/<name>.png TICKS` (800x600, no UI), `node scripts/run.mjs --ui-screen NAME --screenshot out/analysis/ours/<name>.png`. Firing/aimed scenes need the control channel (`spec/debug/control-channel.md`, cards CC-*); cards that need it say so.

## Output locations
- Scratch (ignored): `out/analysis/rec1/` (crops, per-segment TSVs), `out/analysis/ours/` (our screenshots), `out/analysis/names-<card>.tsv` (new exe names per card).
- Committed findings: `spec/analysis/<topic>.md`, header as in `spec/re/README.md` (Card, Author tier, Date, Sources, Status), sections **Matches / Differs / Not observable / Open**, each item with an evidence pointer and the spec ID it confirms or amends.

## REA rules for B/C/D cards
Each elephant opens its own REA session on `out/wine/game/BH2Game/BH2.exe` (or `bh2.ews`), names functions only in its own session, and lists new names in `out/analysis/names-<card>.tsv` (`address<TAB>name<TAB>confidence`); F-B9 merges them into `spec/re/exe-names.tsv`. Do not write to a shared Ghidra project from two agents. Constant lookups that are pure "read the value at X" go to goldfish with the address in the prompt. Load REA tools via ToolSearch (`mcp__rea__*`).

## Frame-review TSV columns (A cards)
`frame  ms  level  shield  enemy  ammo  flares  weapon  crosshair  gun  flash  tracer  fx  shadows  enemies  event  note`
- Values as seen; `-` if not visible, `?` if unreadable. `weapon`: icon/selection seen. `flash`: `none` or `WxH px, colour`. `fx`: explosion/smoke/fire/debris/spark/blood. `shadows`: entity kinds with a visible shadow and its shape (`blob`, `silhouette`, `quad`). `enemies`: kinds from {tank, apc, soldier, parachute, cobra, jet, bomber, ch53, c130, crate}. `event`: hit-taken, kill, death, level-start, level-end, game-over, menu. `note`: <= 10 words.

## Cards
Tier G = goldfish (one tiny task, full prompt, no memory), E = elephant, P = planner. `||` = parallel with its group.

### A. Recording review (frame by frame)
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| F-A0 | G | Crop rec1 windows to the game area and index them | rec1 folders, `frames.log`; `magick` (installed) | `out/analysis/rec1/crop/{game,menu,launcher}/fNNNNN.png` (game 800x600+0+0, menu 640x480+0+0, launcher: crop to the non-black bbox, `magick -trim` to find it), `out/analysis/rec1/index.tsv` (window, frame, ms) | crop counts 466/14/1 = frame counts; first check `f00100.png` really has black beyond 800x600 (else report the real size and stop) | - |
| F-A1..A16 | G `||` | Review frames `30*(k-1) .. 30*k-1` of the game window (A16 = 450..465) | crops from F-A0, the TSV column rules above (paste them into the prompt) | `out/analysis/rec1/seg-NN.tsv` | one row per frame in range, every column filled or `-`, no prose beyond `note` | F-A0 |
| F-A17 | G | Review the menu (14 frames) and launcher (1 frame) | `crop/menu`, `crop/launcher`, `events.log` | `out/analysis/rec1/menu.tsv` (`frame ms screen pulldown_open highlighted visible_labels note`) | 15 rows; for each menu frame say which pull-down (if any) is open and which item is highlighted | F-A0 |
| F-A18 | G | Our matching screenshots | levels 1 and 2 at ticks 30, 300, 900; `--ui-screen` for `title`, `main`, `file`, `scores`, `name` (names: `ui_debug_goto` in `src/ui/ui.c`) | `out/analysis/ours/L01-t0030.png` .. , `ui-<name>.png` | files exist, 800x600, not uniformly black (`magick identify -format %[fx:standard_deviation]` > 0) | - |
| F-A19 | G | HUD/crosshair measurement | 3 clear game crops chosen from F-A1..A16 rows (no `?` in HUD columns), `ours/L01-t0300.png` | `out/analysis/rec1/hud-measure.tsv`: element, original x,y,w,h,rgb, ours x,y,w,h,rgb | rows for SHIELD, ENEMY, AMMO, Level, weapon icons, crosshair, gun model bbox | F-A1..A16, F-A18 |
| F-A20 | E | Consolidate the recording review | all A outputs, `spec/game/*.md`, `spec/engine/*.md`, `spec/ui/frontend.md` | `spec/analysis/recording-review.md` + `out/analysis/rec1/timeline.tsv` (merged segments) | covers every TSV column area (HUD, crosshair, gun, flash, tracer, fx, shadows, sky/terrain, enemy kinds per level, game-over flow, menu after game); every "Differs" item has a frame ref and a spec ID to amend; lists enemy kinds per level vs `Level_01/02` | F-A1..A19 |

### B. REA: enemy behaviour and damage (BH2.exe)
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| F-B1 | E `||` | **Damage matrix**: for each player projectile (MG bullet, AltGun/M60, AltGun2/AA, cannon shell, missile, pistol, bomber bombs) x each target (tank body/turret, APC1/2/3 body/turret, soldier, parachutist, cobra, jet, bomber, CH53, C130, crate/prize): kill on which hit part / HP lost per hit / splash radius / no effect | `BH2.exe @ 0x4154B7` (player shots, hit tests, kills), `0x423D9D` (hit test), `behaviour-weapons.md`, ShapeData part names (`fmt-shapedata.md`) | `spec/analysis/damage-matrix.md` (one table + rules) | every cell filled with value + evidence or `unreached` + reason; explicit verdict on SPEC-GAME-060 (does the gun hurt an APC in the original?) and on "part 0 hit destroys" | - |
| F-B2 | E `||` | **Player damage**: what hurts the player and by how much (tank shell, APC gun/missile, cobra gun/rockets, jet gun, bombs, soldier rifle, anything else), shield range, regen, prizes, cheat `2`, lose countdown, screen flash/shake, searchlight <26 | `0x4051C8` (enemy fire), `0x4021C4` (meters, lose), `behaviour-player.md` | `spec/analysis/player-damage.md` | table enemy-weapon -> shield loss (value + evidence), hit chance/accuracy rule, lose countdown length | - |
| F-B3 | E `||` | **Ground units**: tank and APC1/2/3 state bodies: goal/stop point selection, stop distance (settle the 2800 vs 4000..5000 question), min distance to player, steering, deploy count/once, lifetime, fire rules | `0x4051C8`, `spec/game/states.md`, `enemy-ai.md`, `playtest-fixes.md` items 2 | `spec/analysis/ground-units.md` | verdicts on SPEC-GAME-016/018/019/057/058 with evidence; per-state one-line rule for every state number in `states.md` | - |
| F-B4 | E `||` | **Soldiers**: soldier switch 0x11..0x4A, walk speed, pauses, stop/rifle range, aimed-shot damage, parachutist descent/landing, soldiers from APC/CH53/C130; decode the state->object/frame table at `0x476FA0` (goldfish may read raw values) | `0x4051C8`, `0x476FA0`, `enemy-ai.md`, KNOWN-GAPS soldier sprite item | `spec/analysis/soldiers.md` | verdict on SPEC-GAME-059 (advance speed, pauses) with evidence; frame table written as our own table (state -> Soldiers object index) | - |
| F-B5 | E `||` | **Air units**: cobra, jet, bomber, CH53, C130: per-state rules, spawn/entry points, cobra turn-back, jet climb altitude, terrain probe, yaw-rate smoothing, CH53 landing, C130 drop | `0x4051C8`, `states.md`, `enemy-ai.md`, KNOWN-GAPS "Remaining invented" | `spec/analysis/air-units.md` | each KNOWN-GAPS air item resolved or marked with why not; per-state one-line rule | - |
| F-B6 | E `||` | **Spawning re-check**: Delay/ObjectInc scheduling, spawn sides, caps per type, Aggression use | `0x429201`, `0x4051C8`, `spec/game/spawning.md`, `Level_01/02` | `spec/analysis/spawning-check.md` | each SPEC-GAME spawning item: confirmed / corrected, with evidence; predicted enemy sequence for levels 1-2 (feeds F-B8) | - |
| F-B7 | G `||` | Constant lookups requested by B1..B6 (one card per address list) | address + type + count, given by the owning elephant | appended to the owning elephant's scratch file | values printed with address | (spawned by B1..B6) |
| F-B8 | E | Cross-check REA against rec1: shield drops per hit vs F-B2, enemy kinds/order vs F-B6, APC stop/deploy, soldier advance seen in frames | `timeline.tsv` (F-A20), B1..B6 outputs | section "Observed in rec1" in each of `damage-matrix.md`, `player-damage.md`, `ground-units.md`, `soldiers.md` | each REA claim visible in rec1 is marked `observed` or `contradicted` (contradictions escalate to planner) | F-A20, F-B1..B6 |
| F-B9 | E | Apply: update `spec/re/behaviour-*.md`, `spec/game/*.md`, `spec/game/playtest-fixes.md` (settle its open items; rewrite any request the original contradicts and mark it `CHANGED BY ORIGINAL, maintainer to confirm`), merge `names-*.tsv` into `spec/re/exe-names.tsv` | B1..B8 | the listed spec files | no `static-only` tag left where B/rec1 gave evidence; each changed SPEC ID listed in the commit body | F-B8 |

### C. Weapons, muzzle flash, shadows, effects (rendering)
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| F-C1 | E `||` | Player gun models, muzzle flash (object/sprite, size, blend, alpha, ticks visible, anchor), tracers, recoil/shake | `0x4154B7`, `0x4021C4`, Geometry.3D gun objects (`fmt-geometry3d.md`), `spec/engine/renderer.md`, rec1 `flash` column | `spec/analysis/weapons-render.md` | verdict on SPEC-ENGINE-072 values (size, alpha, duration) with evidence; per-weapon table | - |
| F-C2 | E `||` | Ground shadows: slots 0xFA..0x125, which entities get one, shape (flattened model / sprite / quad), Y offset, scale, alpha, air units, parachutists | `0x4051C8`/`0x4021C4` shadow loop, `enemy-ai.md` section 8, rec1 `shadows` column, `src/main.c` 520 quad | `spec/analysis/shadows.md` | verdict on SPEC-ENGINE-073 with evidence; table entity kind -> shadow kind | - |
| F-C3 | E `||` | Effects verify: explosion/smoke/fire/debris/spark/blood per event, size, life, frame rate; player-hit feedback | `0x4232FA`, SPEC-ENGINE-040/041, rec1 `fx` column | `spec/analysis/effects.md` | every SPEC-ENGINE-040/041 value confirmed or corrected; events without an effect listed | - |
| F-C4 | G | Side-by-side sheet for C1..C3 reviewers | 6 rec1 crops picked by C1..C3 + matching `ours/` shots | `out/analysis/rec1/sxs-<topic>.png` (`magick montage -tile 2x -geometry +4+4`) | one sheet per topic, original left, ours right | F-A18 |

### D. Menu and game-over flow
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| F-D1 | E | Game end: what BH2.exe shows during the lose countdown, when it writes BeachheadOut (values for died/quit/won-all), how the launcher relaunches bh2.ews, which screen and pull-down bh2.ews shows after a game, score-chart entry condition, music | BH2.exe `0x4021C4`, `0x4291B5`; BH2002.exe; bh2.ews (REA); rec1 `menu.tsv`, `events.log`; BeachheadOut fact above | `spec/analysis/game-over-flow.md` | verdicts on SPEC-UI-086 and SPEC-UI-088 (is the FILE pull-down really open after a game?) with frame refs; explains the 1.3 s overlap of menu and game windows | F-A17 |
| F-D2 | G | Record run files | `out/wine/game/BH2Game/BeachheadIn`, `BeachheadOut`, `out/wine/game/BH2002.ini` (text) | `out/analysis/rec1/files.txt`: each value with its meaning from `spec/re/fmt-misc.md` | every value annotated | - |

### E. Gap list
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| F-E1 | E | Rewrite `spec/KNOWN-GAPS.md` as a ranked list: **S1** gameplay wrong (rules, damage, AI, flow), **S2** clearly visible (HUD, effects, shadows, menus), **S3** minor/invisible; each line: gap, severity, evidence, spec ID, proposed fix card | all `spec/analysis/*.md`, old KNOWN-GAPS | `spec/KNOWN-GAPS.md` | every old item kept, closed or re-ranked (nothing silently dropped); every S1/S2 item has a spec ID | F-A20, F-B9, F-C1..C3, F-D1 |
| F-E2 | P | Review the gap list, accept/reject, emit fix cards (Phase F2) | F-E1 | `spec/IMPLEMENTATION-PLAN.md` (done) | each S1/S2 gap has a card or a recorded "won't fix" reason | F-E1 |

## Status (2026-11-23)
Analysis done. A, B (as two merged REA passes: `spec/re/behaviour-damage.md`, `spec/game/{states,spawning,enemy-ai}.md` REA pass 2 sections), C1/C2, D1/D2 delivered; F-C3 (effects) not run as a separate card (open items stay in KNOWN-GAPS S3); F-E1/F-E2 done by the planner: `spec/KNOWN-GAPS.md` and `spec/IMPLEMENTATION-PLAN.md` (the planned `fix-cards.md` is that file).

## Order
F-A0, F-A18, F-B1..B6, F-C1..C3, F-D2 start at once (`||`). F-A1..A17 after F-A0. F-A19, F-A20 after the segments. F-C4 after F-A18. F-B8 after F-A20 + B1..B6, then F-B9. F-D1 after F-A17. F-E1 last, then F-E2. CC-* and DBG-* cards (`spec/debug/`) run in parallel with all of this; once CC-07 is in, A/C reviewers may re-shoot ours in action (firing, aircraft overhead).

## Video capture and timing (ADR-0020)
Periodic screenshots (`tools/wine-ref/record.mjs`, ~440 ms apart) cannot time effects under 1 s. Use video in a private virtual display (Xvfb + ffmpeg x11grab; nothing on your desktop):
- Record: `node tools/wine-ref/video.mjs original [--level N] [--width 1024] [--max S]` (ours: `video.mjs ours [--size 1024x768] -- --level 2`). The original needs about 50 s before the first picture. Stop with `touch out/ref/STOP`. Add notes with `node tools/wine-ref/video.mjs mark "tank hit"`. Output `out/ref/vid-<time>/`: `rec.mkv` (lossless), `rec.mp4`, `frames/NNNNNN.png` (one per distinct image), `frames.tsv` (frame, ms since start), `events.log`, `game.log`.
- Measure: `node tools/wine-ref/frames.mjs info latest`; `sheet latest N M --crop 300x300+400+300` (contact sheet); `diff latest N M --crop WxH+X+Y` (changed pixels per frame: read effect start/end in ms); `at latest MS`.
- Real frame rate: ours 24..37 fps, the original about 11 fps under Wine with software GL (median interval 100 ms). The game logic runs at 34.5 ticks/s on the wall clock, so ms values are true; a frame is about 3 ticks.
- Single shots on the desktop: `node tools/wine-ref/shot.mjs screen|region X,Y,WxH|window APP_ID [out/x.png]` (screen/region capture everything visible, including other windows).
- Unattended play of the original (ADR-0021): `node tools/wine-ref/play.mjs list`, then `play.mjs SCENARIO [LEVEL] [--width 800] [--fps 60]` (e.g. `weapons`, `esc-play`, `esc-gameover`, `squad`, `night`, `tanks`). Inputs are logged in `events.log` on the frame clock. A human on the desktop: `node tools/wine-ref/watch.mjs LEVEL...` or `node scripts/wine-play.mjs [LEVEL]`. Flash/light timing: `frames.mjs stat latest N M --crop WxH+X+Y`.
