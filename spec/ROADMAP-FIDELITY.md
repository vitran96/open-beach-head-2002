# Roadmap: source-level fidelity (Phase T, traces of the original)
Planner, 2026-11-24. Decision record: ADR-0022 (accepted 2026-11-24). Replaces the "maintainer recaptures" route of FX-16/FX-27/FX-28 (`spec/IMPLEMENTATION-PLAN.md` WP6): those cards are closed by the trace cards below, not by video.
**2026-11-24 addendum (ADR-0023, accepted):** third-party playthrough videos of the original on real Windows (`spec/analysis/youtube-survey.md`, cards YT-01..YT-11) are the oracle for native-rate timing and level content; they favour **32 ticks/s on Windows** (31.25 ms, OS timer steps; 42 banner runs, median 4667 ms; the probe still has to confirm that the banner is the 150-tick countdown), 34.5/s under Wine. They replace FT-20 part 1, the look parts of FT-26/FT-28 and the fall part of FT-25; the rest of Phase T is unchanged.

## 1. Strategy (decision)
| Method | Role | Why |
|---|---|---|
| **Differential traces** (original in-process probe vs ours over the control channel, same scenario, same inputs, same seed) | **Primary** | The original's memory is the ground truth at tick resolution. Entity tables sit at fixed addresses, time and input go through a few imports (GetTickCount, GetCursorPos and the message pump: PeekMessageA, TranslateMessage, GetMessageA), and the RNG is the same LCG we use, so one probe answers every open row with numbers instead of pixels. |
| Static REA (Ghidra) | Explainer | Names fields, explains branches, gives spec wording. Used per question, small and targeted, never as the only proof for an OPEN item. |
| Video (ADR-0020/0021) | Looks only | Colour, size, darkness, z-order. Take shots at a known tick (the probe fixes time), never measure durations from wall-clock ms (H1, ADR-0022). |
| gdb / REA gdb tools | Fallback, exploration | Finding an unknown global (watchpoint) or if injection fails. Too slow and fragile as the harness. |
| frida / rizin | Not used | Not installed; frida on a 32-bit Wine process is fragile. Nothing they give that the probe does not. |

**Trace harness feasibility (dumping slots 0x00..0x289 each tick): yes.** Needs: (1) hook points: IAT slots of GetTickCount, GetCursorPos, PeekMessageA and GetMessageA, the once-per-tick call 0x40206B in WinMain (not its return address 0x402070, which a paused tick also reaches), the address of the CRT rand state; (2) a probe DLL + launcher built for i686 Windows; (3) a layout table (field offsets) to decode; (4) about 170 KB per tick (both tables) plus pools, so 6000 ticks = ~1 GB raw: dump every tick only in short scenarios, or a range filter. Speed: with fake time the original runs one tick per rendered frame, ~10..30 ticks/s under llvmpipe; a 600-tick scenario takes under a minute. Rendering stays on (it holds the win/lose logic, 0x4021C4); a lower window size (`BeachheadIn` width 640) is the only speed knob we need now.

