# Hidden cheat / debug menu (SPEC-DEBUG-001..019)
Status: IMPLEMENTED (DBG-12 done: hitboxes and free-fly). Decision: ADR-0013. Purpose: reach any scene fast for comparison with the original (ADR-0012) and for bug hunting. Not a player feature.

## Gating (absent or inert in normal play)
- **SPEC-DEBUG-001** Compiled only when CMake option `OBH_DEV` is ON (default ON for dev builds). `scripts/package.mjs` configures release packages with `-DOBH_DEV=OFF`; then no dev code, strings or key handling exist in the binary. Acceptance: `strings out/dist/.../obh | grep -c DEV-MENU` is 0 for a package build; a CTest built with `OBH_DEV=OFF` compiles and passes.
- **SPEC-DEBUG-002** (Changed 2026-11-23 by SPEC-DEBUG-050: armed by default in `OBH_DEV` builds.) When disarmed with `--no-dev` the menu is inert (`--control` re-arms it). Without it the chord does nothing and no frame differs from a non-dev build. Acceptance: `game_sim` test with dev compiled in but not enabled: 600 ticks of a scripted input with Ctrl+Shift+D injected through the input seam (CC-03) leave the menu closed and give the same Game state hash as the same run without the chord. (Screenshots are not compared: particle jitter uses raylib's time-seeded RNG, `src/engine/gfx.c` `pc_rand`.)
- **SPEC-DEBUG-003** The original's own cheat keys (`1` unlimited ammo, `2` unlimited shield, `=` clear ENEMY; `spec/re/behaviour-player.md`) are original behaviour: they stay in every build and are not part of this menu's gating. The menu's invulnerability/infinite-ammo items toggle the same flags.

## Opening and use
- **SPEC-DEBUG-004** Open/close with **Ctrl+Shift+D** (no original key uses Ctrl, Shift or D). Works in the battlefield and the front-end. While open: the simulation is paused (no ticks), game input is not polled, the cursor is shown; on close, input is recentred (`input_recentre`) and the accumulator reset, as after a `P` pause.
- **SPEC-DEBUG-005** Drawn on top of everything with raylib's default font: a column of items at the top-left, a `DEV-MENU` header, the selected item highlighted. Up/Down select, Left/Right change a value, Enter runs/toggles, Esc closes. Toggles show `[x]`/`[ ]`, values show their number. Acceptance: screenshot via control channel `screenshot` while open shows the list.
- **SPEC-DEBUG-006** Every item calls one entry of the shared **dev action table** (`dev_action(id, args)`), the same entry the control channel's `cheat` command calls (SPEC-DEBUG-040). No item has logic of its own in the menu code.

## Items (dev actions)
Sim actions live in `src/game/` (no raylib, deterministic, unit-tested in `game_sim`); view actions in `src/engine/`.
| ID | Item | Rule | Acceptance |
|---|---|---|---|
| SPEC-DEBUG-007 | Invulnerable | toggles the cheat-`2` flag (shield held at 100) | sim test: with it on, 1000 ticks of level 9 never reach GS_LOST_COUNT |
| SPEC-DEBUG-008 | Infinite ammo | toggles the cheat-`1` flag | sim test: ammo counts unchanged after 300 ticks of fire |
| SPEC-DEBUG-009 | Kill next / kill all | next = destroy the active enemy nearest the player through the normal kill path (wreck, weight, ENEMY counter, drops); all = every active enemy | sim test: ENEMY counter drops by exactly the killed units' weights; level completes after kill-all when the spawn list is empty |
| SPEC-DEBUG-010 | Spawn kind at position | kind in {TANK, APC1, APC2, APC3, JET, BOMBER, COBRA, CH53, C130, soldier, crate}; position = world x,z (y from terrain or the kind's spawn altitude), or "in front of the gun at distance d" from the menu; uses the kind's normal spawn routine and a free slot; fails cleanly when the slot range is full | sim test: spawned entity active in its slot range with its initial state; full range returns an error, no overwrite |
| SPEC-DEBUG-011 | Level: set / skip | set = start level N (1..99) fresh; skip = treat the current level as won (normal advance) | sim test: skip on level 3 starts level 4 with level-4 ammo |
| SPEC-DEBUG-012 | Time: pause, single-step, scale | pause stops ticks; step runs exactly 1 tick (or N from the control channel); scale in {0.25, 0.5, 1, 2, 4} multiplies the tick rate only (per-tick constants unchanged) | tick counter advances by exactly 1 per step; at scale 2 about 68 ticks per wall second |
| SPEC-DEBUG-013 | Show hitboxes | draws each active entity's ShapeData parts as wireframe in its transform (part 0 in a distinct colour), plus bullet segments of the last tick | screenshot shows outlines on a tank and its turret |
| SPEC-DEBUG-014 | Overlay counters | FPS, tick, level, entities active per kind, draw calls (`gfx_stats`), draw distance per kind, seed | values match the state dump of the same tick |
| SPEC-DEBUG-015 | Free-fly camera | view-only: detaches the camera from the gun (WASD + mouse, Shift fast); the sim keeps using the gun; "jump to" places the free camera behind a chosen entity. The player cannot move in the original, so there is no player teleport | sim state identical with free-fly on/off over 300 ticks |
| SPEC-DEBUG-016 | Force game over | sets shield 0 and runs the normal lose path (countdown, end state, front-end) | the front-end appears as SPEC-UI-088 says after the countdown |
| SPEC-DEBUG-017 | Effects toggles | individually hide: muzzle flash, shadows, particles/explosions, HUD, gun model, sky | each toggle changes only its element in a screenshot |
| SPEC-DEBUG-018 | Set seed / restart level | restarts the current level with seed N | two restarts with the same seed and no input give identical state dumps after 600 ticks |
| SPEC-DEBUG-052..055 | Shield set, ammo set, refill, kill level | see `test-framework.md` | `dev_actions` ctest |
| SPEC-DEBUG-019 | Log | prints the action and its result to stdout (`obh-dev: ...`) | each action logs one line |

Implementation notes: hitboxes draw the ShapeData polygons the hit test uses (yaw-only frame; part 0 yellow, others green) and each projectile as its last-tick segment (pos to pos minus velocity) through the `gfx_overlay3d` hook; free-fly keys are arrows (move/turn), PgUp/PgDn (climb), Home/End (pitch), Shift (fast), because WASD and the mouse are the game's own keys (A and S toggle options, the mouse aims the gun); item `fly_to` (value = slot) puts the camera 1500 behind a unit, `free_fly` via the control channel takes optional `x`,`z`,`value`=yaw; `kill_next`/`kill_all` act on spawned units only (a unit still waiting for its spawn block is skipped), `kill_level` also wakes and kills the waiting ones (SPEC-DEBUG-055); kills made by a cheat between ticks emit their events outside a tick, so no explosion is drawn or logged; `spawn` uses the kind's own spawn block and then moves the unit, it does not raise the ENEMY counter; menu `Spawn` cycles the kind with Left/Right (value = kind index) and spawns 3000 in front of the gun; `time_scale` value is an exponent of 2 (-2..2); `time_step` also pauses; the shadow/flash/particle toggles filter sprites by kind (`dev_overlay_filter`).

## Task cards
Every card: ponytail full, `ponytail:ponytail-review`, build via `scripts/build.mjs`, `jj commit`.
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| DBG-01 | E | `OBH_DEV` option, `--dev`/`--seed N` flags, `dev_action` table skeleton (ids, names, arg kinds; empty bodies), menu open/close + drawing + navigation | this spec, `src/main.c`, CMakeLists, `scripts/package.mjs` | `src/game/game_dev.c` + header (sim actions), `src/engine/dev_overlay.c` (menu, view actions), CMake option, `.gitignore` if needed | SPEC-DEBUG-001, 002, 004, 005 checks pass | - |
| DBG-02..07 | G `||` | one card per sim action: 007+008 (one card), 009, 010, 011, 016, 018 | `src/game/game_dev.c` skeleton, `src/game/game.c`, the item's row above | the action body + one `game_sim` test | the row's acceptance as a CTest | DBG-01 |
| DBG-08 | E | time control 012 (main-loop part) | `src/main.c` loop | edit in `src/main.c` | 012 acceptance | DBG-01 |
| DBG-09..11 | G `||` | view actions: 014 overlay; 017 toggles; 019 log | `src/engine/dev_overlay.c`, `gfx_stats` | bodies in `dev_overlay.c` | row acceptance via screenshot | DBG-01 |
| DBG-12 | E | 013 hitboxes and 015 free-fly (need ShapeData transforms and the camera path) | `src/assets/shape.c`, `src/engine/gfx.c` | `dev_overlay.c`, small hook in `gfx.c` | rows 013, 015 | DBG-01 |
