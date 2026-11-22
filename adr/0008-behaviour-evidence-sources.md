# 0008. Sources of evidence for game behaviour
- Status: accepted
- Date: 2026-11-22
## Context
File formats can be derived statically, but gameplay feel (timings, AI, difficulty curve, UI flow) is easier to confirm by watching the original run.
## Decision
Primary: static analysis of `BH2.exe` with REA/Ghidra plus the data files. Secondary (needs user consent to install Wine via `flake.nix`): run the original under Wine to observe behaviour and capture reference screenshots/audio into `out/ref/`. Until approved, behaviour specs mark unobserved items `confidence: static-only`.
## Consequences
Fidelity checks in Phase 8 depend on the Wine decision; open question tracked in `out/session/STATE.md`.

## Update 2026-11-22
User approved Wine in `flake.nix` (`wineWow64Packages.stable`, project-local only). Reference captures go to `out/ref/` (ignored); use a throwaway WINEPREFIX under `out/wine/`.
