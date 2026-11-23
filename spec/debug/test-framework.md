# Play-test framework (SPEC-DEBUG-050..079)
Status: IMPLEMENTED (TF-01..TF-06); TF-07 (Windows TCP transport) open. Decision: ADR-0019. Builds on the control channel (`control-channel.md`, ADR-0013); gated the same way (`OBH_DEV=ON`, `--control`).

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

## Runner (`scripts/play-test.mjs`)
- **SPEC-DEBUG-062** `node scripts/play-test.mjs [CASE|DIR ...] [--update-baseline] [--replay BUNDLE_DIR] [--keep]`; default target `tests/play/`. Node built-ins only; works wherever `node scripts/run.mjs` works. Exit 0 when every case passes, 1 otherwise, 2 on usage errors.
- **SPEC-DEBUG-063** Per case: start the game with `scripts/run.mjs --control out/ctl/test-<case>.sock --hidden --level L --seed S` (plus `--ui` when the case says `ui: true`), retry connecting for up to 60 s, send `pause {on:true}`, then `level {n:L, seed:S}` (play cases) so the case starts at tick 0, run the steps, `quit`, kill the process group on timeout. `--keep` leaves the game running after the last case.
- **SPEC-DEBUG-064** Case files: `*.json` (an object) or `*.mjs` (default export of the same object; steps may also be functions). Fields: `name`, `level` (default 1), `seed` (default 42), `ui` (bool), `timeout` (wall seconds, default 120), `steps` (array).
- **SPEC-DEBUG-065** Steps (one verb per object): `{"step": N}`; `{"launch": {"level", "seed"}}`; `{"input": {...GameInput fields, aim_x, aim_y}, "ticks": N}`; `{"key": "ESCAPE", "action"?}`; `{"mouse": {"x","y","button"?,"action"?}}`; `{"cheat": "name", ...args}`; `{"spawn": "kind", "x"?, "z"?, "dist"?}` (= cheat spawn, the reply's slot saved as `$slot`); `{"ui": "screen"}`; `{"wait_until": PRED, "timeout": ticks, "every": ticks (default 10)}`; `{"assert": PRED}`; `{"screenshot": "name", "compare"?: true, "tolerance"?: 0.02}`; `{"record_start": {"every"?}}`, `{"record_stop": {"gif"?}}`; `{"log_export": {}}`; `{"cmd": "raw", ...}` (any control command); in `.mjs` cases a function `async (t) => {}` with `t.call(cmd, args)`, `t.state()`, `t.vars`, `t.assert(cond, msg)`.
- **SPEC-DEBUG-066** Predicates: `{"source"?: "state"|"stats"|"events"|"hello" (default state), "path"?: "player.shield", "count"?: {field: value, ...}, "eq"|"ne"|"lt"|"le"|"gt"|"ge": value}`. `count` counts items of `entities` (state) or `events` (events) whose fields all equal the filter; `"$slot"` in a value is replaced by the saved slot. `wait_until` steps `every` ticks and re-reads until true or `timeout` ticks have passed (then the case fails with the last value seen).
- **SPEC-DEBUG-067** Screenshots go to `out/play/<run>/<case>/<name>.png`. With `compare`, the shot is checked against `out/play/baselines/<case>/<name>.png` (never in the repo, ADR-0019): same size and at most `tolerance` of the pixels differing by more than 24 in any channel. No baseline, or `--update-baseline`: the shot becomes the baseline and the step passes with a note. PNGs are decoded with `zlib` (8-bit RGB/RGBA, non-interlaced, which is what raylib writes).
- **SPEC-DEBUG-068** Recording: frames under `out/rec/<run>/<case>/<n>/`; on `record_stop`, if `ffmpeg` is on PATH, `video.mp4` (and `video.gif` with `gif: true`) at 34 fps / `every`; otherwise the report says "ffmpeg not found, frames only".
- **SPEC-DEBUG-069** Log: every command sent and reply received goes to `out/logs/<run>/<case>.jsonl` (`{"t":ms,"send":{...}}` / `{"t":ms,"recv":{...}}`).
- **SPEC-DEBUG-070** Failure bundle `out/logs/<run>/<case>-fail/`: `case.json` (resolved case, seed), `script.jsonl` (the commands sent, in order), `game.jsonl` (`log_export` of the last 600 ticks), `state.json` (`dump`), `last.png` (screenshot), `game.log` (the game's stdout/stderr), `error.txt`.
- **SPEC-DEBUG-071** Replay: `--replay BUNDLE_DIR` starts a fresh game, sends `script.jsonl` again in order and compares the `hash` of each `step` reply with the recorded one; reports `replay identical` or the first differing step and tick. Acceptance: a bundle from a sample case replays identical.
- **SPEC-DEBUG-072** Report: a table on stdout (case, result, ticks, wall time, first error) and `out/play/<run>/report.json` (`cases[]` with `name`, `ok`, `error`, `ticks`, `ms`, `artifacts[]`). `<run>` = UTC timestamp `YYYYMMDD-HHMMSS`.

## MCP (`tools/obh-mcp/server.mjs`)
- **SPEC-DEBUG-073** New tools: `obh_stats`, `obh_record_start`, `obh_record_stop`, `obh_log_export`, `obh_run_test` {`target` (case or dir under `tests/play/`), `update_baseline`} which runs `scripts/play-test.mjs` as a child and returns its report JSON. `obh_cheat`'s description lists the new actions. `obh_screenshot` already exists.

## Samples (`tests/play/`)
- **SPEC-DEBUG-074** At least: level 1 starts with ENEMY 38; a spawned APC halts and its 6 soldiers appear; `set_shield` + `invulnerable` hold the shield; Esc in play returns to the front-end; a spawned jet stays in `state` through its pass (does not vanish while near the gun).

## Transport on Windows (TF-07, open)
- **SPEC-DEBUG-075** `--control tcp:PORT` (Windows; also accepted elsewhere): listen on 127.0.0.1 only, write a random 128-bit token (hex) to `out/ctl/obh.token`; the first request must be `hello` with `token`, else the connection is closed; a malformed line before that closes it too. The runner and the MCP bridge use `tcp:` when `process.platform === 'win32'`.

## Test style: `node:test` files (SPEC-DEBUG-076..079; ADR-0019 amendment)
- **SPEC-DEBUG-076**: play tests are plain `.mjs` files under `tests/play/` using Node's built-in `node:test` and `node:assert`; no third-party test framework is installed. Run: `node --test --test-concurrency=1 tests/play/` (serial; one game at a time). Acceptance: the command runs every file and exits non-zero on any failure.
- **SPEC-DEBUG-077**: `tests/play/lib/game.mjs` exports `startGame({level, seed, size})` and `stopGame(game)`. A test calls them in `beforeEach` and `afterEach`. `startGame` spawns the game hidden with its own socket path, waits for the socket (timeout 60 s), sends `hello` and fails if the reply is missing or the game is not paused, then restarts at `level` and `seed`. Acceptance: ten consecutive tests leave no game process or socket file behind.
- **SPEC-DEBUG-078**: `stopGame` sends `quit`, waits for exit, and kills the process after 5 s. Acceptance: a test that throws still ends with no game process.
- **SPEC-DEBUG-079**: on failure `afterEach` writes `out/logs/<run>/<test>-fail/` (log export, state dump, last screenshot, seed). Helpers on the returned object: `step`, `waitUntil(pred, maxTicks)`, `state`, `stats`, `cheat`, `shot`, `record`, `exportLog`. Acceptance: a deliberately failing test leaves the bundle.
- Existing JSON and `.mjs` cases run through `scripts/play-test.mjs` until ported (card TF-08); no new runner features (baseline updater, replay, report) are added.

## Task cards
| Card | Tier | Goal | Output | Acceptance |
|---|---|---|---|---|
| TF-01 | P | menu armed by default + hint (050, 051) | `src/main.c`, `src/engine/dev_overlay.c` | `node scripts/run.mjs`, Ctrl+Shift+D opens it |
| TF-02 | P | dev actions 052..055 + tests | `src/game/game_dev.c`, `tests/game/test_dev_actions.c` | ctest `game_dev` |
| TF-03 | P | ctl 056..061 | `src/ctl.c` | selftest green, manual calls |
| TF-04 | E | runner 062..072 + client | `scripts/play-test.mjs`, `scripts/ctl-client.mjs` | sample cases pass; replay of a bundle identical |
| TF-05 | E | samples 074 | `tests/play/*.json|mjs` | all pass on seed 42 |
| TF-06 | E | MCP 073 | `tools/obh-mcp/server.mjs` | selftest green; `tools/list` shows the tools |
| TF-07 | E | Windows TCP transport 075 | `src/platform/win32.c`, `posix.c`, runner, bridge | `node scripts/test-win.mjs` runs a sample under Wine |
- **TF-08** (E): write `tests/play/lib/game.mjs`, port the 13 existing cases to `node:test` files, drop `scripts/play-test.mjs` once all pass. Acceptance: SPEC-DEBUG-076..079; `node --test --test-concurrency=1 tests/play/` green; commit `test(play): move play tests to node:test`.
