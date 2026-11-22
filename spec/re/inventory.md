# ISO file inventory
- Card: P1-02   - Author tier: elephant   - Date: 2026-11-22
- Sources: `scripts/re/inventory.mjs` (raw TSV in `out/re/P1-02/inventory.tsv`, not committed)
- Status: draft

440 files. Extension -> count, total bytes, covering card.

| Ext | Count | Bytes | Card / note |
|-----|-------|-------|-------------|
| `.t24` | 70 | 30,689,280 | P1-04 (raw 24-bit textures/sprites) |
| `.r24` | 3 | 589,824 | P1-04 (raw 24-bit, 256x256) |
| `.tga` | 175 | 28,581,396 | P1-05 (UI under `Fichas/`, vehicle skins under `vehicles/`) |
| `.pcx` | 2 | 160,288 | P1-05 (`Fichas/TEXMENU`) |
| `.gif` | 1 | 8,299 | P1-05 (`Fichas/TEXMENU`) |
| `.bmp` | 2 | 1,568,872 | P1-05 (`BH2002.bmp` = launcher art; `setup.bmp` = ignore: installer) |
| `.hmap`, `.mmap` | 1 + 1 | 2,253,001 each | P1-06 |
| `.3DB` | 9 | 472,369 | P1-07 (`vehicles/`) |
| `.3D` | 1 | 4,481,880 | P1-08 (`Geometry.3D`) |
| (none) `ShapeData` | 1 | see tsv | P1-09 |
| (none) `Level_01..99` | 99 | see tsv | P1-10 |
| (none) `lbl`, `BeachheadIn`, `BeachheadOut` | 3 | small | P1-11 |
| `.ini`, `.inf`, `.tag`, `.lid`, `.txt`, `.url`, `.bin`, `.dat` (`lang.dat`, `os.dat`, `FINDER.DAT`), `.ews` | 2+1+1+1+2+1+1+3+1 | small | P1-11 (`EULA.txt`, `.url`, `.lid`: ignore, no gameplay content; `bh2.ews` is a PE, also P1-14) |
| `sonidos.dat` | 1 | see tsv | P1-13 (lives in `Fichas/sfx/`) |
| `.wav` | 31 | 1,113,486 | P1-12 |
| `.xm` | 2 | 3,144,872 | P1-12 |
| `.exe` | 8 | 55,876,789 | P1-14 (`BH2.exe`, `BH2002.exe`, ...); installer ones: ignore: installer |
| `.dll` | 5 | 2,354,448 | P1-14 (`_Setup.dll`, DirectX/*: ignore: installer/DirectX) |
| `.cab`, `.hdr`, `.ins`, `.ex_` | 7+3+1+1 | 25.6 MB cabs | P1-03 (InstallShield payload) |

Note: `sonidos.dat` is counted in the `.dat` row of the TSV (4 `.dat` files total: `lang.dat`, `os.dat`, `Fichas/saveload/FINDER.DAT`, `Fichas/sfx/sonidos.dat`); the table above lists the 3 small ones in P1-11 and `sonidos.dat` separately.
`ShapeData` has no extension and lives in `BH2Game/`; the 103 extensionless files = 99 levels + `ShapeData`, `BeachheadIn`, `BeachheadOut`, `lbl`.
The extensionless `menu1/2/3/load` TEXMENU files named in the card do not exist on this ISO (all TEXMENU files carry extensions).
