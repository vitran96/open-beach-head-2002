# Handoff: fidelity work after part 6 (2026-11-30)

For a new session, a different AI agent or a human. Self-contained: read this file, then `CLAUDE.md`, then `docs/lessons.md` (L56..L71). Nothing is pushed; push only when the maintainer asks.

## 1. What this project is
Open Beach Head 2002: a C + raylib reimplementation of *Beach Head 2002* (CMake + Ninja, spec-driven, jj for version control). The goal (v1.0) is a fidelity score of **90% with every area at least 75%** against the original game, measured by `spec/fidelity/scorecard.tsv` (`node scripts/fidelity-score.mjs`). The original runs under Wine and is traced; our build is run with the same input and the traces are compared tick by tick (`tools/trace/`).

## 2. Where we are
Committed score: **67.5%** (ai 82.0, weapons 72.9, levels 56.0, visuals 61.5, ui 52.9, audio 60.7, rules 66.7, night 72.2). The scorecard has **not** been updated for the part-6 work below, so the real number is higher once the proposed statuses (section 6) are verified and set.

Checks on the final tree (all green): build, ctest 22/22, play tests 57/57, trace tests, no-assets, score format. The last **full** `verify-all` (lockstep 125/125, levels) ran before the F8-h/f/e fixes and the byte-check corrections; lockstep for ch53 (600/600), jet (300/300), cobra (600/600) and apc3 (1500/1500 on 5 seeds) and the 15 matching levels were re-run after them. **Run the full `verify-all` once first thing** (about 3 h; it must run alone).

### Part 6 results
- **Part A (verify part 5):** reviewed Antigravity's part-5 cards with three read-only checks, fixed what they found (music seek only after a run, shell crate prizes, soldier slot overflow, a missile-count bug, test that accepted "level ended" as a pass), lessons L61..L67.
- **Measuring tools fixed:** screenshot aim input (T1: soldier pair 82..91% -> 27.8%), menu screenshots (T2: no more black captures, intro skipped by click), `--slot` / `--jobs` for parallel original runs (T4), bomber key is lowercase `b` (T3).
- **Game fixes (all with a test that fails when reverted):**
  - F7-deb, F7-i: air crash debris rolls (6 rand per piece: jet 54, bomber 60, cobra 72, CH53 90, C130 54, APC 78) and the jet roll spin.
  - F7-h: dying and blasted soldiers still stop bullets (`0x4249e9`, `0x41652f`).
  - F6-c: APC3 rockets use fixed slots `0x1d8` / `0x1dc` (`0x420aeb`).
  - F8-h: the frame local `[ebp-0x48]` of the one big AI function (`0x4051c8..0x4154b7`) is shared by tank, C130, jet, cobra and CH53 code (`Game.frame_tmp`); CH53 soldier release now matches the original to the tick on level 40. See SPEC-GAME-096b for which writes are modelled.
  - F8-f: jet tail in doubles, state-9 heading sign, constant `57.2957795` (`0x43a170`), NaN heading error rule.
  - F8-e: cobra bearing and tail in doubles, every air spawn stores `yaw * 0.0174532925` as a float before sin/cos (`0x40CFF3` and four sibling sites), bomb/rocket shield test reads the last soldier's distance (`0x41C0C7`).
- **Measured effect:** levels whose whole run matches the original (counts, spawn ticks, unit states) went from 7 to **15 of the 21 sample levels**: 1, 2, 4, 11, 13, 22, 24, 25, 36, 40, 51, 55, 66, 81, 85. Sound: `lvl-55-s3` 123/123 matched (was 60), soldier-death diffs 137 -> 46, cannon-far 17/17.

### Commits (jj, oldest first, none pushed)
`fc4ad03a` input schedule tool, `3b8dc699` part-5 review fixes, `16267c82` part-6 A statuses (67.5%), `1cf3d50f` missile count, `064838ec` lane markers, then F7-deb/F7-i `svnmmnro`, F7-h `xrnqtlvr` + `tluonmzp`, F6-c `wlonmluw` + `morkpuvn`, menu-shots `vvssmmpm` + `vmtqvrmy`, F8-h `pkoptquo`, F8-f `zrwrlzom`, F8-e `xvqzzomn`, then the byte-check fixes `tvytwtxy`, `yvkvtzmk`, `zqrxwwmr`, `ptuyqyrq`, then the handoff commit. `jj log -n 25` shows them.