### Requirements (spec/debug area)
- **SPEC-DEBUG-090** Probe launch: `node tools/bh2-probe/run.mjs SCENARIO [--ticks N] [--seed S] [--input FILE]` starts the private Wine copy (`out/wine/game`) in Xvfb with the probe loaded, runs N ticks, exits; a scenario level is swapped into the private copy as `Level_01` and the original file is restored on exit (also after a crash, on the next run); the on-disk `BH2.exe` hash is unchanged afterwards.
- **SPEC-DEBUG-091** Fixed time: while the probe is loaded, every loop iteration runs exactly one tick (GetTickCount advances 29 ms per tick); the trace's tick counter equals the number of ticks run.
- **SPEC-DEBUG-092** Scripted input: an input file gives per tick the cursor offset (-320..319, -240..239), left button, and key presses; the original sees the cursor through GetCursorPos and keys through the pump (a key is the character of the message GetMessageA returns after PeekMessageA/TranslateMessage: `'p'` pause, Esc 0x1B; the button is latched from the PeekMessageA message), so the probe must replace PeekMessageA and GetMessageA together. The same file drives ours (`input` over the control channel). The file may also hold pokes (tick, address, 4-byte value) written before that tick, used to set the gun yaw/pitch exactly.
- **SPEC-DEBUG-093** Seed: the RNG state is set to S before tick 0 on both sides (original: write the CRT rand state; ours: `seed`).
- **SPEC-DEBUG-094** Raw trace: after each tick the probe appends the listed memory ranges (default: entity table, state records, player globals, effect pools) with a tick header to `out/trace/orig/<scenario>-<seed>.bin`. Optional rand log: caller address and value per call.
- **SPEC-DEBUG-095** Canonical trace: `tools/trace/decode.mjs` turns the raw file into NDJSON, one line per tick: `{t, g:{...globals}, e:[{key, state, counter, hp, pos, vel, yaw, mat, mask, parent}]}`; `key` = kind + index within the kind (`apc1#0`), the same on both sides. `tools/trace/ours.mjs` writes the same format from our `state` replies.
- **SPEC-DEBUG-096** Diff: `tools/trace/diff.mjs property|lockstep A B` prints a short report and writes `out/trace/report/<scenario>.json`; lockstep reports the first tick, key and field that differ.
- **SPEC-DEBUG-097** Determinism gate: two probe runs of the same scenario, seed and input give byte-identical canonical traces.
- **SPEC-DEBUG-098** Scenario levels: `scripts/trace/scenarios.mjs` writes small level files (our own text in the level format) to `out/scenarios/<name>/`; ours loads one with the dev-only `--level-file PATH`.
- **SPEC-DEBUG-099** Fidelity report: `node tools/trace/report.mjs` writes `out/trace/FIDELITY.md` (section 5); play tests under `tests/fidelity/` skip with a clear message when `out/trace/orig/` is missing.

