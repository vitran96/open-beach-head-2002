# 0007. Support scripts: Node.js ES modules (.mjs), built-ins only
- Status: accepted (amended 2026-11-22: Python stdlib -> Node, user instruction)
- Date: 2026-11-22
## Context
Format analysis needs quick probes (hex views, histograms, image/heightmap previews), and the project needs build/extract/statusline helpers. Installing tools needs user approval. Node 26 is already pinned in `mise.toml` (for REA), so it is available without anything extra.
## Decision
All support scripts are Node ES modules saved as `.mjs`, using only Node built-ins (`node:fs`, `node:zlib`, `node:child_process`, ...), no npm packages. Run with `node scripts/x.mjs`; no `.sh`/`.py` wrappers. Probe scripts live in `scripts/re/*.mjs` (shared helpers in `scripts/re/util.mjs`: PNG via `node:zlib`, `%g` formatting), read from `out/assets/`, write only under `out/re/`. Binary analysis uses REA/Ghidra from `flake.nix`. Anything else (Wine, image libs) needs a new ADR and user consent.
This supersedes the original decision (Python 3 stdlib scripts in `scripts/re/*.py`, run with `python3 -I`). The scripts were ported 1:1 and verified output-identical (PNG pixels identical; compressed bytes may differ).
## Consequences
No new dependencies and a single scripting runtime; scripts are small and disposable; not part of the shipped game.
