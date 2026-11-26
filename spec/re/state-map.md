# State map: our state numbers <-> the original's (R2-c, 2026-11-28)

Purpose: `tools/trace/diff.mjs` (T1-d, prints `state ours NAME (orig N)`), the S2 ground rewrite and S3 (soldier heights). Numbers are always labelled: **`orig N`** is the jump-table index of `BH2.exe` (hex, as the state record +0x00 holds it), **`ours NAME`** is our enum in `include/obh/game.h` and `src/game/ai.c` (L30). Sources: `derived-2026-11-26.md` D6, `derived-2026-11-27.md` D8..D10, `derived-2026-11-28.md` D14..D17, `src/game/ai.c` at `16e47fa` plus the working tree, `include/obh/game.h`. Per-tick order and rand roll order of every orig state of the ground units are in `derived-2026-11-28.md` D14.2 (tank) and D15.2 (APC); the avoidance pass is D16. Tables of the original: tank 0x415130 (12 entries), APC 0x415170 (19), jet 0x415210 (17), cobra 0x41527C (16), CH53 0x4152CC (15).
Reading rule for the diff: a tick on which the original's state is in the right column and ours is in the left column **matches**; ours is often coarser (one state of ours spans several orig states) and sometimes uses a sub-flag (`timer`, `i[0]`, `i[3]`) that is the original's state. "port only" = no original state, "none" = the original has a state we do not model.

## 1. Tank (`GK_TANK`, orig table 0x415130; `ai_ground`)
| ours | meaning in ours | orig | note |
|---|---|---|---|
| `GU_SPAWN` (1) | spawn block | orig 1 | same tick order (spawn then tail) |
| 2 with `timer == -1` | the silent start tick | orig 2 | accel +0.5, no roll for the tank |
| 2 (drive) | steering, dice, box test | orig 3 | ours adds proportional steering, the 400 re-roll and the yaw snap, which orig 3 does not have (KNOWN-GAPS 67); the wander is the flag `i[0] > 0` = **orig 6** (a counter in ours, a state in the original) |
| 2 (after a box exit) | goal re-roll, keeps driving | **none: orig 4** (turn at held +-24 until heading . goal > 0.99) **and orig 5** (drive straight until `|x| < 10000 && z < 10000`) | S2-a adds both |
| (not readable) | collision avoidance | **orig 0xC** (tail only, +-12, own pass D16) | ours is +-24, no roll, no state. `avoiding` is a local of `ai_ground` (`ai.c:209`), not stored in `GameEnt`: **a trace cannot read it**; T1-d must not use it as a key (diff the avoidance by target rate / yaw instead, or expose a field first) |
| 3 | brake (accel -0.5, wait speed 0) | orig 7 | **not tick-equal**: ours brakes one tick late (state set after the tail) and tests the speed after the update; see D14.4 must-change list (derived-2026-11-28) |
| 4 | turret aim then gun pitch (one state) | orig 8 (turret) + orig 9 (gun) | the overshoot exit of orig 9 is missing in ours; also gun step rule, turret re-wrap, return rule (D14.4 list) |
| 5 | fire wait (timer 75, shot at 15, then drive) | orig 10 + orig 11 | orig 11 is its own tick (accel +0.5, state 3, no roll); ours goes 5 -> 2 on the timer-0 tick and rolls the dice next tick (one extra rand per cycle, D14.4 list) |
| `GU_WRECK` (98) | killed hull, inert, brakes by 1 per tick | orig 0 (the kill sets accel -1.0 and state 0, 0x41AC72, 0x41AE48) | |
| `GU_DEAD_FALL` (99) | not used by tanks | n/a | |
| comfort stop-and-aim at `ground_min` (ours 2 -> 3) | `SPEC-GAME-071` | **port only** | not in the original, default off |
Ours has no state for orig 4, 5, 6, 0xC. Orig states seen on the level-22 traces for the tank (`{2,3,6..0xA}`) = ours 2 (first tick), 2, 2 with `i[0]`, 3, 4, 5.

