# Setup cards

## P1-01 Extract ISO  (G)
- Goal: unpack the user's ISO for analysis.
- Inputs: `out/BEACHHEAD2002.iso`.
- Do: `scripts/extract-assets.mjs`.
- Output: `out/assets/` (whole ISO tree).
- Acceptance: `out/assets/BH2Game/BH2.exe` and `out/assets/Fichas/sfx/Menu.xm` exist; `find out/assets -type f | wc -l` prints 440; `jj status` shows nothing new under `out/`.

## P1-02 File inventory  (G)
- Goal: machine-readable list of every file with type guess.
- Inputs: `out/assets/`.
- Do: write `scripts/re/inventory.mjs` that walks the tree and prints TSV columns `path, size, ext, sha256, file(1) output, first 16 bytes as hex`. Run it.
- Output: `out/re/P1-02/inventory.tsv`; `spec/re/inventory.md` = table of extensions -> count, total size, which card covers it (no hashes, no bytes).
- Acceptance: TSV has 440 rows; every extension in it is mapped to a card ID in `spec/re/inventory.md` (or marked "ignore: installer/DirectX").

## P1-03 Installer layout  (E)
- Goal: know what the installed game folder looks like (the ISO may not be the final layout; `DATAENG/`, `DATARUS/`, `Save/`, `Disk1/` are empty) and whether the installers add/patch files.
- Inputs: `Setup.exe`, `setup.ins`, `data1.cab/.hdr`, `_sys1.*`, `_user1.*`, `layout.bin`, `setup_eng.EXE`, `SETUP.INI`, `BH2002.ini`.
- Do: `7z l` each archive/EXE (7z often opens InstallShield/SFX); if it opens, extract into `out/re/P1-03/<name>/`, diff file lists and hashes against `out/assets/`. Read `BH2002.ini` to see how the launcher finds the game.
- Output: `spec/re/install-layout.md`: installed directory tree, which files differ from the ISO, language-specific files, where saves/configs go, what `BH2002.exe` launches.
- Acceptance: doc answers each of: (a) does the English installer contain game data not on the ISO? (b) installed path of `BH2.exe` relative to `Fichas/`; (c) what `extract-assets.mjs` must do differently (or "nothing"). Any change needed to the script is proposed, not made.
