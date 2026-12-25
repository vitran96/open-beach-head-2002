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

## L12 - roadmap acceptance items silently dropped (`FT-31` caller name, `FT-32` FX cards) (2026-11-25)
- **What:** `out/trace/FIDELITY.md` reports only tick counts: no original rand-caller address mapped to an `exe-names.tsv` name (`FT-31`) and no FX card per first divergence (`FT-32`), while `STATE.md` lists `FT-30..32` as implemented.
- **Caught:** `verifier` lockstep review (`out/verify/review-lockstep.md`, `VL-04`, `VL-05`).
- **Prevention:** before claiming a card, copy its acceptance column verbatim into the proof and tick each item with a file/line or output that shows it.

## L13 - a reader's range check taken as the writer's spawn cap (`FX-41` mdrop) (2026-11-25)
- **What:** the pickup test `0x1D2 <= slot < 0x1D5` (`0x4161AC`) became "3-crate mdrop cap", but the writer at `0x40A131` wraps its index at `> 3` (4 slots `0x1D2..0x1D5`, oldest overwritten); the port skips drops instead.
- **Caught:** `verifier` (`out/verify/review-fx.md`, `VF-01`) by disassembling the slot writer next to the reader.
- **Prevention:** for every slot/pool rule cite both the writer (index wrap) and the reader (bounds) addresses in the dossier, and test overwrite-vs-skip behaviour.

## L14 - constants invented where the dossier gives no numbers (Cobra wobble, cannon recoil) (2026-11-25)
- **What:** `FX-37` wobble uses `sinf(tick*0.1)` with `1.0/0.3/0.5/1.5`, while `0x40E81F..0x40E98E` sums 4 global phase sines x `1/(speed+1)` x `2.0/1.5` into 5 fields; `FX-43` recoil `(cd-20)*1.5` has no spec at all.
- **Caught:** `verifier` (`VF-02`, `VF-03`) reading the cited range with `objdump`.
- **Prevention:** a dossier line without numbers and an address is not a spec; every new literal in `src/` cites a spec ID that states it.

## L15 - gap closed as DONE from a trace of the original only (2026-11-25)
- **What:** `spec/KNOWN-GAPS.md` row 22 (night / tank-heavy levels) is DONE with "Ours: verified by `bh2-probe` traces", but `n3-lvl22` / `n3-lvl24` record only `BH2.exe`; no run of the port on those levels was compared.
- **Caught:** proofreader looked for a port-side trace or test next to the cited traces (none under `out/trace/`, `FIDELITY.md` covers only apc1/tank/squad/c130/jet).
- **Prevention:** a gap row reaches DONE only with an "ours" pointer (play test, ctest or lockstep report); an original-only trace closes the RE question, not the port gap.

## L16 - corrected value not propagated to sibling docs (2026-11-25)
- **What:** the muzzle flash was corrected to 4 active ticks (`n2-burst`, `0x42220F`) in SPEC-ENGINE-040/072 and `events.c`, but `spec/re/behaviour-weapons.md:10`, `spec/re/object-weapons.md:12`, `KNOWN-GAPS.md` row 5 and `IMPLEMENTATION-PLAN.md` FX-05 still say 5.
- **Caught:** proofreader grepped every spec for the muzzle-flash duration.
- **Prevention:** when a trace overturns a number, `grep -rn` the old value across `spec/` and fix or mark every hit in the same commit.

## L17 - a new numeric state value broke tests that compare states with `<` / `>=` (2026-11-25)
- **What:** a "silent first tick" was modelled as a new state `GU_START = 97`; play tests wait with `state < 7` / `state >= 8` and exited at once, and a sim test that forced `state = 2` by hand hit the new tick.
- **Caught:** the full play suite and ctest after the change (lead, before commit).
- **Prevention:** model a one-tick marker with a field (`timer == -1`) instead of a new state number; grep `tests/` for state comparisons before adding a state; tests that force a state must also reset its markers.

## L18 - a new optional arg defaulted to a valid value (2026-11-25)
- **What:** `DevArgs` zero-initialised `slot` to 0, which is a valid slot, so the dev menu (which never sets it) could have targeted slot 0.
- **Caught:** reviewing the second caller of `DevArgs` (`dev_overlay.c`) before commit.
- **Prevention:** optional args carry an explicit `has_*` flag; every caller of a shared args struct is checked when a field is added.

## L19 - rand-roll structure copied from the port, not the original (2026-11-25)
- **What:** the port used one dice value for wander and aim and rolled dice during a wander turn; the original rolls APC2 and APC3 aim separately (`0x406E9B`, `0x406F05`), the Tank shares one roll, APC1 makes no aim roll, and no dice run in the wander-turn state. A first guess (APC1 rolls too) was caught by the lockstep rand-count row.
- **Caught:** lockstep `FIDELITY.md` rand calls per tick (apc1 t3, tank t30).
- **Prevention:** count rand calls per kind and state against the original's call sites before porting a roll; rerun lockstep after every AI change.

## L20 - a scratch game started without cleanup leaked for 9 hours (2026-11-26)
- **What:** the lead's throwaway debug test (`dbg`) started a game via `startGame` and timed out in an unfinished await without `stopGame`, leaving `obh` (pid 664767, 105 % CPU) and its `scripts/run.mjs` parent running; a reviewer later saw it and it blocked a clean "one game at a time" determinism run.
- **Caught:** lockstep reviewer (`VL-08`, `ps`), then re-checked by parent pids and the socket name `t-<pid>-dbg.sock`.
- **Prevention:** always pair `startGame` with `stopGame` in `afterEach`/`finally`, even in scratch tests; launchers now kill their child on exit/SIGINT/SIGTERM (`scripts/ctl-client.mjs`, `tools/bh2-probe/run.mjs`); check `ps -eo pid,args | grep out/build/obh` before and after test runs.

## L21 - a revert-proof test asserted a field that cannot show the bug (`FX-43` cannon shake) (2026-11-26)
- **What:** the `FX-43` play test asserted `player.yaw` unchanged after cannon fire, but the port keeps the camera shake in `g->shake` apart from `yaw`, so re-adding `g->shake = 2.0f` on cannon fire left the test green (it passed on a scratch copy with the old bug). The `aim_only` test had the same shape: it compared `timer|state` against a snapshot taken at spawn, which changes on the first tick (state 1 to 2) whatever the AI does.
- **Caught:** infra wave 1, VF-14 proof on a scratch copy of the repo with the fix reverted.
- **Prevention:** a revert proof is part of writing the test: reintroduce the bug in a scratch copy and see red before calling it done; assert the field the bug writes (`state {shake:true}` now exposes `player.shake`), and compare dynamic snapshots only after the first tick (rng movement is a better "the AI ran" signal).

## L22 - scratch build/run copies need short paths, git, and an explicit compiler (2026-11-26)
- **What:** a scratch copy of the repo under the long scratchpad path broke three ways: control sockets exceed the 107-byte `sun_path` limit (game starts, client never connects: "no control socket after 60 s"), `nix develop` refuses a path flake that contains a socket (needs `git init` + ignored `out/`), and a fresh configure inside `nix develop` picks the mingw cross `CC` (build fails on `posix.c`).
- **Caught:** infra wave 1 while proving VF-14.
- **Prevention:** put scratch repo copies at a short path (e.g. `/tmp/claude-1000/s`), `git init && git add -A` there, symlink `out/assets`, and configure with `-DCMAKE_C_COMPILER=<the gcc in the existing out/build cache>`; never `pkill -f <path>` from the same shell (it kills the shell).

## L23 - a dice-window default hid a loader difference behind a matching port (2026-11-26)
- **What:** after the jet spawn fix the lockstep jet seed 2 still diverged at t93: the scenario level has no `Aggression` line, the original keeps raw defaults (jet window `>= 500` never true), our loader keeps `3` and the AI adds 500, so the return state fires. Also `float fx, fz, dist = roll(), lat = roll()` rolls `dist` first (initializers are sequenced), which is how the bomber got the wrong order.
- **Caught:** lockstep per-tick state dump (ours state 9 vs orig state 2) and the rand-call column.
- **Prevention:** when a roll window uses a level value, test the missing-line default against the original's static value; never put two `rnd()` calls in one declaration list, use one statement per roll.

## L24 - a spec sentence covered three units, the port and its test only one (2026-11-26)
- **What:** SPEC-GAME-088 (wave 2a) says the air spawn tick runs only the shared tail, in a paragraph about jet, cobra and CH53; the original does that for all three (cobra 0x40D0B8 -> 0x40E60F, CH53 0x40F018 -> 0x41039A), but only `ai_jet` skips the state body, so the cobra still rolls its `rand>>7` cruise dice on the spawn tick. The test covered the jet only.
- **Caught:** verifier of wave 2a, reading the end of each state-1 block with objdump.
- **Prevention:** when a spec line names several kinds, grep every kind's function for the change and give each kind one assertion (or scope the sentence to the kind actually ported).

## L25 - the scratch mutation copy was stale (`rm` is aliased to a missing `safe-rm`) (2026-11-26)
- **What:** refreshing `/tmp/claude-1000/v2a` with `rm -rf src && cp -r src ...` failed ("safe-rm: command not found"), so `cp -r` nested the new tree inside the old one (`src/src`) and the first mutation pass would have run against the old sources and old tests.
- **Caught:** the error lines in the same command output; confirmed by grepping the new test symbol in the scratch tests.
- **Prevention:** refresh scratch copies with `/usr/bin/rm -rf` plus `cp -rT`, and grep a new symbol in the scratch tree before running mutations.

## L26 - invented model parts stood in for a flight model that was never read (2026-11-26)
- **What:** the port held the jet's altitude with `climb_to` and a `ground + 500` clamp, and rolled an extra `rnd & 1` for the mid-band climb target; the original has no altitude hold at all: pitch rate and target rate drive Y (states 6, 7, 8, 14, tail 0x40C1F8), the dice 300 and 400 only set the target rate. The first lockstep symptom was a small Y difference (2030 vs 2005) that looked like a terrain detail.
- **Caught:** lockstep jet seeds (Y 2005 vs 2030), then the per-tick dump of pitch and state in seed 3 (y += speed*sin(pitch) matched to 0.001).
- **Prevention:** when a lockstep diff shows a smooth quantity (Y, pitch) differing, dump the original's rates and state for those ticks before adding a patch; read every branch of a state, including the fields it does not write.

## L27 - a second mutation run started while the first still ran, then `pkill -f` killed the shell (2026-11-26)
- **What:** `( node mut3.mjs > mut3.out ) &` failed on `noclobber` but the foreground retry had already been queued, leaving two runs that rewrote the same scratch `ai.c`; the cleanup `pkill -f v2a/run.sh` matched the shell's own command line (L22) and killed it.
- **Caught:** `ps` showed two `mut3.mjs`; the shell exited 144.
- **Prevention:** one mutation run per scratch tree (start it with `run_in_background`, never both `&` and a retry); stop processes by pid from `ps`, and re-copy the sources into the scratch tree afterwards because a killed run leaves a mutated file.

