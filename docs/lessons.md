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

## L5 - test bypassed the outer filter (`targetable()`) (2026-11-25)
- **What:** `FX-38` / `FX-32` shipped with `GK_BOMBER` excluded from `targetable()` and `GU_WRECK` exposed to `missile_hit()`, while `test_damage_matrix()` called `projectile_hit()` directly and hid both bugs.
- **Caught:** `verifier` on `FX-32` and `FX-38`.
- **Prevention:** simulation tests must step `game_step()` / `update_projectiles()` end-to-end instead of calling internal hit helpers directly.

## L6 - wrong sign / dead initialization in steering & smoothing (2026-11-25)
- **What:** `FX-32` inverted `(fx*dz - fz*dx)` avoidance sign, `FX-36` damped uninitialized `s->vel = 0`, and `FX-37` initialized `float turn = e->f[3]` before `0.08/0.92` smoothing so timed turns froze at `0.08 * target`.
- **Caught:** `verifier` on `FX-32`, `FX-36`, `FX-37`.
- **Prevention:** every steering/smoothing/damping change needs a multi-tick trajectory test asserting sign, non-zero initial state, and convergence.

## L7 - shared `destroy()` / `bare` flag conflated instant-kill vs crash-dive (2026-11-25)
- **What:** `destroy()` emitted `ExplodeV` + `ExFar` unconditionally (except `GK_CH53`), suppressing `CH53` instant-shatter audio while firing ground-impact FX in mid-air on `GU_DEAD_FALL`; `bare` hid `C130` props on `HP <= 0` crash and skipped Tank turret blow-off.
- **Caught:** `verifier` on `FX-33`, `FX-34`, `FX-38`, `FX-40`, `FX-41`.
- **Prevention:** gate `destroy()` effects by `instant` vs `GU_DEAD_FALL` and assert event types (`EV_FX_EXPLOSION`, `EV_SND_EXFAR`, `EV_FX_DEBRIS`) in `game_sim`.

## L8 - hijacked existing global (`shake`) or parity (`missiles & 1`) instead of real state (2026-11-25)
- **What:** `FX-43` set `g->shake = 2.0f` on cannon fire (yaw camera shake) instead of barrel recoil, used `g->missiles & 1` (broken under `cheat_ammo`), and reused MG brass slots `0x1D..0x22` for Pistol.
- **Caught:** `verifier` on `FX-43`.
- **Prevention:** verify state isolation (`shake == 0` after cannon fire, `cheat_ammo` rail alternation, `0x23..0x24` pistol slots) in tests.

## L9 - lockstep probe modified `out/wine/game` without `--recopy` (2026-11-25)
- **What:** `tools/trace/report.mjs` overwrote `out/wine/game/BH2Game/Level_95..99` in place while `run.mjs` skipped recopying `out/trace/game-copy/`, so `BH2.exe` ran shipped levels while `ours` ran synthetic scenarios.
- **Caught:** final `verifier` (`V2-01`).
- **Prevention:** never write scenarios to `out/wine/game/`; write only to `out/trace/game-copy/` (or pass `--recopy`) and verify both sides' level headers match.

## L10 - vacuous play-test assertions (`s0.yaw === s1.yaw` on `undefined`) (2026-11-25)
- **What:** `tests/play/fx-fixes.test.mjs` checked `s1.yaw === s0.yaw` when `state` nests `yaw` under `player.yaw`, and asserted `ev.snd_cannon > 0` instead of `fx_debris`/`snd_exfar`.
- **Caught:** final `verifier` (`V2-03`).
- **Prevention:** always check `assert.equal(typeof s0.player.yaw, 'number')` before comparing fields, and verify every test fails when its fix is reverted.

## L11 - shared gun-shell pool (`0x476E00`) & non-vacuous bin/tick assertions (2026-11-25)
- **What:** `GK_PSHELL` and `GK_ESHELL` share `BH2.exe` pool `0x476E00` (same flight/hit/terrain-audio code), so gating terrain explosion sound on `k == GK_PSHELL` alone omitted `GK_ESHELL`; also `g->tick` increments at the end of `game_step()`, and asserting only `!EV_SND_EXMUFFLE` at `Z=500` passed vacuously because `explode_snd` emits `EV_SND_EXCLOSE` at `Z=500`.
- **Caught:** final `verifier` (`V5-01`, `V5-02`).
- **Prevention:** match shared original pools symmetrically (`GK_PSHELL || GK_ESHELL`), set `g->tick` directly to the tested value before `game_step()`, and assert all negative sound/explosion variants across `ExClose`/`ExFar`/`ExMuffle` bins.
