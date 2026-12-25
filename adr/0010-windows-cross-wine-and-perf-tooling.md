# 0010. Windows cross build in the flake, Wine test runner, perf counters
- Status: accepted
- Date: 2026-11-22
## Context
ADR-0009 left the MinGW build untested. The nix flake already had Wine; the host is Fedora with working Mesa.
## Decision
- `flake.nix` adds `pkgsCross.ucrt64.stdenv.cc` (project-local, rule 5). `node scripts/build.mjs --win` builds into `out/build-win` (wraps itself in `nix develop` when the cross gcc is missing). raylib is fetched (the host raylib is a Linux .so); the toolchain sets a (possibly absent) find-root so the host raylib stays hidden.
- raylib's FetchContent config leaves `SUPPORT_FILEFORMAT_TGA` off, but the UI art is TGA: the root CMake defines it on the fetched target. (System raylibs from nix/Fedora already had it.)
- `node scripts/test-win.mjs` runs ctest plus a headless render under Wine. Wine's GL works when the nix Wine is given the host Mesa with `LD_LIBRARY_PATH=/usr/lib64` (this contradicts the failed attempt logged in ADR-0008 for BH2.exe; see Update there).
- The toolchain sets `CMAKE_CROSSCOMPILING_EMULATOR` to wine when it is on PATH.
- `obh --perf [N]` plus `gfx_stats()` give frame split and draw-call counters; `gfx_warm()` removes lazy-load hitches (spec/engine/perf.md).
- `node scripts/package.mjs [--win]` zips binary + README + docs + extract script, never assets.
- MSVC: flags and libm are guarded in CMake but the code has not been compiled with cl; still unsupported.
- Update 2026-12-25 (maintainer): Windows releases are the MSVC-ABI build (clang-cl + xwin SDK, static CRT); `package.mjs --win` packages it. MinGW stays for dev and Wine tests. `cl.exe` itself is still unverified.
## Consequences
Windows is verified as far as Wine allows (7/7 ctest, full render). Real Windows and macOS remain unverified. The Linux package links the dev-shell raylib dynamically, so it is not portable; a release build needs a static raylib. Windows exe needs the Universal CRT (Windows 10+, or the UCRT redistributable on 7/8).
