# Level Batch Property Comparison (S1-a / M1, 2026-12-05)

Re-run with the current build (`out/build/obh`, after `d1bdb66`). Tool: `node tools/trace/levels.mjs --levels <22 levels> --seeds 1,2,3` (ours recorded fresh, original traces `out/trace/lvl-<N>-s<S>/ticks.bin` cached from earlier Wine runs; target 3000 ticks, shorter when the original level ended). Properties compared: per-kind unit counts, spawn ticks, mapped state sequences, spotlight/daytime/enemy_total flags.

**Scope note:** `--all` means 99 levels x 3 seeds, but originals exist only for these 22 levels (66 traces). The other 77 levels need about 230 Wine runs (3 to 4 h), not run here. The machine was under heavy load from another build, so runs used `--jobs 1..3` and some batches were repeated after control-channel timeouts (a tool/machine artefact, not a game difference).

## Summary

| Seed 1 (22 levels) | before today's fixes (`out/trace/verify-levels.md`, 21 levels) | now (22 levels, L5 new) |
|---|---|---|
| counts match | 19 / 21 | **22 / 22** |
| spawn ticks match | 19 / 21 | **22 / 22** |
| unit states match | 15 / 21 | **22 / 22** |

Fixed since the old table (all were diverging in seed 1): L3 (tank wander state end, t=1213), L4 and L32 (tank#0 resume regression, t=1466 / 1431), L70 (soldiers 48/54, t=1004), L79 (tank#1 state end t=1300), L95 (soldiers 48/36, t=2011). Seeds 2 and 3: 21 of 22 levels match on counts, spawns and states; **L70 seed 3 still diverges**.

## Per level (seed 1, then seeds 2 and 3)

Columns: ENEMY = `enemy_total`; counts are orig/ours per kind; "match" = every kind and every unit equal.

| Level | Ticks s1 | ENEMY | Counts s1 (orig/ours) | Spawns s1 | States s1 | Ticks s2,s3 | ENEMY | Counts s2,s3 | Spawns s2,s3 | States s2,s3 |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 3000 | 38 | apc1 3/3; cobra 2/2; soldier 18/18 | match | match | s2:2676, s3:2621 | 38 | match | match | match |
| 2 | 2251 | 48 | apc1 3/3; apc2 2/2; c130 1/1; soldier 38/38 | match | match | s2:2371, s3:2101 | 48 | match | match | match |
| 3 | 2160 | 80 | tank 2/2; apc1 3/3; apc2 2/2; cobra 2/2; soldier 30/30 | match | match | s2:1900, s3:2240 | 80 | match | match | match |
| 4 | 1623 | 92 | tank 3/3; apc1 3/3; apc2 4/4; soldier 42/42 | match | match | s2:1748, s3:1469 | 92 | match | match | match |
| 5 | 1888 | 58 | apc1 3/3; jet 4/4; soldier 18/18 | match | match | s2:2320, s3:2209 | 58 | match | match | match |
| 11 | 3000 | 24 | ch53 4/4; soldier 24/24 | match | match | 3000 | 24 | match | match | match |
| 12 | 2734 | 46 | cobra 3/3; c130 2/2; soldier 16/16 | match | match | s2:2777, s3:1880 | 46 | match | match | match |
| 13 | 1301 | 106 | tank 4/4; cobra 3/3; c130 7/7; soldier 36/36 | match | match | s2:1678, s3:1390 | 106 | match | match | match |
| 22 | 1635 | 70 | tank 3/3; apc1 3/3; apc2 2/2; soldier 30/30 | match | match | s2:1684, s3:1799 | 70 | match | match | match |
| 24 | 1855 | 96 | jet 9/9; ch53 1/1; c130 1/1; soldier 6/6 | match | match | s2:2221, s3:1868 | 96 | match | match | match |
| 25 | 2460 | 112 | jet 3/3; c130 6/6; soldier 52/52 | match | match | s2:2356, s3:2171 | 112 | match | match | match |
| 32 | 1476 | 216 | tank 4/4; apc1 4/4; apc3 4/4; c130 4/4; soldier 72/72 | match | match | s2:1739, s3:1521 | 216 | match | match | match |
| 36 | 3000 | 20 | c130 2/2; soldier 20/20 | match | match | s2:2820, s3:3000 | 20 | match | match | match |
| 40 | 2132 | 88 | cobra 4/4; ch53 8/8; soldier 48/48 | match | match | s2:1852, s3:2264 | 88 | match | match | match |
| 51 | 1869 | 66 | tank 4/4; apc1 3/3; c130 1/1; soldier 26/26 | match | match | s2:2264, s3:1994 | 66 | match | match | match |
| 55 | 1314 | 150 | jet 15/15; c130 1/1 | match | match | s2:1051, s3:1185 | 150 | match | match | match |
| 66 | 2674 | 82 | apc1 4/4; cobra 4/4; ch53 3/3; soldier 42/42 | match | match | s2:2668, s3:2581 | 82 | match | match | match |
| 70 | 1029 | 256 | tank 12/12; apc1 4/4; apc2 4/4; apc3 4/4; ch53 4/4; c130 1/1; soldier 48/48 | match | match | s2:818, s3:878 | 256 | DIFF | DIFF s3 soldier count 0/6 | s3: tank#0 state ours T_BRAKE (orig 6) @orig t=592, ours t=575 |
| 79 | 1307 | 224 | tank 8/8; apc1 4/4; cobra 12/12; c130 1/1; soldier 24/24 | match | match | s2:1131, s3:1246 | 224 | match | match | match |
| 81 | 2804 | 106 | tank 7/7; ch53 6/6; c130 1/1; soldier 36/36 | match | match | s2:2647, s3:2711 | 106 | match | match | match |
| 85 | 1626 | 395 | tank 6/6; apc1 3/3; apc3 1/1; cobra 6/6; c130 2/2; soldier 16/16 | match | match | s2:1734, s3:1575 | 395 | match | match | match |
| 95 | 2406 | 160 | tank 4/4; apc1 4/4; apc2 2/2; ch53 2/2; c130 1/1; soldier 48/48 | match | match | s2:1908, s3:1898 | 160 | match | match | match |

**Update 2026-12-05 (SPEC-GAME-121):** L70 seed 3 now matches whole (cause: tank and player shells share a six-row ring and overwrite a live shell, see `spec/game/enemy-ai.md`; ours kept a seventh shell that hit the ground at t=510 and made 30 debris rolls). Re-checked whole after the fix: L3, L4, L32, L70 (s1,s2,s3), L79, L95 seeds 1..3. The text below is the state before the fix.

## Remaining divergence (one level)

**L70 seed 3** (orig ends at t=878; seed 2 ends t=818 and matches):
- First divergence: lockstep rng at **t=511**: the original makes 7 rand calls, ours makes 37; the last original call comes from `apc_state_3` (`0x406b76`, `+0x5`, the unit-state routine that owns the APC3 drive state), ours then makes 30 more calls. 30 = five soldier spawns x 6 rolls, and ours ends with 6 soldiers by t=878 where the original has 0 (`soldier count 0/6`). Everything after (12 tank state sequences, first `tank#0 T_BRAKE` ours t=575 vs orig t=592) follows from the shifted RNG.
- Hypothesis: one APC3 releases its soldiers at t=511 in ours but not in the original: the soldier-release condition (ramp-open / halt counter or distance test) differs in a branch that seed 1 and 2 never take, or the original is killed or blocked first (L70 has 4 APC3 and 12 tanks, tanks shoot APCs: related to the tank ray pose rule, S0-b, `0x423D9D`).
- Next card (S1-b first item): dump the original APC3 slot states for t=500..515 in `out/trace/lvl-70-s3/ticks.bin`, find which APC3 diverges, then diff its state field and counters against ours; check the `apc_state_3` rand call sequence `0x406b76..` against the state routine that spawns soldiers (SPEC-GAME APC unload).

## Ranked card list

| Rank | Level / seed | Cause hypothesis | Addresses | Rows |
|---|---|---|---|---|
| 1 | L70 s3 | APC3 soldier release at t=511 in ours only (extra 30 rolls = 5 soldier spawns) | `0x406b76` `apc_state_3` (rand call +0x5); soldier spawn site after the unload | LVL-16 (L70 group), AI-03, AI-14 |

No other level diverges in the three seeds that were run. Unrun: levels without cached original traces (77 of 99).

## Not verified
- Levels other than the 22 above (needs Wine, about 3 to 4 h).
- Whether the `0x406b76` hypothesis is the cause (only the first divergent tick and caller come from the trace tool; no bytes were read).
- Tick counts above are the lengths of the cached original traces, capped at 3000.