## L28 - a loader default change broke a second level builder (the debug room) (2026-11-26)
- **What:** making a missing `Aggression` line mean "windows shut" changed `game_init(GAME_DEBUG_LEVEL)`, which zeroes its `ObhLevel` by hand (it has no file) and relied on the old "add the offset anyway" in the AI; the tank stop-and-aim play test never saw a brake roll.
- **Caught:** the full play suite (`ground AI rules in the debug room`); ctest and the trace were green.
- **Prevention:** when a default moves from the AI into the loader, grep for every other place that builds an `ObhLevel` (`memset(&lv`, `game_init`) and give it the value explicitly; run the play suite, not only ctest.

## L29 - the port's order of state body and tail differed from the original, which showed as a constant one-tick lag (2026-11-26)
- **What:** after the D1/D6 fixes the lockstep still diverged on a tiny yaw step (apc1 seed 2 t69, tank seed 1 t29): ours turned one tick after the original on every wander roll, and the first turn tick was 3.7 % too strong. Cause: the original runs the state body, then the shared tail, so a new target drives the same tick's tail and the tail's yaw uses the speed from before this tick's acceleration; ours ran steering and tail first and the dice after, with the new speed.
- **Caught:** a per-tick dump of orig vs ours around the first yaw difference (the whole yaw curve of ours equalled the original's one tick earlier), then reading the tail 0x407CEF..0x407E50.
- **Prevention:** when a smooth quantity is shifted by exactly one tick, compare the order of "decide" and "integrate" in both sides and which value (speed, position) each reads before changing anything else; test the tick on which a decision is rolled, not only the ticks after it.

## L30 - our state numbers read as the original's state numbers (2026-11-26)
- **What:** the lockstep dump printed `st 6` for ours (our `APC_STOPPING`) and I read the dossier's "state 6" (the original's wander turn) into it, so for some minutes I explained a halt that only the port made; the original was in a wander turn at that moment (state 6, countdown 17, rate -5.5) and runs none of the state-3 tests then.
- **Caught:** dumping the original's state-table fields (`state`, `countdown`, `rate`) for the same ticks instead of inferring them from positions.
- **Prevention:** never compare numbers from the two sides without saying whose numbering it is; before explaining a divergence print the original's own state fields (`decodeSlot(...).state`) for those ticks.

## L31 - a fidelity fix lowered a crude bot's win rate and the test assertion, not the code, was the thing to adjust (2026-11-26)
- **What:** removing APC homing (D6, confirmed by 300 matching lockstep ticks) made the level-1 bot test (`wins >= 1` of 5 seeds) fail: APCs now park at long range where the bot misses, win rate 17/20 -> 5/20. I first tried temporary edits in the working tree to bisect, which the permission layer refused and which the rules forbid anyway.
- **Caught:** `test_bot_level1` in ctest; bisected on short-path scratch copies with 20 seeds (`apc` revert gave 15/20, `align` and `c130` did not move it).
- **Prevention:** bisect behaviour changes in a scratch copy (L22), measure over 20 seeds not 5, and when the original-faithful behaviour is proven by lockstep adjust the statistical test only as far as needed and say so in the test comment. Update: the first widening to 12 seeds was not needed once the final code was in (the bot wins seeds 1 and 3 of the first 5), so `test_bot_level1` is back to 5 seeds; re-check a widened test when the code settles.

## L32 - a ported state body matched the traced branches but not the untraced guards (2026-11-26)
- **What:** wave 2b rewrote the APC state-3 body and the C130 drop states from the binary, and the lockstep went to 300/300, but three guards the scenarios never reach were left out or misstated: the aim roll is skipped on a tick that just rolled a wander turn (`cmp state,6` at 0x406E86 / 0x406EE1), the aim roll covers every slot below 0x51 (APC1 too, 0x406E8F), and each C130 arming copies the level's h/a/p/m stock into the working stock again (0x4098A7..0x4098F5), so every pass refills the crates.
- **Caught:** the wave 2b verifier re-reading 0x406B76..0x406F4A and 0x409809..0x4099EE with `objdump`; mutation of the scratch copy showed no test distinguishes these paths.
- **Prevention:** when porting a state body, list every compare/jump in it (state, slot range, flags, copies) and map each to a line of ours or to a KNOWN-GAPS row; a lockstep match covers only the branches the scenario takes, so add a unit test per guard that the scenario does not reach.

## L33 - a mutation that survives may be equivalent because of the if/else chain, and a state change can break an unrelated old test (2026-11-26)
- **What:** fixing V1..V8 I mutated the APC1 aim-roll guard and it survived: APC1 fell through the else-if chain into the APC3 branch, which rolls too, so the mutant changed nothing. Separately, the arming refill (V3) zeroed the stock of `test_fx41_c130_mdrop_cap`, which armed the plane implicitly by leaving `i[0] = 0`.
- **Caught:** the mutation run (survivor), ctest (`game_sim`).
- **Prevention:** when a mutant survives, read the surrounding chain before declaring the test weak and mutate every link; when a state transition gains a side effect, grep the tests that sit in the state before the transition and set them to the state they mean.

## L34 - a plan asked new lockstep scenarios to reach states behind a dice window the scenario keeps shut (2026-11-26)
- **What:** PLAN-WAVE3 T1-c asked `jet-long`, `tank-long` and `apc2` to reach jet 12/13, stop-and-aim and APC aim rolls, with "lengthen or reseed" as the fallback. The scenario template has no `Aggression` line, so the original keeps the .data defaults 1,3,3,3 (0x43b060..0x43b06c). The offsets are added only by the parse branch (0x429e97), so the jet's state-9 window `[500, 3]` and the tank and APC windows `[320, 1]` never open. Plan 4 A9 had already asked for the line and was dropped.
- **Caught:** a proofreader pass on the plan, which read the window compare (0x43b064 / 0x43b060) and the .data bytes.
- **Prevention:** before a scenario card names a target state, trace the entry path to that state and list every level value it compares with; check that the scenario text sets each one (an `Aggression` line), and carry open items of the previous plan into the new one.

## L35 - a play-test card assumed behaviour the port does not have (flare light mask) (2026-11-26)
- **What:** PLAN-WAVE3 S4-a planned a test-only card: lit vs unlit at the class ranges 5288/5670/6270. But ours lights each pixel with a `1 - d/5000` falloff (`src/engine/gfx.c:216`) and has no per-class mask (SPEC-ENGINE-074 still calls it open). The test would be red, or would measure the shader instead.
- **Caught:** a proofreader pass that grepped `src/` for the mask before accepting "no new code needed".
- **Prevention:** before planning a test for a rule, grep `src/` for the code that does the rule and cite file:line in the card; if there is none, the card needs a spec item and a code step.

## L36 - "the tail makes no rand calls" was proven on a partial range (cobra spawn tick) (2026-11-27)
- **What:** wave 2 and the plan proofread (PW3-08) closed KNOWN-GAPS 64 with "cobra spawn-tick tail makes no rand calls", reading 0x40E60F..0x40E9A0. The cobra tail does not end there: the wobble block is followed by the move and the turn-back check (0x40EB99..0x40EC92), which rolls three times on the spawn tick (state 2 beyond 20000). The claim, a test and SPEC-GAME-088 carried the error.
- **Caught:** R1 read the cobra function to the jump back to the loop (0x40EC92) while answering "does the cobra have state 3"; the nearby `[state] = 3` write was not in the cobra bodies.
- **Prevention:** a "no calls in X" claim is proven only by counting `call 0x430230` between the entry and the unconditional jump back to the loop head (`jmp 0x40CD83` here), not between a name and the last address already read; the range and the count go into the spec (`derived-2026-11-27.md` D12 row 10).

## L37 - a "what the port must change" list was written from the original only, not diffed against `src/` (R1 D8.6/D9.4) (2026-11-27)
- **What:** R1 derived jet states 9..14 and the CH53 approach correctly from the bytes, but its S1 lists asked to fix what ours already does (J_FIRE already runs on the state-9 timer; the `i[0] = 1` is at `ai.c:561`, the 14 -> 7 hand-over) and left out live differences: ours makes no rand call on the state-9 aligning tick (0x40B7D9, `ai.c:536`), steers state 9 with a per-tick sign instead of the held `tturn` and the `err/16` rate, and rolls the CH53 goal with 4 rolls per try and 32 tries (`ai.c:678`) where the original rolls 2 per try with no limit (0x40F02B..0x40F201).
- **Caught:** proofreader pass that read `src/game/ai.c` next to each derived state and counted `rnd(g)` per state against `call 0x430230`.
- **Prevention:** every "S1 must change" bullet cites the `src/` file:line it changes, and the list is built by walking each derived state side by side with our code (rand calls per state on both sides, every field write), not by restating the derivation.

## L38 - a spec correction fixed one clause and left the next clause contradicting it (SPEC-GAME-088) (2026-11-27)
- **What:** R1 added "the cobra tail makes three rolls on the spawn tick" to SPEC-GAME-088 but kept "so the cobra's cruise dice ... start on the next tick" (wrong: the cobra is in state 3 after that tick) and "up to 32 tries of 4 rolls" for the CH53 goal, which R1's own D9.1 contradicts.
- **Caught:** proofreader re-read the whole corrected item against `derived-2026-11-27.md` D9.1/D10.
- **Prevention:** when superseding part of a spec item, re-read the entire item (and the tests it names) against the new derivation and mark or fix every clause that depends on the changed fact.

## L40 - a gap was written down as "a frame difference" before the frame was applied (2026-11-26)
- **What:** KNOWN-GAPS 68 and PLAN-WAVE3 T1-a said the squad position difference at the first drop tick (208/273/225/299/239) was only the original storing a hanging paratrooper carrier-local; a frame-aware compare would then give "a real next divergence". With the carrier matrix applied (orig world = carrier slot 0x126 position + M * (0,-300,0)) the first drop tick still differs: the original's carrier is a separate falling slot that stays at the plane's pre-move XZ and swings in pitch, ours hangs the trooper under the post-move plane and drifts with it (seed 1: about 42 units per tick in X, 2600 units after 62 ticks).
- **Caught:** T1-a built the compare and dumped orig world, orig render position (step lengths 12.9 = 12.9) and ours side by side before accepting the premise.
- **Prevention:** a gap explained by a coordinate frame is only a frame difference after the transform is implemented and the remaining error is printed; check a frame model with an invariant (step length of the render position) before using it.

## L41 - a zero-filled synthetic trace slot is a valid parent (2026-11-26)
- **What:** the first test fixture for the frame-aware diff left `parent` at 0, which is slot 0, so every tank in the fixture looked parented and all old diff tests went red (the real trace uses -1).
- **Caught:** `node --test tools/trace/` right after the change (11 of 22 red).
- **Prevention:** fixtures write the "none" value (-1) explicitly for every index-like field (same shape as L18); decoding helpers treat only `>= 0` as a link.

