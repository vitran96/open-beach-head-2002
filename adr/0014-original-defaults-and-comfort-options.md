# 0014. Original behaviour by default; comfort options and deliberate deviations
- Status: accepted (maintainer, 2026-11-23)
- Date: 2026-11-23
## Context
The REA pass and the recording (ADR-0012) contradicted several playtest requests: soldiers walk 8x faster than requested, ground units have no distance clamp, the muzzle flash is about 3x bigger than the requested fallback, and Esc in the original ends the run at once while our build opens a Resume/Quit dialog (which, through a bug, made Esc look dead). The maintainer may still find the original harder than wanted.
## Decision
- Every gameplay and presentation rule defaults to the original's value. A request the original contradicts is rewritten to the original and marked `CHANGED BY ORIGINAL` in the spec.
- Where the original is harder than the maintainer wants, an **optional comfort setting** may exist: `[COMFORT]` keys in our `obh.ini`, no menu row, default = original, documented as SPEC IDs (first set: SPEC-GAME-070..072 in `spec/game/playtest-fixes.md`). A comfort key never changes anything at its default.
- **Esc** follows the original: it ends the run immediately (end state 1, no score) at any time. Our pause dialog is removed; `P` is the pause (no text, as in the original).
- Deliberate deviations kept (not fidelity bugs): one process instead of launcher + menu + game; ~~letter keys work regardless of Caps Lock/Shift~~ (superseded 2026-11-30 by Amendment below: letter keys match the original lower-case-only rule, SPEC-GAME-046, RUL-17); no start-up yaw drift (SPEC-GAME-040); no END screen of our own after level 99: follow the original, which replays levels 91-99 (maintainer decision 2026-11-23).
## Consequences
- Fidelity checks run at the defaults only. Comfort keys need one unit test each.
- If the maintainer wants the pause dialog back it returns behind `P` or a comfort key, never on Esc.
## Amendment 2026-11-23 (planner, playtest v0.5)
- Grenade visibility (KNOWN-GAPS 31) is handled as fidelity first: the original throws far more grenades than ours (25 % of settled soldiers are permanent grenadiers, SPEC-GAME-085) and draws them face-on (SPEC-ENGINE-076). **No comfort key is added now.** If, after FX-20 and FX-26, the maintainer still finds grenades hard to see, the only allowed deviation is a `[COMFORT]` key `GrenadeScale` (percent 100..300, default 100, scales the drawn quad only, never the hit radius), to be specified then as SPEC-GAME-073 with one unit test.
- The soldiers' sideways strafes and runs (SPEC-GAME-084) and permanent roles are original behaviour, not deviations; `SoldierSpeed` (SPEC-GAME-070) scales walk, strafe and run alike.

## Amendment 2026-11-30 (maintainer decision, RUL-17)
- **Lower-case letter keys match the original (`SPEC-GAME-046`, `RUL-17`):** the 2026-11-23 deliberate deviation is reversed (maintainer decision 2026-11-30). Gameplay letter actions (`a`, `b`, `f`, `g`, `i`, `m`, `p`, `r`, `s`) act only on lower-case (Shift or Caps Lock alone yields upper-case and does nothing; `Caps Lock + Shift` together yields lower-case as `TranslateMessage` -> `WM_CHAR` does in `BH2.exe @ 0x40137a..0x4013ed`, `0x40216b..0x4021c3`). Non-letter keys (`Esc`, `Space`, `1`, `2`, `=`), control-channel `key` names (`P`, `ESCAPE`, etc., injected without Shift/Caps Lock), and front-end text entry (`in_char()`) stay unchanged.
