#!/usr/bin/env bash
# Configure + build the host platform with capped parallelism.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
jobs="${BH_JOBS:-4}"; [ "$jobs" -gt 5 ] && jobs=5
cmake -S "$root" -B "$root/out/build" -G Ninja -DCMAKE_BUILD_TYPE="${BUILD_TYPE:-Debug}" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$root/out/build" -j "$jobs"
