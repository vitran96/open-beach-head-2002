# Behaviour: enemies
- Card: P1-16   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2.exe` 0x4051C8 (enemy AI and movement, about 64 KB of code, decompile lines 225-4500), 0x429201 (level loader), 0x4154B7 (hit and kill), `ShapeData`, `Level_01..99`
- Status: draft. **Tank/APC/soldier rows below superseded by `behaviour-damage.md` sections 4-5 (REA 2026-11-23): tanks have no stop distance (random brake rolls), APCs stop at 2800 horizontal distance and APC1 parks while APC2/3 resume driving, soldiers walk at 4.0 per tick, ground units die only to shells/missiles.** All other rules still `static-only`. Random numbers: C-runtime style `rand()` (linear congruential, 15 bits, 0..32767) seeded once with the sum of the cursor X and Y at start-up; a faithful replay therefore depends on mouse position, so do not try to match random sequences.

Notation: `r6 = rand() >> 6` (0..511), `r7 = rand() >> 7` (0..255). **Aggression** (level line `Aggression t j g r`, each 1..9; the loader adds a base to each) controls how often a unit fires: a unit fires on a tick when its per-tick random number falls inside a window of width (aggression + 1) values.

## Units (all named in assets: `vehicles/*.3DB`, `ShapeData`, `Level_NN`, `Fichas/data`)
| Unit (level keyword, model) | Slots | Max per level | Kill weight (ENEMY) | Hit points / weak point | Start | Speed | Fire rule |
|---|---|---|---|---|---|---|---|
| Tank (`TANK`, MBT70) | 12 | 12 | 10 | no hit points; only cannon shells and missiles kill it (bullets do nothing) | ground, spawns 7500+ units out on its entry edge, only on land | drives a straight axis line inward, stops at random to aim and fire, no stop distance (SPEC-GAME-013); speed 20 | `r6` in [320, 320+t] (t = tank aggression, default 1..9): probability (t+1)/512 per tick while driving; `r6` 310/311 makes it turn |
| APC basic (`APC1`) | 4 | 4 | 6 | as tank (immune to bullets) | same as tank | ground | stops 2800 from the player, drops 6 soldiers |
| APC gun turret (`APC2`) | 4 | 4 | 11 (6 vehicle + 5 turret) | | | | |
| APC missile turret (`APC3`) | 4 | 4 | 11 | | | | |
| Jet (`JET`, F104) | 16 | 16 | 10 | 4 HP; part 0 tanks kills, body -2 | altitude 2000 + (0..6095) | 160 + (0..31) | `r6` in [500, 500+j] starts the return-to-arena run (then aim and gun burst every 2nd tick); `r6` 100/300/400 change course or altitude (SPEC-GAME-053) |
| Bomber (`BOMBER`, B58) | 9 | - | 0 (friendly, only with key B) | 4 HP | altitude 2240 + (0..4095) | 200 | raid of 9 from key B; 4 bombs each, hurt soldiers and the player only (SPEC-GAME-027) |
| Cobra gunship (`COBRA`) | 12 | 12 | 10 | 8 HP; part 0 engine/tubes kills; body_primary -2; body_secondary -1 | altitude 1500 + (0..2047) | 140 | gun burst when `r7` in [40, 40+g] (g = helicopter-gun aggression); rocket run when `r7` in 50..53 (fixed); `r7` 20 turns, 30 changes altitude |
| CH53 transport (`CH53`) | 8 | 8 | 6 | 8 HP, same part rule | helicopter, lands soldiers | | carries up to 16 soldiers (`troops1`, `troops2`) |
| C130 transport (`C130`) | 8 | 8 | = `troops1 + troops2` (soldier count) | 8 HP, same part rule | altitude 4000 + (0..2047) | 140 | does not shoot; paratroopers and prize boxes dropped over `passes` flyovers |
Weights come from the level loader (it sums them to get the level's ENEMY total) and from the kill code (same values). Max per level: from the `(maximum N)` comments in the level files and slot counts. Speeds are units per tick.

## Entry edges
Level keywords `North`, `South`, `East`, `West` (one per unit group, written after the group) set the edge for all units of that type; none set means a random edge per unit. Edge number: North 1 (starts at large negative Z, heading 180 deg), South 2 (positive Z, heading 0), East 3 (positive X, heading 90), West 4 (negative X, heading 270). Start offset is 7500 plus a random 0..2047 beyond that edge line and a random 0..16383 along it (minus 8192). Air units start further out (about 32000 for jets, 65000 for bombers).

## Delay and spawn
`Delay n` before an `Object`/`ObjectInc` holds that unit back for n ticks after level start (units without Delay are present at once). The ENEMY total counts all units whether present or delayed. (likely)

## Transport units
`troops1`, `troops2` = soldier counts (each capped at 16); `hdrop`, `adrop`, `pdrop`, `mdrop` = number (0..4 each) of health, ammo (bullets), shell and missile prize boxes; `passes` = flyovers (1..127, default 1); `alternate` = drop side alternates; `far` = fly a farther route. Parachute and ground soldier shapes exist in `ShapeData` (`Parachute`: part `soldier`; `BoxAir`, `BoxGround`: part `box`).

## Level ramp (all 99 level files parsed)
- Ammo values per level: bullets 0..500, shells 0..20, missiles 0..20, flares 0..20 (night levels give flares).
- Aggression per slot ranges 3..9 (tank/heli gun/heli rocket), 4..9 (jet).
- Day vs night: 73 levels day, 19 with `Spotlight` (night), `AltGun` in 75, `AltGun2` in 17, `Bombers` in 30. Crosshair in all 99. Level 1: 3 APC1 + 2 cobras, ammo 400 / 5 / 10 / 0, aggression 3 4 3 3. Level 50: 12 tanks, 8 APC, 13 jets, 12 cobras, 8 CH53, 1 C130.

## Open questions
- Exact state machines and turn rates (tank 20 per tick is a state value whose meaning is not fixed: speed or turn rate).
- Soldier behaviour (walk speed, grenades, rifle damage); `Rifle.wav`, `Grenade64x64.t24` suggest rifles and grenades.
- Prize drop rules when an enemy dies.
