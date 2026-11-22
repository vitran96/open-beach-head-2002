# Platform layer (SPEC-PLAT)
All OS-specific code lives in `src/platform/` behind `include/obh/platform.h`. Verified by `tests/platform` (ctest `platform`) on the host; Windows/macOS by CI.

- **SPEC-PLAT-001** Config dir `obh_platform_config_dir()`: `$BH_CONFIG_DIR` if set, else Linux `$XDG_CONFIG_HOME/obh` or `~/.config/obh`; Windows `%APPDATA%\obh`; macOS `~/Library/Application Support/obh`. The directory (and parents) is created; NULL on failure.
- **SPEC-PLAT-002** Save dir `obh_platform_save_dir()`: `$BH_SAVE_DIR` if set, else Linux `$XDG_DATA_HOME/obh` or `~/.local/share/obh`; Windows `%LOCALAPPDATA%\obh`; macOS same as config. Created like 001.
- **SPEC-PLAT-003** `obh_platform_exe_dir()` returns the directory of the running executable (Linux `/proc/self/exe`, macOS `_NSGetExecutablePath`, Windows `GetModuleFileName`), no trailing separator.
- **SPEC-PLAT-004** `obh_platform_find_ci()` appends one path component to a directory path, matching case-insensitively (exact case wins); used by the asset resolver (SPEC-ASSET-001..003) so original mixed-case names work on case-sensitive filesystems. Windows relies on the OS and keeps the caller's case.
- **SPEC-PLAT-005** Build: raylib is used from `find_package` (>= 5.0) if present, else fetched with FetchContent at tag 5.5. Toolchain files: `cmake/toolchains/mingw-w64-x86_64.cmake`, `macos-clang.cmake`. Builds use <= 4 jobs (ADR-0004).
- **SPEC-PLAT-006** CI (`.github/workflows/ci.yml`) builds without assets on Linux, Windows (MinGW gcc) and macOS and runs ctest; the asset smoke test skips (exit 77) when assets are absent. POSIX-only `tests/assets` is skipped on Windows.
- **SPEC-PLAT-007** Windows cross build: `node scripts/build.mjs --win` (MinGW-w64 ucrt from the nix flake) -> `out/build-win`; `node scripts/test-win.mjs` runs ctest + `obh.exe --headless-check` under Wine (host Mesa via `LD_LIBRARY_PATH=/usr/lib64`). Fetched raylib must define `SUPPORT_FILEFORMAT_TGA`. Acceptance: 7/7 ctest pass and `out/headless.png` renders (verified 2026-11-22).
- **SPEC-PLAT-008** `node scripts/package.mjs [--win]` produces `out/dist/obh-<rev>-<linux|windows>.zip` with binary, README, docs and `scripts/extract-assets.mjs`; no game assets.
- **SPEC-PLAT-009** CMake is MSVC-guarded (warning flags, libm via `OBH_M`, `/utf-8`, CRT warnings); unverified, MSVC still unsupported.
