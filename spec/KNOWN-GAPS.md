# Known gaps (ranked, Phase F)
Updated 2026-11-23 (planner, card F-E1/F-E2). Severity: **S1** breaks play or a core rule, **S2** clearly visible fidelity gap, **S3** polish, minor or unverified. Evidence: `rec1` = `out/ref/rec-2026-11-22T17-36-09-144Z/` (frame `fNNN` of the game window, `menu fNN`), REA = `BH2.exe` / `bh2.ews` address. "Ours" names the code as read on 2026-11-23. Fix cards: `spec/IMPLEMENTATION-PLAN.md`. Status 2026-11-23 (end of F2): rows 1-21 fixed (**DONE**, cards FX-01..FX-15, checks in `spec/analysis/verify-ours.md`); rows 22-23 wait for FX-16; row 24 fixed, row 25 is a dev-tool limit. Original counts: **S1 4, S2 7, S3 12 with a card** plus 9 carried-over groups without one.

## S1 - breaks play
| # | Gap | Original (source) | Ours | Spec | Card |
|---|---|---|---|---|---|
| 1 | **Esc does nothing in play** | Esc ends the run at once at any time, also paused and in a countdown; end state 1 (REA 0x40101D, case 0x1B at 0x4016CF) | `main.c:135` opens the pause dialog and in the same frame `ui_pause_frame()` reads the same Esc as Resume (`ui.c:149`, `ui_flow.c:231`); `main.c:134` zeroes `in.in.quit`; `game.c:440` returns on pause before the quit check | SPEC-GAME-061, ADR-0014 | FX-01 **DONE** |
| 2 | **Bullets kill tanks and APCs** | Bullets do nothing to tanks/APCs (spark, consumed); shells and missiles kill on any polygon; aircraft part 0 kills, parts 1/2 cost 2/1 HP (REA 0x4154B7, `behaviour-damage.md` 2); rec1 f13-26: MG on an APC did not move ENEMY | `game.c:414-419`: every `GK_PBULLET` runs `ent_hit` against tanks/APCs and `apply_hit` destroys them; `bomb_blast` (`game.c:310`) never hurts the player | SPEC-GAME-015, 060, 027 | FX-02 **DONE** |
| 3 | **APC deploy and afterwards** | Below 2800 or lifetime end: brake, ramp 60 ticks, 6 soldiers in a line along the axis, 90-tick wait; APC1 parks forever, APC2/3 drive on (REA 0x4051C8 states 7..11) | `ai.c:155` deploys instantly while driving, soldiers scattered +-200 (`ai.c:86`), no brake/ramp/wait, APC1 keeps driving | SPEC-GAME-016, 051, 057, 058 | FX-03 **DONE** |
| 4 | **Game-over return flow** | 150-tick countdown with the world running, then front-end entrance with the FILE pull-down open and its text fading in about 0.7 s (rec1 f456-465, menu f01-f07; `bh2.ews` 0x401D70, 0x4013A0) | countdown matches; then `ui_flow.c:328` `after_title(f, 0, ...)` opens the main screen without a pull-down, no fade; maintainer saw an empty screen once (not reproduced from the code) | SPEC-UI-088, 086 | FX-04 **DONE** |

