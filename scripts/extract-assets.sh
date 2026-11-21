#!/usr/bin/env bash
# Extract game files from the user's own ISO (or copy from an installed game folder) into out/assets.
# Usage: scripts/extract-assets.sh [ISO_OR_DIR] [DEST]   (default: out/BEACHHEAD2002.iso -> out/assets)
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
src="${1:-$root/out/BEACHHEAD2002.iso}"; dest="${2:-$root/out/assets}"
mkdir -p "$dest"
if [ -d "$src" ]; then cp -a "$src"/. "$dest"/
elif [ -f "$src" ]; then 7z x -y -o"$dest" "$src" >/dev/null
else echo "not found: $src" >&2; exit 1; fi
echo "extracted to $dest (gitignored; do not commit)"
