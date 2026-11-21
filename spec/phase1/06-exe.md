# Executable cards (REA / Ghidra, see `.claude/skills/reverse-engineer-anything`)

## P1-14 Exe triage  (E)
- Goal: high-level facts for every PE on the disc that matters.
- Inputs: `BH2Game/BH2.exe` (main), `BH2002.exe` (launcher), `Autorun.exe`.
- Do: REA import into a Ghidra project at `out/re/ghidra/`; record PE headers, compiler/linker, packer (if any), sections, imports by DLL (DirectDraw/Direct3D version, DirectSound, DirectInput, WinMM, ...), every file-name string and format-like string (e.g. "%s%02d" for Level_NN), registry keys, command-line switches.
- Output: `spec/re/exe-overview.md` (facts per exe, own words); raw dumps in `out/re/P1-14/`.
- Acceptance: DirectX version and every asset file name referenced by BH2.exe listed; launcher behaviour summarised in <= 10 lines.

## P1-15 BH2.exe subsystem map  (E)
- Goal: a map of the game binary that later cards can target by address.
- Inputs: Ghidra project from P1-14, `spec/re/fmt-*.md` so far.
- Do: find WinMain, main loop, frame timing; loader function for each asset type (via file-name string xrefs); renderer setup; input polling; sound calls; level loading; menu/state machine; save/load; score table. Name functions in the Ghidra project (stays in `out/`).
- Output: `spec/re/exe-map.md`: table subsystem -> function address(es) -> one-line description in own words -> spec doc that covers it. Plus a list of follow-up deep-dive cards (title, address, question) for Phase 1.5/2.
- Acceptance: every asset format in `spec/re/inventory.md` has a loader address; main loop and game state machine identified; follow-up card list exists.

## P1-16 Gameplay and behaviour notes  (E, goldfish per sub-question `||`)
- Goal: rules of play in our own words with numbers.
- Inputs: P1-15 map, `fmt-level.md`, `README.TXT` facts.
- Do: per subsystem (turret aim limits + speed, each weapon: rate/damage/ammo/reload; each enemy: HP, speed, behaviour, score; waves/difficulty; prizes; damage to player; win/lose), read the code region and write behaviour as plain-language rules + constants.
- Output: `spec/re/behaviour-<area>.md` (weapons, enemies, scoring, player, level-flow). Each rule has a confidence tag (`static-only` until Wine check, ADR-0008).
- Acceptance: each file lists all units/weapons named in assets; no decompiled code pasted.

## P1-17 Menu flow  (E)
- Goal: screen graph of the front-end.
- Inputs: P1-05 catalogue, P1-15 menu/state machine.
- Do: map states, transitions, buttons and their hit rectangles, which TGA tiles each screen uses, options and where they are stored.
- Output: `spec/re/menu-flow.md` (state list + transition table; optional mermaid diagram).
- Acceptance: every TGA in `Fichas/` is assigned to a screen or marked unused.
