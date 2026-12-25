# Open Beach Head 2002

A clean-room-style reimplementation of the 2002 arcade shooter *Beach Head 2002*, written in C with raylib and built with CMake + Ninja. Behaviour was recovered by reverse engineering the original and is written down in our own words in `spec/`.

**No game assets are included and none may be committed.** You need your own copy of the original game (ISO/CD image or installed folder). This is an unofficial fan project, not affiliated with or endorsed by the original authors or publishers; *Beach Head* and all original art, sound and data belong to their owners.

## Build
Needs a C11 compiler, CMake >= 3.25, Ninja, raylib 5+ (fetched automatically if missing). All builds use at most 4 jobs.

- Nix: `nix develop -c node scripts/build.mjs`
- mise (pins Node 26): `mise install && node scripts/build.mjs` (compiler, CMake, Ninja and raylib from your system, see `docs/BUILDING.md`)
- Tests: `ctest --test-dir out/build`
- Sanitizers: `SANITIZE=1 node scripts/build.mjs` (ASAN+UBSAN, `out/build-asan`)

Windows/macOS: see `docs/BUILDING.md` (CI builds them, only Linux has been run by hand).

## Get the assets
    node scripts/extract-assets.mjs [ISO_OR_GAME_FOLDER] [DEST]
Defaults: `out/BEACHHEAD2002.iso` -> `out/assets/` (gitignored; an ISO needs `7z`). Elsewhere: set `BH_ASSET_DIR`.

## Run
    node scripts/wine-setup.mjs     # once: original game from your ISO/folder -> out/wine (needs Wine)
    node scripts/wine-play.mjs [N]  # play the ORIGINAL BH2.exe under Wine, level N
    node scripts/run.mjs            # menu -> play (uses the nix shell + host Mesa on Fedora)
    out/build/obh --level 12        # straight into a level
Dev flags: `--static`, `--screenshot FILE [ticks]`, `--ui-screen NAME`, `--headless-check`. Settings and saves live in per-OS dirs (see `docs/USER-GUIDE.md`).

## Controls
Mouse: aim, hold left button to fire. `Space` next weapon (machine gun, cannon, pistol), `G` pistol, `M` missile, `F` flare (night levels), `B` bombers, `A` tight/loose aim, `I`/`R` invert mouse, `S` sound, `P` pause, `Esc` ends the run at once, `F11` or `Alt+Enter` fullscreen. Letter keys only work in lowercase (no Caps Lock or Shift). Original cheats: `1` unlimited ammo, `2` unlimited shield, `=` enemy count to zero. Menus: mouse, `Enter`, `Esc`, arrows.

## Project layout
`src/` code (assets, game sim, engine, ui, platform) | `spec/` requirements and RE findings (start with `spec/ROADMAP.md`, gaps in `spec/KNOWN-GAPS.md`) | `adr/` decisions | `tests/` | `tools/obh-view` asset viewer | `out/` all generated/extracted output (ignored).