## L87 - a planned colour test sat on a mask whose radius equals the model extent, so both sides of the line look the same (2026-11-28)
- **What:** PLAN-WAVE3 S4-a (after the L35 fix) asked for "lit at 5000 + R - 10, not lit at + 10, colours differ, per class". R2-d read the mask and the meshes: R (288 tank ... 1270 C130) is about the model's horizontal half extent, so at 5000 + R +- 10 the nearest vertex is already 5000 or more from the flare and the per-vertex term (`1 - d/5000`) is zero on both sides. Only the C130 (wing tips up to 410 inside the cutoff, horizontal measure; an earlier 483 mixed in the 3D distance) and objects outside the mask tables differ visibly.
- **Caught:** R2-d compared the radius constants with the farthest vertex of each exported Geometry.3D mesh instead of accepting "the mask is a lit/unlit switch".
- **Prevention:** before planning a visual test for a gate, compute whether the gated quantity is already zero at the gate (here: vertex term at the object-origin distance); put that number in the spec (`derived-2026-11-28.md` D13.4) and test the pure function plus the one case where the two models differ.

## L88 - a state table does not list every state: tail-only states and a second pass hid the avoidance logic (2026-11-28)
- **What:** the tank table has 12 entries and the APC table 19, so "tank orig 0xC" and "APC orig 0x11" are not in any body; they are written by two separate passes after the unit loops (`tank_avoid_pass` 0x408092, `apc_avoid_pass` 0x408A3E) and run the tail only. Reading the jump tables and the bodies (as the earlier ground work did) leaves the port's `avoiding` block looking like a fix that has no original; it is a different mechanism (+-12 with one roll, a state, returns on the first clear tick, square 1500 test) from the port's +-24 cross-product override.
- **Caught:** counting every write of the state field (`+0x463160`) and of the target rate (`+0x4631A4`) between the first loop and the end of the function, which showed stores outside the table range.
- **Prevention:** to map a state machine list every store to the state field in the whole function (and callers), not only the jump-table entries; grep with `mov` only (a `cmp` also matches the address, 0x406E8C is a compare); note out-of-table values as tail-only states.

## L39 - a KNOWN-GAPS row rewrite dropped an open clause and replaced it by "ours already does" (R2, row 67, D14.4) (2026-11-28)
- **What:** R2 rewrote KNOWN-GAPS 67 and dropped the old clause "the tank's states 3..5 (brake, aim, fire) keep the port's order (body after the tail)" without saying it was settled; D14.4 then said ours 3/4/5 "already" follow orig 7..11. In `src/game/ai.c` they still run after `ground_tail`: the aim-roll brake takes effect one tick late (accel +0.5 applied on the roll tick, orig -0.5), the resume tick after the fire wait makes a dice roll that orig 11 / APC orig 0x10 do not make (rand stream shift), and ours 6 -> 7 starts the ramp one tick before orig 8 -> 9.
- **Caught:** proofreader walked each orig state body (0x4055B4, 0x4061EE, 0x407C56, 0x4071FC) next to `ai_ground` (speed update at line 199, tail at 226, switch after it) and counted `rnd(g)` per tick on both sides.
- **Prevention:** when a gaps row is rewritten, diff the old text clause by clause and keep or explicitly close every open clause; an "ours already matches" claim needs the per-tick order (body before or after the tail) and rand count checked on both sides, not only the state numbers.

## L42 - the original's enemy shots start moving the tick after the unit decides (S1) (2026-11-27)
- **What:** jets fired in the AI body and the new bullet already flew that tick, from the pre-move pose; the original (0x4154B7) runs the flight pass first and makes the shots later in the same function, from the post-move pose, so a hit on the player came one tick late (jet-long seeds 2 and 3: one extra armour-sound roll at one tick).
- **Caught:** a single rand call in ours with none in the original, at the tick a bullet passed the player; the call order inside 0x4154B7 (flight at 0x4156F4, `cmd` consumers from 0x41E7F2) explained it.
- **Prevention:** AI bodies only set `cmd`; `enemy_fire` makes the shot after `update_projectiles`; when a rand count differs by exactly one at a hit tick, check creation versus flight order before touching ranges.

## L43 - a divide by an uninitialised frame temp is a behaviour, not an error to port (CH53 orig 4) (2026-11-27)
- **What:** CH53 orig 4 chose its turn direction from a bearing computed with `dz / [ebp-0x48]` where that temp is a local of the one function that loops over jets, cobras and CH53s and holds the last value written in that call (0 when nothing wrote it); every CH53-only trace shows -2 whatever the true error sign, so the bearing is NaN (asin out of range) and the unordered x87 compare lands in the negative branch. Porting the "obvious" sign test turned 600/600 into 112/600.
- **Caught:** all five orig seeds had `tturn -2` at the state 5 entry with errors of both signs; reading 0x40F313 found the division by a value no code on the path computes.
- **Prevention:** when a derived rule disagrees with every seed, re-read the exact operands of the compare (which temp, who writes it); keep the quirk as a named shortcut and say what the condition for it was (other units on the level can write the temp).

## L44 - yaw range and a knife-edge error test (jet-long seed 2) (2026-11-27)
- **What:** the original keeps yaw in [-180, 180]; ours kept [0, 360), which changes where `wrap(bearing - yaw)` falls when a jet flies exactly away from the origin (error 180.0001 versus -179.9999) and so the sign of the held turn target. After the range change seed 2 still differs: the error is within 1e-4 of 180 and float rounding of the long cruise differs by 0.02 units (x87 versus float math).
- **Caught:** per-tick dump of yaw and the error at t1148; ours had the turn target +2, the original -2, with the same yaw bit pattern modulo 360.
- **Prevention:** use the original's angle range when a body tests a wrapped error; record a remaining knife-edge as a rounding gap (KNOWN-GAPS 63) instead of adding a bias.

## L45 - a ported rand block was put after a call that also rolls (rocket debris vs soldier blast, S1 verify) (2026-11-27)
- **What:** S1 added the 30 debris rolls of an enemy rocket ground hit (> 400 from the player) after `bomb_blast`, which already makes the soldier-blast rolls (3 per soldier within 500); the original makes the debris rolls first (0x41BEA4..0x41C017) and runs the soldier loop after them (0x41C01C). Same roll count, different consumers: any soldier near a far rocket hit gets other values. The unit test had no soldier near the hit and the lockstep scenarios have no soldiers, so nothing failed.
- **Caught:** verifier read the bytes after the debris loop (jump target 0x41C01C is the soldier loop) and compared with the call order in `update_projectiles`.
- **Prevention:** when adding rolls next to an existing call, list every rand consumer in the original block in address order and in ours in call order, and make the test place a second consumer (here a soldier) in range so the order can fail.

## L46 - a swept hit test stood in for the original's point test (gun shell on the player, tank-long) (2026-11-28)
- **What:** ours tested an enemy gun shell against the player with the closest point of the whole step (`seg_point_dist`, 107 away, hit at once); the original tests the shell position after the move against 250 (0x41891A, `fst [ebp-0x20]; fcomp 250.0`), so the shell passed the player (261 and 343 at the two samples), flew on and hit a hill 38 ticks later with 30 debris rolls. The rng stream then differed by 30 rolls at one tick in four of five seeds.
- **Caught:** `tank-long` rand count per tick (orig 30 or 31, ours 0 or 1) after the AI states matched; the original rolls per tick (`out/trace/rolls.mjs`) showed no roll at the tick we consumed the shell.
- **Prevention:** when ours consumes a projectile and the original does not, print the original's per-tick roll counts first and compare "position after the move" against "segment" for the hit test; read the player-hit block of the pool before trusting a spec line tagged `likely` (SPEC-GAME-014).

