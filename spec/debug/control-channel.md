# Control channel: Claude drives our game (SPEC-DEBUG-020..049)
Status: IMPLEMENTED (WP2). Decision: ADR-0013 (Unix-domain socket with JSON lines inside the game, behind `--control`; Node stdio MCP bridge with no dependencies). Gating as SPEC-DEBUG-001/002: compiled only with `OBH_DEV=ON`, active only with `--control`.

## Transport and security
- **SPEC-DEBUG-020** `obh --control [PATH]` opens a listening `AF_UNIX` stream socket; default PATH `out/ctl/obh.sock` (relative to the working directory, which `scripts/run.mjs` sets to the repo root). The game creates `out/ctl/` with mode 0700 and the socket with mode 0600 (umask 077 before bind). If PATH exists: unlink it only if it is a socket (stale), else refuse to start with an error. The socket is unlinked on exit. Acceptance: `stat -c %a out/ctl out/ctl/obh.sock` = `700 600`; a regular file at PATH makes `obh --control` exit non-zero without touching it.
- **SPEC-DEBUG-021** Without `--control` no socket is created (SPEC-DEBUG-002). One client at a time; a second connection is accepted and closed immediately with `{"ok":false,"error":"busy"}`.
- **SPEC-DEBUG-022** Platform code (socket, non-blocking accept/read/write) lives in `src/platform/` only: `obh_ctl_open/poll/send/close` in `posix.c`; `win32.c` returns "unsupported" (shortcut per ADR-0013).
- **SPEC-DEBUG-023** Input validation at the boundary: lines longer than 65536 bytes close the connection; malformed JSON or unknown `cmd` returns an error and keeps the connection; numbers are range-checked per command. Output paths (`screenshot`, `dump`) must be relative, contain no `..`, and are written under `out/` (prefix enforced); nothing reads files or runs programs on request.

## Protocol
- **SPEC-DEBUG-024** UTF-8 JSON, one object per line (`\n`). Request `{"id":N,"cmd":"name",...args}`; reply `{"id":N,"ok":true,...result}` or `{"id":N,"ok":false,"error":"text"}`. `id` is echoed (integer). Replies come in request order.
- **SPEC-DEBUG-025** Commands are read once per frame, at the top of the main loop (before input poll and ticks). Commands that need ticks or a drawn frame (`step`, `screenshot`, `run`) reply when done; later requests wait behind them.
- **SPEC-DEBUG-026** A flat JSON subset is enough: objects with string, integer, number, boolean, and arrays of numbers/strings; one nesting level (`game` object of `input`). The parser is ours (~150 lines, unit-tested), no library.

