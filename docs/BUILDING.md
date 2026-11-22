# Building Open Beach Head 2002

Requirements on every OS: a C11 compiler, CMake >= 3.25, Ninja. raylib 5.0+ is used if CMake finds it; otherwise it is downloaded with FetchContent (tag 5.5, needs network on first configure). The game never needs assets to build.

All builds use at most 4 parallel jobs (ADR-0004). `scripts/build.mjs` does configure + build into `out/build` (needs Node; `BH_JOBS`, `BUILD_TYPE` env vars).

## Linux
Fedora: `sudo dnf install gcc cmake ninja-build raylib-devel` (or `mesa-libGL-devel libX11-devel libXrandr-devel libXi-devel libXcursor-devel libXinerama-devel alsa-lib-devel` to let raylib be fetched).
Debian/Ubuntu: `sudo apt install build-essential cmake ninja-build libgl1-mesa-dev libx11-dev libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libasound2-dev`.
Nix: `nix develop -c node scripts/build.mjs` (flake supplies raylib and tools).

    cmake -S . -B out/build -G Ninja && cmake --build out/build -j 4 && ctest --test-dir out/build

## Windows
Native: install MSYS2 (UCRT64/MinGW) with `mingw-w64-ucrt-x86_64-{gcc,cmake,ninja}`, then in that shell run the three commands above. MSVC is not supported yet (the code is only tested with gcc/clang).
Cross from Linux: install `mingw-w64-gcc` (Fedora) / `gcc-mingw-w64-x86-64` (Debian), then

    cmake -S . -B out/build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake
    cmake --build out/build-win -j 4

The exe is statically linked against libgcc. Tests cannot be run in a cross build without Wine.

## macOS
`brew install cmake ninja` (optionally `brew install raylib`), then the Linux commands. For the other architecture add `-DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/macos-clang.cmake -DOBH_OSX_ARCH=x86_64|arm64`. Minimum macOS 11.

## Status
Only Linux is verified by the authors. Windows and macOS are built by CI (`.github/workflows/ci.yml`) but have not been run by hand yet.