## 3. How to work here (rules and traps)
- **jj, not git.** Never install anything. Never commit anything under `out/` or game assets (`scripts/check-no-assets.mjs` guards it). Build only with `node scripts/build.mjs` (max 4 jobs); ctest with `nix develop --offline -c ctest --test-dir out/build --output-on-failure`; play tests with `node --test --test-concurrency=1 tests/play/`.
- Every behaviour fix: spec first (own words + byte address), then code, then a test that **fails when the fix is reverted** (keep the failing CHECK line). Never accept `GS_END_WON` / "level ended" as a pass. Verify every address with `objdump -d -M intel out/wine/game/BH2Game/BH2.exe` before it goes into a spec. A second reader (proof-read against the bytes) found a real error in every batch so far: do it.
- **Do not use jj workspaces** in this repo: they write `extensions.relativeWorktrees` into `.git/config` and `nix develop` then fails everywhere (`libgit2 error code = 6`). If it ever shows up: `git config --unset extensions.relativeWorktrees`.
- **Never `pkill -f` a pattern that appears in your own command line** (L57, repeated twice): it kills your own shell. Use `pkill -x obh`, and start `verify-all` from a small wrapper script file, never with two runs at once (L67).
- Wine runs (the original game) share `out/trace/game-copy` and `out/wine/prefix`: strictly one at a time unless using `--slot N`. Ours-only runs with cached original traces (`levels.mjs`, `compare.mjs`, `sound.mjs`) can run in pairs; three at once crashed one with a ctl timeout.
- Parallel "lanes" with workspaces and one lock were tried and failed (builds blocked, long lock queues, agents handing back early). Work serially in the main checkout.
- Shell: `rm` is aliased to a missing `safe-rm` (use `command rm`); zsh `noclobber` is on (use `>|`).
- `out/` is local and gitignored: the research notes named below live only on the machine that did the work (`out/trace/*.md`, `out/verify/*.md`, `out/session/*`). Their key content is repeated in section 5, so this file is enough to continue.

## 4. Commands
- Full gate: `node scripts/verify-all.mjs` (build, ctest, play, trace, no-assets, score, lockstep 125 baselines in `spec/fidelity/lockstep-baselines.tsv`, levels). `--quick` skips lockstep and levels.
- Levels (ours vs cached original): `node tools/trace/levels.mjs --levels 1,2,3,... --seeds 1 --out out/trace/x.md`; all 99 levels: `--all --seeds 1,2,3 --jobs 3` (T4 slots, about 3..4 h).
- Lockstep scenario: `SCENARIO=<name> SEEDS=1,2,3,4,5 node tools/trace/compare.mjs`. Sound: `node tools/trace/sound.mjs --batch --out out/trace/x.md`. Screenshot pairs: `node tools/trace/shotpair.mjs --batch scripts/trace/shot-pairs.json --out out/trace/x.json`.

## 5. Next plan (do in this order; each card = one jj change, spec + code + reverting test)

### Step 0 (Claude/agent): bank the progress
1. Run the full `verify-all` alone; fix anything that regressed (lockstep baselines must be equal or better; raise a baseline only for a measured gain).
2. Set statuses from the section-6 list in `spec/fidelity/scorecard.tsv` (only what the command shows), run `node scripts/fidelity-score.mjs`, commit `spec(fidelity): verify part 6, score <n>%`.