## L47 - an aim state ended one tick early because the gun origin and hull tilt were guessed (S2) (2026-11-28)
- **What:** the first S2 tank matched orig 8 and 10 but orig 9 ended one tick early on every seed (7 steps of 0.5 instead of 8): ours measured the aim from `pos + 170` with a flat hull, the original from the gun child's render position (offset (0, 119, -110) in the turret frame, read from the trace slot +24) with the hull matrix applied; the APC2 gun is (0, 175.5, -47), APC3 (0, 192, 0).
- **Caught:** per-tick dump of the original and of ours around the first rng difference (state 11 one tick before orig's).
- **Prevention:** when a state ends one tick off and the threshold is an angle, dump the child slots of the trace (position, pitch) before touching the threshold; the shell origin (0x4206A2: gun child position + 241 forward) uses the same point.

## L48 - a redirect under `noclobber` kept the previous run's file, and I read it as the new result (2026-11-28)
- **What:** `cmd > file &` printed an error to the terminal only (zsh `noclobber`), the old results stayed in the file and I analysed the same first divergences again after a code change.
- **Caught:** identical numbers after a fix that must have moved them.
- **Prevention:** write result files with `>|` (or a fresh name), and check that a file is newer than the change before reading it.

## L49 - only the inner branch of a bounds test was ported (gun shell pool beyond 15000, S2 verify) (2026-11-28)
- **What:** S2 gave the shell pool the nearest-cell ground and the 30 debris rolls, but the original's ground test has two branches (0x417BF8..0x417C57): inside `|x| < 15000 && |z| < 15000` the cell height with dust, debris and the soldier loop; outside, only `y < 0`, and then the shell is freed with nothing else (jump to 0x4181DD). Ours uses `game_ground` (0 outside) and runs dust, 30 rolls, explosion and the soldier loop on that outer hit too, so every shell that comes down between 15000 and 25000 consumes 30 extra rolls.
- **Caught:** verifier read the bytes before 0x417C94 (the `fcomp 15000.0` at 0x417C0C / 0x417C2A and the `y < 0.0` free at 0x417C37) and a mutant moving the 15000 band survived the unit tests; no lockstep scenario fires the player's cannon.
- **Prevention:** when porting a block at an address, read back to the branch that guards it and port every exit of that branch (including the "do nothing" one), and give each exit a unit test.

## L50 - a conditional roll was ported as "roll only when it counts" while the original rolls first and tests later (soldier walk, S3-a) (2026-11-28)
- **What:** SPEC-GAME-083 said a walking soldier rolls only on counter 88 (once per 14 ticks), a "confirmed" reading; the bytes (0x411393..0x411398, 0x41150D) call `rand` on every tick and compare the counter afterwards, so the original draws 14 times as many values. Together with an exit landing tested every tick against the interpolated height (the original tests on sinking ticks only, against the nearest cell) the APC lockstep diverged at 422 / 1235 / 480 / 652 while the first divergent roll looked like a soldier's.
- **Caught:** the v2 rand callers of `apc1-long` seed 1: caller 0x411398 once per tick from 467, 0x411075 / 0x411095 at 466; ours had a roll at 422 that a backtrace (noinline `rnd` printing `__builtin_return_address`) put in the walk case of a soldier that had "landed" on a hill on its first tick.
- **Prevention:** for every roll in a state, read whether the call sits before or after the test that uses it (`call rand` then `cmp counter` = a roll per tick); a lockstep first divergence at a soldier needs the original's per-tick caller list first (`tools/trace/metrics/callerSummary`), not the spec text; check each landing / ground test for the branch it sits in (a test inside the sink branch is not a per-tick test).

## L51 - a pool without an owner was ported with an owner (enemy bullets vs soldiers, bullets vs the player as a segment) (S3) (2026-11-28)
- **What:** the bullet pool 0x462260 is tested by one loop for every bullet whatever wrote it: an APC2 gun bullet kills a soldier on its line (0x416514, below Y 750) and hits the player by its end point (< 300 of (0,800,0), 0x416382), not by the segment. Ours tested enemy bullets against the player only, with the segment, so `apcbox` seed 4 lost a roll at 1752 (the original's roll was the soldier's death sound) and, once the soldier test existed, ours hit the player one tick early.
- **Caught:** `apcbox` seed 4, orig caller 0x41662F (soldier kill block) at the first divergence; then the point-versus-segment difference by the tick offset.
- **Prevention:** same as L46 and KNOWN-GAPS 73: when a projectile pool is ported, list every consumer of the pool in address order and give each test its original shape (point or segment) and no owner filter unless the bytes have one; a unit test places a second target (a soldier) on the line and a bullet whose segment crosses the player but whose end point does not.

## L52 - movement sat inside the state body, so a state change did not move the soldier on its own tick (S3) (2026-11-28)
- **What:** ours slid soldiers inside each state body (`so_move` / `so_step`) and tested boxes after the slide; the original runs the body first and one common step (0x413F7C) after it with the state the body left, so choose slides 4 units on its own tick, the far / near radial tests see the position before the move, and the aim and recover states keep sliding. The old spec called the aim "standing still" a deviation and had a shot at the end of recover that the original does not make.
- **Caught:** reading 0x413F7C against the soldier bodies for D17, then the lockstep after the first fix.
- **Prevention:** port shared per-tick tails as a tail (`so_common`), never per state; `test_s3_soldier` pins each box test with the soldier one unit either side of the line and the tick count of every pose.

## L53 - a divergence was explained by a guess about the original (carrier smoothing) without reading the original's own slot (S3 verify V1) (2026-11-28)
- **What:** `squad-long` seed 1 stopping at 669 was written down as "the carrier's sideways smoothing is not ported"; the original's carrier slot never moves sideways, our C130 was already 0.0088 off at t10 (float trig noise of the yaw matrix, hidden by the 1.0 lockstep tolerance).
- **Caught:** the verifier printed the carrier slot and our plane for ticks 10 / 100 / 247.
- **Prevention:** before naming a cause in KNOWN-GAPS print the original's own slots for the entity the cause is about (position to 4 decimals at 3 ticks), and the same for ours; a sub-unit offset that grows over time points at the producer of the position, not at the consumer that tripped over it.

## L54 - scorecard credit taken from the spec text, not from the cited test or a run-time compare (2026-11-27)
- **What:** the first fidelity scorecard gave `match` to rows backed only by bytes and a unit test, and `partial` to rows whose cited test does not check the claim or that have no test; 48.5% became 43.6% after the proofread.
- **Caught:** the proofreader opened every cited test body and the cited documents.
- **Prevention:** `partial` / `match` evidence names a test whose body was read and checks the claim; `match` also names the run-time compare (scenario + tick, or recording frame). The verifier, not the working agent, sets a row's status (SPEC-FID process).

## L55 - a mapping test checked the counter, not the mapped value, and the code differs from the original (after level 99) (2026-11-27)
- **What:** the scorecard row "after level 99" was `match` from the spec text; the original loads `Level_(n % 10 + 91)` (0x4297EA), ours `91 + (n - 100) % 9`; `test_after_99` checks only the level counter.
- **Caught:** the proofreader decoded the loader next to `level_file()`.
- **Prevention:** read the port code beside the bytes before scoring a row; a mapping test asserts the mapped value at the edges (100, 108, 109, 110). KNOWN-GAPS 74.

## L56 - the compare tool wrote scenario levels through a symlink into the original install (2026-11-27)
- **What:** `tools/trace/compare.mjs` symlinks every file of `out/wine/game/BH2Game` into `out/trace/s1-scen`, then wrote `Level_<n>` with `writeFileSync`, which follows the symlink: 13 shipped levels (85..92, 95..99) in `out/wine/game` were replaced by short scenario files, against the tool's own "never out/wine/game" comment.
- **Caught:** Antigravity's T1 level batch found `Level_85`/`Level_95` 53..94 bytes long next to the shipped copies in `out/assets` (sha256 compared).
- **Prevention:** a tool that stages files next to symlinks removes the path before writing (`fs.rmSync(p, { force: true })`, as `report.mjs` already does); levels restored from `out/assets` after checking hashes.

## L57 - `pkill -f wine` killed the verification run that called it (2026-11-28)
- **What:** the verifier started `pkill -f out/build/obh; pkill -f wine; node scripts/verify-all.mjs ...` in one shell; `pkill -f wine` matched that shell's own command line (the log path and `verify-all` text) and the run exited with 144 at once.
- **Caught:** the background task failed with exit code 144 before printing anything.
- **Prevention:** let `verify-all` kill leftovers itself; by hand use `pkill -x obh` and `pkill -f wineserver`, never a bare `pkill -f wine` in a command that contains that word.

## L58 - magic-number division decoded without its shift (2026-11-28)
- **What:** C7 read `imul 0x66666667` at `bh2.ews @ 0x4038f3` as `ms * 2 / 25` and missed the `sar edx, 2` after it; the real play fade is `64 - ms / 10` (14/64 at 500 ms, not 24/64). Code, two spec lines and the unit test all pinned the wrong value.
- **Caught:** the verifier's byte check of part 4.
- **Prevention:** a `mov eax, <magic>; imul; sar edx, n` division is `x * magic / 2^(32+n)`: always count the `sar`, and check one value by hand against the formula before writing the test.

## L59 - state reset added at level load without a write in the level-start code (2026-11-28)
- **What:** A12 added `memset(g->crate_ring, 0, ...)` to `load_level`; the original mdrop ring `0x447898` is only written at `0x40a12c` / `0x40a13a` (advance and wrap), never in the level start `0x429201`, so the "4th mdrop gives no missiles" slot shifted on level 2 and later.
- **Caught:** the verifier's byte check of part 4 (all writes of the global listed with objdump).
- **Prevention:** before resetting a ported global at level or game start, list every write to its address (`objdump ... | grep ds:<addr>`); reset only if one of them is in the start path.

## L60 - pool loop read as "stops at the first hit" (2026-11-28)
- **What:** C2 ported the ownerless shell pool `0x476E00` as one hit per shell per tick and skipped the player test for player shells; the bytes jump back into the target loop after a hit (`0x4184e8: jmp 0x4181e6`) and the player test at `0x41891a` has no owner check.
- **Caught:** the verifier's byte check of part 4.
- **Prevention:** for every hit loop, follow the branch after a hit to its target and write down whether it leaves the loop; an "ownerless" pool means every test applies to every shell.

## L61 - a one-time entry test read as "on every screen entry" (F4) (2026-11-29)
- **What:** F4 seeked `Menu.xm` to (12, 31) on every title -> main-menu transition, and the test pinned it. The bytes test `[esi+0x82c] == 1` once at Run entry (`0x402351`); the loop back-edge (`0x403a3d jmp 0x4023de`) lies after it and the title buttons that write the flag are inside the loop, so only a launch without "intro" (back from a run) seeks. The same RE note also claimed "preludio plays until a title button, then `0x401fbf` stops it" (impossible order: `0x403ed0` is a resource loader and `0x401fbf` runs in the ctor).
- **Caught:** proof-read A2 (`proof-p5-bytes.md` P5-01, P5-02).
- **Prevention:** for a flag test at a function head, find the loop back-edge and every writer of the flag; a writer after the back-edge target never reaches the test. A behaviour the bytes do not prove is written in the spec as an open question and the code keeps the older, smaller behaviour (`ui_flow_music` + `test_title`: the seek only after a run).

## L62 - a spec sentence survived next to RE that disproves it, and the test pinned the sentence (F1) (2026-11-29)
- **What:** the F1 RE note says shells that hit a carrier "grant the crate prize" (`0x41871a..0x41884c`), but SPEC-GAME-036 still said crates are never tested by shells and `test_c2_ownerless_shell` asserted it. The crate hit was also centred on the cargo instead of the parachute (250 higher, `0x415f2b`, `0x40a0e5`).
- **Caught:** proof-read A1 (B-1, B-2) and A2 (P5-03).
- **Prevention:** when a card rewrites a spec item, re-read every old sentence of that item against the new RE doc; each branch the RE doc lists gets a test, and for a linked slot (parachute -> cargo) the test hits the parachute and misses the cargo (`test_f7_bullet_fallthrough_and_y`).

## L63 - a test kept a fallback that accepts the failure it should catch (F3) (2026-11-29)
- **What:** F3 removed `GS_END_WON` as a pass in three tests but `test_flow` kept `GS_END_WON || (GS_PLAY && level == 2)`; the fix was limited to the lines the card named.
- **Caught:** verifier A3 (V-01).
- **Prevention:** after removing a bad pattern, grep the whole tree for it and paste the grep into the proof (`grep -n "GS_END_WON ||" tests/` must be empty). A pass condition has one outcome, not "A or the failure".

## L64 - a test measured a number that cannot tell the cases apart (F4) (2026-11-29)
- **What:** the XM test compared jar_xm's computed song length (it does pin order 12 row 31, but is not playback) and then only checked "time played > 0".
- **Caught:** verifier A3 (V-09).
- **Prevention:** a playback test listens to what is played (`AttachAudioStreamProcessor` on the stream; the first non-silent frame arrives within a row for the seeked song, 3.7 s later for the plain one). Beware: raylib's `jar_xm_reset` keeps the last note ringing, so the test song cuts its note (`C00`). raylib's `GetTime`/`WaitTime` spin without a window: use `nanosleep`.

## L65 - a base constant was changed while offsets tuned against it stayed (F7) (2026-11-29)
- **What:** the shot start moved from the 820 eye line to the Mount's 800, but the muzzle flash is placed from the shot position with a `drop` tuned from 820, so every flash sank 20 (rec1-calibrated SPEC-ENGINE-072 heights broken). Also a constant was copied from the sibling pool (shell radius 250 into the bullet pool's player test, real 300 at `0x416385`) and "+0x70 unused" was written without listing its readers (`0x41e89c` adds it to the roll every frame).
- **Caught:** proof-read A1 (B-3, B-4, A-1).
- **Prevention:** when a base value changes, grep every consumer and re-derive calibrated offsets in the same change, with a test on the derived number (`test_muzzle_flash` flash heights). Every constant in a spec line names its own address; before tagging a field unused, grep every read of `+off` (`objdump | grep 0x<base+off>]`), including the per-frame integrators in `0x4154b7`.

## L66 - an overflow the original has was replaced by a drop without matching it (F2) (2026-11-29)
- **What:** past soldier slot `0x1C5` the original overwrites that slot (`0x4072d6`, `0x4073d5`); the port returned NULL and did not even advance the cursor, and the spec called it "safe".
- **Caught:** proof-read A2 (P5-06), verifier A3 (V-08).
- **Prevention:** a deliberate deviation from the original is labelled `shortcut:` in the code with its limit, and the observable part of the original (cursor counts on, the occupant of the slot is gone) is still matched and tested (`test_a12_lvl_states`).

## L67 - verify-all started from a command line containing "wine" killed itself and left a second run behind (2026-11-29)
- **What:** `verify-all`'s `killLeftovers()` runs `pkill -f wine`; a shell command whose text contained the word (`grep ...wine...`) was killed mid-run, but the node child kept going. I started it again, so two runs shared the game processes: one play test and the levels step failed with "connection closed" for no code reason.
- **Caught:** two summary tables in one log.
- **Prevention:** start `verify-all` from a wrapper script file (no "wine" in the command line), check `ps` for a leftover `verify-all` first, and when the log shows two summaries, rerun the failed step alone.

