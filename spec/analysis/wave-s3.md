# Wave S3 Verification: Soldiers, Nearest-Cell Heights & Pool Bullets

- Scope: Wave S3 (`SPEC-GAME-101`, `SPEC-GAME-048`, `SPEC-GAME-014`; `spec/re/derived-2026-11-28.md` D19)
- Sources: `BH2.exe` disassembly (`objdump -d -M intel`), `tests/game/test_game.c`, and lockstep traces via `tools/trace/compare.mjs`

## 1. Lockstep Coverage (`RUL-02`, `AI-14`)

Command:
- First unit + full-level RNG stream from tick 0: `SCENARIO=<name> node tools/trace/compare.mjs`
- All soldier slots (positions + RNG; camera yaw ignored because `0x41401D` writes `0x447828` camera yaw into soldiers in states `2..0x45`): `SCENARIO=<name> KIND=soldier node tools/trace/compare.mjs`

Results (seeds `1..5`, ticks matched / ticks run from tick 0):

| Scenario | Mode | Ticks matched (seeds 1..5) | Notes |
|---|---|---|---|
| `apc1`, `tank`, `c130`, `jet` | default | `300/300` x5 each | 20/20 runs |
| `cobra`, `ch53` | default | `600/600` x5 each | 10/10 runs |
| `tank-long` | default | `3000/3000` x5 | — |
| `apc1-long`, `apc2` | default (`APC#0` + RNG) | `1500/1500` x5 each | — |
| `apc1-long` | `KIND=soldier` | `1500, 1146, 1500, 1500, 1500` | s2 t1146: `soldier#3` y 144 vs 136 at `z=1100.0` cell edge (`KNOWN-GAPS 66`) |
| `apcbox` | default (`APC#0` + RNG) | `2400/2400` x5 | — |
| `apcbox` | `KIND=soldier` | `2400, 1146, 2400, 1767, 2400` | s2 t1146 same cell edge; s4 t1767: orig keeps dead slot active in state 0 (`0x410BD0`, `KNOWN-GAPS 66`) |
| `squad` | default | `208, 273, 225, 299, 239` / `300` | first drop tick hang position (`KNOWN-GAPS 68`); no-hang `300/300` x5 |
| `squad-long` | `KIND=soldier` (hang ignored) | `669, 1500, 1500, 1500, 1500` (`6669/7500`) | s1 t669: `soldier#5` y 192 vs 184 at `x=-2499.9/-2500.0` cell edge from C130 x-drift `0.137` at t247 (`0x40347E` yaw matrix, `KNOWN-GAPS 66/68`) |

- **`RUL-02` (tick order):** Every lockstep scenario above runs from tick 0 with matching RNG streams across activation, AI, flight/shot pass, and meters (`SPEC-GAME-048`).

## 2. Byte-Verified Rules & Pinned Tests

- **`AI-17` (soldier grenades):** Grenade launch is inline in the soldier AI loop (`BH2.exe @ 0x4126AB` and `0x413194`: `cmp eax, 0x6b` -> `call 0x430230` (`rand`), `sar eax, 6`, `sub 0x100`), with no `cmd` deferral (`KNOWN-GAPS 72`). Cycle and flight are pinned by `test_grenadier_cycle` and `test_grenade_flight`; terrain end remains unmeasured (`KNOWN-GAPS 31, 33`) and grenade ground height still interpolates (`KNOWN-GAPS 66`).
- **`AI-20` (ownerless bullet pool `0x462260`):** `apcbox` seed 4 tick 1752 (`rand` caller `0x41662F`) shows an APC2 bullet killing a soldier. The loop checks player hit first at `0x416382` (post-move end point `< 300` from `(0, 800, 0)`) and then runs the soldier hit check at `0x4164C3` (below `Y 750`, states `2..0x29`), even on a tick that hit the player (`KNOWN-GAPS 73`). Pinned by `test_s3_bullets`.
- **`WPN-11` (nearest-cell terrain test for shells and pool bullets):** Inside `|x|, |z| < 15000`, the gun-shell pool (`0x476E00`) tests against the nearest terrain cell (`8 * hmap[...]`, `0x417C5C..0x417CD9`; outside that box only `y < 0` frees silently at `0x417C37`, `SPEC-GAME-014`). The bullet pool (`0x462260`) uses the same nearest-cell formula at `0x4158C3..0x41593B` (`SPEC-GAME-101`). Both are pinned across the cell boundary by `test_s2_shell` (`KNOWN-GAPS 66`).
- **`VIS-09` (soldier death states `0x40..0x42`):** The `0x3C` death-pose dispatch (strafe/run A -> `0x41`, B -> `0x42`, rifle hold `0x1E/0x26` -> `0x40`, else `rand>>13` -> `0x3D..0x3F`, 14 ticks) is verified from bytes and pinned by `test_s3_bullets`. The corresponding sprite frames (sub-frames `3..5` via frame table `0x476FA0`, read at `0x4223C2`, written at `0x4289CE`) were not checked visually on screen.
- **`AUD-10` (sound-flag gate `0x43B07C`):** `movsx reg, WORD PTR ds:0x43B07C; cmp reg, 1` gates the soldier death-sound roll (`0x41661A..0x41662A`) and the player-hit armour roll in both the bullet pool (`0x4163B5..0x4163C5`) and soldier rifle hit (`0x4120CC..0x4120DC`). Pinned by `test_s3_bullets` with `sound_on = 0`.
