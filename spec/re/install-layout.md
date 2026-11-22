# Installer and installed layout
- Card: P1-03   - Author tier: elephant   - Date: 2026-11-22
- Sources: `Setup.exe`, `setup_eng.EXE`, `setup_rus.EXE`, `*.cab/*.hdr`, `layout.bin`, `BH2002.exe`/`bh2.ews` strings; `scripts/re/wise_scan.mjs` (Node built-ins probe); raw output in `out/re/P1-03/` (not committed)
- Status: draft

## What the installers are
- `Setup.exe` + `setup.ins` + `_sys1/_user1/data1.cab/.hdr` + `_INST32I.EX_` = an **InstallShield** stub installer. 7z lists `Setup.exe` but cannot open the cabs; the cabs are tiny (`data1.cab` 469 bytes, `_sys1.cab` 181 KB, `_user1.cab` 3.8 KB) so they carry only installer support files, not the game. confirmed (sizes).
- `setup_eng.EXE` (27.4 MB) and `setup_rus.EXE` (27.3 MB) are **Wise Installation** self-extractors (stub strings `WiseMain`, "Beach Head 2002 Installation"). They are the real payload: 7z cannot open them, but after a 15,024-byte stub the data is a run of back-to-back raw-deflate streams, each followed by a 4-byte CRC-32 (our probe `wise_scan.mjs` walks them: 420 streams, every CRC verified). confirmed.
- `DATAENG/`, `DATARUS/`, `Disk1/`, `Save/` are empty on the ISO.

## Answers to the card questions
**(a) Does the English installer contain game data that is not on the ISO?** No. Of its 420 streams, 406 are byte-identical (SHA-256) to ISO files and **all 401 game files** under `BH2Game/`, `Fichas/`, `vehicles/` are among them. The other 14 are installer internals (Wise DLL/stub PEs, installer bitmap, icon, an installer script blob) and a `BH2002.ini` variant. The only content difference found: the installer's `BH2002.ini` has no CR on its last line (cosmetic). The installer also carries `BH2002.exe`, `bh2.ews`, `README.TXT`, `EULA.txt`, `Visit Infogrames.url`. confirmed.

**(b) Installed path of `BH2.exe` relative to `Fichas/`?** Siblings: `<install>/BH2Game/BH2.exe` and `<install>/Fichas/`. The launcher `BH2002.exe` runs `./bh2game/bh2.exe` and `BH2.EWS` relative to its own folder; the front-end uses `FICHAS/...` and `./BH2002.ini` relative to the current directory (assumed = install root). So the install tree equals the ISO tree minus installer files. The install directory name chosen by Wise is not recovered (its script is not decoded): irrelevant for us. likely.

**(c) What must `extract-assets.mjs` do differently?** Nothing. The ISO already holds the final layout, byte-identical to what the installer would write. We never need to run or unpack the installers.

## Installed directory tree (likely)
```
<install>/
  BH2002.exe        launcher (starts BH2.EWS menu, then BH2Game/bh2.exe)
  BH2.EWS           menu/interface front-end (a PE)   [file on ISO: bh2.ews]
  BH2002.ini        settings + high scores (writable)
  README.TXT EULA.txt
  BH2Game/          game exe, models, textures, sounds, levels, BeachheadIn/Out (exchange files, rewritten at run time)
  Fichas/           menu art (TGA), music (sfx/*.xm), sonidos.dat, saveload/
  vehicles/         3DB models + skins
  SAVE/             save games, written by the front-end
```

## Language-specific files
`setup_rus.EXE` differs from `setup_eng.EXE` in about 115 streams: translated menu/help/data-sheet TGAs (`Fichas/**`), a different `BH2.exe` (same size, 251,392 bytes) and one different 128x128 texture (49,152 bytes, likely `Icons128x128.t24`). 3D data, levels, sounds and music are shared. The ISO is the English edition. A Russian edition can be mined later from `setup_rus.EXE` with the same probe; not needed now.

## Saves and configuration
- Config + high scores: `./BH2002.ini` (see fmt-misc.md).
- Save games: `./SAVE/00000001.sav` ... `00000020.sav` (20 slots, names found in the front-end strings; format unknown, P1-15/16). The slot thumbnails/frames shown in the save/load screens are `Fichas/saveload/load01..04.tga`/`save01..04.tga` (static art, not per-slot images). `FINDER.DAT` is a Mac artefact.
- Menu <-> game exchange: `BH2Game/BeachheadIn`, `BeachheadOut`.

## What `BH2002.exe` launches
Launcher only (28 KB; strings "Can't execute th.ews", "Can't execute game", "Can't get menu status", "Can't get game status"): runs `BH2.EWS`, reads its result, then runs `./bh2game/bh2.exe`, and loops back to the menu. Note the string `intro` (an intro movie/sequence name). likely.

## Implications for the reimplementation
- `BH_ASSET_DIR` should point at a directory that has `BH2Game/`, `Fichas/` and `vehicles/` side by side, exactly as `out/assets/` does.
- We replace the launcher/front-end/game split with one process: menu screens and game in one program, state passed in memory.

## Open questions
- Decode the Wise script to learn the default install directory and shortcuts (not needed for gameplay).
- Format of `.sav` files.