## 2. APC1 / APC2 / APC3 (`GK_APC1..3`, orig table 0x415170; same function)
| ours | meaning | orig | note |
|---|---|---|---|
| `GU_SPAWN` (1) | spawn | orig 1 | |
| 2 with `timer == -1` | the silent start tick, rolls the lifetime `(rand>>8)+400` | orig 2 | |
| 2 with `timer == 0` | drive, dice, box test, halt test, aim roll | orig 3 | |
| 2 with `timer == 1` | turning to the out-of-box goal at +-24 | orig 4 | |
| 2 with `timer == 2` | driving home to the box | orig 5 | |
| 2 with `i[0] > 0` | wander turn | orig 6 | flag, not a state |
| (not readable) | override | **orig 0x11** (no body, tail only; D16) | ours +-24 and no roll; `avoiding` is a local (`ai.c:209`), not in `GameEnt`, not readable from a trace |
| `APC_STOPPING` (6) | halt: brake until speed 0 | orig 7 (one tick: out-of-box check, accel -0.5) + orig 8 (wait for speed 0) | `ours NAME` 6 is **not** orig 6: orig 6 is the wander (L30) |
| `APC_RAMP` (7) | ramp opens +2 per tick, six soldiers at 120 | orig 9 | |
| `APC_WAIT` (8) | 90-tick wait | orig 0xA | |
| `APC_PARKED` (0) | APC1 after the deploy | orig 0 | tail only |
| (APC2/3 after the wait: ours goes to ours 2 and closes the ramp while driving) | | **orig 0xB** (ramp closes while standing, 60 ticks, then accel +0.5, state 3) | KNOWN-GAPS 71: ours 60 ticks early |
| 3 (APC2/3 brake after an aim roll) | | orig 0xC | orig sets accel -0.5 on the roll tick (before the tail); ours sets state 3 after the tail, one tick late (`ai.c:255` / `256`); goal (0, 860 or 840, 0) at speed 0 |
| 4 (aim) | turret then gun | orig 0xD (turret) + orig 0xE (gun) | same gaps as the tank: turret re-wrap, gun step by `perr` vs `dir.y > fwd.y`, return rule (D14.4 must-change list) |
| 5 (fire wait, timer 60) | APC2 shots at 20/18/16/14, APC3 volley at 20 | orig 0xF (APC2) / orig 0x12 (APC3) + orig 0x10 (resume: accel +0.5, state 3) | orig 0x10 is its own tick; ours 5 -> 2 and rolls the dice next tick (one extra rand per cycle); ours APC_STOPPING tests speed after the update (ramp one tick early) |
| `GU_DEAD_FALL` (99) | shot down | none read (the APC kill code was not read in R2) | |
Reminder: APC1 slots 0x49..0x4C (no turret), APC2 0x4D..0x50, APC3 0x51..0x54. The wander target rate persists through orig 7, 8, 9, 0xA, 0xB (KNOWN-GAPS 69, D15.4).

## 3. Jet (`GK_JET`, orig table 0x415210; `ai_jet`) - numbers equal the original's
| ours | meaning | orig | note |
|---|---|---|---|
| `GU_SPAWN` (1) | spawn block, ends in the tail | orig 1 | |
| `J_CRUISE` 2 | cruise dice | orig 2 | |
| `J_FACE` 3 | turn-back (rate held, goal) | orig 3 | the turn-back check runs in the tail after the move (D7); ours still tests before |
| `J_INBOUND` 4 | back to the box | orig 4 | |
| `J_TURN` 5, `J_LEVEL` 6, `J_CLIMB` 7, `J_ALT` 8, `J_RETURN` 9 | as the original | orig 5, 6, 7, 8, 9 | |
| orig 0xA, 0xB (ordnance run) | not modelled | unreachable (`ammo +0x6C` is never set for jets, `derived-2026-11-27.md` D8) | |
| `J_AIM` 12, `J_FIRE` 13, `J_PULL` 14 | gun run | orig 0xC, 0xD, 0xE | rules `derived-2026-11-27.md` D8.3..D8.5 (S1-a) |
| `GU_DEAD_FALL` (99) | shot down | orig 0xF (start, set by the hit code 0x416D2D / 0x416D7C) then orig 0x10 | likely: R1 D8.5 lists orig 15 as 3 rolls |

## 4. Cobra (`GK_COBRA`, orig table 0x41527C; `ai_cobra`) - numbers equal the original's except the turn-back
| ours | orig | note |
|---|---|---|
| `GU_SPAWN` (1) | orig 1 | the spawn tick **rolls 3 times** in the tail (D10), ours does not |
| 2 | orig 2 | cruise dice |
| flag `i[3]` "strayed out" | **orig 3** (turn-back, entered by the tail check) and **orig 4** (return) | port-only logic today, replaced in S1-b |
| 5, 6 | orig 5, 6 | |
| 11 (gun-run face) | orig 0xB | |
| 12 (hold), 13 (burst) | orig 0xC, 0xD | |
| 9 (rocket-run face), 10 (volley), 8 (exit run) | orig 9, 0xA, 8 | |
| `GU_DEAD_FALL` (99) | orig 0xE (start, hit code 0x417481 / 0x4174D0), orig 0xF (fall) | |

## 5. CH53 (`GK_CH53`, orig table 0x4152CC; `ai_ch53`) - ours is coarser
| ours | meaning | orig | note |
|---|---|---|---|
| `GU_SPAWN` (1) | spawn, ends in the tail | orig 1 | |
| 2 with `timer == -1` | goal pick tick | orig 2 | goal rolled, state 3 in the same tick in the original |
| 2 (enter and approach) | fly to the goal, descend, land | orig 3 (box) + orig 4 + orig 5 + orig 6 | S1-b adds orig 3/4 (D9.4) |
| 3 | ramp opens +2 to 35, six soldiers leave | orig 7 | wobble excluded (orig 7..9) |
| 4 | 90-tick wait | orig 8 | |
| 5 | ramp closes, climb out | orig 9, 0xA, 0xB, 0xC | orig 0xC ends in orig 0 (leaves at 60000) |
| `GU_DEAD_FALL` (99) | shot down | orig 0xD (start, 0x415D08 / 0x415D78), orig 0xE (fall) | |