## 2. Control channel: keep JSONL, no protobuf (decision)
- Nothing to fix: the channel works, the selftest and 16 play tests are green; per-tick traffic for traces is a few hundred bytes of commands plus one `state` reply, and a 6000-tick scenario over the Unix socket takes seconds.
- Protobuf would need installs on both sides (C: `protobuf-c` or `nanopb` plus `protoc` codegen; Node: `protobufjs` from npm, breaking "Node built-ins only", SPEC-DEBUG-043) and a build step for every schema change.
- MCP speaks JSON anyway, so the bridge would only add a translation layer. The web build has no socket at all, so it gains nothing. You also lose `socat`-readable lines for debugging.
- The bulky data (the original's tables) is raw binary from the probe, decoded in Node: protobuf would not help there either.
- **What we change instead:** nothing in C to start (FT-08 uses `step 1` + `state`). Add fields to `state` only when a scenario needs them (FT-09). Install list for protobuf, should anyone want it later: `protobuf-c` + `protobuf` (protoc) in `flake.nix`, `protobufjs` via npm. **Not recommended; not requested.**

## 3. Cards (phases, order, tiers)
Tiers: P planner, E elephant (coordinates goldfish, does no hands-on work), G goldfish. `||` = parallel. Every card: ponytail full, `ponytail:ponytail-review`, `jj commit`, STATE.md line. Nothing under `out/` is committed.

### Phase T0 - approvals (maintainer, before FT-03)
D1 in-memory injection of the private copy, D2 the fallback install only if FT-01 fails, D3 retire the recapture cards. See the end of this file.

### Phase T1 - probe spike (go/no-go)
| ID | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| FT-01 | G | Can the dev shell build an i686 Windows DLL + EXE with no new install? Build a 20-line EXE that loads a 10-line DLL whose DllMain writes a file | `flake.nix` shell (`clang-unwrapped`, `lld`, `llvm-dlltool`), target `i686-pc-windows-msvc`, `-nostdlib`, kernel32 import lib made by `llvm-dlltool` from a 5-line `.def` | `out/probe-spike/` (binaries), a 10-line note in the reply | `wine out/probe-spike/hello.exe` (from `nix develop --offline`) creates `out/probe-spike/ok.txt`. If not: report the exact error and stop (D2) | - |
| FT-02 | G `||` | Probe hook facts from BH2.exe: IAT slot addresses of GetTickCount, GetCursorPos, PeekMessageA; the call that starts the per-tick chain in WinMain and the return point after 0x4050F1; the CRT rand state address (read 0x430230); srand call site; does the busy-wait catch up (H1) | REA on `out/wine/game/BH2Game/BH2.exe`, `spec/re/exe-map.md` | new table "Probe hook points" in `spec/re/exe-map.md` (address, what, how found; own words) | every row has an address and evidence; H1 answered yes/no with the address of the wait loop | - |
| FT-03 | E | Probe v0: launcher (create suspended, load DLL, resume) + probe with fake time and a per-tick dump of the entity and state tables | FT-01 toolchain, FT-02 table, ADR-0022 | `tools/bh2-probe/{launch.c,probe.c,build.mjs,run.mjs}`; builds to `out/bh2-probe/` | `node tools/bh2-probe/run.mjs level1 --ticks 300` writes `out/trace/orig/level1-*.bin` with 300 records; game window shows play in an Xvfb shot; `sha256sum` of BH2.exe unchanged (SPEC-DEBUG-090, 091, 094) | FT-01, FT-02, D1 |
| FT-04 | G `||` | Layout table and decoder: entity record (active, parent, matrix, prev/cur pos, angles, +0x80 mask), state record (state, counter, hp, delay, velocity), slot ranges -> kind keys | `spec/re/exe-map.md` entity table section, FT-02 | `tools/trace/{layout.mjs,decode.mjs}` (self-test inside `decode.mjs`: `node tools/trace/decode.mjs --selftest`) | self-test green; decoding an FT-03 file gives 300 lines, tick 0..299, player gun keys present (SPEC-DEBUG-095) | FT-02 |
| FT-05 | G | Determinism gate + H1 check: run FT-03 twice, compare canonical traces; compare tick count with wall time of a normal (no fake time) run | FT-03, FT-04 | one line per check in `out/session/STATE.md`; if H1 holds, a note in `adr/0020` consequences pointing to ADR-0022 | identical sha256 of both canonical traces (SPEC-DEBUG-097). **If not identical: escalate to planner (no-go review)** | FT-03, FT-04 |

### Phase T2 - harness on both sides
| ID | Tier | Goal | Inputs | Output | Acceptance | Depends |
|---|---|---|---|---|---|---|
| FT-06 | E | Probe v1: scripted input (GetCursorPos, PeekMessageA from a binary per-tick file), pokes, seed write, effect pools + player globals in the dump, optional rand log | FT-03, FT-02 | `tools/bh2-probe/probe.c`, `tools/trace/input.mjs` (JSON script -> binary file) | a script "fire 30 ticks at tick 100" lowers the AMMO global in the trace (AltGun, level 1); rand log non-empty (SPEC-DEBUG-092, 093) | FT-05 |
| FT-07 | G `||` | Scenario levels: one APC1, one APC2, one CH53, one C130 drop, a squad, one tank, a night (`Spotlight`) level with flares, a jet pass | `spec/re/fmt-level.md`, `spec/game/spawning.md` | `scripts/trace/scenarios.mjs` -> `out/scenarios/<name>/Level_01` | each file loads in the original (FT-03 run reaches tick 300 with the unit present in the trace); ours is checked in FT-10 (SPEC-DEBUG-098) | FT-04 |
| FT-08 | G `||` | Ours side: Node driver that runs a scenario tick by tick over the control channel and writes canonical NDJSON | `tests/play/lib/game.mjs`, `spec/debug/control-channel.md` | `tools/trace/ours.mjs` | 300-tick run of level 1 seed 42 gives 300 lines; two runs identical | FT-04 |
| FT-09 | G | Add to `state` any field FT-04 decodes that ours lacks (expected: orientation matrix of children, light mask, velocity) | FT-04 field list, `src/ctl.c` | `src/ctl.c`, spec row SPEC-DEBUG-037 updated | selftest green; new fields present | FT-08 |
| FT-10 | G | Dev-only `--level-file PATH` (SPEC-DEBUG-098) | `src/main.c`, `src/game/game.c` level loading | those files + one ctest | ours starts the FT-07 APC scenario; release build has no flag | FT-07 |
| FT-11 | E | Diff tool, property and lockstep modes; metric plug-ins per question (one small file each) | FT-04, FT-08 | `tools/trace/diff.mjs`, `tools/trace/metrics/*.mjs`, `tools/trace/diff.test.mjs` | self-diff of one trace = 0 differences; a hand-edited copy reports the edited tick/key/field (SPEC-DEBUG-096) | FT-04, FT-08 |
| FT-12 | G | Report: `out/trace/FIDELITY.md` (section 5) + `tests/fidelity/*.test.mjs` that skip without original traces | FT-11 | `tools/trace/report.mjs`, `tests/fidelity/` | report lists every scenario with pass/fail per metric; `node --test tests/fidelity/` skips cleanly on a fresh clone (SPEC-DEBUG-099) | FT-11 |

### Phase T3 - close the open rows (each: trace -> numbers -> spec in our words -> FX card for code)
Cheapest reliable method first; all G cards here run in parallel once T2 is done (they only read traces and write `spec/analysis/trace-<topic>.md`). Code fixes are new FX cards emitted by the planner after each finding.
| ID | Row | Tier | Method | Output / acceptance |
|---|---|---|---|---|
| FT-20 | 23 short effect timings | G | Trace level 1 with a fire script per weapon; read shot spawn ticks, flash rows (0x477740), ExplodeV/ExplodeA rows, AMMO globals, game-over counter. First re-read rec2 with H1 (ticks = fps x seconds) | `spec/analysis/trace-weapons.md`: rate, flash ticks, ammo per shot, banner ticks as exact tick counts; each rec2 "Differs" closed or confirmed |
| FT-21 | 29 ramp sign | G | APC1/APC2/CH53 scenarios: ramp child matrix per tick from the entity table; sign of the X rotation and the 0->120 / 0->35 curve | `spec/analysis/trace-ramps.md`: sign, ticks per step; SPEC-ENGINE-075 OPEN removed; metric `ramp` in FT-11 |
| FT-22 | 28 exit queue | G | APC/CH53 scenarios: soldier slots 0x166.. first-active tick and position in the hull frame | exit spacing in ticks, offsets; SPEC-GAME-080/081 confirmed or amended |
| FT-23 | 30 run/strafe, 35 aim pose | G | Squad scenario (seeds 1..10): per soldier state 0x15..0x1C, speed and tangential direction; velocity during aim A/B | `trace-soldiers.md`; SPEC-GAME-084 aim-pose question answered (moves or not) |
| FT-24 | 31 grenade end | G | Squad scenario: grenade ring 0x462EE0 rows per tick, Y vs terrain height (from `out/assets` hmap), what frees the row, any effect row or shield change | SPEC-GAME-085 terrain-end OPEN resolved |
| FT-25 | 32 paratroopers, 34 parachutist hit | E | C130 scenario trace for fall/landing; for the hit rule: first a targeted REA read of the bullet-vs-soldier loop (0x424897) for the hanging state, then confirm with a lockstep scenario that pokes the gun yaw/pitch at the parachutist and fires | SPEC-GAME-082 OPEN resolved with both static and trace evidence |
| FT-26 | 33 flare light mask, 0x462240 | G | Night scenario: +0x80 mask per entity and the 0x462240 word per tick, with and without a flare; one Xvfb shot pair at the same tick for the look | SPEC-ENGINE-007/074 notes updated; meaning of 0x462240 stated |
| FT-27 | states 0x32..0x34 | G | All scenarios: histogram of states per kind; for 0x32..0x34 the kind, entry tick and previous state; then a 1-function REA read for the wording | `spec/game/states.md` rows for 0x32..0x34 |
| FT-28 | 22 night and tank levels | E | Trace two real levels (one `Spotlight`, the most tank-heavy by grep of `Level_*`) 3000 ticks each, property diff vs ours (spawn order, tank brake/fire ticks, flare use) | `trace-levels.md`; FX-16 closed |
| FT-29 | 36 resolution hand checks | G | Not an original-fidelity item. Automate what Xvfb can do (live resize with `xdotool windowsize`, menu clicks at 1366x768 and 3840x2160); F11/Alt+Enter need a window manager and stay as they are | `tests/play/resize.test.mjs` |

### Phase T4 - lockstep (source-level match)
| ID | Tier | Goal | Acceptance |
|---|---|---|---|
| FT-30 | G | rand calls per tick on both sides without new C code: count LCG steps between consecutive `rng` values (ours `state.rng`, original CRT rand state) | `metrics/rand.mjs`; counts per tick listed in the diff |
| FT-31 | E | Lockstep scenarios (single APC1, single tank, squad, C130, jet) at seeds 1..5; first-divergence report with the original's rand caller address mapped to a name (`spec/re/exe-names.tsv`) | report per scenario: ticks matched / total |
| FT-32 | P | Loop: for each first divergence, decide spec change (own words) and emit one FX card; re-run | the matched-tick count rises scenario by scenario; target = whole scenario matches |

### Order and parallelism
```
T0 approvals ─┐
FT-01 || FT-02 ──> FT-03 ──> FT-05 (go/no-go) ──> FT-06 ──┐
          FT-02 ──> FT-04 ─┬─> FT-07 ──> FT-10 ───────────┼─> FT-11 ─> FT-12 ─> T3 (FT-20..29 all ||) ─> T4
                           └─> FT-08 ──> FT-09 ───────────┘
```
FT-20 part 1 (re-read rec2 with H1) needs nothing and can start now. FT-29 is independent of everything.

## 4. Risks and rule checks
- **Injection or fake time breaks under Wine** (DirectSound timing, wineserver): FT-05 is the go/no-go; fallback is gdb attach (slow, exploration only). Probe keeps sound on; if DirectSound misbehaves, the probe may make DirectSoundCreate fail (the game has a sound-off flag).
- **Our slot layout differs** (768 slots vs 650): solved by kind keys (`apc1#0`), never raw slot numbers.
- **Lockstep may never be fully reached** where rand call order depends on rendering or on code we model differently; property mode still closes every T3 row.
- **Trace volume**: short scenarios, range filter, files in `out/` only.
- **ADR-0002/0017**: probe builds, traces, scenario copies, the Wine game copy and any patched or injected run stay in `out/` (gitignored; `*.exe`/`*.dll` already ignored). The probe source has addresses and our own hook logic, never copied game bytes (the detour copies the prologue at run time). `scripts/check-no-assets.mjs` must stay green.
- **ADR-0005**: findings are written in our own words with `BH2.exe @ 0x...` or `trace <scenario> t<tick>` evidence; no decompiler output, no raw trace dumps in `spec/`. Numbers (ticks, angles, offsets) are interop facts.
- **Legal**: instrumenting a lawfully owned copy for interoperability, never distributed; the patched state exists only in memory of a local process.
- **Installs**: none planned (FT-01 tries the existing clang/lld). Only on FT-01 failure: D2.

## 5. How the maintainer checks progress (no RE needed)
- One command: `node tools/trace/report.mjs` -> `out/trace/FIDELITY.md`. Per scenario a row: `scenario | metric | original | ours | tolerance | PASS/FAIL`, e.g. `apc1 | ramp max angle | 120 | 120 | 0 | PASS`, `squad | strafe speed | 4.0 | 4.0 | 0 | PASS`.
- Lockstep line per scenario: `apc1 seed 3: identical for 412 of 600 ticks; first difference at tick 413, soldier#2 state: original 0x17, ours 0x19`. The number going up over time is the progress metric.
- A count of KNOWN-GAPS rows still OPEN (today 22, 23, 33, 34..40: rows 28..32 are DONE or only keep a sign open -> target 0 after T3).
- Optional side-by-side PNG pairs at the same tick in `out/trace/shots/` for the looks.
- After T3 the hand test is a normal play session, not a measuring task.

## Decisions (maintainer, 2026-11-24): D1..D4 all accepted
Rule from the maintainer: **never modify the original file in place.** Allowed: in-memory changes (probe DLL, memory pokes) or a patched COPY under `out/`. Binary patching of a copy is allowed as an experiment tool (force a state, change a constant to see what moves) and as the fallback way to load the probe (small import/entry patch) if the suspended launcher fails under Wine (decided in FT-01). D2 (MinGW) is approved but still used only if FT-01 fails with the tools already in the shell. D4: JSONL stays.

## Decisions asked of the maintainer (answered above)
- **D1** Allow the probe to load into a private copy of `BH2.exe` under Wine (in memory; the file on disk is not changed). Already within freedom (b); confirm the in-memory form is fine.
- **D2** Only if FT-01 fails: add `pkgs.pkgsCross.mingw32.stdenv.cc` (i686 MinGW GCC) to `flake.nix` (project-local).
- **D3** Retire the video recapture cards FX-25/27/28 and the night/tank part of FX-16 in favour of FT-20..FT-28 (no one needs to play the original).
- **D4** Keep the control channel on JSONL (no protobuf). Say so if you still want protobuf; the install list is in section 2.

### Phase N1 fix cards (FX-30..FX-43, from dossier vs port diff)
| Card | Goal | Spec IDs | `KNOWN-GAPS` | Verifying test |
|---|---|---|---|---|
| `FX-30` | **Done (2026-11-25):** Render hull `pitch`/`roll`, `gun_pitch`, and `Z->X->Y` transform (`engine.h`, `events.c`, `gfx.c`) | `SPEC-GAME-002/011/016/051`, `SPEC-ENGINE-075` | 41 | `ramp_hinge` (`gfx_gun_point`) + `fx-fixes.test.mjs` |
| `FX-31` | **Done (2026-11-25):** Aim Y `860`/`840`, Tank `310|311` & APC `320|321`/`160..163` dice, `APC3` `-48/+48` & `-65*fwd` (`ai.c`) | `SPEC-GAME-013/017/051` | 42, 47, 48 | `test_fx31_aim_dice_apc3` |
| `FX-32` | **Done (2026-11-25):** Tank inward spawn `(0,0)`, Tank/APC `0xC`/`0x11` avoidance (`<1500`/`±200`), dead-wreck shell/missile hits (`ai.c`, `game.c`) | `SPEC-GAME-013/050` | 43 | `test_fx32_avoid_wreck` |
| `FX-33` | **Done (2026-11-25):** Tank intact turret blow-off (no shatter) and `EV_FX_SPARK` (`FX_EXPLODE_F`) on MG bullet hit (`game.c`, `events.c`) | `SPEC-GAME-015/060`, `SPEC-ENGINE-041` | 44, 45 | `test_fx33_34_40_destroy_events` + `fx-fixes.test.mjs` |
| `FX-34` | **Done (2026-11-25):** `ExFar.wav` on `destroy()` (no double call on shell kill) and `Ricocht3` in `ARMOUR_PICK` (`game.c`, `events.c`) | `SPEC-ENGINE-034` | 46, 49 | `test_fx33_34_40_destroy_events` |
| `FX-35` | **Done (2026-11-25):** Soldier day tint `0xD7D7D7` (`gfx.c:503`) | `SPEC-ENGINE-007` | 49 | `fx-fixes.test.mjs` |
| `FX-36` | **Done (2026-11-25):** `SO_FALL` `0.992` lateral damping and instant clear on hit (`ai.c`, `game.c`) | `SPEC-GAME-082` | 34, 50 | `test_fx36_paratrooper_fall` |
| `FX-37` | **Done (2026-11-25):** Jet/Cobra `0.08/0.92` & `0.05/0.95` smoothing, Cobra `<30` wobble, `0xB` `0.0625*err` in `[0.5,32)` (`ai.c`) | `SPEC-GAME-010/053/055` | 51 | `test_fx37_39_air_smoothing_geometry` |
| `FX-38` | **Done (2026-11-25):** Air crash heights (`200`/`300`/`100`), jittered smoke, `-5` shield `<300` & `-10` on crash, instant Bomber/part-0/shell/missile (`ai.c`, `game.c`) | `SPEC-GAME-008/023/027/053`, `SPEC-ENGINE-041` | 52, 60 | `test_fx38_air_crash` |
| `FX-39` | **Done (2026-11-25):** Jet `25000` turn-back, `0xC` `|pitch err|<0.5`, `0xE->7`, 3D `Col 2`/`Col 1`; Cobra `+600*fwd/-190*Col 1` & `-165*Col 1` (`ai.c`) | `SPEC-GAME-024/034/053/055` | 53, 54 | `test_fx37_39_air_smoothing_geometry` |
| `FX-40` | **Done (2026-11-25):** Remove extra `ExplodeV` + sound on `CH53` shot-down (`game.c`) | `SPEC-GAME-030/056` | 55 | `test_fx33_34_40_destroy_events` |
| `FX-41` | **Done (2026-11-25):** `C130` crate ring without cap (4 slots per kind; `0x1D5` pickup gives nothing) and `bare` crashed C130 (`ai.c`, `events.c`) | `SPEC-GAME-028` | 56 | `test_fx41_c130_mdrop_cap` |
| `FX-42` | **Done (2026-11-25):** Exact bounding gate radii and full 3D inverse `Z->X->Y` `ent_hit()` (`game.c`) | `SPEC-GAME-060` | 57 | `test_fx42_ent_hit_bounds` |
| `FX-43` | **Done (2026-11-25):** Bullet size `45`, smoke `60` ticks, rail `470/471`, cannon recoil, Pistol brass/cheat dec, flare `S_MISSILE`, per-tick clamp (`game.c`, `events.c`, `renderer.md`) | `SPEC-GAME-007/031/032/047`, `SPEC-ENGINE-040/072` | 58, 59, 60 | `test_fx43_weapons_clamps` + `fx-fixes.test.mjs` |
| `FX-44` | **Done (2026-11-25):** Run `0x4050F1` activation countdown before `enemy_ai()` so `Delay n` spawns on tick `n` (`game.c`, `spawning.md`) | `SPEC-GAME-004` | — | `test_fx44_delay_same_tick_spawn` |

## Plan 16 cards (2026-12-08)
| Card | Goal | Spec IDs | `KNOWN-GAPS` | Verifying test |
|---|---|---|---|---|
| `FID-16` | **Open (plan 16, 2026-12-08):** spec batch S0: turret flight, t414 outcome, L82/L88 spawn offset, tank/APC state timing, interface page, name entry, new compare tools | `SPEC-GAME-132..135`, `SPEC-UI-107/108`, `SPEC-DEBUG-114..117` | KNOWN-GAPS 84..86 | per item acceptance |
| `FID-16` (continued) | **Update 2026-12-08:** WINE-A / WINE-B results recorded as `SPEC-GAME-137` (weapon cycle, no carry-over), `SPEC-GAME-138` (missile launch tick, 90 records), `SPEC-GAME-139` (C130 pass end on the pre-move pose), `SPEC-UI-109` (front-end measurements); tick-rate wording fixed to 32/s (SPEC-GAME-049). Still open: RUL-07 pause (pause scenario unresolved), UI-13 (maintainer decision), blocked lockstep scenarios (soldier-blast pair, jet, crate-ring and crate-cap, cobra-down, ch53-down). NEW checks named by these items, to be built by FID-16 follow-up cards: `test_empty_fire_keeps_weapon`, per-tick `weapon_mode` compare in the trace tools, `test_highscore_strict`, pairs `ui-title-hover-*` and `ui-weapdata-*` | `SPEC-GAME-137..139`, `SPEC-UI-109` | KNOWN-GAPS 78, 87 | `wpn-cycle`, `wpn-noammo`, `wpn-missile`, `c130-alt` lockstep |
