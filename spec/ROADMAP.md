# Roadmap

Tiers: **P** = planner (decisions/review only), **E** = elephant (owns a package), **G** = goldfish (one tiny task). `||` = can run in parallel with the other `||` tasks of the same phase.
Every phase ends with a planner review of its exit criteria and an update of `out/session/STATE.md`.

## What we know (file-listing level, 2026-11-22)
ISO (`out/BEACHHEAD2002.iso`, 440 files, 154 MiB). Game data lives in `BH2Game/` and `Fichas/`; `vehicles/` holds model sources.
- **Executables**: `BH2Game/BH2.exe` (251 KB, the game), `BH2002.exe` (28 KB, launcher, reads `BH2002.ini`), `Autorun.exe`, InstallShield setup (`Setup.exe`, `data1.cab`, `_sys1.cab`, `setup_eng.EXE`/`setup_rus.EXE` ~27 MB each). `DirectX/` = redistributable, ignore.
- **Raw images** `.t24`/`.r24`: sizes equal `W*H*3` exactly (e.g. `Sky1.t24` 196608 = 256x256x3, `Blood64x640.t24` = 64x640x3) -> headerless 24-bit, dimensions in the file name or 256x256 default. `Soldiers128x29808.t24` = sprite strip.
- **Terrain**: `HMap1501x1501.hmap` and `MMap1501x1501.mmap`, both 2253001 = 1501x1501 bytes -> 8-bit height map + 8-bit material/mask map.
- **Models**: `Geometry.3D` (4.4 MB, likely all world/vehicle meshes), `vehicles/*.3DB` (per-vehicle), `ShapeData` (55 KB, unknown).
- **Levels**: `Level_01..Level_99` (~2 KB each, unknown, probably wave scripts).
- **Audio**: `BH2Game/*.wav` (standard), `Fichas/sfx/Menu.xm`, `preludio.xm` (tracker music, raylib can play XM), `Fichas/sfx/sonidos.dat` (188 KB, sound bank).
- **UI**: `Fichas/**/*.tga` (standard TGA; 196652 = 256x256x24 + 44 B header/footer, 262188 = 256x256x32, 98348 = 256x128x24); menu screens are split into tiles `*01..*04`. A few `.pcx`/`.gif`. Some TGAs have no extension (`menu1`, `load`).
- **Misc**: `BH2002.ini`, `BeachheadIn`/`BeachheadOut`, `DATA.TAG`, `SETUP.INI`, `lang.dat`, `os.dat`, `bh2.ews`, `Fichas/saveload/FINDER.DAT`. `DATAENG/`, `DATARUS/`, `Disk1/`, `Save/` appear empty on the ISO (installer may populate them).

## Priority (2026-11-23, ADR-0012)
**Match the original as closely as possible first.** Phase F below runs ahead of every other open item. Resolution/upscaling (ADR-0011, R-01..R-08) was released after Phase F and is implemented (WP7).

## Phase F - Fidelity to the original (current)
**Next (proposed 2026-11-24): Phase T, per-tick traces of the original and differential tests, `spec/ROADMAP-FIDELITY.md`, ADR-0022; replaces the video recaptures FX-16 rest/FX-25/27/28 once the maintainer approves D1..D4.**
**Status: F1 analysis done; F2 implementation complete 2026-11-23 (FX-01..FX-15 fixed and verified, `spec/analysis/verify-ours.md`); FX-16 (new recording, needs the maintainer) and the maintainer's play check are open; **WP8 (playtest v0.5: far-unit cull, soldier hit test, exit queue, soldier AI, grenades, ramps; cards FX-18..FX-26, SPEC-GAME-080..087, SPEC-ENGINE-074..076) is next, FX-25 capture optional/non-blocking**; plan: `spec/IMPLEMENTATION-PLAN.md` (WP1 dev tools -> WP2 control channel -> WP3 S1 -> WP4 S2 -> WP5 S3 -> WP6 new capture).**
**Goal**: every visible and gameplay difference between the original and ours is found, ranked and fixed, using the Wine recording `rec1` (`out/ref/rec-2026-11-22T17-36-09-144Z/`) and REA on `BH2.exe`/`bh2.ews`.
**Deliverables**: findings `spec/analysis/*.md`; corrected `spec/re/behaviour-*.md`, `spec/game/*.md`, `spec/game/playtest-fixes.md`; ranked `spec/KNOWN-GAPS.md`; fix cards `spec/IMPLEMENTATION-PLAN.md` (FX-01..FX-26); dev tools: cheat menu (`spec/debug/cheat-menu.md`, SPEC-DEBUG-001..019) and control channel + MCP bridge (`spec/debug/control-channel.md`, SPEC-DEBUG-020..049, ADR-0013).
**Exit criteria**: F-E2 signed off by planner; every S1 gap fixed and checked against rec1 or a new capture; S2 gaps fixed or accepted by the maintainer; control-channel selftest green.
**Tasks**: F1 analysis `spec/analysis/README.md` (F-A0..A20, F-B1..B9, F-C1..C4, F-D1..D2, F-E1..E2); dev tools `spec/debug/*.md` (DBG-01..12, CC-01..10), parallel with F1; F2 = fix cards FX-01..FX-16 in `spec/IMPLEMENTATION-PLAN.md` (include the playtest fixes as settled in `spec/game/playtest-fixes.md`; decisions ADR-0014).