## 6. C130 (`GK_C130`, orig functions `c130_state_0..3`; `ai_c130`)
| ours | orig | note |
|---|---|---|
| `GU_SPAWN` (1) | orig 1 (0x4094C2) | |
| `state == 2` with `i[0] == 0` | orig 2 (wait for the box, 0x409809) | arming copies the level stock (V3 of wave 2b) |
| `state == 2` with `i[0] == 1` | orig 3 (drop, 0x4099F3) | |
| `state == 2` with `i[0] == 2` | orig 4 (all stocks empty, flies out) | |
| `GU_DEAD_FALL` (99) | orig 5 (hit code 0x4178C9 / 0x417918) then orig 6 (0x40A383) | not read further |
Note: ours keeps the C130's `state` at 2 and uses `i[0]` as the original's 2/3/4, so a diff that reads `state` alone sees no change; T1-d must read `i[0]` for this kind.

## 7. Bomber (`GK_BOMBER`)
Not part of R2 (friendly key B, ours `ai_bomber`); no map written.

## 8. Entities that are not state machines
Crates (`GK_CRATE`), projectiles and flares have no original state field to compare.

## 9. Soldiers (`GK_SOLDIER`, original soldier switch 0x410BD0..0x413F7C; for S3 and the soldier diff)
Orig numbers below are from `object-soldier.md`, `behaviour-enemies.md` A..D and SPEC-GAME-082..085 (existing, read earlier); **only the height guard is re-read in R2** (D17).
| ours | orig | height rule (`soldier_common_move_and_height` 0x413F7C) |
|---|---|---|
| `SO_FALL` (1) | orig 1 (hanging under a carrier) | not run (state <= 1): placed by the carrier |
| `SO_LAND` (10) | orig 2 (touchdown frames 231..239) | moves, **no** nearest-cell height (`< 0x11`) |
| `SO_EXIT` (9) | orig 9 (APC) and orig 5 (CH53) vehicle exit | moves, no cell height; the exit state sinks the soldier itself |
| `SO_CHOOSE` (11) | orig 0x11 | **cell height** (`8 * hmap[nearest]`) |
| `SO_FAR` (12), `SO_WALK` (2), `SO_NEAR` (13) | orig 0x12, 0x13, 0x14 | cell height |
| `SO_AIM` (14, `i[3]` = sense) | orig 0x15 (A) / 0x16 (B) | cell height |
| `SO_STRAFE` (15), `SO_RUN` (16) | orig 0x17 / 0x18 (strafe A/B), 0x19 / 0x1A (run A/B) | cell height |
| `SO_RECOVER` (17) | the fire-and-recover tail of a strafe or run loop (orig number not read in R2) | cell height if the orig state is >= 0x11 (the loops are 0x17..0x1A) |
| `SO_RIFLE` (4), `SO_CROUCH` (5) | orig 0x1D (standing, 125..137), 0x20 (crouching, 118..124) and the settled rifle states 0x1E, 0x21, 0x26, 0x28 | cell height |
| `SO_GRENADE` (6) | orig 0x23 (near throw), 0x29 (grenadier) | cell height |
| `SO_IDLE` (3) | orig 0x24 (settled, picks its role) | cell height |
| `SO_DYING` (7), `SO_BLAST` (8) | orig 0x32..0x45 death and blast-reaction poses | cell height while the orig state is below 0x46 |
| (blast-throw deaths) | orig 0x46..0x4A | the whole move/height block is skipped (`state >= 0x46`, 0x413F95) |
So S3's rule for ours: use `game_ground_cell` for every soldier state except `SO_FALL`, `SO_LAND`, `SO_EXIT` and the thrown phase of `SO_BLAST` (orig 0x46..0x4A); the height is written after the move in the same tick, from the **new** x, z.

## 10. For T1-d
`avoiding` (ours) is not a trace key: it is a local variable, not in `GameEnt` (P2-4). The diff prints `state ours NAME (orig N)`; a state mismatch counts only through this map. Kinds that need a derived key rather than `state`: tank and APC (`state` plus `timer` for the APC sub-states 0/1/2 and the flag `i[0] > 0` for orig 6), C130 (`i[0]`), cobra (`i[3]`). The original's number is always read from the trace's state record (`decodeSlot(...).state`), never inferred from positions (L30). The original's own table gives the candidate set per kind: a state outside it (tank above 0xB, APC above 0x12) runs the tail only.
