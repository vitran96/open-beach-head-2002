# Lessons (mistakes caught, and what prevents them)
Append-only log, newest last. Entry: **what went wrong** / **how it was caught** / **prevention** (prefer a mechanical check). Read at session start (CLAUDE.md). Keep entries to three lines.

## L1 - enum changed, parallel table not (2026-11-25)
- **What:** FX-33 inserted `EV_FX_SPARK` into `GameEventType` (`include/obh/game.h`); the name table `EVNAME` in `src/ctl.c` was not extended, so later events were reported under wrong names and the play test for the LEVEL COMPLETE banner failed.
- **Caught:** `tests/play/` run by the reviewer; ctest was green and the summary said "all green".
- **Prevention:** `scripts/check-event-names.mjs` (ctest `event_names`) compares enum and table. When adding an enum value, grep for every table indexed by it.

## L2 - "green" claimed from ctest only (2026-11-25)
- **What:** a finished card reported `ctest 17/17` while 1 of 36 play tests failed.
- **Caught:** reviewer re-ran `node --test --test-concurrency=1 tests/play/`.
- **Prevention:** CLAUDE.md rule: report ctest AND play tests before saying done; the verifier re-runs both.

## L3 - inference written as "confirmed" (2026-11-25)
- **What:** `spec/analysis/trace-weapons.md` is marked confirmed, but two conclusions are inferences (video AMMO steps = "capture artefact"; jet smoke = "player missiles" with no missile in the trace). Muzzle flash trace (4 ticks) vs port (5 ticks) left unexplained.
- **Caught:** reviewer read the claim against the trace it cites.
- **Prevention:** tag a conclusion `confirmed` only if a trace/disassembly shows it directly; otherwise `likely` and name the missing experiment.

## L4 - fix cards without tests (2026-11-25)
- **What:** 14 FX cards (~970 changed lines) landed with one 2-line test edit, so regressions depend on luck.
- **Caught:** reviewer diffstat.
- **Prevention:** each FX card names its verifying test in the roadmap row and the commit adds it (ctest or `tests/play/`); the verifier checks it.