## S2 - visible fidelity
| # | Gap | Original (source) | Ours | Spec | Card |
|---|---|---|---|---|---|
| 5 | Muzzle flash | 30-unit screen-blend quad 80 ahead (AltGun) / 220 (twin), 5 ticks, core 14..23 % of the height, brass casing to the right (REA 0x4154B7 ring 0x477740; rec1 f13-26, f389-426) | `events.c:52`: every muzzle (player, soldier, tank) spawns the 400-unit tank flash at the shot position; no brass | SPEC-ENGINE-072 | FX-05 **DONE** |
| 6 | Shadows | draped silhouette meshes (Geometry.3D 250..293) at terrain + 12, multiply, only tank/APC/cobra/CH53 (REA 0x4051C8 tail; rec1 f64, f296) | fixed 520-unit quad with texture 15 for all four kinds (`gfx.c:452`, `events.c:130,133`), reads as a black slab (ours L01-t0900) | SPEC-ENGINE-073 | FX-06 **DONE** |
| 7 | Title screen background | trench scene `ini01..04.tga` (RGB only) behind the title and the entrance; props are painted in it (Wine capture 2026-11-22 in `out/ref/`) | black; no `ini0*` load in `src/ui/ui.c` | SPEC-UI-082a/b | FX-07 **DONE** |
| 8 | HUD scaled at 1024x768 | HUD unscaled: 108x22 boxes at 1024 (rec1 f100) | `hud.c:37` scales by max(1, H/600) (1.28x at 768); default config resolution 2 = 1024 (`ui_data.c:18`) | SPEC-ENGINE-006, 050 | FX-08 **DONE** |
| 9 | Soldier look and groups | photo-like poses from a state -> frame table (0x476FA0, not decoded); loose groups from the deploy line (rec1 f390-440) | approximate `eng_soldier_frame`; tight packs from the random scatter (ours L02-t0900) | SPEC-ENGINE-010, SPEC-GAME-016/019 | FX-09 (+ FX-03) **DONE** |
| 10 | Destroyed tank | turret blown off, hull stays as an inert braking wreck (REA 0x4154B7) | tank removed with shatter (`game.c:156`) | SPEC-GAME-015, SPEC-ENGINE-041 | FX-10 **DONE** |
| 11 | AI values from REA pass 2 | bomber raid = all 9 at once, 65000..196000 out; cobra rocket window fixed 50..53; C130 speed 140, `far` lanes, troops2 second wave; CH53 ramp up, then release, then 90-tick wait (`states.md`, `spawning.md` REA pass 2) | one bomber in slot 0x85 at 65000 (`game.c:271`, `ai.c:516`); rocket window uses aggression (`ai.c:355`); C130 speed 136 (`ai.c:479`); CH53 waits 90 before the ramp (`ai.c:434-447`) | SPEC-GAME-027, 028, 030, 054, 055, 056 | FX-11 **DONE** |

## S3 - polish, minor, unverified
| # | Gap | Original (source) | Ours | Spec | Card |
|---|---|---|---|---|---|
| 12 | HUD label font | solid light-grey bold bitmap, caps about 10 px, centred (rec1 f100) | raylib default, white, smoothed (`hud.c:24`) | SPEC-ENGINE-050 | FX-12 **DONE** |
| 13 | Pause text | P shows nothing (REA 0x40101D) | "PAUSED" banner (`main.c:80`) | SPEC-GAME-061 | FX-01 **DONE** |
| 14 | Backspace recentre | no such key (REA key switch) | port addition (`input.c:19`) | SPEC-GAME-061 | FX-01 **DONE** |
| 15 | Tick rate | 28..29 ms per tick, about 34.5/s (REA 0x40101D; rec1 150 ticks = 4309 ms) | `T_TICK_HZ 34` (`tune.h:9`) | SPEC-GAME-048, spawning REA pass 2 | FX-13 **DONE** |
| 16 | Shared message counter | one counter: a prize pickup resets a running level-end countdown to 150 (REA 0x4021C4) | `msg_timer` separate from `countdown` (`game.c:174`) | spawning REA pass 2 | FX-13 **DONE** |
| 17 | ENEMY bar steps | 100 * ENEMY / TOTAL px, level 1 total 38: steps 15.8 / 26.3 / 2.6 % (rec1 `hud-bars.tsv`) | formula and weights look right (`game.c:146-151`, `hud.c:50`); not checked by a test | SPEC-GAME-008 | FX-15 **DONE** |
| 18 | Ammo bar | gun rounds/5 px, cannon 5 px per shell, red below 26 (rec1) | code gives 80 px at 400; a 68 px measurement on ours is unexplained | SPEC-ENGINE-006 | FX-15 **DONE** |
| 19 | Cannon view, tracers, hit feedback | cannon tube view with AMMO = shells; no tracers or hit flash visible at 440 ms sampling (rec1 f29, f120-156) | not checked in action | SPEC-GAME-047, SPEC-ENGINE-040 | FX-15 **DONE** |
| 20 | EXIT GAME card | `final.tga` 3 s inside the door/frame animation, then exit (rec1 menu f10-f13; `bh2.ews` state 90) | `US_FINAL` draws `final` (`ui.c:314`); sequence not checked | SPEC-UI-082, 084a | FX-15 **DONE** |
| 21 | Comfort options | n/a (ours, ADR-0014) | not implemented | SPEC-GAME-070..072 | FX-14 **DONE** |
| 22 | Night, tank-heavy and later levels | not recorded yet | unverified | SPEC-ENGINE-007 | FX-16 |
| 23 | Short effect timings | flash/hit timing below 440 ms not measurable in rec1 | REA values used | SPEC-ENGINE-040, 072 | FX-16 |
| 24 | Control `ui` command is ignored while a run is playing | n/a (tooling) | `ui {screen}` now leaves the run first, as Esc does (`host_ui` in `src/main.c`) | `spec/debug/control-channel.md` | **DONE** (DBG-12) |
| 25 | `kill_*` cheats ignore the level's own units | n/a (tooling) | act on spawned units only (verify-ours.md row 12) | `spec/debug/cheat-menu.md` | open, dev only |