## Commands
| ID | cmd | Args | Result / effect |
|---|---|---|---|
| SPEC-DEBUG-027 | `hello` | - | `version`, `tick`, `screen` (`menu`/`play`/`pause`), `level`, `seed`, list of `cmds` |
| SPEC-DEBUG-028 | `pause` | `on` (bool) | when on, the sim advances only through `step`/`run`; wall-clock accumulator is ignored |
| SPEC-DEBUG-029 | `step` | `n` (1..100000, default 1) | runs exactly n sim ticks (paused or not) with the current injected input, renders one frame, replies `tick` |
| SPEC-DEBUG-030 | `seed` | `value` (uint32), `restart` (bool, default true) | restarts the current level with that seed (SPEC-DEBUG-018) |
| SPEC-DEBUG-031 | `level` | `n` (1..99) | starts level n from any screen (same path as the menu's UA_START) |
| SPEC-DEBUG-032 | `input` | `game` object: any `GameInput` field (`fire`, `next_weapon`, `missile`, `flare`, `bomber`, `pistol`, `loose_toggle`, `invert`, `pause`, ...) plus `aim_x`,`aim_y` (absolute cursor offset, clamped -320..319 / -240..239); `ticks` (how long held, default 1) | injected into the input seam (`src/engine/input.c`); one-shot fields fire once, held fields (`fire`) last `ticks` ticks |
| SPEC-DEBUG-033 | `key` | `key` (raylib name without `KEY_`, e.g. `ENTER`, `ESCAPE`, `SPACE`, `A`), `action` (`press`/`down`/`up`) | raw key for the front-end and play (e.g. `ESCAPE` ends the run, SPEC-GAME-061); `press` = down for one frame |
| SPEC-DEBUG-034 | `mouse` | `x`,`y` (640x480 canvas coords in menus, window px in play), `button` (`left`/`right`, optional), `action` (`move`/`press`/`down`/`up`) | raw mouse for the front-end |
| SPEC-DEBUG-035 | `ui` | `screen` (any `--ui-screen` name) | jumps the front-end (`ui_debug_goto`); during play it first ends the run as Esc does |
| SPEC-DEBUG-036 | `screenshot` | `path` (under `out/`, default `out/ctl/shot-<tick>.png`) | after the next `EndDrawing`, writes the window PNG; replies `path`, `w`, `h`, `tick` |
| SPEC-DEBUG-037 | `state` | `kinds` (optional list), `all` (bool: include inactive slots), `colors` (bool, SPEC-DEBUG-084) | `tick`, `screen`, `level`, `game_state`, `countdown`, `seed`, `rng`, `enemy` counter, `player` {`yaw`,`pitch`,`shield`,`weapon`,`bullets`,`shells`,`missiles`,`flares`,`clip`,`cheat_ammo`,`cheat_shield`}, level timers (spawn delays), `entities`: [{`slot`,`kind`,`state`,`hp`,`pos`:[x,y,z],`yaw`,`timer`}] |
| SPEC-DEBUG-038 | `dump` | `path` (under `out/`) | the `state` result written to a file (for big scenes), replies `path` |
| SPEC-DEBUG-039 | `events` | `since` (tick) | game events (EV_* with tick and position) emitted since that tick, from a ring of the last 4096 |
| SPEC-DEBUG-040 | `cheat` | `action` (dev action name from SPEC-DEBUG-007..018, e.g. `invulnerable`, `kill_next`, `spawn`), action args (`kind`, `x`, `z`, `on`, `value`) | runs the shared dev action (SPEC-DEBUG-006), replies its result |
| SPEC-DEBUG-056..061 | `stats`, `record_start`, `record_stop`, `log_export`, `hash` field, `cheat.weapon` | | see `test-framework.md` |
| SPEC-DEBUG-041 | `quit` | - | replies, then closes the window normally (exit 0) |
| SPEC-DEBUG-090 | `audio_record_start` | `path` (under `out/`, must end `.wav`, same rules as `screenshot`, default `out/audio/rec-<tick>.wav`) | taps the final mix (raylib `AttachAudioMixedProcessor`, raylib 6.2) and appends it as 16-bit stereo PCM to the WAV; error when there is no audio device, a recording runs, or the file cannot be opened; replies `path` |
| SPEC-DEBUG-091 | `audio_record_stop` | - | detaches the tap, writes the RIFF header, replies `frames` written and `rate` (Hz, estimated as frames over wall time snapped to a standard rate, because raylib exposes none); error `not recording` otherwise. The tap runs on the audio thread, so frames follow the sound device's wall clock, not sim ticks: a `step` that finishes in 50 ms records about 50 ms of audio (use `pause` off or sleep between start and stop for length). Not byte-deterministic; loudness (RMS/peak per window, `tools/trace/audioenv.mjs`) is the comparison. The game loop keeps working with the window hidden; it needs a sound device (none: start is refused). The `fwrite` happens in the callback (shortcut, see `audio.c`). Acceptance: `tests/play/audio-record.test.mjs` |
| SPEC-DEBUG-082 | `subscribe`, `unsubscribe` | see below | pushes entity lines every n ticks |

## Debug room, subscription, day/night, colours (2026-11-24)
- **SPEC-DEBUG-080** Level **-1** is the debug room: an empty level built in code (no `Level_NN` file): no units, 500/20/20/20 ammo, day, crosshair, second gun and bombers on. It is never won (ENEMY is 0 from the start) and never lost by running out of ammo; losing all shield still ends it. `level_skip` is refused there. Start it with `level {n:-1}`, `cheat level_set value -1`, or `--level -1`. Units come from `cheat spawn`. Acceptance (`tests/play/debug-room.test.mjs`): 400 ticks later `game_state` is 0 and `screen` is `play`; with ammo set to 0 it still is.
- **SPEC-DEBUG-081** Cheat `set_daynight` {`value`: 0 day, 1 night, 2 night with searchlight} switches the lighting of the running level at once (any level, mainly the debug room); other values are an error. `state` reports `daytime` and `spotlight`. Acceptance: `debug-room.test.mjs` (flags flip, value 3 refused, the drawn colour of a unit differs between day and night).
- **SPEC-DEBUG-082** `subscribe` {`kinds` (optional list as in `state`), `every` (1..1000 ticks, default 1), `all` (include inactive slots)} makes the game push, after every `every`-th tick (also ticks inside one `step`), a line with no `id`: `{"event":"entities","tick":T,"player":{yaw,pitch,shield,weapon,bullets,shells,missiles},"entities":[...as in state...],"events":[{type,arg,slot,pos}]}`. `unsubscribe` stops it. One subscription per connection; a second `subscribe` replaces the first. The subscription ends when its client disconnects (the next client starts without one). A push over 256 KiB is dropped (narrow with `kinds` or `every`). Pushes are sent from the game loop: a client that stops reading stalls the game for up to 1 s per push and is then dropped. Clients tell pushes from replies by the `event` key (`scripts/ctl-client.mjs` `onPush`, `g.subscribe()` in `tests/play/lib/game.mjs`). Use: aim with `input` (`game.aim_x/aim_y`) or fire and watch the target's position, state and hp and the hit events tick by tick to test hit boxes. Acceptance: pushes arrive for each tick, in order, only the asked kinds, every 5th with `every:5`, none after `unsubscribe`.
- **SPEC-DEBUG-083** `gfx_project(world, out)` (`src/engine/gfx.c`) gives the pixel of the last drawn frame for a world point (camera of that frame incl. the free-fly camera, focal = view height x 4/3, SPEC-ENGINE-004); 0 when behind the camera or outside the view rectangle.
- **SPEC-DEBUG-084** `state` {`colors`:true} replies after the next drawn frame and adds: `view` [x,y,w,h] of the battlefield in the output image, `image_w`, `image_h`, and for every listed entity that is on screen `screen` [x,y] and `color` [r,g,b], the colour of the pixel really drawn there (shadows, lighting, other objects in front included). Entities off screen have neither field. It needs a running game. Acceptance: `debug-room.test.mjs`; checked by hand that `color` equals the PNG pixel of a `screenshot` taken in the same state (day, night, searchlight).
- **SPEC-DEBUG-085** Front-end state and clock. While the front-end is shown, `state` carries a read-only `ui` object read from the data the screen draws from: `screen` (intro title main save load audio video controls slides vehlist vehdata scores final playing loading), `dropdown` (0 none, 1 FILE, 2 OPTIONS, 3 HELP), `deck` (controls overview interface credits, "" off the slides), `page`, `sub_page`, `vehicle`, `trans` (0 none, else the transition id of `UiFlow`) and `trans_t` (seconds), `frame`, `door`, `fade` (pull-down sheet seconds left), `alpha` (intro card), `card`, `sel` (lit bar button), `hover` (button id under the mouse, 0 none), `slot_sel`, `rank`, `text` (typed name), and the settings `resolution`, `music`, `fx`, `mouse_mode`, `mouse_invert`, `progress`. While the channel is `pause`d, the front-end frame time is 1/60 s per frame `step` counts and 0 between steps (`ctl_menu_dt`, `ui_set_dt`); unpaused it is the wall clock as before. Acceptance: `tests/play/ui-flow.test.mjs` (SPEC-UI-100..104).

## Determinism
- **SPEC-DEBUG-042** Given `seed`, `level`, and the same sequence of `input`/`step` commands, two runs produce byte-identical `state` replies (floats printed with `%.9g`). Rendering, audio, wall clock and the dev menu never touch sim state or the sim RNG. Acceptance: CC-09.

## MCP bridge (`tools/obh-mcp/server.mjs`)
- **SPEC-DEBUG-043** Node built-ins only (`net`, `child_process`, `readline`, `fs`). Speaks MCP over stdio (JSON-RPC 2.0: `initialize`, `tools/list`, `tools/call`, `notifications/initialized`; protocol version string as the client sends it). Logs go to stderr only.
- **SPEC-DEBUG-044** Tools are generated from one table: `obh_launch` {level, seed, hidden, ui (bool: start in the front-end)} spawns `node scripts/run.mjs --control --seed S --level L [--hidden]` (or attaches if the socket answers `hello`), waits up to 15 s for the socket; `obh_attach`; one tool per command above (`obh_pause`, `obh_step`, `obh_seed`, `obh_level`, `obh_input`, `obh_key`, `obh_mouse`, `obh_ui`, `obh_screenshot`, `obh_state`, `obh_dump`, `obh_events`, `obh_cheat`, `obh_quit`), each with a JSON schema mirroring the args. Results are returned as text JSON; `obh_screenshot` also returns the PNG as MCP `image` content (base64) so Claude sees it.
- **SPEC-DEBUG-045** Errors: game not running -> tool error "not running, call obh_launch"; reply timeout 30 s (`step` 120 s) -> tool error, connection kept.
- **SPEC-DEBUG-046** Registration (per user, never committed): `claude mcp add -s local obh -- node tools/obh-mcp/server.mjs` run from the repo root. Acceptance: `claude mcp list` shows `obh` connected; a fresh session can call `obh_launch` then `obh_screenshot`.

## Acceptance (end to end)
- **SPEC-DEBUG-047** `node tools/obh-mcp/selftest.mjs`: launches the game hidden at level 1 seed 42, pauses, steps 100, takes a screenshot, injects `fire` for 30 ticks, checks the `bullets` count dropped, spawns a COBRA via `cheat`, checks it in `state`, quits; exits 0. Also checks that a second connection gets `busy`, a 70 KB line is rejected, and `screenshot` with `path:"../x.png"` is refused.
- **SPEC-DEBUG-048** Off by default: `obh` without `--control` creates no `out/ctl/obh.sock` (checked by the selftest after a plain `--screenshot` run).
- **SPEC-DEBUG-049** Docs: a short "Driving the game from Claude" section in this file's tail is kept current with the tool list.

## Task cards
Every card: ponytail full, `ponytail:ponytail-review`, build via `scripts/build.mjs`, `jj commit`. Order: CC-01, CC-02, CC-03 `||` -> CC-04 -> CC-05..CC-07 `||` -> CC-08 -> CC-09, CC-10.
| Card | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| CC-01 | G | JSON-lines mini parser + writer (flat subset, SPEC-DEBUG-026) with tests | this spec | `src/engine/jsonl.c/.h`, test in existing ctest | round-trip tests incl. escapes, nested `game` object, bad input rejected, 64 KiB limit | - |
| CC-02 | G | Socket shim (SPEC-DEBUG-020..022) | `src/platform/posix.c`, `win32.c`, platform header | `obh_ctl_open/poll/send/close` | a ctest connects with a socketpair/temp path, sends a line, reads a reply; modes 700/600 checked; stale-socket and regular-file cases | - |
| CC-03 | E | Input injection seam: `input.c` and the 7 raylib reads in `src/ui/ui.c` go through `in_key_pressed/down`, `in_mouse_pos/pressed` that OR an injection buffer (SPEC-DEBUG-032..034) | `src/engine/input.c`, `src/ui/ui.c` | edits there + `engine.h` | no behaviour change without injection (screenshots identical); unit test for one-frame `press` | - |
| CC-04 | E | Dispatcher in the main loop (SPEC-DEBUG-024, 025, 028, 029, 041), `--control` and `--hidden` flags (`--hidden` reuses the hidden-window path of `--headless-check` in `main.c`), deferred replies; today `--level` only takes effect with `--screenshot`/`--perf` (else the front-end starts), so `--control --level L` must start play at L unless `--ui` is given | CC-01..03, `src/main.c`, DBG-01 skeleton | `src/ctl.c` (next to `main.c`) + hooks | `hello`/`pause`/`step`/`quit` work by hand with `socat - UNIX-CONNECT:out/ctl/obh.sock` if present, else a 10-line node script | CC-01..03, DBG-01 |
| CC-05 | G `||` | `state`, `dump`, `events` (037..039) | `src/ctl.c`, `game_int.h` | handlers in `src/ctl.c` | fields as listed; events ring 4096 | CC-04 |
| CC-06 | G `||` | `screenshot`, `ui`, `level`, `seed` (030, 031, 035, 036) with the `out/` path rule (023) | `src/ctl.c`, `save_shot` in `main.c` | handlers | `../` refused; PNG written | CC-04 |
| CC-07 | G `||` | `input`, `key`, `mouse`, `cheat` (032..034, 040) | `src/ctl.c`, CC-03 seam, DBG action table | handlers | inject `fire` 30 ticks lowers ammo | CC-04, DBG-01 (actions filled by DBG-02..12) |
| CC-08 | E | MCP bridge + selftest (043..045, 047, 048) | this spec | `tools/obh-mcp/server.mjs`, `tools/obh-mcp/selftest.mjs` | `node tools/obh-mcp/selftest.mjs` exits 0 | CC-05..07 |
| CC-09 | G | Determinism check (042) as part of the selftest or a ctest | CC-08 | addition to `selftest.mjs` | two runs, identical `state` text | CC-08 |
| CC-10 | G | Register MCP locally and document (046, 049): run the `claude mcp add` line, append the usage section here | CC-08 | this file's tail | `claude mcp list` shows `obh` | CC-08 |

## Driving the game from Claude
Register once per user (never committed), from the repo root: `claude mcp add -s local obh -- node tools/obh-mcp/server.mjs`. The game needs `out/assets` (`node scripts/extract-assets.mjs`) and a display; it takes about 10 s to load before the socket exists.

Typical flow, every visual check saved under `out/verify/<card>/`:
1. `obh_launch {level, seed, hidden}` starts `node scripts/run.mjs --control ...` (or attaches to a running game), then `obh_pause`.
2. Set the scene: `obh_cheat {action:"spawn", kind:"tank", dist:2000}`, `{action:"invulnerable"}`, `obh_seed {value}`, `obh_level {n}`.
3. Drive it: `obh_input {game:{fire:true}, ticks:30}`, `obh_key {key:"ESCAPE"}`, `obh_mouse`, `obh_ui {screen:"file"}`, then `obh_step {n}`.
4. Look: `obh_screenshot {path:"out/verify/FX-02/a.png"}` (returned as an image), `obh_state {kinds:["tank"]}`, `obh_events {since}`, `obh_dump`.
5. `obh_quit`.

Tools: `obh_launch obh_attach obh_hello obh_pause obh_step obh_seed obh_level obh_input obh_key obh_mouse obh_ui obh_screenshot obh_state obh_dump obh_events obh_cheat obh_stats obh_record_start obh_record_stop obh_log_export obh_run_test obh_quit`. Play tests: `node --test --test-concurrency=1 tests/play/` (`test-framework.md`). Check: `node tools/obh-mcp/selftest.mjs` (about 60 s, exits 0).

Behaviour notes (decisions made while implementing):
- `step` in play runs n sim ticks in one frame; in the front-end it runs n frames. A paused game answers in a couple of frames (no vsync under `--control`).
- `input.game.fire` is held for `ticks` ticks; the other fields are one-shot edges consumed by the next tick; `aim_x/aim_y` set the cursor offset (the vertical offset change becomes that tick's pitch delta). `--control` ignores real mouse movement so runs stay deterministic.
- `events`: returns events with tick > `since` (tick = `Game.tick` after the step that emitted them); `truncated:true` means ask again from the last tick shown. `state` and `dump` print numbers with `%.9g`; the bridge strips the request id from results so two state texts compare equal.
- `seed` always restarts (`restart:false` is refused). `level` takes an optional `seed`. `cheat` toggles take `on` (default true); `time_scale` takes `value` as an exponent of 2 (-2..2).
- Paths for `screenshot` and `dump` must start with `out/` and end with `.png` / `.json`, no `..`, `:` or `\`. Symlinks inside `out/` are followed.
- `--hidden` windows keep their 800x600 surface; a visible window uses the size from the user's config.

**Maintainer decision (2026-11-23): the chord Ctrl+Shift+D and path `out/ctl/obh.sock` are approved; the socket exists only when `--control [PATH]` is passed, never by default, ini or environment (SPEC-DEBUG-021/048). Purpose: let an AI agent interact with the game to debug and test.**

## Controlled play: place, hold, yaw (SPEC-DEBUG-101..104, dev builds only)
All arguments are optional; a `cheat` call without them behaves exactly as before (same sim, same hash).
| ID | Item | Rule | Acceptance |
|---|---|---|---|
| SPEC-DEBUG-101 | `cheat spawn` + `yaw`, `hold`, `aim_only` | `yaw` (degrees, same convention as `state.entities[].yaw`) sets the heading after the kind's own spawn block; missing = faces the origin as before. `hold:true` starts the unit frozen (`aim_only:true`: mode 2) | play test `controlled.test.mjs`: yaw 90 + hold keeps pos and yaw for 60 ticks; spawn without the arguments still drives |
| SPEC-DEBUG-102 | `cheat place` {`slot`, `x`, `z`, `y`?, `yaw`?, `pitch`?} | moves an active unit without touching its state, hp or timers; ground units follow the terrain unless `y` is given; error "slot N is not active" otherwise | place keeps `state`, sets pos and yaw |
| SPEC-DEBUG-103 | `cheat hold` {`slot` \| `kind` \| `all`, `on`, `aim_only`?} | `on:true` (default) freezes the AI of the selected hostile units (no AI run, no rand calls); hits, damage, wrecks, ENEMY accounting and drops keep running. `aim_only`: pos, yaw, pitch, roll and speed are restored after the AI step, so turret/gun/timers and fire still run. `on:false` resumes from the same state. No selector = error | held units stay put; a released unit moves; kind selector reports the count |
| SPEC-DEBUG-104 | Safety | `GameEnt.hold` is cleared by every level (re)start (the Game is zeroed); release builds compile none of it (`OBH_DEV` only); the actions are listed in the dev menu but need a slot/kind/all from the control channel | `controlled.test.mjs`, sim ctest |