## L68 - a shared frame local's writers were searched in the unit's own code only (F8-h) (2026-11-30)
- **What:** F8-h wrote "the local `[ebp-0x48]` is written by earlier CH53 slots" and zeroed it before the CH53 pass; the same function (`0x4051C8..0x4154B7`) writes it about 150 times in the tank, C130, jet, cobra and CH53-spawn code before the CH53 bodies, and nothing zeroes it.
- **Caught:** proof-read B1 (B1-01, B1-02).
- **Prevention:** a shared frame local's writers are listed across the whole function (`objdump | grep 'ebp-0x48\]'` with a `fstp`/`mov` filter and the function's address range) before the model is written; a zeroing the bytes do not show is a deviation, labelled `shortcut:` with its scope, never a model (`test_f8h_frame_local_writers`).

## L69 - a degree constant was typed by hand instead of read from `.rdata` (F8-f) (2026-11-30)
- **What:** the jet bearing used 180/pi (57.29577951308232) where `0x40B08D/0x40B725/0x40B842` multiply by the double at `0x43A170`, 57.2957795; the 2.3e-10 relative gap flips the float rounding of some bearings (the cobra and CH53 already had the right one).
- **Caught:** proof-read B1 (B1-03).
- **Prevention:** decode every constant operand from `.rdata` (struct unpack of the address in the `fmul`/`fcomp`) and write the decoded number; never type 180/pi or pi/180 by hand. The test pins a bearing where the two constants round differently.

## L70 - an x87 compare was ported as the C comparison that treats NaN the other way (F8-f, F8-e) (2026-11-30)
- **What:** `fcomp; test ah,0x1; je` jumps unless the first operand is below; an unordered (NaN) result sets C0, so it falls into the "below" path. The port wrote `err < 0 ? -2 : 2` and `fabsf(err) < 0.5f`, which treat NaN the opposite way, although the spec itself says axis-aligned goals give a NaN bearing.
- **Caught:** proof-read B1 (B1-04).
- **Prevention:** port `fcomp; test ah,1; je` as `!(x >= k)` for the taken-when-below path (and `test ah,0x41` as `!(x > k)`, `test ah,0x40` as `x == k` false for NaN), name the unordered outcome in the spec, and add a NaN case to the test (`test_f8h_nan_heading_error`).

## L71 - an "every site" claim listed addresses the code did not all implement (F8-e) (2026-11-30)
- **What:** SPEC-GAME-095b said every air spawn (cobra, jet, CH53, C130, bomber `0x40C873`) stores the angle as a float, but the bomber port never used `air_ring`; the same card tested a 270 degree offset with a `> 5e-4` threshold that the real offset (0.0004..0.0006, then float rounding) straddles, so it passed for 60 seeds by luck.
- **Caught:** proof-read B1 (B1-05, B1-07).
- **Prevention:** for an "every site" list, write the port line next to each address (or "not ported, card Fn") before the spec says "every"; a numeric threshold in a test is re-derived over the whole input range, or replaced by the exact expected value computed from the formula (`test_f8e_air_spawn_angle` compares with the float-angle position and counts cases the old angle would miss).

## L72 - the trace tool applied scripted input one tick later than the original (W1-C, T3b) (2026-12-03)
- **What:** `tools/trace/ours.mjs` applied events with `tick == t-1` before the step that yields record `t`, so the key `b` at tick 10 reached our game for record 11; the original consumes BH2I row N in the frame that yields record N. The bomber raid started one tick late and the lockstep failed at t=10 (10/1500) for a tool reason, not a game reason. It stayed hidden because the bomber was the only scenario with scripted input.
- **Caught:** T3b: both sides made the same rand calls in the same order, only the tick differed (orig 29 calls at t=10, ours 1). Moving the key one tick earlier moved the first divergence from t=10 to t=333 (seed 1) and t=437 (seed 2).
- **Prevention:** when a comparison tool maps an input timeline, test the mapping against a known original record (a rand-call burst at the input tick) before judging the game; `ours.mjs` now applies events at `tick == t` (row 0 at t=1). Bomber rows are pinned in `lockstep-baselines.tsv`.

## L73 - a rule tagged "derived, needs the runtime check" was ported and its play test rewritten to match (S0-a) (2026-12-04)
- **What:** the tank ray port put tank / APC hulls at last tick's camera-space position (hit only while aiming), from a static reading; the FX-30/33 play test was flipped to "no kill" instead of questioning the rule. L4 (matched before) and L32 then ended with tank#0 in a different state; the rng split at t=1142 in L4 (an extra player-hurt roll: an enemy bullet the original consumes on a tank in state 10).
- **Caught:** reading the level report's `<end>` as "the original removed the tank" was wrong; the first rng divergence plus the original bullet pool (`extra.bin`) showed the bullet vanishing at a tank hull in a non-aim state.
- **Prevention:** a `derived` item may not change a test's expectation; run the rule on every cached level (rng first-diff, not only the state report) before accepting it; unit test `test_w2a_tank_pose` now hits a tank in states 3 and 10.

## L74 - SPEC-GAME-105 read the APC3 rocket slot loop as "copies to themselves" (S0 L32) (2026-12-04)
- **What:** `0x420dfa..0x420e09` increments both the slot base `[ebp-0x50]` and the hull counter `[ebp-0x68]` every turret iteration; the spec took them as one value, so a second APC3's rocket overwrote the first's slot and the 30 debris rolls at t=1101 in L32 never happened. A unit test (`test_c3_rocket_ring_alternation`) pinned the wrong behaviour.
- **Caught:** L32 first rng divergence plus the original slot table (`lvl-32-s1`, slot 0x1da holds a rocket).
- **Prevention:** a loop-counter reading in a spec needs a trace row that shows each slot, not only the bytes; tests that pin a derived reading are changed together with the evidence (`test_f6c_apc3_fixed_slots` now has a third-hull check).

## L75 - the player-shot tick offset, the tank-kill rolls and the wreck motion had no lockstep test because no scenario fired at a tank (P1, P3) (2026-12-05)
- **What:** (1) the port made the player's gun, shell and pistol shots in the input step, before the projectile pass; the original consumes the request flags (`0x41EFCA..0x41FD..`) after the bullet and shell loops, so its rounds stand at the muzzle in the record of the tick fired and every muzzle is 1 unit further ahead (`-1 * forward` term). (2) A shell or missile kill of a tank makes 4 turret rolls (`0x418CCB..0x418D5E`) and leaves state 0 = shared tail only (accel -1, the turn keeps running); the port made none and froze the yaw. The same 4 rolls were the first rng divergence of Level 70 (an enemy shell killing a tank). (3) A cobra rocket is entity `0x1E0 + ring` and overwrites a live rocket (Level 79 t=1273: the survivor made 30 debris rolls the original never made).
- **Caught:** `tank-shot` seed 1 (264 -> 415 of 450, seed 2 277 -> 450/450) and the first rng divergence + original rocket slot table of lvl-70 / lvl-79; a comment in `test_f7_debris_rolls` pinned "tank 0 rolls" (true for the shatter helper only).
- **Prevention:** a scenario with a player shot at each target class (tank-shot) and a first-rng-divergence check on every level before accepting a card; fixed-slot ring writers (cobra rockets, APC3 pods, bomb ring) are tested with a live occupant in the slot (`test_p3_cobra_rocket_ring_overwrite`).

## L76 - three fidelity gaps were carried for weeks as "tool noise / not located" until the first divergence was read to the byte (S1-b L70 s3, Z2, Z3) (2026-12-05)
- **What:** (1) L70 seed 3: ours kept a seventh tank shell the original had overwritten: tank and player shells share a six-row ring (`0x447854`, no active test) and the port used free generic slots; the replaced shell lived on, hit the ground and made 30 debris rolls one tick later. (2) Z2: KNOWN-GAPS 68 said the carrier pitch writer was "not located"; it is `0x409CEE` (pitch 45, rate 0), already ported, and only the world position of the hanging trooper (carrier + matrix * (0,-300,0), matrix yaw = carrier yaw + 180) was missing. (3) Z3: `apc1-long`/`apcbox` seed 2 stopped at t=1146 and was filed as "cell edge, KNOWN-GAPS 66"; the real cause was a one-ulp float step in `move_fwd` (the original sums wide) that moved an APC by 0.025 by t=605.
- **Caught:** a temporary `__func__:__LINE__` log in `rnd` at the divergent tick (L70), the orig carrier matrix columns (Z2), and a per-tick position diff of the unit that spawned the soldier, not only of the soldier (Z3).
- **Prevention:** a "known cell-edge / noise" note on a divergence needs the first tick where the owner of the value (hull, plane, pool) differs by more than 1e-4; `test_s1b_shell_ring_overwrite`, `test_z2_hang_swing` and `test_z3_move_wide` fail when their key line is reverted.

## L77 - a flash offset tuned from one recording survived next to bytes that contradicted it (S2-c, SPEC-ENGINE-081) (2026-12-05)
- **What:** the muzzle flash was placed 30 units further ahead than the bullet (and rotated with pitch) because rec1 "showed depth ~110"; the bytes (`0x41F161..0x41F1A8`) copy the bullet position and add +10 in Y only. The same-tick pair against the original showed the flash 25 px too high and 1.4 x too small; the casing also lacked its rolled upward velocity, its 2-velocity start offset and its three spin axes (the port threw the 4 rolls away "values unused").
- **Caught:** `b5-fire-altgun` pair (7.47 -> 3.30 % after the fix; the casing then matched to the pixel).
- **Prevention:** a tuned offset next to a byte-verified source line is a defect, not a calibration: write the byte formula, and keep a recording-derived number only as a label with the pair that proves it. Rolls that the port "consumes and discards" are checked for visible consumers before being declared unused (`test_flash_brass_launch` pins the values).

## L78 - a font substitute was assumed to reach Wine through fontconfig (list font, SPEC-UI-072b) (2026-12-05)
- **What:** after installing Comic Relief with a fontconfig alias for "Comic Sans MS", the first Wine re-capture was byte-identical to the old one (fallback sans); Wine registers the font file but does not follow fontconfig aliases. Also raylib `LoadFontEx(16)` sizes by line height, so the first glyphs were 30 % smaller than GDI's 16 px em.
- **Caught:** `cmp` of the new capture against the old one, then the side-by-side crop.
- **Prevention:** compare a re-capture with its predecessor before reading it (identical bytes = nothing changed); the Wine prefix needs `FontSubstitutes`; a font size is checked by cap height in a side-by-side crop, and `tests/play/ui-font.test.mjs` pins the measured ink box.

