# Behaviour: scoring, prizes, high scores
- Card: P1-16   - Author tier: elephant   - Date: 2026-11-22
- Sources: `BH2.exe` 0x4021C4, 0x4154B7, 0x429201, 0x4291B5; `BH2002.ini`; `bh2.ews` strings
- Status: draft. `static-only`.

**There is no points counter in the game.** The "score" is the level reached. BH2.exe keeps no score variable that is displayed or saved; at exit it writes `BeachheadOut` = `<end state> <level number>` and the menu keeps the high-score table (`BH2002.ini` `[SCORES]`, defaults 50, 30, 25, 20, 15, 13, 11, 9, 7, 5, ten names `[NAMESCORES]`), which the defaults suggest is level-based (assumption, `likely`).

## ENEMY meter (progress inside a level)
Level total (computed at load, `0x429201`): TANK 10, APC1 6, APC2 and APC3 11 (loader total; at kill time the 6 is only subtracted while the soldiers are still aboard, the +5 for APC2/3 always: `behaviour-damage.md` section 2), JET 10, COBRA 10, CH53 6 each, plus for each C130 the sum `troops1 + troops2`. Each kill subtracts its weight (jets 10, tanks 10, cobras 10, CH53 6, APC vehicle 6 / turret 5, C130 soldiers 1 each, destroying an enemy shot 1). The level ends when the remaining value reaches zero (the HUD bar is remaining / total).

## Prizes (pickups)
Four kinds, each four slots (0x1C6..0x1D5), collected by shooting the falling box (`BoxAir` / `BoxGround`):
| Kind | Slots | Effect |
|---|---|---|
| shield | 0x1C6-0x1C9 | +15 shield (cap 100) |
| bullets | 0x1CA-0x1CD | +50 bullets |
| shells | 0x1CE-0x1D1 | +4 cannon shells |
| missiles | 0x1D2-0x1D4 | +2 missiles |
Each collect plays `Prize.wav` and starts a 150-tick on-screen message timer. (likely) Prize counts per level come from `hdrop adrop pdrop mdrop` on the C130 groups (0..4 each; health, ammo, shell, missile).

## Level progression
Win: level + 1 (the same process loads the next level file; level numbers 100+ reuse `Level_91..`). Lose or Esc: exit to menu with state 0 or 1. Max 99 distinct levels. There are no lives; one death ends the run.

## Open questions
- How the menu converts `BeachheadOut` into a high-score entry (needs analysis of `bh2.ews`).
- Whether any bonus for remaining shield or ammo exists (none found in BH2.exe).
