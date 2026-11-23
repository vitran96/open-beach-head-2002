# Web build (SPEC-PLAT-016..) status: PLANNED, see ADR-0015
Goal: the game runs in a desktop browser (WebGL2) built with Emscripten + raylib PLATFORM_WEB. `emcc` is not installed yet; nothing here is verified.

- **SPEC-PLAT-016** `node scripts/build.mjs --web` runs `emcmake cmake` + build (<= 4 jobs, ADR-0004) into `out/build-web`, producing `obh.html/.js/.wasm`. Flags: `-sUSE_WEBGL2=1 -sFULL_ES3=1 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB`, single-threaded, no ASYNCIFY. `OBH_DEV` is forced OFF. raylib is built for `PLATFORM_Web` (FetchContent tag 5.5 keeps `SUPPORT_FILEFORMAT_TGA`).
- **SPEC-PLAT-017** The frame body of `main()` is one function; desktop loops on it, web registers it with `emscripten_set_main_loop(frame, 0, 1)`. Fixed-step simulation (`T_TICK_HZ`) keeps using the accumulator, clamped (e.g. <= 0.25 s of owed time) so a background tab does not run a burst of ticks on return. Desktop behaviour unchanged.
- **SPEC-PLAT-018** `src/platform/web.c` implements `include/obh/platform.h` for Emscripten: config dir `/persist/cfg`, save dir `/persist/save`, exe dir `/`, case-insensitive component lookup through the virtual FS, control-socket functions return unsupported. CMake picks it when `EMSCRIPTEN`.
- **SPEC-PLAT-019** `/persist` is an IDBFS mount, loaded (`FS.syncfs(true)`) before `main` runs and flushed (`FS.syncfs(false)`) after every settings or save write and at run end. A failure to persist degrades silently to in-memory.
- **SPEC-PLAT-020** Assets are supplied by the user at runtime and never served by the host: the page offers a folder picker and drag and drop (original game folder, or the output of `extract-assets.mjs`), writes files under `/assets`, then starts the game with `BH_ASSET_DIR=/assets`. Missing assets show a visible message (not a console line) and the game does not start. The user's copy may be cached in their own IndexedDB; the deployed site and repo contain no game data.
- **SPEC-PLAT-021** Shaders compile on desktop GL 3.3 and WebGL2: one macro supplies the version header (`#version 330` vs `#version 300 es` plus default float precision `highp`); bodies are shared. The blend modes (screen flash, multiplied shadow, alpha) render the same as desktop (checked by screenshot comparison in a browser). Touches `src/engine/gfx.c` and `hud.c`.
- **SPEC-PLAT-022** Audio: the audio device and music start only after the first user gesture (picker or Start click); until then the game is silent without errors. Sound toggle and XM music keep working.
- **SPEC-PLAT-023** Input: Start (a click) requests pointer lock for mouse look; losing lock (browser Esc) behaves like the existing pause/leave path and a click re-locks. Fullscreen is the browser's (F11 or a page button); the game does not call `ToggleFullscreen`. Canvas keeps the 800x600 logical size with CSS scaling (ADR-0011).
- **SPEC-PLAT-024** Command-line flags and dev tools are unavailable on web: `--screenshot`, `--perf`, `--control`, `--dev` are not parsed (compiled out). The default front-end flow is the only entry.
- **SPEC-PLAT-025** Level start and first-use texture/mesh uploads must not freeze the tab longer than about 2 s on a mid laptop; if measured worse, show a loading frame and split the work across frames. Peak heap with level 1 loaded is recorded in this file once measured.
- **SPEC-PLAT-026** CI: a build-only web job (emsdk pinned in `flake.nix` or `mise.toml` after the maintainer agrees); host tests (`ctest`) stay desktop-only. Acceptance of the port: front-end renders, a level plays at >= 30 fps in Chromium and Firefox with user-supplied assets, settings persist across reload.

## Task cards (ordered)
1. **W0** Maintainer decision: add emsdk to the nix flake (or `mise`); then `emcc --version` works. No code.
2. **W1** Split the `main()` loop body into `frame()` (desktop unchanged; verify ctest + `--headless-check`). Coordinate with the agent working in `src/game`/`src/engine`. (SPEC-PLAT-017)
3. **W2** CMake `EMSCRIPTEN` branch, `scripts/build.mjs --web`, `src/platform/web.c`; get a window to link and run with stub assets; review `long`/`size_t` file-size code. (016, 018, 024)
4. **W3** Shader header macro + WebGL2 checks of lit/env/keyed shaders and blends. (021)
5. **W4** Page shell (`web/shell.html`, JS): asset picker -> MEMFS, IDBFS mount, audio unlock, pointer-lock handling. (019, 020, 022, 023)
6. **W5** Measure memory and load stalls, add a loading frame if needed. (025)
7. **W6** CI job and README note on hosting without assets. (026)