## L79 - "ring order" was taken from the card text, not from the loop bounds (S4 card B, SPEC-GAME-124) (2026-12-05)
- **What:** the card said the original walks the bullet pool "in ring order from the cursor at `0x447850`". The loop head (`0x4156d2..0x4156f4`) counts rows 0..79; the cursor only decides which row a new bullet is written to. Separately, one soldier rifle state (`0x21`, `0x412425`) advances the bullet cursor without writing a bullet (the other three poses advance the flash cursor), which no spec listed; and the sound batch compared our step labelled `ticks` against an original that had only run frames 0..ticks-1 (a phantom diff at tick 1700 in every long run).
- **Caught:** reading the loop head and every `0x447850` writer (8 increment-and-wrap sites); the last diff of `snd-l3-soldead` was exactly one tick past the original's last record.
- **Prevention:** before porting an "order" claim, read the loop's start value and step in the bytes and list every writer of the shared cursor (`grep 0x447850` over the disassembly); a trace comparison must bound our side to the frames the original ran (`diffSoundEvents(..., { ticks })`, test in `sound.test.mjs`); `test_s4_bullet_ring` fails when bullets go back to first-free slots.

## L80 - a state test passed while the LOADING card was never on screen (S4 card A, SPEC-UI-097) (2026-12-05)
- **What:** `ui_flow_tick` switched `US_LOADING` to `US_PLAYING` on the tick that returned `UA_START`; the frame drawn and presented before the caller's blocking load was therefore the black `US_PLAYING` frame, not the card. The unit test only checked the sequence of states, and the gap note said "one frame", which was already wrong.
- **Caught:** reading `ui_frame` (update, draw, present, return) against `main.c` (start_level after the return).
- **Prevention:** for anything that must be visible during a blocking call, test the screen state at the moment the action is returned, not after; `ui_logic` now checks `US_LOADING` with `UA_START` and `ui_flow_started` ends it.

## L81 - a "cause unknown, over budget" note sat next to a trace that already held the answer (S4 card C, SPEC-ENGINE-083) (2026-12-05)
- **What:** KNOWN-GAPS / shot-pairs said the gun and crosshair offset at L4 t325 had an unknown cause and needed the original's matrices. `out/trace/lvl-4-s1/ticks.bin` already holds the Mount's view-space matrix: a 2.0 degree turn at tick 325 (`m02 = sin 2 deg`), -1.7 at 326, identity before and after: the Mount keeps the unshaken yaw while the camera is shaken. `tan(2 deg) x 800 = 27.9 px` is the 28 px; the earlier line "shake moves the world, not the gun" was the wrong half of the same fact.
- **Caught:** decoding slots 0x12 / 0x13 at ticks 324..330 with `tools/trace/decode.mjs`, then the centroid of the crosshair ring in both screenshots (372 against 400).
- **Prevention:** a visual offset with an unknown cause is first converted to degrees and compared with every rotation in the same-tick trace row (matrices, shake, rates) before it is parked; `tests/play/gun-shake.test.mjs` fails when the crosshair stays at rest during a shake.

## L82 (2026-12-05): a clean pair or full baseline is not proof of a row
The plan listed rows as match candidates because a pair was clean (VIS-13: no unit shattered in the frame) or a baseline was full (AI-18: only one soldier dies in the five originals). Caught by the proofreader. Prevention: before upgrading a row, check that the trace or pair contains the row's event and name the row's remaining difference; scripted per-seed input (`SHOT_AIM`) must throw on a missing seed instead of falling back to seed 1.

## L83 (2026-12-06): a terrain colour "difference" was a missing object that only shows when the view looks down
The soldier pair (level 3, view pitched down) read as a terrain/colour problem (70 % of 23 % diff); no day pair looked down, so the never-drawn SandBags ring (slot 532, light mask handled but no draw call) stayed hidden. Cause found by listing which Geometry.3D objects carry a grey texture and the entity-active writes in the init code, not by comparing terrain textures. Prevention: when a region differs in kind (grey dome against tan ground), check that every active entity slot written at load (`0x429530` area) has a draw path; `tests/play/sandbags.test.mjs` pins this one.

## L84 (2026-12-06): a "wrong frame or facing" soldier was a half-drawn sprite; raylib depth-mask calls do not flush the batch (V5, SPEC-ENGINE-089)
The b5-soldiers pair showed one soldier narrow and dark; the card guessed frame or yaw. Our state, timer and counter equalled the original's, the sprite frame (86) is the front-on pose, and forcing any frame still cut the same soldier. Bisecting with a throw-away env switch (skip each slot, no depth test) showed the quad was depth-clipped by its neighbour: `rlDisableDepthMask` / `rlEnableDepthMask` only call `glDepthMask`, so the last immediate-mode batch of `draw_sprites` was flushed after the mask was back on. Prevention: a pixel difference between two states that agree in the trace is a render-state question first (skip passes, disable depth test), not a data question; flush the raylib batch (`rlDrawRenderBatchActive`) before any depth/blend state change that must apply to queued quads; `tests/play/soldier-depth.test.mjs` fails without the flush.

## L85 (2026-12-06): "no fireball" was a wrong spawn rule and the debris model came from a wrong spec line (V6, SPEC-ENGINE-091)
Pair w3-shatter showed no fireball and a few specks; game state (slot 75 killed at t772) already matched the trace. Ours spawned the ground-impact ExplodeV for an APC kill, which the original writes only at terrain hits; the ExplodeA row is written only inside the two shatter routines (`0x4237F2` only beyond 400). SPEC-ENGINE-041 ("first N polygons become N pieces, +-8 deg, float divides") contradicted SPEC-GAME-112 (pieces = ceil(records / chunk)) and the trace (integer rates -15..15, integer velocities). Prevention: when a spec line and a trace disagree, decode the effect's trace slots first (rates, velocities at spawn tick) and re-derive the formula from the bytes; keep the rolls the game makes instead of discarding them so the port can reproduce the trace values; `tests/play/fireball.test.mjs`.

## L86 (2026-12-06): a pair diff of 35 % was the pair tool one tick late, a 4.9 % one a 1-unit muzzle term (SPEC-GAME-125/126)
`shotpair.mjs` `applyInputSchedule` gave BH2I row N to the step that yields record N+1 (ours.mjs and probe.c give it to record N), so every scripted pair ran one tick short: w4-ch53-ramp yaw 147.60 against the original's 144.36 (35.25 % -> 5.53 %). Fixing it exposed that the flare launched one tick too early (the flight loop `0x41D253` runs before the launch `0x420396`; b5-night-soldiers 3.55 -> 43 % until fixed). Separately, L45 s1 soldier 380 survived because the cobra gun bullet started 600 instead of 601 ahead (extra `-1 * Col2` term, as for the jet): 0.9 unit made the bullet 299.7 instead of 300.4 from the player, an armour roll the original never made, and the rng forked at t=1226. Caught by: decoding the original yaw per tick, then first rng diff + a temporary `__func__:__LINE__` log in `rnd`, then the bullet pool rows of `extra.bin` against ours. Prevention: pair input mapping is unit-tested (`shotpair.test.mjs`); any round that passes within 1 unit of a hit radius means a 1-unit origin term matters: check the bytes for `-1 * Col` terms on every muzzle; `test_z4_cobra_gun_origin`, flare block of `test_game.c`.

## L89 - general-purpose agents were used instead of the planner/elephant/goldfish swarm (2026-12-06)
- **What:** about 95 subagents in one session were `general-purpose` (or Plan/claude) instead of the swarm types defined in `.claude/agents/`.
- **Caught:** session review.
- **Prevention:** global swarm-gate PreToolUse hook (`~/.claude/hooks/swarm-gate.mjs`) blocks general-purpose/Plan/claude subagents when `.claude/agents/planner.md` exists. (moved to project .claude/hooks/swarm-gate.mjs, ADR-0024)

## L90 - asked to look at black Wine windows, the agent asked back instead of taking a screenshot (2026-12-06)
- **What:** the user asked the agent to look at the black Wine windows; the agent asked what to capture instead of capturing it.
- **Caught:** user feedback.
- **Prevention:** when asked to look at a window or screen, capture a screenshot yourself first (`scripts/wine-play.mjs` / screenshot tooling) before asking.

## L91 - the Antigravity rea plugin ran with another cwd, splitting the Ghidra checkpoint (2026-12-06)
- **What:** the Antigravity rea plugin MCP server ran from a different cwd, so its checkpoint went to `.agents/plugins/rea/out/rea/ghidra-checkpoint` instead of `out/rea/ghidra-checkpoint`, splitting the knowledge.
- **Caught:** finding two checkpoint dirs.
- **Prevention:** the plugin command must `cd` to the repo root first (ai-config wave 3, task 12); check both dirs before an RE session.

## L92 - a spec exemption was cited from a code comment written for another tool (2026-12-07)
- **What:** a soldier-heading difference was called exempt, citing a comment in code for a different tool instead of a spec line; SPEC-DEBUG-105 has no such exemption.
- **Caught:** verifier T13 looked up the cited spec line.
- **Prevention:** an exemption exists only if a spec item or ADR says so; cite its ID and open it before writing "exempt". Otherwise list the difference as remaining.

## L93 - a `match` scorecard row carried an accepted difference (VIS-16, 2026-12-07)
- **What:** VIS-16 was `match` while its evidence said terrain minification was ACCEPTED, so a known difference earned full credit.
- **Caught:** verifier T13 reading the evidence text.
- **Prevention:** `scripts/fidelity-score.mjs` now rejects a `match` row whose evidence contains "accepted" (test in `scripts/fidelity-score.test.mjs`); accepted differences get their own `accepted` row (VIS-25).

## L94 - made-up data was counted as proof (2026-12-07)
- **What:** a mutation test (shift a tick by one, the checker must fail) was read as showing that ours equals the original.
- **Caught:** verifier T13.
- **Prevention:** a mutation test only proves the checker can fail, never that ours matches. A `match` needs a real orig-vs-ours comparison on real runs; say which parts rest on unit tests only.

## L95 - a spec requirement named a page it never measured (SPEC-UI-106 credits, 2026-12-07)
- **What:** SPEC-UI-106 required "the credits page shows no seam either" with no measured number and no acceptance check for it (the pair list leaves out `ui-credits`); the fix then found the original's row 304 is dark on credits (`src/ui/ui.c:48`), so the requirement asked for a difference from the original.
- **Caught:** global-spec-verifier review of the S1 spec batch, comparing each requirement clause with its acceptance check and the fix commit.
- **Prevention:** every clause of a requirement needs its own measured original value and a check that can fail; a page that was not measured is listed as "not measured", never given a target.

## L96 - a pair difference was explained from numbers without viewing the images (UI-11 interface, 2026-12-07)
- **What:** the 8.01 % ui-if-interface difference was explained as "original shows a cursor, ours none"; ours draws a cursor too, and the real differences are arrows, bars, screws and a tab label. The commit message carries the wrong claim (history not rewritten).
- **Caught:** verifier V7 viewed `out/trace/shot-k6-ui-if-interface/{orig,ours}.png`.
- **Prevention:** the card hand-off names the viewed crop path for every pair explanation; the verifier views it before accepting.

## L97 - stale "remaining:" text left behind after a fix (RUL-09, AI-21, 2026-12-07)
- **What:** RUL-09 still said ENEMY was never compared / never run after K5 had run it, and AI-21 still said ours has no turret entity after bc9c84f7 added one.
- **Caught:** verifier V1 / V3 reading the scorecard rows against the runs.
- **Prevention:** a card that lands rewrites the row's remaining text in the same commit.