### Carried over without a card (kept from the pre-Phase-F list; nothing dropped)
- After level 99: `BH2.exe` plays `Level_91 + n % 10` forever (`Level_100` would be missing at level 109); the front-end's handling is unknown; done in FX-04: we replay 91-99 and the END screen is gone (maintainer decision 2026-11-23, SPEC-UI-086).
- Front-end window: the original menu is always a 640x480 window; ours scales the 640x480 canvas into the game window. Resolution work (WP7, ADR-0011) is IMPLEMENTED: any size, Hor+, F11/Alt+Enter.
- Letter keys work regardless of case (original: lowercase only): deliberate (ADR-0014). Start-up yaw drift not copied (SPEC-GAME-040): deliberate.
- Assets: `ConvertTexturedL` TxtrAdjust formula and `Animated`/`Film` slot arithmetic (SPEC-ASSET-023); sonidos entry 4 signedness; negative level numbers clamp to 0; `obh-view` shows vertex colours only.
- Engine: spot cone/range term order; rotor/turret yaw2 phase; unit and shot pitch/roll in `EngModel` (yaw only); HUD missile pip fine positions; back-face culling off (winding unknown); flash vs gun-model z-order (REA open); performance only measured on Iris Xe.
- Game: tank/APC steering bodies only partly re-read (goal pick, wander), cobra turn-back-to-arena rule, jet climb altitude in state 7, jet terrain probe (port: fixed clearance), yaw-rate smoothing for jets/cobras, APC3 rocket rows 0x1D8..0x1DF "likely" same impact rule, C130 `alternate` flag effect unknown, overrun `ObjectInc` slot weights (Level_32/79), win and lose countdown running together.
- Audio: one-shot picks partly guessed (Soldead variant, AltGun sample); XM order-range loop 12..31 of `Menu.xm` not reproduced; no audio in rec1.
- UI: vehicle tabs SCHEMATIC/TESTIMONIALS/DATA absent from disc; door timing assumes 60 fps; hover art choices inferred; title hover-extra positions never seen; music fade during the final card; PLAY/NEW GAME level right after a game not re-read; vehicle viewer unlit.
- Platform: native Windows, macOS, MSVC and CI never run; Linux package links raylib dynamically.
- Web (spec/platform/web.md): only verified in headless Chromium 157 with SwiftShader (nix's Playwright Chromium has no WebGL2 here); not checked on real GPUs, Firefox/Safari, audio audibility, real pointer lock, long-session memory, level-start stall time; persistence flush untested across a reload; the thin vertical seam in the centre of the 3D/title view appears in the web screenshots (not investigated on desktop). Only `--level/--play/--ui-screen/--seed` exist on web.

## Closed by Phase F (for the record)
Start pitch -12 and the original look (SPEC-ENGINE-050); FOV = focal W (SPEC-ENGINE-004, consistent with rec1 flash size); HUD layout, bar colours, shield 100 per level; level 1 content 3 APC + 2 cobras; lose countdown 150 ticks then exit; BeachheadIn/Out values; no closing video (it is `final.tga`); the "launcher" in rec1 is the cannon; jets never drop ordnance; no respawn of killed units; soldier walk speed 4.0 (ours already 4); APC stop at 2800 (ours already).