## Phase 0 - Bootstrap (done)
Stack (ADR-0001), no assets in repo (0002), swarm (0003), build cap (0004), REA/Ghidra in `flake.nix`, `scripts/extract-assets.mjs`, empty raylib window.

## Phase 1 - Analyse binaries and assets, write RE specs
**Status: done** (static analysis only; no runtime reference captures, ADR-0008 Wine abandoned).
**Goal**: every file type and every major subsystem of `BH2.exe` is understood well enough to write implementable specs.
**Deliverables**: `spec/re/*.md` (one per format/subsystem, ADR-0005 rules), `scripts/re/*.mjs` probes (ADR-0007), previews in `out/re/`, `spec/assets/*.md` requirement stubs for Phase 2.
**Exit criteria**: each format card in `spec/phase1/` has met its acceptance check; `spec/re/exe-map.md` names the code region for loading, rendering, input, audio, game logic, menus; open questions listed in STATE.md; planner has signed off.
**Tasks**: see `spec/phase1/README.md` (P1-01..P1-18). Almost everything after P1-01 is `||`.

## Phase 2 - Asset loaders (C)
**Status: done** (SPEC-ASSET-001..072, `assets_unit`, `assets_fuzz`, `assets_smoke`).
**Goal**: C library `src/assets/` that loads every original format into raylib types (ADR-0006).
**Deliverables**: one loader per format with unit tests on tiny synthetic fixtures generated by the test itself (no game data in repo); `obh-view` dev tool to browse textures, models, terrain, sounds from `BH_ASSET_DIR`.
**Exit criteria**: every `SPEC-ASSET-*` passes; `obh-view` opens every file in `out/assets` without error; tests run in CTest without assets.
**Tasks**:
- E: own `src/assets/` + CTest wiring; review goldfish loaders.
- G `||`: one card per loader: t24/r24, hmap/mmap, Level, 3DB, Geometry.3D, ShapeData, sonidos.dat, asset path resolver (`BH_ASSET_DIR`, case-insensitive lookup).
- E: `obh-view` tool.
- P: review loader API shape before goldfish fan-out.

## Phase 3 - Core engine
**Status: done, fidelity partial** (raylib renderer, terrain, sprites; FOV decoded; fog/lighting/blend are guesses; FPS unmeasured on real GPU).
**Goal**: the battlefield renders and runs: fixed-step loop, camera from the player's turret, terrain from hmap/mmap with close/far textures, sky dome/cylinder, static models, billboards/sprite strips, particles (smoke, fire, explosions, tracers), shadows.
**Deliverables**: `src/engine/` (time, input abstraction, renderer, scene), `src/platform/` (only place for OS code).
**Exit criteria**: `SPEC-ENGINE-*` pass; reference view (from Phase 1 notes or Wine screenshots, ADR-0008) matches in layout; 60 FPS on host at 1024x768.
**Tasks**: P: engine architecture ADR (entity model, fixed timestep, coordinate system). E: renderer package. E: terrain package. G `||`: sky, billboard, particle emitter types, input mapping table, timing.

## Phase 4 - Gameplay
**Status: done, partial fidelity** (headless sim `game_sim`; bot clears levels; several AI details guessed, see KNOWN-GAPS).
**Goal**: playable levels 1-99 with original rules.
**Deliverables**: `src/game/`: turret aiming/weapons (MG, cannon, missiles, AA as found in RE), enemy types (soldiers, APCs, MBT70 tanks, trucks, helicopters Cobra/CH53, jets F104/B58, C130 drops), level/wave scripting from `Level_NN`, damage/health, scoring, prizes, win/lose.
**Exit criteria**: `SPEC-GAME-*` pass; levels load and finish; numbers (speeds, HP, scores) match RE values.
**Tasks**: E per subsystem `||`: weapons, enemy AI per family, level script runner, scoring/state. G: per-unit stat tables, per-weapon tables.

