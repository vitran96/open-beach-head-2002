#!/usr/bin/env bash
# Run the game from the nix dev shell. On non-NixOS hosts the nix raylib cannot find the system Mesa/EGL
# drivers, so point it at them (Fedora paths; harmless elsewhere). Usage: scripts/run.sh [obh args]
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
glenv=()
[ -x "$root/out/build/obh" ] || "$root/scripts/build.sh"
if [ -e /usr/lib64/libEGL_mesa.so.0 ]; then
  glenv=(LD_LIBRARY_PATH=/usr/lib64 __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json)
fi
# env vars go inside the shell: LD_LIBRARY_PATH on the outer command would break nix itself
cd "$root" && exec nix develop --offline -c env "${glenv[@]}" "$root/out/build/obh" "$@"
