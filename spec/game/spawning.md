# Game: level scripts become spawned enemies (FU-5)
- Work package F   - Tier: elephant   - Date: 2026-11-22
- Evidence: `BH2.exe` level loader 0x429201, per-tick activation helper 0x4050F1, enemy-AI first-tick blocks in 0x4051C8. Behaviour read statically (ADR-0008); tags: **confirmed** (read directly), **likely**, **guess**.
- Related: `spec/re/fmt-level.md` (file grammar), `spec/re/exe-map.md` (slot ranges), `spec/game/enemy-ai.md`.

Terms. A *slot* is one fixed entry of the entity table; each enemy kind owns a contiguous slot range (table in `exe-map.md`; capacities TANK 12, APC1 4, APC2 4, APC3 4, JET 16, BOMBER 9, COBRA 12, CH53 8, C130 8). A *tick* is one simulation step (~34 per second).

## Requirements

**SPEC-GAME-001 - Slot record reset (confirmed).** On every level start every one of the 650 entity slots gets a game-state record with: state = 1, delay = 0, all movement fields = 0. Slots 0x00-0x07 and 0x14-0x217 are marked inactive first. Acceptance: after loading, no enemy exists until a `Object` line declares one.

**SPEC-GAME-002 - `Object <KIND>` (confirmed).** Sets the *cursor* to the first slot of that kind and marks that slot active. `ObjectInc` increments the cursor by one and marks the new slot active. There is no bounds check (a long `ObjectInc` run walks into the next kind's slots; that behaviour is reproduced by the original and appears in Level_32/79; a port may clamp but then must keep the declared counts). Each declared slot also receives a *class code*: 4 for slots 0x75-0x8D (jet, bomber), 8 for 0x8E-0xD9 (cobra, CH53, C130), else 0 (the class code of an object is whatever the last class assignment was; likely: draw/sprite class, unused by the AI).
Acceptance: Level_01 (3 APC1 + 2 cobras) yields active slots 0x49-0x4B and 0x8E-0x8F.

**SPEC-GAME-003 - `Delay n` (confirmed).** Applies to the cursor slot (the unit named by the latest `Object`/`ObjectInc`). It stores n in the slot's delay field and clears the slot's active flag. Units without `Delay` stay active and appear at tick 0. n counts **ticks** (seen 0..14600, so up to about 7 minutes). `Delay 0` makes a unit that never appears (delay must be > 0 to ever fire): do not write it in new levels; a port may treat 0 like "no delay" only if it also never loads such files (none ship).

**SPEC-GAME-004 - Activation countdown (confirmed).** Once per tick, at the end of the tick, the game visits the slots of TANK, APC (1-3), JET, COBRA, CH53 and C130 (BOMBER slots are skipped; turret/gun child slots are not visited). For each *inactive* slot it subtracts 1 from the delay; when the result is exactly 0 it sets active = 1 and state = 1. Undeclared slots have delay 0, go negative and never fire. Acceptance: a unit declared with `Delay 100` appears on the 100th tick after level start (101st call of the AI), not before.

**SPEC-GAME-005 - Spawn on first AI tick (confirmed shape).** The state-1 (initial) block of each kind's AI picks the unit's position, heading, altitude and speed at random at that moment (see enemy-ai.md per kind). There is no global spawn timer or wave manager; the level is entirely: set of declared slots + per-slot delay + per-group entry side (SPEC-GAME-006) + aggression values.

**SPEC-GAME-006 - Entry side (confirmed).** `North|South|East|West` (codes 1,2,3,4) after any unit of a group stores the code for the whole group of the cursor slot: TANK group, APC group (APC1+2+3 share), JET, BOMBER (stored as float 1.0..4.0), COBRA, CH53, C130. Code 0 (none given) = each spawn rolls 1..4 uniformly. Last keyword wins. Ground units: side picks the edge of a square ring ~7500-9547 units from the origin (see enemy-ai.md); air units spawn on a circle of radius 32000-48383.

**SPEC-GAME-007 - Level difficulty globals (confirmed).** `Aggression a b c d` adds fixed offsets to give the four *fire windows*: tank/APC = a+320, jet = b+500, cobra gun = c+40, cobra rocket = d+50 (a roll `rand>>6` (tank/APC/jet) or `rand>>7` (cobra) inside [base, base+value] triggers the action; for tanks/APCs and cobras that is stop-and-aim / attack run, for jets (likely) the return-to-arena trigger, since jets fire during their firing run; this corrects behaviour-enemies.md; see enemy-ai.md). Ammo caps: bullets 500, others 20. `Daytime`, `Spotlight`, `Crosshair`, `Bombers`, `AltGun`, `AltGun2` as in fmt-level.md.

**SPEC-GAME-008 - ENEMY total (confirmed).** After parsing, ENEMY (the on-screen enemy counter and level goal) = sum over *declared units* (active **or** delay > 0) of: tank 10, APC1 6, APC2 11, APC3 11, jet 10, cobra 10, CH53 6, C130 (troops1 + troops2 of that plane); bomber 0. The value is stored as a float; HUD bar = remaining / total. The counter is later decremented by kill code (kill weight, see `spec/re/behaviour-scoring.md`), by each soldier death sequence (1 per soldier, SPEC-GAME-021), and by unspent C130 payload when a C130 is shot down. Level ends when it reaches 0. (kill/payload decrements: likely)

**SPEC-GAME-009 - C130 payload record (confirmed).** For each C130 (counted by `ObjectInc` since `Object C130`, index 0..7) the loader keeps a 15-byte record: passes (default 127; 0 -> 1; max 127), alternate flag (default 1; `alternate` clears), far flag, troops1 (max 16), troops2 (max 16), hdrop/adrop/pdrop/mdrop (max 4 each). Keywords after `Object C130` apply to the *latest* index. Note the original indexes records with a counter that is only initialised on `Object C130`; `passes/troops/...` before any C130 line write to garbage index - never occurs in shipped data.

## Open questions
- Whether the activation of delayed units has a visible intro (first AI tick runs the spawn block in the same tick as activation: likely yes, as the unit is processed next tick).
- The jet and cobra spawn blocks appear (in the decompile) to clear their own active flag; the units clearly stay in play, so this is a decompiler misattribution of a child/parent flag. Treat jets/cobras like all other kinds.
