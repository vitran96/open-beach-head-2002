# 0012. Fidelity to the original first; resolution work deferred
- Status: accepted
- Date: 2026-11-23
## Context
The maintainer reprioritised: the port must match the original as closely as possible before any enhancement. A 205 s recording of the original running under Wine now exists (`out/ref/rec-2026-11-22T17-36-09-144Z/`, ignored), and REA can read `BH2.exe` and `bh2.ews`. ADR-0011 (native-resolution 3D, 4:3 canvas upscale) is an enhancement, and its widescreen default changes what the player sees.
## Decision
- New **Phase F (fidelity)** runs ahead of everything else: compare original vs ours exhaustively (`spec/analysis/`), settle every behaviour guess by REA or by the recording, rank gaps by severity (`spec/KNOWN-GAPS.md`), then fix them.
- **Source precedence** when sources disagree: (1) the recording of the original and (2) REA reading of the original code/data (equal, highest; if they disagree, investigate before choosing), (3) the maintainer's playtest experience and requests in `spec/game/playtest-fixes.md` (confirmed by the maintainer 2026-11-23), (4) our own guesses. A playtest request that contradicts the original is rewritten to the original's behaviour and flagged to the maintainer (its own header already says "where the original disagrees, amend").
- ADR-0011 and `spec/engine/resolution*.md` (R-01..R-08) were deferred until Phase F exited; released by the maintainer after v0.3 (WP7). The window stays 800x600 by default (the original size).
- Dev tooling that makes the comparison cheaper (cheat menu, control channel, ADR-0013) is part of Phase F.
## Consequences
- Some maintainer playtest items may change meaning after the REA pass (e.g. SPEC-GAME-057 stop distance, SPEC-GAME-060 APC gun immunity); the maintainer is told before code changes.
- Widescreen/4K users wait; the original 4:3 look is the only target for now.