## L98 - a refining item contradicted the item and trace it refined (SPEC-GAME-132 vs 127, SPEC-DEBUG-115 vs 111, 2026-12-08)
- **What:** SPEC-GAME-132 set a vertical drop of 2 while the samples recorded in SPEC-GAME-127 only fit a drop of 3 (start 40, gravity 3 before the move); SPEC-DEBUG-115 allowed 1 tick / 1 unit while SPEC-DEBUG-111 still said a 1 tick move must fail, so both items were live and could not both pass.
- **Caught:** the spec-verifier recomputed 127's samples with 132's constants.
- **Prevention:** a refining item recomputes every recorded number of the old item with its new constants and edits or supersedes each clause it contradicts in the same change.

## L99 - acceptance named a gate that does not measure the requirement (turret position, UI-106, 2026-12-08)
- **What:** SPEC-GAME-132 cited the `tank_turret` compare key for the turret position, but that key only held the active flag and state; SPEC-UI-106 pointed to SPEC-UI-107 for the EXIT / SAVE / CANCEL labels, but 107 covers only the INTERFACE tab, so the gate was circular.
- **Caught:** the spec-verifier opened the tool and the cited item.
- **Prevention:** an acceptance that points to a tool or item names the exact key or field it checks, and the verifier opens the tool to confirm.

## L100 - spec stated a symptom and an allowlist that the cited report does not show (SPEC-GAME-134, SPEC-DEBUG-105, 2026-12-08)
- **What:** SPEC-GAME-134 said L82/L88 spawn ticks differ but `levels-t2.md` shows them as match (the diffs are jet/c130 spawn position, L82 jet heading, L88 count); SPEC-DEBUG-105 promised heading equal on all 99 levels despite the L82 heading diff, and allowlisted L73 for a 1-unit offset the 8-unit tolerance already accepts (the report predates the tolerance).
- **Caught:** the spec-verifier read the report row by row against each claim and the tolerance constants in `tools/trace/diff.mjs`.
- **Prevention:** every per-level symptom or allowlist entry quotes the report cell it comes from, and the report is regenerated with the current tool before the spec cites it.

## L101 - a tool wrote a scenario level through a symlink into the shipped game dir (aimtune.mjs, 2026-12-08)
- **What:** tools/trace/p9/aimtune.mjs wrote out/trace/scenarios/Level_77 with writeFileSync; that path is a symlink into out/wine/game/BH2Game, so the write replaced the shipped Level_77 with the crate-ring scenario text. A stale regular Level_NN stub left in a scenario dir was also loaded at a level change (tank-shot L81 -> L82, the earlier 156-vs-6 ENEMY gap).
- **Caught:** the TOOL agent compared mtimes of every out/wine/game/BH2Game/Level_* after a failing fixture test; the stub case was found by the S1 card tracing the tank-shot level change.
- **Prevention:** every tool that writes a level file into a scenario dir unlinks before writing and drops stale regular Level_NN files (dropStubs in scripts/trace/run-ours.mjs, tested); compare.mjs does the same. Open: a regression test that a symlinked Level file is not followed by aimtune. 2026-12-23: `report.mjs` still kept old stubs (wpn-missile-jet loaded a CH53 stub as level 90 at t=344, a false divergence); it calls `dropStubs` now.

## L102 - weapon carry-over fix read a constant counter as proof of a behaviour (2026-12-08)
- **What:** a comment and a note in the port said the selected weapon carries over a level change, based on a counter that stayed constant across the level change in `tank-shot` t414..422. The counter was constant because the fire button was not held, so it proved nothing about the weapon mode. The original writes the machine gun unconditionally at level load (`0x429277`, mode 1 -> 0, confirmed on the trace); `0x42a350` then writes the pistol only when the bullet counter is 0.
- **Caught:** the REA read of the level-start routine (`0x429277` writes mode 0 unconditionally, `0x42a350` the pistol only when bullets are 0) contradicted the comment; the trace of the weapon-mode word then showed 1 -> 0.
- **Prevention:** when a counter is constant, check the input that would change it before calling it evidence; read the REA bytes first, use the trace to confirm, and the acceptance check should name the traced field itself (the weapon-mode word `0x4478F0`, extra.bin byte 36), not a side counter. Open: `tools/trace/p9/wpn18.mjs` still derives the weapon from the counter that drops on a shot and no tool compares the word per tick (NEW tool card, SPEC-GAME-137 (d)).

## L103 - runs started outside the shared run lock contaminated lockstep results (2026-12-08)
- **What:** lockstep runs overlapped another game instance and failed at t0, then were first read as divergences. Sources: the S5b report (tank-long seed 2-5 failed at t0 while a stray `tools/bh2-probe/run.mjs --level 76 ... lock-c130-alt-s2` ran outside the flock; the rerun was clean). Jet seeds 4/5 and apcbox seeds 4/5 showed t0 transients that were never explained; the same cause is plausible, not confirmed.
- **Caught:** the failures were at t0 (not a game divergence); the tank-long cause was the stray run outside `flock /tmp/obh-run.lock` (S5b report).
- **Prevention:** every game, report or probe command takes `flock /tmp/obh-run.lock`. Mechanical check wanted (not implemented here): the run helpers in `scripts/lib.mjs` and `tools/trace/` should take the lock themselves or refuse to start when the lock is free and another `BH2.exe` or game process is running, and the compare report should flag any t0 failure as a possible lock problem instead of a divergence.

## L104 - a measurement record was written as a spec item with acceptance checks that name no test and no threshold (SPEC-UI-109, 2026-12-08)
- **What:** SPEC-UI-109 (a)/(b) cited `tests/play/` checks that do not exist, and (c) had no number, pair id or tool for the check; (d) had neither a pair id nor a threshold.
- **Caught:** spec-verifier.
- **Prevention:** an acceptance check names an existing test file or command, or `NEW: <file> by card X`, plus the pair id and a numeric threshold; a requirement that only records what the original does says it is record-only and points to the follow-up card.

## L105 - a dev-only link dependency hid a release-build failure (events.c -> game_ent_pos, 2026-12-08)
- **What:** `events.c` started calling `game_ent_pos` (defined in the sim library) but `obh_engine` linked `obh_game` only when `OBH_DEV` was on, so the release configuration (`OBH_DEV=OFF`, used by `scripts/package.mjs`) failed to link the engine tests; the debug build and ctest were green.
- **Caught:** building the Windows package (`node scripts/package.mjs --win`) after the weapon and C130 work.
- **Prevention:** a library dependency a source file really needs is linked unconditionally; `obh_engine` now links `obh_game` always. Before saying a card is done after touching link or include graphs, build the release configuration once (`scripts/package.mjs` or `BUILD_TYPE=Release OBH_DEV=OFF scripts/build.mjs`).

## L106 - `--help` on scripts without it started real runs (report.mjs, build.mjs, package.mjs, 2026-12-08)
- **What:** an agent ran `node tools/trace/report.mjs --help`; the script had no `--help`, ran its default scenario and started a Wine session for about 2 minutes outside the game lock. `build.mjs --help` and `package.mjs --help` started builds the same way.
- **Caught:** the WINE-A part 2 agent reported it; the main agent saw the same with build/package.
- **Prevention:** `helpOnly` in `scripts/lib.mjs` prints the header and exits before any side effect (report, compare, build, package; `scripts/help.test.mjs`); `bash-guard.mjs` denies game and Wine tools outside `flock /tmp/obh-run.lock` (tests in `.claude/hooks/bash-guard.test.mjs`); CLAUDE.md: read the header of a script without `--help` instead of trying it.

## L107 - loop bounds, compare constants, and camera-space matrices misread in RE-derived specs (W2-S1, 2026-12-12)
- **What:** `SPEC-GAME-140` (and `derived-2026-12-12.md` §1) assigned loop `0x41C023` (`0x1E0..0x207`, cobras+bombs) to rockets only and `0x41CA8C` (`0x1D8..0x1DF`, APC3 rockets) to bombs; `SPEC-ENGINE-094` copied `|x|>400 || |z|>400` from `SPEC-ENGINE-080` onto `0x41BE90`/`0x41C8FB` (`sqrt` `0x43A448`); and `SPEC-GAME-122` inverted carrier swing by reading camera-space `C.mat` (`ticks.bin`, `cam_yaw=180`) as world space (`SPEC-ENGINE-093`).
- **Caught:** `global-spec-verifier` checked each loop header (`0x41B935`, `0x41C49A`), `fcomp` operand (`0x43A448` vs `0x43A428`), and `0x4037d8`/`lock-squad-long-s1` camera transform with `objdump` and Python.
- **Prevention:** when promoting RE loops to `spec/`, verify `[lo..hi]` bounds, each `fcomp` address, and world-vs-camera coordinate spaces directly in `objdump`, and check every stale sibling spec/tool (`SPEC-ENGINE-080`, `SPEC-GAME-122`, `SPEC-GAME-137`, `SPEC-UI-109`) in the same diff.

## L108 - `carrier_pass` skipped `e->roll` on crates and `compare.mjs` skipped crate slots (2026-12-13)
- **What:** `carrier_pass` (`src/game/ai.c:1160`) guarded `if (!crate) e->roll = g->carrier[ci].yaw;`, so hanging `GK_CRATE` entities kept `roll = 0`. On `c130-alt` (yaw 0), `roll = 0` matched by accident, and `compare.mjs` (`KIND=c130` / `KIND=soldier`) reported `2400/2400` without checking `crate` slots; on Level 88 (yaw 180), `game_ent_pos` flipped the Z swing (`-4985.7` vs `-4634.3`), and `diff.mjs property` on `c130-alt` failed on all 10 crates until `bac6cd8e` removed `if (!crate)` (and cleared `c.roll = 0` in `events.c:214` for rendering).
- **Caught:** running `levels.mjs --levels 88 --seeds 1` (`16ff00ed`) and Batch V3.6 `diff.mjs property` on `c130-alt`.
- **Prevention:** when a scenario tests a multi-kind feature (`c130-alt` drops crates), run `diff.mjs property` alongside `compare.mjs`, and check yaw != 0 cases (`L88`) when unifying carrier child transforms.

## L109 - RE-derived spec claims promoted without checking surrounding instructions and `.data`/`.rdata` literals (2026-12-16)
- **What:** `derived-2026-12-16.md` and `spec/` misread `0x43b63c` (`"far"` vs `"alternate"`), `+3.0f` on `pos.y` vs `vel.y` (`0x421d5c..0x421de0`), `0x4232FA` vs `0x4237F2` shatter constants, `I_SAVE` `[ebp+0x9c8] = 1` before `0x4075fd`, and `0x407fe7` inside the 3x3 vehicle-grid loop.
- **Caught:** `W1b-PROOF` cross-checked each address, instruction, and `.data`/`.rdata` string/float with `objdump`.
- **Prevention:** check surrounding instructions and decode `.data`/`.rdata` strings/floats with `objdump` before copying `spec/re/derived-*.md` summaries into `spec/`.

## L110 - unverified correlation scalar and non-existent script mode cited in `spec/` (2026-12-16)
- **What:** `SPEC-AUDIO-009` and `SPEC-UI-050` cited `r = 0.9643` and a `tools/trace/audioenv.mjs` correlation mode that does not exist in the committed script.
- **Caught:** `W1b-PROOF` checked `tools/trace/audioenv.mjs` and the cited evidence.
- **Prevention:** never cite an ad-hoc correlation scalar or non-existent script mode in `spec/` without a committed reproducible check.

