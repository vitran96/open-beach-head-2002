# RE findings (`spec/re/`)

Committed, human-written descriptions of what we learned from the original game. Rules from ADR-0002 and ADR-0005.

## Allowed here
- File layouts as field tables: `offset | size | type | name | meaning | confidence`.
- Behaviour as plain-language rules or short pseudocode **we wrote** from understanding, not translated line by line.
- Constants needed for interop or fidelity (magic numbers, record sizes, speeds, damage values), each with evidence.
- Evidence pointers: `BH2.exe @ 0x00401234` (function address), `Geometry.3D +0x1F0` (file offset), probe script name.
- Open questions, as a list at the end of each file.

## Not allowed here (keep in `out/re/`)
- Decompiler/disassembler output, hex dumps longer than a 16-byte example, string dumps.
- Asset content: images, audio, models, whole level files, long copied text from the game.
- Ghidra projects, converted previews, scratch notes.

## File naming
- `fmt-<format>.md` : one file format (e.g. `fmt-t24.md`, `fmt-3db.md`).
- `exe-overview.md`, `exe-map.md` : binary facts and the subsystem/address map.
- `behaviour-<area>.md` : gameplay rules (weapons, enemies, scoring, player, level-flow).
- `menu-flow.md`, `install-layout.md`, `inventory.md`, `fmt-misc.md`.

## Header of every file
```
# <title>
- Card: P1-NN   - Author tier: elephant|goldfish   - Date: YYYY-MM-DD
- Sources: <files / exe addresses / scripts>
- Status: draft | reviewed (planner)
```

## Confidence tags
`confirmed` (verified by conversion/round-trip or code reading + data agreeing) · `likely` (one source of evidence) · `guess` (hypothesis) · `static-only` (behaviour from code, not yet observed running; ADR-0008).

## From finding to code
`spec/re/*` (what the original does) -> `spec/<area>/*.md` (what we must implement, `SPEC-<AREA>-NNN` + acceptance check) -> task card -> code. Implementers read `spec/`, never `out/re/`.
