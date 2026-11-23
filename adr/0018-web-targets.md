# 0018. Web build targets: `web` and `web-static`
- Status: accepted (implements ADR-0015; amends its items 1 and 11)
- Date: 2026-11-23
## Context
ADR-0015 planned a browser port. The maintainer approved project-local Emscripten and Playwright and builds everything locally; assets may be bundled in build outputs (ADR-0017), and a build without them must still be usable.
## Decision
1. **Tooling**: `flake.nix` adds `emscripten` (6.0.9, nixpkgs) and `playwright-driver` (1.64.1; browsers path and driver dir exported as env vars; no npm install). `emcc` runs with `EM_CACHE=out/emcache` (the store is read-only). Web builds use raylib 5.5 for `PLATFORM_Web` with `GRAPHICS_API_OPENGL_ES3` (WebGL2), reusing an already fetched raylib source dir when present (offline).
2. **Targets** (`scripts/build.mjs`): `--web` -> `out/web`, `--web-static` -> `out/web-static`, `--all-web` or both flags -> both. One compile (`out/build-web`, Release, `OBH_DEV` forced OFF, <= 4 jobs) feeds both; `scripts/web-package.mjs` assembles each. Both are single-threaded, need no special headers (no COOP/COEP), and use only relative URLs.
   - `web`: `index.html obh.js obh.wasm assets.json obh-assets-N.{js,data} LICENSE THIRD-PARTY-LICENSES.txt`; for any static server.
   - `web-static` adds `.nojekyll` and `sw.js` (cache-first service worker with a per-build cache name, relative scope, so it works under `/repo-name/`); `index.html` carries `<meta name=obh-sw>` to opt in to registration.
3. **Assets**: with assets (default; `--no-assets` skips; missing assets warn and continue) the runtime set is packed with `file_packager` into chunks of at most 80 MB (limit on a single file stays far below Pages' 100 MB), preloaded at `/assets`; `assets.json` lists the loader scripts. With none (`{"scripts":[]}`), the page shows an import screen: a folder picker / drag and drop whose files are kept in the user's IndexedDB (`obh-assets`) and written to `/assets` before start.
4. **Page shell** (`web/shell.html`): loading progress, Start button (the user gesture for audio and pointer lock; the module is only fetched and run after it), fullscreen button, WebGL2-missing message, error panel. Query string: `?level=N`, `?play=1`, `?screen=NAME`, `?seed=N` become `--level/--play/--ui-screen/--seed`.
5. **Persistence**: `/persist` is IDBFS, loaded before `main`, flushed every 3 s and on pagehide / tab hide.
6. **Game changes**: loop body is `frame()`; web uses `emscripten_set_main_loop(…, 0, 1)` without raylib's frame wait and `WindowShouldClose` (both `emscripten_sleep`, i.e. ASYNCIFY); tick accumulator clamped to 0.25 s; `#version 300 es` + `precision highp float` via the `SHV` macro; pointer-lock loss is delivered as Esc; fullscreen is the browser's.
7. **Test**: `scripts/test-web.mjs` (Playwright, Chromium) serves both outputs (static one under `/obh-test/`), checks no console errors, non-blank canvas, front-end and level 1 (`?play=1&level=1`), and the import path; screenshots in `out/verify/web/`.
## Consequences
- nix's Playwright Chromium starts here but exposes no WebGL2 (no GL/Vulkan backend for its GPU process); the test probes `$OBH_CHROMIUM`, `/usr/bin/chromium-browser`, then nix's, and uses the first with WebGL2 (system Chromium 157 + SwiftShader here).
- Not verified here: real-GPU browsers, Firefox/Safari, audible audio (the context starts; no ear on it), real pointer lock (headless), frame rate on real hardware.
- No CI is added (maintainer builds locally, deploys by hand).
