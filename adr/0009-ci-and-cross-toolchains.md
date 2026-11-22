# 0009. CI and cross-platform toolchains
- Status: accepted
- Date: 2026-11-22
## Context
Cross-platform is a goal (CLAUDE.md rule 6); only the Linux host can be exercised locally.
## Decision
GitHub Actions builds without assets on ubuntu-24.04, windows-2022 (MinGW gcc) and macos-14 with `-j 4` and runs ctest (asset smoke test skips). CMake toolchain files for MinGW-w64 and macOS clang live in `cmake/toolchains/`. raylib comes from `find_package` first, else a pinned FetchContent tag (5.5). OS code lives in `src/platform/` behind `include/obh/platform.h`. MSVC is unsupported.
## Consequences
Windows/macOS builds are untested until CI runs; POSIX-only calls may remain in `src/main.c`, `tools/obh-view`, `tests/*`.

## Update 2026-11-22
MSVC is now a planned goal (a Visual Studio solution generated from CMake): SPEC-PLAT-010..015. Until implemented it remains unsupported.
