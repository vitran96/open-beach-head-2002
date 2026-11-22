# Open Beach Head 2002: user guide

The game needs the original *Beach Head 2002* data files. They are **not** included and must come from your own copy.

## 1. Extract the assets
You need Node.js 20+ and either the game's ISO/CD image or an installed game folder.

    node scripts/extract-assets.mjs [ISO_OR_GAME_FOLDER] [DEST]

With no arguments it reads `out/BEACHHEAD2002.iso` and writes to `out/assets/` (gitignored, never committed). An ISO needs `7z` on your PATH; a game folder is just copied.

To keep assets elsewhere, set `BH_ASSET_DIR` to that folder when running the game. File names are matched case-insensitively on every OS.

## 2. Run
Build first (see BUILDING.md), then from the repository root:

    out/build/obh --level 1

Without assets the game prints a hint instead of starting. On Linux with a Nix raylib use `scripts/run.mjs`.

## Where settings and saves go
| OS | Settings | Saves |
|---|---|---|
| Linux | `$XDG_CONFIG_HOME/obh` (default `~/.config/obh`) | `$XDG_DATA_HOME/obh` (default `~/.local/share/obh`) |
| Windows | `%APPDATA%\obh` | `%LOCALAPPDATA%\obh` |
| macOS | `~/Library/Application Support/obh` | same |

Override with `BH_CONFIG_DIR` / `BH_SAVE_DIR`.
