# Level_NN scripts
- Status: draft   - Source: spec/re/fmt-level.md   - Code: src/assets/level.c

Requirement IDs are stable. "Verify" names the check (T = unit test in tests/assets/test_assets.c, S = smoke test `obh-view --check` over real assets).

| ID | Requirement | Verify |
|----|-------------|--------|
| SPEC-ASSET-040 | Level files are tokenised by whitespace; case-sensitive keywords; unknown tokens (including misspellings such as `pasess`, `Far`, `//Delay`) are silently skipped; parsing stops at `End`. | T, S |
| SPEC-ASSET-041 | A numeric argument that is not a number is not consumed and the previous value stays (e.g. bare `mdrop`). | T |
| SPEC-ASSET-042 | `Ammo` (4 values, clamped 500/20/20/20), `Aggression` (4 raw values, defaults 1,3,3,3), flags `Daytime`, `Crosshair`, `Bombers`, `AltGun`/`AltGun2` (last wins). `Spotlight` counts only when `Daytime` has not yet been read. | T |
| SPEC-ASSET-043 | `Object <KIND>` starts a unit group at the kind's first slot (TANK 0x25, APC1 0x49, APC2 0x4d, APC3 0x51, JET 0x75, BOMBER 0x85, COBRA 0x8e, CH53 0xb2, C130 0xd2) and activates it; `ObjectInc` activates the next slot with no per-kind bounds check (overrun is kept). | T |
| SPEC-ASSET-044 | `Delay n` sets the current unit's delay and clears its active flag; a unit exists if active==1 or delay>0 (so `Delay 0` removes it). | T |
| SPEC-ASSET-045 | `North/South/East/West` set side code 1..4 for the group of the current slot (the three APC kinds share one group); a slot outside every group (orphaned overrun) is ignored. | T |
| SPEC-ASSET-046 | After `Object C130`/`ObjectInc`, `passes` (0 becomes 1, max 127, default 127), `troops1`/`troops2` (max 16), `hdrop adrop pdrop mdrop` (max 4), `alternate`, `far` apply to that plane. Negative values clamp to 0 (assumption). | T |
| SPEC-ASSET-047 | The per-unit class code is 4 for slots 0x75-0x8d, 8 for 0x8e-0xd9, else 0. | T |
| SPEC-ASSET-048 | Threat total = 10 per tank, 6 APC1, 11 APC2/APC3, 10 jet, 10 cobra, 6 CH53, plus troops1+troops2 per existing C130, over in-range slots only. It equals the P1-10 probe for all 99 levels. | T, S |
| SPEC-ASSET-049 | `Level_%02d` for 1..99 resolves through the asset resolver; all 99 shipped files parse. | S |