### Step 1: finish the code cards (levels and sound are the weakest areas)
| Card | Rows | What is known |
|---|---|---|
| **F9-burn** (blocks F8-a, F7-d, F7-c, F7-e) | LVL-03, AUD-08, AUD-07, AUD-09 | Level 3 diverges at t=778: the original runs a handler `0x41D5C5..0x41D7E5` when a vehicle is destroyed: soldiers within 600 of it are set on fire (new soldier states `0x32..0x3B`, code `0x4130A0..0x413A60`, Soldead sounds), with 5 rand rolls at `0x41D741`. Ours has none of it, so everything after is shifted. Port it, then re-check F7-c armour ricochet pick (`snd_armour` orig 202 / ours 225), F7-d soldier death samples (Soldead2/4), F7-e rifle cadence (`snd_rifle` orig 134 / ours 148) on `snd-l3-soldead` (level 3, seed 2, 1700 ticks, cached `out/trace/snd-l3-soldead/sound.bin`). |
| **Tank ray test** (F8-b, F8-c, F8-g) | LVL-16, LVL-19, LVL-24, AI-21 | Ours kills tanks and APCs with other tanks' shells that the original's ray test (function `0x423D9D`, about 700 asm lines, not our `seg_tri`) does not hit. Symptoms: L70 soldiers orig 48 / ours 12, L32 tank wreck ours t=654 vs orig 685, L95 ours 1505 vs orig 1564 (soldiers 48 / 42). Port the function faithfully, in pieces, and re-check those three levels. |
| **F9-bomber** | AI-07, RUL-16 | Bomber spawn `0x40C7xx..0x40C8xx`: angle stored as a float (`0x40C873 fmul 0x43A130`, `0x40C879 fstp [ebp-0x48]`), double sin/cos (`0x430384` / `0x430434`), double products. Port on the `air_ring` pattern, write `frame_tmp` at `0x40C879`, test a 90/270 side. Also fix the trace tool (card T3b below) before judging the lockstep. |
| **ExBig volume** | AUD-15 | The original plays ExBig (slot `0x3e`) at SetVolume -184 (linear 0.809); ours plays 0 dB (`src/audio/audio.c:19`). Soldead2/4 (-500) and all one-shots match. Also unknown: Soldead1/3, engine-loop distance mapping, master volume (`audio_master` is never called, `src/audio/audio.c:122`). |
| **F6-d** | AI-03 | Remaining APC3 doubts: the ammo-flag link `0x4631cc` -> unit field is from the old spec, not re-proved; two APC3s volleying in one tick share slot `0x1d8` (done and measured, apc3 1500 x5). |
| **Remaining first divergences** | LVL-* | `out/trace/levels-p6a.md` (seed 1): L3 (F9-burn), L12 cobra rng split now at t=1802 (was 1144), L70 / L32 / L95 / L79 (tank ray test), L40 matches. Re-run the 21 levels after each card. |
| **Z cards** | RUL-18, AI-13, AI-14, AI-15 | Z1 start-up yaw drift (trace `ticks.bin` yaw t=0..60); Z2 `squad-long` first-drop hang swing (carrier pitch writer slots `0x126..0x165`, `0x4154B7`); Z3 landing/APC-exit soldier fractions (`apc1-long`, `apcbox`, `squad-long`). |
| **Smaller** | misc | Dying soldiers keep stopping bullets in more places (checked `0x424897` only); jet/cobra/C130 modelling of `[ebp-0x48]` writes is partial (SPEC-GAME-096b lists the gaps: tank/APC body writes, other jet/cobra state writes); soldier-spawn parity of `0x44789c` across a level change is unchecked; F2 drops the overflowing soldier spawn instead of copying the original's half-written slot; `sound.mjs` reads the final rng one record earlier than before (the tool test pins it, matches the probe hook `0x40206B`). |

