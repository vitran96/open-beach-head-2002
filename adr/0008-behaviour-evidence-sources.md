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

## Update 2026-11-22 (b): Wine abandoned by user
Wine 11 (nix wow64) starts BH2.exe but wined3d cannot create a GL context: the nix-built Wine cannot see the Fedora Mesa drivers (EGL vendor lookup fails, Vulkan enumeration returns an error), then the game faults on the missing D3D7 device. Mixing host libs via LD_LIBRARY_PATH hits glibc version clashes. The user decided to stop; fidelity work is static-only (REA). No reference captures exist; items stay `confidence: static-only`/`guess`.

## Update 2026-11-22 (later)
Wine under nix failed (wined3d got no GL context: nix Wine cannot see Fedora's Mesa; host libs clash with nix glibc). User decision: skip for now, **retry Wine later** (ideas: Fedora-packaged Wine against host Mesa; `winecfg -v winxp`; a DirectDraw wrapper would need user consent; or captures from a real XP machine). Until then items stay `static-only`.
