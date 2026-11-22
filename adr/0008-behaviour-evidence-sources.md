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

## Update 2026-11-22 (c): Wine GL works with host Mesa
Round 3 found that the nix Wine renders OpenGL when launched as `LD_LIBRARY_PATH=/usr/lib64 wine ...` (no glibc clash seen; our MinGW `obh.exe` creates a GL 3.3 context and renders a full frame, see ADR-0010). The original `BH2.exe` (D3D7 via wined3d) was started the same way from `out/assets/BH2Game`: it ran for 25 s with no Wine `err:` lines; whether it actually drew was not inspected (no screen capture was taken). Next step for the planner: capture frames (e.g. `WINEDEBUG=+d3d`, or Xvfb + `xwd`) and reconsider reference captures.

## Update 2026-11-22 (d): original BH2.exe runs and is captured
With `LD_LIBRARY_PATH=/usr/lib64` set only inside the nix shell (set on the outer shell it crashes nix itself), BH2.exe draws normally: 800x600 window at the X origin, level taken from BeachheadIn line 1. `magick x:root` returns 1x1 under Xwayland; capture the window by id (`_NET_ACTIVE_WINDOW`) instead (1920x1080 image, game in the top-left 800x600). `tools/wine-ref/capture.mjs` automates it; `tools/wine-ref/run.sh.txt` is the launcher (copy to `out/wine/run.sh`, game copy in `out/wine/game`, prefix `out/wine/prefix`). No input injection tool exists on the host, so only unattended frames were taken. Findings: `spec/KNOWN-GAPS.md`.