### Step 2: finish the measuring cards (no game code)
- **T3b bomber trace:** the original and ours make the same rand calls in the same order, but our raid starts **one tick late**: the key-to-tick mapping in `tools/trace/ours.mjs` (around lines 33..45: the event at tick T is applied before the step that produces record T+1) is the likely cause, and the bomber scenario is the only key-driven one. Test: move the key to tick 9 in a copy of the scenario under `out/`. The original makes 29 rand calls once at tick 10 (1 raid heading at `0x401685`, 27 from 9 bombers x 3 draws in `0x40C79A`, 1 tank draw); the `0x40169A..0x4016C8` loop activates bomber slots `0x85..0x8d`. After the fix add bomber rows to `lockstep-baselines.tsv` and update the row count in `scripts/verify-all.test.mjs`.
- **T2b menu shots:** after the fixes the capture works (14 PNGs: title, file/options/help pull-downs, video, audio, controls, help pages, weapons, scores, credits, final). Still wrong: `main.png` shows the FILE pull-down still open. Then run `node tools/trace/shotpair.mjs --batch scripts/trace/ui-pairs.json` (earlier pair diffs 65..99% were against bad captures) and open every pair (rows UI-01..15, AUD-13).
- **M1** `levels.mjs --all --seeds 1,2,3 --jobs 3` and rewrite `spec/analysis/trace-levels.md`; **M2** re-run `shot-pairs.json` (open every pair over 10%, say rendering vs timing difference); **M4** `sound.mjs --batch` into `spec/analysis/trace-sound.md`; **M5** add new scenarios to the lockstep baselines; **M6** unchecked rows VIS-16/18/19/24, UI-11, AUD-15 (each unchecked -> partial is +0.5).

### Step 3: maintainer decisions (answered 2026-11-30)
- **UI-16: keep ours.** The scaled 640x480 menu in one resizable window (ADR-0011) stays as a **deliberate difference** from the original's `SetDisplayMode(640, 480, 16)` (`bh2.ews`). Nothing to change in code; record it in the scorecard row (status `differ` with the note "deliberate, maintainer decision 2026-11-30") and keep ADR-0011.
- **RUL-17: match the original. New code card.** The original reads letter keys in lower case only (`BH2.exe 0x40216b`, `WM_CHAR` table maps `'a'..'s'`, `0x61..0x73`; confirmed by T3: `'B'` is ignored). Make ours accept only the lower-case letters the original accepts (currently any case, via physical keys, ADR-0014): spec first (`spec/` rules/input section and ADR-0014 superseded or amended by a new ADR), then the input code, then a test that fails on the old code (the same key with Shift / Caps Lock must do nothing, the lower-case key must act), then check the play tests and the bomber key (`b`) still work. Keep the control-channel key names working. After it, row RUL-17 can be `match`.
- Open question for AUD-02: the original's title/intro music before the first title button is unproven (the constructor starts MENU.XM at `0x401fbf`..`0x401fca`); needs an audio capture. The Menu.xm seek to (order 12, row 31) happens once at run entry (`bh2.ews 0x402351`, `[esi+0x82c] == 1`).

## 6. Proposed status changes (not yet set; each command must show it)
- AI-09, AI-16, LVL-12 `match` for L40: `node tools/trace/levels.mjs --levels 40 --seeds 1 --out out/trace/x.md`.
- LVL-09, LVL-10, AI-06 `match` (L24, L25): `--levels 24,25`.
- LVL-01, LVL-02, LVL-06/12 partial (L12 now runs to t=1802), LVL-16 partial (L22), L66, L85 `match`: `--levels 1,2,12,22,66,85`.
- AI-20 / WPN-05 / WPN-08 (shared bullet pool, spawn Y 800, crate parachute), AI-22 / AUD-06 (jet crash rolls and sound): re-run `sound.mjs --batch` and the jet lockstep, then set.
- Do **not** credit: AI-07 / RUL-16 (bomber, 10/1500 until T3b), UI-* (until the pair comparison is clean; UI-16 stays `differ`, deliberate), AUD-02 title music. RUL-17 becomes `match` only after the lower-case card above.
- Statuses count: match = 1, partial = 0.5, differ or unchecked = 0, or a fraction.

## 7. Process notes from this session
- Work was split into a planner plan (`out/session/PLAN-FIDELITY-6.md`, local), reviewed by proof-reading agents against the original bytes; every batch had at least one P0/P1 error caught that way (L61..L71). Keep doing the byte check before crediting a row.
- Worker agents often hand back before their background jobs finish: tell them to run every command in the foreground.
- Antigravity (another agent) was the executor of plans in parts 1..5 and hit a quota limit; part 6 Part B was done by Claude directly.
