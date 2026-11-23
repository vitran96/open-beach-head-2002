# 0015. Web build with Emscripten (raylib PLATFORM_WEB)
- Status: accepted (implemented by ADR-0018; item 1 amended by ADR-0017, item 11 resolved: emscripten is in the nix flake)
- Date: 2026-11-23
## Context
A browser build would let people try the game without installing it. Audit of the current tree (no `emcc` is installed; `flake.nix` and `mise.toml` do not mention Emscripten):
- `src/main.c` runs a blocking `while (!WindowShouldClose())` loop; the browser needs a callback loop. Level start (`start_level`, `gfx_warm`) and asset loads run synchronously inside it.
- Assets are read with plain `fopen` from `$BH_ASSET_DIR` (default `out/assets`). The ISO-derived data is not redistributable (ADR-0002), so a hosted build cannot ship it.
- All shaders are `#version 330`; WebGL2 needs GLSL ES 3.00. Custom blend factors (screen, multiply shadow) are plain `glBlendFunc` and work on WebGL2.
- `src/platform/` has posix.c and win32.c. The control socket (`obh_ctl_*`, `src/ctl.c`) is dev-only and meaningless in a browser.
- Config/save use `obh_platform_config_dir/save_dir` (POSIX `mkdir`, `$HOME`); in the browser the virtual FS is memory-only unless backed by IndexedDB.
- Audio goes through raylib/miniaudio (Web Audio backend). Browsers block audio until a user gesture; XM music is decoded by raylib's own loader, which is portable.
- The 60 fps cap uses `SetTargetFPS`; the sim is a fixed-step accumulator driven by `GetFrameTime`, so it already decouples from the display rate.
## Decision
Port to `PLATFORM_WEB` with raylib 5.5 and Emscripten, as a secondary target after desktop. Key choices:
1. **Assets are user-supplied at runtime, never hosted.** The page asks the user to pick the original game folder (or a zip made by `extract-assets.mjs`) via `<input type=file webkitdirectory>` / drag and drop; JS writes the files into MEMFS under `/assets` and sets `BH_ASSET_DIR=/assets` before `main`. Files stay in the user's browser (optionally cached in IndexedDB on the user's machine). The site serves only our code. No assets in the repo or on the host.
2. **Main loop**: factor the loop body of `main()` into `static void frame(void)`; desktop keeps `while`, web calls `emscripten_set_main_loop(frame, 0, 1)` (0 = use requestAnimationFrame). Behaviour-neutral on desktop.
3. **No ASYNCIFY.** Loads that stall (`start_level`, first-use texture uploads) are accepted as short pauses at first; if too long, split behind a "loading" frame state. Revisit only if measured badly.
4. **GL**: link with `-sUSE_WEBGL2=1 -sFULL_ES3=1`; raylib `GRAPHICS_API_OPENGL_ES3`. Shaders get their header from a macro (`#version 330` desktop, `#version 300 es` plus `precision mediump float;` on web); bodies stay shared. MSAA hint is ignored on web; fine.
5. **Platform**: add `src/platform/web.c` (config/save dirs under `/home/web_user/.obh` or `/persist`, `exe_dir` returns `/`, `find_ci` via MEMFS `opendir`, ctl functions return unsupported). CMake selects it when `EMSCRIPTEN`. Persistent settings/saves: mount IDBFS at `/persist`, `FS.syncfs` after each save (config save and run end).
6. **Dev features off**: `OBH_DEV=OFF` for web (no socket, no cheat menu, no `--control`). Command-line flags are not available; only the default front-end path is.
7. **Memory**: `-sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB -sMAXIMUM_MEMORY=1GB`. The 1501x1501 height map and Geometry.3D are small next to that; the real cost is MEMFS holding a copy of all assets (user-supplied) plus the wasm heap. Sizes to be measured.
8. **Input**: Esc is eaten by the browser when leaving pointer lock, so keep pointer lock request on first click after menu start (`DisableCursor` maps to the Pointer Lock API and needs a user gesture; the Start click provides it). Fullscreen toggle via a page button / `F11` is left to the browser; do not rely on `ToggleFullscreen`. Re-lock on click after losing lock, and treat lock loss like the existing pause path.
9. **Audio**: start `InitAudioDevice` only after the first click (the file-picker or Start click), then resume. Music streams are loaded from MEMFS as usual.
10. **Threads, sockets, dlopen**: none needed on web (no pthread usage found outside ctl). Keep it single-threaded (no COOP/COEP headers required, simple static hosting).
11. **Toolchain**: `cmake/toolchains/emscripten.cmake` is only needed if not using `emcmake`; prefer `emcmake cmake` in `scripts/build.mjs --web` (still capped at 4 jobs), output `out/build-web/obh.html`. emsdk comes from the nix flake or `mise` (ask the maintainer before adding).
12. **64-bit**: wasm32 has 32-bit `long`/`size_t`. No `long`-width reliance was found in `src/` outside `src/game`; a compile with `-Wconversion`-style review of file-size code (`ftell`, `size_t`) is part of task W2.
## Consequences
- Size of the port: moderate. Mechanical: main loop split, shader header macro, web.c, CMake branch, JS shell page. Risky: file upload UX, level-load stalls, pointer lock behaviour, GLES differences in the lit/env shaders (precision, `discard`), IDBFS persistence.
- Another agent is editing `src/game`, `gfx.c`, `events.c`, `dev_overlay.c`; task cards touching those wait for that work to land.
- Web build is not a replacement for desktop; CI gets a build-only job once emsdk is available (ADR-0009 pattern).
- Licensing stance stays the same as ADR-0002: the hosted page contains no game data, the user brings their own copy.
