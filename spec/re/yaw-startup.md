# Start-up yaw drift (RUL-18, Z1)

Date 2026-12-04. Method: existing traces (`out/trace/lock-*-s1/ticks.bin`), `objdump -d -M intel out/assets/BH2Game/BH2.exe`, no REA/Ghidra call, no code changed.

## Result in one paragraph

The "drift" is **not in any existing trace and is not a game rule**. All 18 `lock-*-s1` traces (300..3000 ticks each) hold camera yaw `180.0` and pitch `0.0` on every tick. The original only drifts when the OS cursor is not at the fixed neutral point (320,240) at the first main-loop read: at 800x600 and 1024x768 `WinMain` puts the cursor off-neutral on purpose-by-accident, and the cursor then stays there (nothing re-centres it), so yaw turns at a constant rate until the player moves the mouse. The probe (`tools/bh2-probe/probe.c:164` `fake_cursor`) hides it by returning exactly (320,240) (plus scripted dx/dy), so the lockstep baselines contain no drift. The arithmetic of the yaw writer is already identical to ours (checked below), so there is no float/double or order-of-operations error to fix. RUL-18 therefore stays a deliberate difference unless the maintainer wants the quirk reproduced; if so, the port plan below applies and one new trace (cursor offset (80,60)) proves it.

## Evidence from traces

Entity slot `0x13` (Mount) receives the **unshaken** camera yaw/pitch every tick (`0x401abf..0x401ae6`, SPEC-GAME-044), so `yaw_deg` (+0x48) and `pitch_deg` (+0x44) of slot `0x13` in `ticks.bin` are the player's yaw/pitch per tick.

Command: a node loop over each `ticks.bin` reading slot `0x13` (decode.mjs shows one tick per call, e.g. `node tools/trace/decode.mjs out/trace/lock-tank-s1/ticks.bin --tick 0 --slot 0x13`: `yaw_deg 180.0000`, `pitch_deg 0`). Over all ticks of apc1, apc1-long, apc2, apc3, apcbox, bomber, c130, ch53, ch53-long, cobra, jet, jet-long, sides, squad, squad-long, tank, tank-apc, tank-long: exactly one distinct value pair, `180.00000 0.00000`, for 100 % of ticks (counts 300, 1500, 1500, 1500, 2400, 1500, 300, 1500, 600, 600, 1500, 300, 300, 1500, 300, 1500, 3000, 300 resp. as listed in directory order). Soldier `yaw_deg` (which the original overwrites with the camera yaw, `0x41401d`) is ignored by the compare for the same reason (`compare.mjs` `ignoreYaw`).

So the premise of the card ("our yaw differs from the original during t=0..60") cannot be reproduced from existing traces: both sides are constant 180. Ours also starts at `g->yaw = 180`, `g->pitch = T_START_PITCH 0.0f` (`src/game/game.c:279`, test `test_game.c:49`).

## What the original does (bytes)

| Address | Fact |
|---|---|
| `0x462254` | `screen_width_px` (exe-names.tsv) |
| `0x401326..0x40137a` | Three compares of width against `0x280` (640), `0x320` (800), `0x400` (1024); each calls `SetCursorPos` (IAT `0x47b280`, args pushed y then x) with (320,240), (400,300), (512,384). |
| `0x4018b5` | Per tick `GetCursorPos` (IAT `0x47b288`) into `0x476c48` (x), `0x476c4c` (y). Absolute screen coordinates, not client. |
| `0x4018e4..0x4018ff` | `X = cx - 0x140` -> `0x44a9c8`; `Y = cy - 0xf0` -> `0x44a9cc`. Neutral is fixed (320,240) at every resolution. |
| `0x401905..0x401957` | Clamp X to [-320 (`0xfffffec0`), 319 (`0x13f`)], Y to [-240 (`0xffffff10`), 239 (`0xef`)]. |
| `0x401834..0x4018a9` (previous values) | `[0x477c40]` <- previous X, `[0x44ab40]` <- previous Y, saved before the new read (`0x40189d`, `0x4018a9`); both are `.bss` zero at start. |
| `0x40195d..0x401985` | `0x44abb8 = X - prevX` (not used for yaw); `dy = Y - prevY` -> int `0x44abb4` -> `fild` -> float `0x45fc3c`; X -> float `0x463048`. |
| `0x401997..0x4019b4` | Tight mode (`[0x44a9d0] == 0`): `yaw = yaw - X * 0.02f` (`0x43b030` = `0x3ca3d70a` float 0.019999999552965164), x87: product in extended precision, subtract in extended, one rounding on `fstp dword [0x447828]`. |
| `0x4019bc..0x4019f4` | Loose mode: `yaw = (double)yaw - ((|X / 20.0|) * X * 0.02f * 0.1)` (`0x43a008` = 20.0, call `0x430130` = fabs, `0x43a010` = 0.1), rounded once to float. |
| `0x4019fa..0x401a35` | Pitch: `[0x44aba8] == 0`: `pitch = pitch - dy * 0.2` (`0x43a018` = 0.2 **double**); else `+`. Stored float `0x447824`. |
| `0x401a3b..0x401a72` | Pitch clamp: `> 80.0` (`0x43a020`) -> `0x42a00000`; `< -25.0` (`0x43a028`) -> `0xc1c80000`. |
| `0x401a75..0x401abf` | Yaw wrap: `< 0.0` (`0x43a030`) add 360.0 (`0x43a038`); `<= 360.0` kept, `> 360` subtract 360. One step each, no loop. |
| `0x4296d8` | Level load writes yaw `0x447828` = `0x43340000` = 180.0f. Pitch `0x447824` is never written there (bss 0.0f). Previous X/Y (`0x477c40`, `0x44ab40`) are not reset at level load. |

