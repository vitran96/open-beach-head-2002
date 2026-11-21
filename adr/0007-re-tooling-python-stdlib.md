# 0007. RE probe/preview scripts: Python 3 stdlib only
- Status: accepted
- Date: 2026-11-22
## Context
Format analysis needs quick probes (hex views, histograms, image/heightmap previews). Installing tools needs user approval.
## Decision
Probe and preview scripts live in `scripts/re/*.py`, use only the Python 3 standard library (host `python3`, PNG written via `zlib`+`struct`), read from `out/assets/`, write only under `out/re/`. Run with `python3 -I`. Binary analysis uses REA/Ghidra from `flake.nix`. Anything else (Wine, image libs) needs a new ADR and user consent.
## Consequences
No new dependencies; scripts are small and disposable; not part of the shipped game.
