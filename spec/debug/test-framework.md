# Play-test framework (SPEC-DEBUG-050..079)
Status: IMPLEMENTED (TF-01..TF-06, TF-08); TF-07 (Windows TCP transport) DROPPED (2026-11-23, maintainer: we only test on this OS). Decision: ADR-0019. Builds on the control channel (`control-channel.md`, ADR-0013); gated the same way (`OBH_DEV=ON`, `--control`).

## Dev menu availability
- **SPEC-DEBUG-050** In `OBH_DEV` builds the Ctrl+Shift+D menu is armed by default; `--no-dev` disarms it (then SPEC-DEBUG-002's "inert" check applies). Release packages (`scripts/package.mjs`) and the web build compile with `OBH_DEV=OFF`, so the chord does not exist there. Acceptance: `node scripts/run.mjs` then Ctrl+Shift+D in the front-end or in play opens `DEV-MENU`.
- **SPEC-DEBUG-051** Discoverability: when armed and not driven by `--control` or `--screenshot`, the front-end shows a small dim line `Ctrl+Shift+D: dev menu` at its bottom-left, and startup prints `obh: dev build, Ctrl+Shift+D opens the dev menu`. Screenshot and control runs never show the hint (baselines stay clean).

## New dev actions (shared table, SPEC-DEBUG-006)
| ID | Action | Rule | Acceptance |
|---|---|---|---|
| SPEC-DEBUG-052 | `set_shield` (value 0..100) | sets the shield; 0 runs the normal lose path on the next tick | sim test: value 37 -> shield 37 |
| SPEC-DEBUG-053 | `set_ammo` (value 0..9999, control arg `weapon` = `bullets`/`shells`/`missiles`/`flares`, default all four) | sets the count(s) | sim test per weapon |
| SPEC-DEBUG-054 | `refill` | ammo back to the level's starting counts | sim test: after 300 ticks of fire, refill restores level-1 counts |
| SPEC-DEBUG-055 | `kill_level` | `kill_all` plus every hostile level unit still waiting (inactive with a delay, or in its spawn state): each is activated through its own spawn block, then killed through the normal kill path, so ENEMY drops by the same weights as in play. Closes KNOWN-GAPS 25 | sim test: level 1, `kill_level`, ENEMY is 0 and the level is won within its countdown |

## Control-channel additions (SPEC-DEBUG-024 framing)
| ID | cmd | Args | Result |
|---|---|---|---|
| SPEC-DEBUG-056 | `stats` | - | `tick`, `level`, `game_state`, `enemy`, `enemy_total`, `killed` (= total - enemy), `shield`, `bullets`, `shells`, `missiles`, `flares`, `active` {kind: count}, `events` {type: count since the current level started} |
| SPEC-DEBUG-057 | (field) `hash` | - | `state` and `step` replies carry `hash`: FNV-1a 32-bit (hex string) over the sim state (tick, rng, state, counters, ammo, view angles, all entity slots). Equal inputs give equal hashes (SPEC-DEBUG-042) |
| SPEC-DEBUG-058 | `record_start` | `dir` (under `out/`, default `out/rec/<tick>`), `every` (1..1000, default 1: ticks in play, frames in the front-end) | from the next drawn frame, every `every` ticks one PNG `dir/f000000.png`, `f000001.png`, ...; at most one per drawn frame; replies `dir` |
| SPEC-DEBUG-059 | `record_stop` | - | `dir`, `frames` (count written); error if not recording |
| SPEC-DEBUG-060 | `log_export` | `path` (under `out/`, `.jsonl`, default `out/logs/ctl-<tick>.jsonl`), `last` (ticks, 1..4096, default 600) | JSONL file: line 1 `{"kind":"meta","level","seed","tick"}`, then `{"kind":"cmd","tick","line"}` for the last 512 commands received, then `{"kind":"tick","tick","hash","events":[names]}` for each of the last `last` ticks; replies `path`, `lines` |
| SPEC-DEBUG-061 | `cheat` | gains `weapon` (string, `set_ammo`) | - |

Paths follow SPEC-DEBUG-023 (relative, `out/` prefix, no `..`, `\`, `:`).

## Runner (SPEC-DEBUG-062..072): REMOVED (TF-08)
The declarative runner `scripts/play-test.mjs` (JSON/`.mjs` cases, predicates, baseline updater, replay, report) was replaced by plain `node:test` files (SPEC-DEBUG-076..079 below); IDs 062..072 are retired. What survived: the failure bundle (079), per-test logs and shots under `out/play/<run>/<test>/`, frame recording on demand (`g.record`, frames under `out/rec/<run>/<test>/<n>/`), and the game-side `log_export`. Dropped with it: JSON cases, `ffmpeg` encoding, `--replay`, `report.json`, `--update-baseline` (the one screenshot-baseline test, `level1-enemy`, writes `out/play/baselines/level1-enemy/start.png` when missing; delete the file to re-baseline).

## MCP (`tools/obh-mcp/server.mjs`)
- **SPEC-DEBUG-073** New tools: `obh_stats`, `obh_record_start`, `obh_record_stop`, `obh_log_export`, `obh_run_test` {`target` (a `*.test.mjs` file or dir under `tests/play/`)} which runs `node --test --test-concurrency=1 <target>` as a child and returns `{ok, exit, output}` (output = the last 8000 chars); `update_baseline` was dropped with the runner. `obh_cheat`'s description lists the new actions. `obh_screenshot` already exists.

## Samples (`tests/play/`)
- **SPEC-DEBUG-074** At least: level 1 starts with ENEMY 38; a spawned APC halts and its 6 soldiers appear; `set_shield` + `invulnerable` hold the shield; Esc in play returns to the front-end; a spawned jet stays in `state` through its pass (does not vanish while near the gun).

## Transport on Windows (TF-07, DROPPED)
Dropped by the maintainer 2026-11-23: only the host OS is tested, so the TCP transport is not built; the text below is kept as a record, not a requirement.
- **SPEC-DEBUG-075** `--control tcp:PORT` (Windows; also accepted elsewhere): listen on 127.0.0.1 only, write a random 128-bit token (hex) to `out/ctl/obh.token`; the first request must be `hello` with `token`, else the connection is closed; a malformed line before that closes it too. The runner and the MCP bridge use `tcp:` when `process.platform === 'win32'`.

## Test style: `node:test` files (SPEC-DEBUG-076..079; ADR-0019 amendment)
- **SPEC-DEBUG-076**: play tests are plain `.mjs` files under `tests/play/` using Node's built-in `node:test` and `node:assert`; no third-party test framework is installed. Run: `node --test --test-concurrency=1 tests/play/` (serial; one game at a time). Acceptance: the command runs every file and exits non-zero on any failure.
- **SPEC-DEBUG-077**: `tests/play/lib/game.mjs` exports `startGame({level, seed, size})` and `stopGame(game)`. A test calls them in `beforeEach` and `afterEach`. `startGame` spawns the game hidden with its own socket path, waits for the socket (timeout 60 s), sends `hello` and fails if the reply is missing or the game is not paused, then restarts at `level` and `seed`. Acceptance: ten consecutive tests leave no game process or socket file behind.
- **SPEC-DEBUG-078**: `stopGame` sends `quit`, waits for exit, and kills the process after 5 s. Acceptance: a test that throws still ends with no game process.
- **SPEC-DEBUG-079**: on failure `afterEach` writes `out/logs/<run>/<test>-fail/` (log export, state dump, last screenshot, seed). Helpers on the returned object: `step`, `waitUntil(pred, maxTicks)`, `state`, `stats`, `cheat`, `shot`, `record`, `exportLog`. Acceptance: a deliberately failing test leaves the bundle.
- All 13 former cases are ported (card TF-08), later joined by `esc-paths` (SPEC-GAME-061, SPEC-UI-088) and `level-won`: 21 `it` cases in 15 `tests/play/*.test.mjs` files (apc-ramp and grenade-throw each split into two tests, one game each), plus `png.test.mjs` (decoder check, no game). Exception to one game per test: `soldier-spread` restarts the level through `level` ten times inside one test (seeds 1..10).

## Task cards
| Card | Tier | Goal | Output | Acceptance |
|---|---|---|---|---|
| TF-01 | P | menu armed by default + hint (050, 051) | `src/main.c`, `src/engine/dev_overlay.c` | `node scripts/run.mjs`, Ctrl+Shift+D opens it |
| TF-02 | P | dev actions 052..055 + tests | `src/game/game_dev.c`, `tests/game/test_dev_actions.c` | ctest `game_dev` |
| TF-03 | P | ctl 056..061 | `src/ctl.c` | selftest green, manual calls |
| TF-04 | E | runner 062..072 + client (runner removed by TF-08) | `scripts/ctl-client.mjs` | sample cases pass; replay of a bundle identical |
| TF-05 | E | samples 074 | `tests/play/*.test.mjs` | all pass on seed 42 |
| TF-06 | E | MCP 073 | `tools/obh-mcp/server.mjs` | selftest green; `tools/list` shows the tools |
| TF-07 | E | **DROPPED** Windows TCP transport 075 | `src/platform/win32.c`, `posix.c`, runner, bridge | `node scripts/test-win.mjs` runs a sample under Wine |
- **TF-08** (E) **DONE**: write `tests/play/lib/game.mjs`, port the 13 existing cases to `node:test` files, drop `scripts/play-test.mjs` once all pass. Acceptance: SPEC-DEBUG-076..079; `node --test --test-concurrency=1 tests/play/` green; commit `test(play): move play tests to node:test`.
