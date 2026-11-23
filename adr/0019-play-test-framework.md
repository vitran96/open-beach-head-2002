# 0019. Play-test framework over the control channel
- Status: accepted (implemented; the declarative runner was replaced by node:test files; Windows transport dropped)
- Date: 2026-11-23
## Context
The control channel (ADR-0013, `spec/debug/control-channel.md`) lets an agent drive the game one command at a time. The maintainer wants repeatable checks on top of it: "level 1 starts with ENEMY 38", "an APC halts and deploys 6 soldiers", "Esc returns to the menu", with screenshots, frame recordings, a log that explains a failure, and a way to replay a failing run. The same must work from Claude (MCP) and from a terminal, on Linux, macOS and Windows, with no new dependencies (CLAUDE.md: no installs).

Options for the test layer:
1. **Node `.mjs` runner, built-ins only, cases as JSON or `.mjs` under `tests/play/`.** Same language and transport code as the MCP bridge; JSON cases are data an agent can write; `.mjs` cases cover what a predicate cannot say.
2. **C tests (ctest) that link the sim.** Already exist for sim rules (`tests/game/`), but cannot see the real front-end, the renderer or the main loop, which is where the reported bugs are.
3. **A Python/pytest or Playwright harness.** Needs an install; rejected.

Options for determinism evidence: (a) compare full `state` dumps after each step (large); (b) the game prints a **state hash** per tick (FNV-1a over the sim state) and keeps the last 4096 in a ring. Chosen: (b), with full dumps only in a failure bundle.

Transport on Windows: Node's `net` maps a path to a named pipe on Windows, not to AF_UNIX, so the Unix socket cannot be reused there. Options: a Windows named pipe in `win32.c`, or TCP on 127.0.0.1 with a per-run token. Chosen for later: **TCP loopback with a token file** (`--control tcp:PORT`, the token in `out/ctl/obh.token`, mode 0600; the first line must be `hello` with the token, any malformed line closes the connection, so a browser POST cannot drive it). Named pipes were rejected because their non-blocking accept needs overlapped I/O, more code than a loopback socket.

## Decision
- Runner (since replaced by `node --test`, see the amendments), client `scripts/ctl-client.mjs`. Node built-ins only (`net`, `child_process`, `fs`, `zlib` for PNG decoding).
- One game process per case (`--control out/ctl/test-<case>.sock --hidden`), paused at once, then `level {n, seed}` so every case starts at tick 0 with a known seed. Isolation beats the ~10 s start cost.
- Game additions (`src/ctl.c`): `stats`, `hash` in `state`/`step` replies, `record_start`/`record_stop` (PNG frames to `out/rec/...`), `log_export` (JSONL: recent commands, per-tick hash and events). New sim dev actions (`src/game/game_dev.c`): `set_shield`, `set_ammo`, `refill`, `kill_level`.
- Screenshot baselines are **renders of game assets**, so they never enter the repo (ADR-0002/0017): they live in `out/play/baselines/<case>/<name>.png`, created by `--update-baseline` or on first run.
- Recording writes numbered PNGs; when `ffmpeg` is on PATH the runner also writes `.mp4` (and `.gif` on request). Missing `ffmpeg` is reported, never installed.
- The dev menu is armed by default in `OBH_DEV` builds (`--no-dev` disarms); release packages and the web build stay `OBH_DEV=OFF`. Supersedes the "inert unless `--dev`" part of SPEC-DEBUG-002: the maintainer could not find the menu because `scripts/run.mjs` never passed `--dev`.
## Consequences
- Screenshot comparison is fuzzy (particle jitter uses raylib's time-seeded RNG, SPEC-DEBUG-002), so it uses a pixel tolerance; sim assertions and hashes are exact.
- A failing case leaves a bundle that `--replay` re-runs against a fresh game and reports the first tick whose hash differs.
- Windows runs of the framework are not supported (card TF-07 dropped, see the 2026-11-23 amendment). Linux is the tested host; macOS uses the same AF_UNIX path untested.
- The game still needs a display (raylib opens a GL window even when hidden); on a machine without one, `xvfb-run` can be used if it is already installed.

## Amendment 2026-11-23: write play tests as plain test files, not a runner product
The maintainer prefers tests written as ordinary `.mjs` files with a standard test framework (Jest was the example), one game process per test started in a before-each hook, run serially. This is valid and cheaper than growing the declarative runner: no compile step, no parallelism to manage, and the isolation we already chose (one fresh game per case) maps directly to a `beforeEach`/`afterEach` pair.
- **Framework**: Node's built-in **`node:test`** (`node --test --test-concurrency=1 tests/play/`). Same shape as Jest (`describe`, `it`, `beforeEach`, `afterEach`, `assert`), but built in: no install (CLAUDE.md rule), no config, no transform, works on Linux/macOS/Windows. Jest stays an option only if the maintainer wants it; it needs an approved project-local `npm`/mise pin and `--experimental-vm-modules` for ESM.
- **Harness**: `tests/play/lib/game.mjs` (small, built on the existing `scripts/ctl-client.mjs`): `startGame({level, seed, size})` spawns `obh --control <sock> --hidden`, waits for the socket, sends `hello`, checks protocol version and that the game is paused, restarts at `level`/`seed`; `stopGame()` sends `quit`, waits for exit, and kills it after a timeout. Helpers: `step(n)`, `waitUntil(pred, maxTicks)`, `state()`, `stats()`, `cheat(...)`, `shot(name)`, `record(name, fn)`, `exportLog()`. In `afterEach`, a failed test automatically saves a failure bundle (log export, state dump, last screenshot, seed).
- **Scope cut**: no further work on the declarative JSON runner, baseline updater, replay command or report format. `scripts/play-test.mjs` and its cases were removed once ported (TF-08, done); new tests are written as `node:test` files. The control channel, `ctl-client.mjs`, recording, log export, state hash and MCP tools stay (they are what the harness and the AI use).

## Amendment 2026-11-23 (2): Windows transport dropped, runner removed
- The maintainer only tests on this OS, so the Windows TCP transport (TF-07, SPEC-DEBUG-075) is **dropped**: no `tcp:` listener, no token file. `ctl-client.mjs` keeps accepting a `tcp:` address but nothing listens there.
- TF-08 is done: `tests/play/lib/game.mjs` + `*.test.mjs`; `scripts/play-test.mjs`, the JSON cases, replay, baseline updater and report are gone. `obh_run_test` runs `node --test --test-concurrency=1` and returns the tail of its output.