## Phase 5 - Audio
**Status: partial** (SFX events and loops done in `src/engine/sfx.c`; XM music not wired into a separate `src/audio/`; loops are retriggered, not gapless).
**Goal**: all SFX and music as in the original.
**Deliverables**: `src/audio/`: WAV playback with distance variants (Close/Far/Muffle), positional mixing, `sonidos.dat` menu sounds, XM music.
**Exit criteria**: `SPEC-AUDIO-*` pass; every game event triggers its sound.
**Tasks**: E: audio manager. G `||`: event->sound table, volume curve.

## Phase 6 - UI and menus
**Status: done; main-menu and pull-down rectangles recovered (SPEC-UI-060), vehicle viewer (061), other rects guessed** (SPEC-UI-001..062).
**Goal**: original menu flow: disclaimer/logos, main menu, options (audio/video/controls), help/overview/vehicle data screens, save/load, scores, credits, ending.
**Deliverables**: `src/ui/`; tiled TGA screens assembled from `*01..*04` pieces; config persistence.
**Exit criteria**: `SPEC-UI-*` pass; every screen reachable as in the original flow chart (`spec/re/menu-flow.md`).
**Tasks**: E: UI framework + flow. G `||`: one card per screen.

## Phase 7 - Cross-platform
**Status: done on Linux, untested elsewhere** (toolchains, CI, per-OS dirs; tests are now portable C; Windows/macOS never run).
**Goal**: builds and runs on Windows and macOS.
**Deliverables**: `cmake/toolchains/*.cmake` (MinGW cross, macOS), raylib via FetchContent there, CI building without assets, save/config paths per OS in `src/platform/`.
**Exit criteria**: CI green on 3 OSes; a manual run on each.
**Tasks**: P: CI/toolchain ADR. E: toolchains + CI. G `||`: per-OS path helpers.

## Phase 8 - Polish and testing
**Status: robustness done, fidelity open** (ASAN/UBSAN over ctest, bot on levels 1..99, every UI screen and 99 level renders, parser fuzz tests; no reference captures so no side-by-side; v1.0 not tagged). Remaining work: `spec/KNOWN-GAPS.md`.
**Goal**: fidelity and robustness.
**Deliverables**: side-by-side comparisons against reference captures (`out/ref/`), perf pass, bug list, release notes, user docs on extracting assets.
**Exit criteria**: no known crash; planner-approved fidelity list; v1.0 tag.
**Tasks**: E: fidelity audit per area `||`. G: individual bug fixes.

## Cross-cutting
- Spec IDs: `SPEC-ASSET-`, `SPEC-ENGINE-`, `SPEC-GAME-`, `SPEC-AUDIO-`, `SPEC-UI-`, `SPEC-PLAT-`, `SPEC-DEBUG-`.
- Escalate to planner: architecture, ambiguity, a task that failed twice.
- Builds via `scripts/build.mjs` only (ADR-0004).

## Release status
**v0.1** (2026-11-22): all phases delivered once; builds and 7/7 ctest on Linux, Windows cross build tested under Wine. Not yet verified by hand-play; open items in `spec/KNOWN-GAPS.md`. **v1.0 is tagged only after the maintainer verifies the game by playing it.**

**v0.2..v0.5** (2026-11-23): F2 fidelity fixes, dev tools + control channel, resolution/upscaling, MSVC (clang-cl) and web builds, licenses. **Next**: WP8 playtest fixes are implemented (FX-18..24, 26); open: TF-08 (play tests on `node:test`), TF-07 (Windows control transport), FX-25 and FX-16 (new captures of the original, maintainer), v1.0 after hand-play.

## Future
- **Playtest fixes**: moved into Phase F (verified against the original first, F-B9), then implemented as F2 cards.
- **MSVC / Visual Studio**: generate a VS solution from CMake (SPEC-PLAT-010..015, `spec/platform/platform.md`). Needs a Windows machine or CI to verify.
- **WP7 IMPLEMENTED - Resolution / upscaling / fullscreen**: logical 640x480 front-end canvas + native-resolution battlefield (Hor+), integer-preferred fit, borderless fullscreen (F11/Alt+Enter), sizes 640x480..3840x2160, assets never resampled. `spec/engine/resolution.md` (SPEC-ENGINE-060..071), ADR-0011, cards R-01..R-08 in `spec/engine/resolution-tasks.md`.

- **WEB build IMPLEMENTED** (`spec/platform/web.md`, ADR-0015/0016/0017/0018): `node scripts/build.mjs --web | --web-static | --all-web`, Playwright check `node scripts/test-web.mjs`, MIT LICENSE + generated THIRD-PARTY-LICENSES.txt, assets bundled into build outputs (never the repo). Open: real-GPU/Firefox/Safari checks, audio audibility, pointer lock by hand, memory/stall measurement on real hardware.
