# 0001. Stack: C + raylib, built with CMake + Ninja
- Status: accepted
- Date: 2026-11-22
## Context
We reimplement Beach Head 2002 from reverse-engineering findings. Needs a small, portable, 2D/audio-friendly stack.
## Decision
C (C11) with raylib; CMake (>=3.25) generating Ninja builds; toolchain pinned via `flake.nix` (compiler, cmake, ninja, raylib, 7zip) and `mise.toml` for node/REA. raylib is taken from the Nix dev shell on Linux and via `FetchContent` fallback for other platforms.
## Consequences
Cross-platform via CMake toolchain files later; only host OS (Linux) is built for now. Platform-specific code isolated in `src/platform/`.
