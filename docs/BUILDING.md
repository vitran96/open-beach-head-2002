# Building Open Beach Head 2002

Requirements on every OS: a C11 compiler, CMake >= 3.25, Ninja. raylib 5.0+ is used if CMake finds it; otherwise it is downloaded with FetchContent (tag 5.5, needs network on first configure). The game never needs assets to build.

All builds use at most 4 parallel jobs (ADR-0004). `scripts/build.mjs` does configure + build into `out/build` (needs Node; `BH_JOBS`, `BUILD_TYPE` env vars).

## Linux
Fedora: `sudo dnf install gcc cmake ninja-build raylib-devel` (or `mesa-libGL-devel libX11-devel libXrandr-devel libXi-devel libXcursor-devel libXinerama-devel alsa-lib-devel` to let raylib be fetched).
Debian/Ubuntu: `sudo apt install build-essential cmake ninja-build libgl1-mesa-dev libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libasound2-dev`.
Nix: `nix develop -c node scripts/build.mjs` (flake supplies raylib and tools). This binary only runs on the build machine.
Portable (**the release build**): `mise install && node scripts/build.mjs --linux` -> `out/build-linux/obh`; set `BUILD_TYPE=Release OBH_DEV=OFF` for a release (`package.mjs` does). zig comes from mise, CMake and the headers from the nix shell; needs glibc 2.35 or newer to run (ADR-0025).

    cmake -S . -B out/build -G Ninja && cmake --build out/build -j 4 && ctest --test-dir out/build

## Windows
Native: install MSYS2 (UCRT64/MinGW) with `mingw-w64-ucrt-x86_64-{gcc,cmake,ninja}`, then in that shell run the three commands above. MSVC / Visual Studio support is planned (SPEC-PLAT-010..015: `cmake -G "Visual Studio 17 2022" -A x64` to generate a solution) but not implemented yet; the code is only tested with gcc/clang.
Cross from Linux (verified): `nix develop -c node scripts/build.mjs --win` (flake provides the MinGW-w64 ucrt gcc; raylib is fetched, needs network once) builds `out/build-win/obh.exe` and the tests. Without nix: install `mingw-w64-gcc` (Fedora) / `gcc-mingw-w64-x86_64` and run

    cmake -S . -B out/build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake
    cmake --build out/build-win -j 4

The exe is statically linked (needs only the Universal CRT: Windows 10+, or the UCRT redistributable on 7/8).
Tests under Wine: `flock -w 900 /tmp/obh-run.lock node scripts/test-win.mjs [--msvc]` (ctest + a headless render, CPU renderer). The nix Wine finds no GL by itself; the script passes `LD_LIBRARY_PATH=/usr/lib64` so it uses the Fedora host Mesa. Needs `out/assets` for the render and the asset smoke test.
MSVC ABI from Linux (**the release build**): `node scripts/build.mjs --msvc` (clang-cl + lld-link, static CRT) -> `out/build-msvc/obh.exe`; needs only DLLs that ship with Windows. One-time SDK download: see `cmake/toolchains/msvc-clang-cl.cmake`. Visual Studio and `cl.exe` itself: planned, SPEC-PLAT-010..015.

## macOS
`brew install cmake ninja` (optionally `brew install raylib`), then the Linux commands. For the other architecture add `-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/macos-clang.cmake -DOBH_OSX_ARCH=x86_64|arm64`. Minimum macOS 11.

## Package
`nix develop -c node scripts/package.mjs [--win]` -> `out/dist/obh-<rev>-<linux|windows>.zip` (binary, README, docs, `scripts/extract-assets.mjs`, licenses; game assets unless `--no-assets`). `--win` packages the MSVC build. It uses `out/build-linux` (`out/build-msvc` for `--win`), configured as Release. Both zips are self-contained.

## Profiling
`obh --level N --perf [FRAMES]` prints frame times and draw-call counters (spec/engine/perf.md). Run it through `node scripts/run.mjs` so the GPU driver is found.

## Status
Linux native and the Windows cross build (run under Wine) are verified. macOS and native Windows are built by CI (`.github/workflows/ci.yml`) but have not been run by hand. macOS toolchain file was reviewed by reading only.


## Native build without nix (any OS)
Install CMake (>= 3.20), Ninja, a C11 compiler (gcc, clang, or MinGW-w64 on Windows) and Node.js (>= 20; `mise.toml` pins 26). raylib is found with `find_package(raylib)` if installed, else fetched at a pinned tag (needs internet once). 7-Zip (`7z` on PATH) is needed only to extract the ISO; with an installed game folder it is not.
```
node scripts/extract-assets.mjs path/to/BEACHHEAD2002.iso   # or an installed game folder; writes out/assets
node scripts/build.mjs                                      # cmake + ninja, <= 4 jobs
node scripts/run.mjs --level 1                              # build if needed, then start
```
The scripts use tools on PATH and fall back to `nix develop` only when `cmake` is missing and `nix` exists. `BH_ASSET_DIR` overrides `out/assets`. Windows: run these in a shell where gcc, cmake and ninja are on PATH (MSYS2 UCRT64); Visual Studio is planned (SPEC-PLAT-010..015).
