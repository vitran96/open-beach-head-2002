# 0013. Dev tools: one action table, cheat menu, Unix-socket control channel + MCP bridge
- Status: accepted
- Date: 2026-11-23
## Context
Comparing with the original (ADR-0012) needs scenes that are hard to reach by hand (a cobra overhead, an APC deploying, a given level, the game-over flow), and Claude must be able to drive our game: screenshots, state, input, deterministic stepping. Today we only have `--screenshot FILE [ticks]`, `--ui-screen`, `--level`. The sim is already deterministic given seed + `GameInput` stream (`src/game/game.c`), and every raylib input read sits in `src/engine/input.c` (8 calls) and `src/ui/ui.c` (7 calls).

Options for the control channel:
1. **Unix-domain socket, JSON lines, inside the game, behind `--control`.** Attach to a game the maintainer started; stdout stays for logs; one non-blocking accept/read per frame in `src/platform/`. Windows 10+ has AF_UNIX too (later).
2. **stdin command pipe.** No socket code, but only works when the controller spawned the game, shares stdout with logs, and non-blocking stdin is platform code anyway.
3. **HTTP on localhost.** Any local user/process (and browsers, via DNS rebinding) can reach a TCP port; needs an HTTP parser. Rejected.
4. **MCP server inside the game.** Would tie the game to MCP framing and to stdio. Rejected: keep the game protocol dumb.

## Decision
- **Option 1 + a Node stdio MCP bridge** (`tools/obh-mcp/server.mjs`, Node built-ins only: `net`, `child_process`, `readline`; no npm deps). The bridge can launch the game with `--control` or attach to a running one, and maps each MCP tool to one JSON line (`spec/debug/control-channel.md`).
- **One action table** (`dev_actions`): every cheat/debug action is implemented once; the cheat menu (`spec/debug/cheat-menu.md`) and the control channel both call it. Sim actions live in `src/game/` (no raylib, unit-testable), view actions in `src/engine/`.
- **Gating, two layers**: CMake option `OBH_DEV` (default ON for dev builds; `scripts/package.mjs` builds release packages with `-DOBH_DEV=OFF`, so the code is not compiled in). At runtime nothing is active without `--dev` (cheat menu chord) or `--control` (socket; implies `--dev`). The original's own cheat keys `1`, `2`, `=` are original behaviour and stay as they are in every build.
- **Security**: socket at `out/ctl/obh.sock` (dir 0700, socket 0600, current user only), off by default, one client, 64 KiB max line, screenshot/output paths confined to `out/`, no command reads arbitrary files or runs programs.
- **Injected input** goes through the existing input seam: a tiny injection buffer in `src/engine/input.c` that `input_poll` and the UI's key/mouse queries OR with the real devices.
- MCP registration is per-user local scope (`claude mcp add -s local`), never committed in `.mcp.json`.
## Consequences
- Windows: the socket shim is POSIX-only first (`src/platform/posix.c`); `win32.c` returns "unsupported" (shortcut, upgrade with AF_UNIX via `afunix.h` when Windows is tested).
- A `--seed N` flag is needed (main.c seeds from `GetRandomValue` today).
- Release packages cannot be debugged remotely; that is the point.

## Maintainer decisions (2026-11-23)
- Cheat chord **Ctrl+Shift+D** and socket path **`out/ctl/obh.sock`** approved.
- The socket is **off by default** and enabled only by the command-line parameter `--control [PATH]` (no ini key, no environment variable). Its purpose is to let an AI agent drive the game for debugging and tests.