## L111 - a target gate was assumed, and "1500/1500 lockstep" did not cover it (AI-23 / SPEC-GAME-143, 2026-12-23)
- **What:** ours made shot-down aircraft untargetable; the original tests only the active flag, so in `ch53-down` seed 2 a later bullet shattered the falling CH53 at t=971 while ours fell until t=983. The scorecard row said `match` on `1500/1500`, but that count compares the states of live units and did not flag the 12 extra ticks.
- **Caught:** W4-VERIFY ran `ai23.mjs` on every seed; the original's random calls and debris rows at t=971 showed a mid-air shatter, not a ground crash.
- **Prevention:** a row's evidence runs its own item check (`ai23.mjs`) on every seed it names, not only the lockstep count; a gate that ours adds to a hit loop cites the compare instruction in the original.

## L112 - audio rows were `match` on recordings that did not show the thing (AUD-13..15, 2026-12-23)
- **What:** the rows cited rms / peak of the original's WAVs only, never compared with ours. The "final card" capture clicked inside the title's PLAY zone, so it held the PLAY fade; `parecord` buffered about 2 s, so the last sounds were cut off. Behind that, ours played every sound 3.25 dB too quiet (raylib's pan law), menu sounds 14 dB too loud, and had no vehicle-list hover sound although SPEC-UI-051 lists it.
- **Caught:** the W4-VERIFY audio findings; `tools/trace/audiocmp.mjs` compared both sides for the first time.
- **Prevention:** an audio row cites `audiocmp.mjs compare` (both sides, per sound, limit 1.5 dB); `audio-capture.mjs` uses a 30 ms buffer and saves a screenshot of the screen it recorded.

## L113 - rows set to `match` while their own acceptance limit failed (VIS-09/12/13, UI-02/10/15, 2026-12-23)
- **What:** the 100% close-out changed six rows to `match` with numbers above the limits in their spec items, dropped the open points the `partial` text listed, left out the worst pair (11.57%) and cited a test file that does not exist.
- **Caught:** the final `global-verifier` run compared every changed row with its spec acceptance and the recorded JSON.
- **Prevention:** a row goes to `match` only with the limit next to the number; each open point of the old `partial` text is closed or kept; if a maintainer decision changes a limit, the spec item changes in the same commit.

## L114 - a half-pixel shift was called the "16-bit floor" for weeks (VIS rows, 2026-12-23)
- **What:** screenshot pairs stopped at 3 to 5 % and notes explained the rest with the original's 16-bit colours. Most of it was our whole 3D view sitting half a pixel too high and left (D3D7 against OpenGL pixel centres); with the shift fixed the same pairs are near 1 %. The floor also hid real faults: missing hit flashes, a wrong draw order, one orientation for every smoke puff.
- **Caught:** the planner of PLAN-100-CLOSE-1 fitted ours to the original with sub-pixel moves and all 12 pairs it tried wanted the same direction.
- **Prevention:** before a residual difference is called a floor, fit a sub-pixel shift over several pairs; if they agree, it is a fault. When a limit fails, look at both images side by side for what is missing, not only at the number.

## L115 - a total was called 100 % while the worst pair of its own batch still showed a fault (NGT-03/07, 2026-12-23)
- **What:** after the half-pixel fix 38 pairs were near 1 % and b5-night-soldiers stood at 3.19 %. It was reported as "highest pair" without a look, although SPEC-ENGINE-082 already said the bush was lit in ours only. The spot light position was wrong. The new pairs taken for the re-check then showed two more faults at once: no recoil on the twin gun and pistol, and the pistol flash 5 units too far left (a point the spec had listed as "not verified").
- **Caught:** `global-verifier`, by measuring regions of the outlier pair.
- **Prevention:** when one pair stands out from its batch, view it before closing any row it touches; before a 100 % claim, grep the spec for "not verified", "still", "unchecked" and close or list each hit; take pairs at the moment something happens (a shot, a kick), not after it.

## L116 - full lockstep matches hid a guided missile that turned one tick early (WPN-14/15, 2026-12-23)
- **What:** `wpn-missile-jet` was 1500/1500 and the rows said `match`, but the comparison reads enemies, random numbers and counters, not the missile's own path. The missile started to turn one tick early, took the compass bearing instead of the original's `acos(-z)`, wrapped at 180 instead of 40 degrees, and turned to the wrong side when fired straight down the axis (the angle was cut to a float before the sine). A second trap on the way: an experiment that "ruled out" the depth buffer had switched only unlit materials, while the terrain is a lit one.
- **Caught:** the smoke trail in `w5-air-shatter` lay beside the original's; a trace of the original with the same input showed the first wrong tick.
- **Prevention:** for each thing that moves, compare its own positions, not only its effect on others (`test_missile_turn` pins the four values). Fix one pair, then re-check every pair with the same object: the second missile pair got worse and showed the axis fault. Before a negative result counts, check that the switch reached the thing under test.

## L117 - a green score hid faults in things no comparison looked at (VIS-09/12/17, VIS-10, 2026-12-23)
- **What:** five faults were left at "100 %": a blown-off turret took the hull's heading, flames were one picture ahead, thrown soldiers did not spin, empty parachutes vanished, and a loop in `main.c` undid the approved point filter of transparent textures at every level start (dark edges on every tree). Lockstep compares positions, not angles; no pair showed a thrown soldier or a crate, and the open list said so ("no pair yet") while the rows said `match`.
- **Caught:** `global-verifier` found the first two; the others showed the moment the missing pairs of KNOWN-GAPS 82 and 87 were shot and viewed.
- **Prevention:** an open point of the form "no pair / no run yet" keeps its row from `match`: run it first. For a value set at load time, grep for later writers of the same state. Tests: `test_empty_canopy`, `test_scene_fx`, `test_game`; pairs `w7-*`.

## L118 - all picture checks ran offscreen, so a fault in the real window stayed unseen (2026-12-23)
- **What:** the window has MSAA, the `--size` shots of the pair tool have not. White lines beside rocks were in the window only.
- **Caught:** the `level1-enemy` play test (drawn in the window) moved from under 2 % to 2.02 %; the cause was looked for instead of taking a new baseline.
- **Prevention:** before a new baseline, view the difference and explain every kind of changed pixel. `level1-enemy` now also checks for the white lines.

## L119 - a pair from one side does not show a tilt (2026-12-23)
- **What:** hanging troopers were drawn upright; the original tilts them with the parachute. The only pair had the swing towards the viewer. The first new pair was nearly upright too, and its 0.73 % looked like proof.
- **Caught:** a verifier compared the matrix the original stores with our code.
- **Prevention:** choose the tick from the trace so that the thing to prove is large on screen, then look at the picture. `test_sprite_tint` checks the axes against the stored matrix.

## L120 - a difference explained as "resampling" was a half-pixel shift (2026-12-23)
- **What:** all menu pictures sat half a pixel off. 5 to 11 % difference was called colour resampling and part of it was marked `accepted` (UI-18, UI-21). The same shift had been found in the game view and in single menu pages before, and was fixed there only.
- **Caught:** a verifier asked for limits beside the numbers; the difference pictures showed outlines round every object.
- **Prevention:** outlines round everything mean a shift, not a colour effect: try shifts of a quarter pixel before accepting a rest. Fix such a rule in the shared draw function, not per page.

## L121 - hover states were never compared (2026-12-23)
- **What:** the vehicle under the mouse vanished behind a solid blue box, the hovered menu row turned grey, the hovered save slot was nearly invisible, and three corner labels were cut from the wrong place. All rows said `match`.
- **Caught:** a verifier read the draw order and blend factors in the bytes. All menu pairs had the mouse beside the controls, and one with a hovered row (0.54 %) was under its limit.
- **Prevention:** nine `ui-hover-*` pairs against the original with a limit of 0.2 %. A percentage of the whole screen hides a small wrong part: give small parts their own low limit.

## L122 - "it stays empty" was true only for the state in the capture (2026-12-23)
- **What:** SPEC-UI-072a said the name field of the save screen is never drawn into. The capture had no slot picked; with one picked the original shows the name and a caret there.
- **Caught:** a verifier read the call in the bytes and found two spec items that contradict each other.
- **Prevention:** "never" needs the code, not one picture. Pairs now cover the picked slot, the option rows and the data page arrow.

## L123 - debug jumps hid wrong ways through the menus (2026-12-23)
- **What:** after leaving a page ours showed closed doors without a list, EXIT on a vehicle page went to the main screen, SAVE stayed on its page, names kept small letters and the score name was filled in. The rows said `match`; one test even asserted the wrong behaviour.
- **Caught:** a verifier asked which button is lit when, and clicked through both programs. All pairs had used the `ui` jump, which sets the state itself.
- **Prevention:** eight `ui-back-*` pairs use real clicks, six of them all the way from the title or main screen. A picture proves a page, not the way to it: for a flow, click the way in both programs. A test of behaviour cites the capture or bytes it follows.

## L124 - the host's raylib hid white guns in the shipped builds (2026-12-24)
- **What:** guns drew plain white on the web build. The Linux build links raylib 6.x from nix, web and Windows build raylib 5.5, where `rlBegin` after `rlSetTexture` drops the texture when the mode changes. Ground shadows and shatter pieces used the same order.
- **Caught:** the maintainer played the published web build. All picture pairs run on the host build; the web test only checked that the canvas was not blank.
- **Prevention:** `test-web.mjs` now looks at the gun (`*-gun`). A picture check on the host proves nothing about a build with another library version: look at a play screenshot of each shipped build.

## L125 - the MSVC build was never tested, and rounded constants differently (2026-12-25)
- **What:** `test-win.mjs` only ran the MinGW build. The clang-cl Release build failed `game_sim`: clang folds `a*b+c` on constants as one fused step, so the last float bit differed (in the test's own reference value; the sim matched).
- **Caught:** `test-win.mjs --msvc`, added when Windows releases moved to MSVC.
- **Prevention:** `-ffp-contract=off` for clang-cl in `CMakeLists.txt`; run `test-win.mjs --msvc` on every Windows package.

## L126 - the Linux package only worked inside nix (2026-12-25)
- **What:** the rc1..rc3 Linux zips held the nix dev binary (loader and raylib in `/nix/store`); `./obh` failed with "Failed to get EGL display" on Fedora and could not start at all on a machine without nix.
- **Caught:** the maintainer ran the rc3 zip; tests always went through `run.mjs`, which sets the driver paths.
- **Prevention:** `package.mjs` ships the `--linux` build and refuses a binary that mentions `/nix/store`. Start the unpacked package itself, with no wrapper or extra environment.

## L127 - jj workspaces broke `nix develop` (2026-11-30, moved here from the deleted part-6 handoff)
- **What:** a jj workspace writes `extensions.relativeWorktrees` into `.git/config`; every `nix develop` then fails with `libgit2 error code = 6`.
- **Caught:** builds stopped in all checkouts during the part-6 work with parallel agents.
- **Prevention:** no jj workspaces in this repo. Repair: `git config --unset extensions.relativeWorktrees`.
