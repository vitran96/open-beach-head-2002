# 0014. Original behaviour by default; comfort options and deliberate deviations
- Status: proposed (maintainer to confirm, see `spec/IMPLEMENTATION-PLAN.md` "Decisions")
- Date: 2026-11-23
## Context
The REA pass and the recording (ADR-0012) contradicted several playtest requests: soldiers walk 8x faster than requested, ground units have no distance clamp, the muzzle flash is about 3x bigger than the requested fallback, and Esc in the original ends the run at once while our build opens a Resume/Quit dialog (which, through a bug, made Esc look dead). The maintainer may still find the original harder than wanted.
## Decision
- Every gameplay and presentation rule defaults to the original's value. A request the original contradicts is rewritten to the original and marked `CHANGED BY ORIGINAL` in the spec.
- Where the original is harder than the maintainer wants, an **optional comfort setting** may exist: `[COMFORT]` keys in our `obh.ini`, no menu row, default = original, documented as SPEC IDs (first set: SPEC-GAME-070..072 in `spec/game/playtest-fixes.md`). A comfort key never changes anything at its default.
- **Esc** follows the original: it ends the run immediately (end state 1, no score) at any time. Our pause dialog is removed; `P` is the pause (no text, as in the original).
- Deliberate deviations kept (not fidelity bugs): one process instead of launcher + menu + game; letter keys work regardless of Caps Lock/Shift; no start-up yaw drift (SPEC-GAME-040); our END screen after level 99 until the front-end's behaviour there is known.
## Consequences
- Fidelity checks run at the defaults only. Comfort keys need one unit test each.
- If the maintainer wants the pause dialog back it returns behind `P` or a comfort key, never on Esc.