Nothing else writes yaw during play except the hit-shake read in `CamMatrix` (`0x403d26`, which does not modify `0x447828`).

## The exact drift, derived (not observed in any trace)

Yaw is a rate (`yaw -= X * 0.02f` per tick) and X is the held offset, so with the OS cursor frozen at the `SetCursorPos` point and no mouse movement:

- 640x480: (X,Y) = (0,0). No drift. This is what the probe produces.
- 800x600: cursor (400,300) -> X = 80, Y = 60. Yaw falls 1.6 deg per tick every tick (178.4, 176.8, 175.2, ... as floats: 178.39999390, 176.79998779, 175.19998169, 173.59997559; tick 59: 83.99984741; tick 60: 82.39984893; wraps through 0 -> +360 after about 112 ticks, then keeps turning forever, 1.6 deg/tick = about 51 deg/s at 32 ticks/s). Pitch: tick 0 only, `dy = 60 - 0` -> `-12.0`; afterwards `dy = 0`, pitch holds -12 (matches the Wine observation in SPEC-ENGINE-050).
- 1024x768: cursor (512,384) -> X = 192, Y = 144. Yaw falls 3.84 deg/tick (176.16, 172.32, ...); pitch tick 0: `-28.8` -> clamped to `-25.0`.
- Any mouse movement changes X and ends the constant rate (the offset is the new cursor position, it does not accumulate). The "drift" is therefore not limited to ticks 0..60; it lasts until the first mouse move. This matches Wine reports of a view that spins at start.

Float check (node, float32 emulation): for X = 80 and X = 192, 61 ticks, original order (`fround(yaw - X*k)`, product exact in extended) vs ours (`fround(yaw - fround(X*k))`): **0 differing ticks**. Pitch tick 0 (-12): original `0.2` double vs ours `0.2f`: both -12.0. So there is no precision gap at the values that matter. Remaining sub-ULP differences, none visible in the tested range: pitch uses a double constant 0.2 in the original and `0.2f` in ours (`game.c:412`), and loose mode uses `0.02f * 0.1` in extended precision against our `0.002f` in float (`game.c:409`); a faithful port would use `(double)` arithmetic there (cheap, no test needs it today).

## Why the existing "deliberate" call stands (open for the maintainer)

Reproducing the drift means shipping a start where the view spins and the pitch is -12 (or -25) until the player touches the mouse, which is a window/OS-cursor accident of the original at 800x600+; our window is resizable and uses relative mouse motion (SPEC-GAME-040: "the true screen centre mapped to zero offset, which is the intent"). KNOWN-GAPS.md line 44 and scorecard `RUL-18` already record it as deliberate. The only open maintainer decision: keep `differ (deliberate)` (recommended), or add an opt-in "faithful start cursor" mode.

## Proposed spec ids (only if the opt-in mode is wanted)

- **SPEC-GAME-040b** Start cursor offset: an optional start state `start_off = (X0, Y0)` (default (0,0); faithful values (80,60) at 800x600, (192,144) at 1024x768, (0,0) at 640x480, from `0x401326..0x40137a`) held as the mouse position until the first real mouse motion; previous X/Y start at 0 (so tick-0 `dy = Y0`).
- **SPEC-GAME-041b** Yaw/pitch arithmetic exactness: pitch step in double with constant 0.2, loose-mode step as `|X/20| * X * 0.02f * 0.1` in double, single rounding to float (`0x4019bc..0x4019f4`, `0x401a05..0x401a35`).

## Port plan (signatures only)

1. `src/game/game.c` (aim block at 408..412): take the held offset from the input struct as today (`in->mouse_x`, `in->mouse_dy`); no change to the formula for 041a. For 041b change the two constants to double arithmetic.
2. `src/engine/input.c` (`input_poll`, around line 83): an `input_set_start_offset(int x0, int y0)` hook used only by the opt-in mode and tests; until the first real motion `out->mouse_x = x0` and `s->last_oy` starts at 0 so `mouse_dy = y0` on the first tick.
3. Default stays (0,0). No platform code outside `src/platform/`.

## What would prove it

- Unit (`tests/game/test_game.c`): with `mouse_x = 80`, `mouse_dy = 60` on tick 0 then 0, 61 ticks of `game_step`: yaw sequence equals the float values above (178.39999390, 176.79998779, ..., tick 60 82.39984893), pitch -12.0 from tick 0; same for (192,144): yaw 176.16, pitch exactly -25.0.
- New original trace (not in `out/trace/`, needed to claim `match` rather than only a derivation): run the probe with a scripted input whose every tick has `dx = 80`, `dy = 60` (`fake_cursor` returns `320 + dx`, `240 + dy`, so no probe change; the tick-0 `dy = 60` against zero previous gives the -12 pitch, later ticks `dy = 0` because the previous Y is now 60), on any 100-tick scenario, then read slot `0x13` yaw/pitch per tick: expect 178.3999939, 176.7999878, ... and pitch -12.0. Note the probe's scripted dy would have to be held at 60 (the cursor is absolute), which it is.
- Then compare to ours with the lockstep tool for slot `0x13` (extend `ours.json` to emit the Mount yaw/pitch, currently ignored by compare).

## Open questions

- Whether 800x600 is the original's default width (the Wine captures run at 800x600; the `bh2.ews` default not re-read here). Does not change the formula.
- Whether Windows' real fullscreen DirectDraw mode centres the cursor itself before `SetCursorPos` (no, the code sets it explicitly; the first `GetCursorPos` in the loop therefore reads the set point).
- The tick-0 read happens after `SetCursorPos` and window creation; if the cursor is clipped or the window is not at 0,0 under Wine the exact X/Y may differ; only a real-cursor capture (screenshot or probe without `fake_cursor`) can settle it.
