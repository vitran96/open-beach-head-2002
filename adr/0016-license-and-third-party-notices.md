# 0016. MIT license for the source, generated third-party notices
- Status: accepted
- Date: 2026-11-23
## Context
The project needs a license for its own code, and every distributed build links third-party code (raylib and the single-header libraries it bundles, toolchain runtimes) whose licenses require their notices to travel with binaries. Game assets are not ours.
## Decision
1. `LICENSE` is MIT, copyright 2026, holder = the maintainer's VCS user name. It covers source code only.
2. `scripts/licenses.mjs` generates `THIRD-PARTY-LICENSES.txt` (default `out/`): it opens with the notice "Game assets included in this build (images, models, sounds, levels) are NOT owned by the author of this software; they remain the property of their respective owners. The MIT license applies to the source code only.", then the real texts, cut from the raylib 5.5 sources fetched for the build (`out/build*/_deps/raylib-src`, cloned into `out/deps` when absent) and from the toolchain installs (Emscripten root from `em-config`, libgcc texts from `/usr/share/licenses/libgcc`). Each section says which build variants it applies to (desktop, MinGW, MSVC, web).
3. `scripts/build.mjs` and `scripts/package.mjs` write `LICENSE` and `THIRD-PARTY-LICENSES.txt` into every build directory and package; web builds put them next to the page.
## Consequences
- The generator fails loudly when a text cannot be found instead of inventing one. The mingw-w64 runtime/winpthreads and the MSVC runtime are covered by a notice only (their texts are not available offline); the Linux build lists glibc and the system raylib as dynamically linked, not bundled. The Linux build uses the nix raylib 6.2 shared library while the texts come from raylib 5.5 sources: re-check on a raylib bump.
- qoi/qoa headers carry only an SPDX tag; the standard MIT body is used for them and says so.
- 2026-12-05 addendum: one font is bundled, Comic Relief v1.300 (SIL OFL 1.1, metric-compatible with Comic Sans MS) as `data/fonts/ComicRelief-Regular.ttf` + `OFL.txt`, for the save/load/score list text (SPEC-UI-072b). It is an own resource, not a game asset (`check-no-assets` does not match `.ttf`). The OFL text comes from `data/fonts/OFL.txt` into `THIRD-PARTY-LICENSES.txt` (all builds); packages ship it as `fonts/` next to the exe, web builds preload it at `/fonts/`. The OFL allows bundling and redistribution with software, with the copyright notice and licence kept; the font is not renamed or sold alone.
