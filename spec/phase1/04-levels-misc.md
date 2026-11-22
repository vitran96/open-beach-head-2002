# Level and misc cards

## P1-10 `Level_NN` files  (E)
- Goal: grammar/layout of the 99 level files and what they control.
- Inputs: `BH2Game/Level_01..Level_99`.
- Do: check text vs binary (`file`, byte histogram). If text: derive the grammar (keywords, fields, units), list all keywords with counts across 99 files. If binary: find record size, tabulate fields across levels to see which grow with level number (difficulty). Goldfish `||`: "diff Level_01 against Level_NN, list changed lines/offsets" for 10 sample levels.
- Output: `spec/re/fmt-level.md` (grammar/record table, meaning per field, ranges seen); `out/re/P1-10/levels.tsv` (one row per level, parsed fields).
- Acceptance: a parser script `scripts/re/level_parse.mjs` parses all 99 files with no unknown token/byte left; doc does not reproduce whole level files, only the format and value ranges.

## P1-11 Small config/text files  (G, one goldfish per file, all `||`)
- Goal: describe each small file's purpose and format.
- Inputs (one per goldfish): `BH2002.ini`, `BH2Game/BeachheadIn`, `BH2Game/BeachheadOut`, `DATA.TAG`, `SETUP.INI`, `lang.dat`, `os.dat`, `layout.bin`, `bh2.ews`, `Fichas/saveload/FINDER.DAT`, `autorun.inf`, `Visit`, `lbl`, `README.TXT` (gameplay/controls facts only, in own words).
- Do: `file`, hex/strings view; say text or binary, key/value names, which program reads it (guess from name + P1-14 strings).
- Output: one section per file appended to `spec/re/fmt-misc.md` (format: `## <file>` / purpose / format / relevant to reimplementation yes/no / confidence).
- Acceptance: section exists for the assigned file; no more than 5 short quoted values per file; "relevant" field filled.
