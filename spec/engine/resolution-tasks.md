# Resolution / upscale task cards (R-01..R-08)

**Status: IMPLEMENTED** (R-04..R-06 landed in one commit; see `spec/engine/resolution.md` implementation notes).

Spec: `spec/engine/resolution.md` (SPEC-ENGINE-060..071). Decision: ADR-0011. Every card: ponytail full, `ponytail:ponytail-review` before commit, build via `scripts/build.mjs` (max 4 jobs), no asset files touched (SPEC-ENGINE-070). Screenshots go to `out/shots/res/` (already under ignored `out/`).

Order: R-01 and R-02 in parallel -> R-03, R-04 (parallel) -> R-05 -> R-06 -> R-07 -> R-08.

| Card | Tier | Depends |
|---|---|---|
| R-01 fit math + unit test | goldfish | - |
| R-02 window modes, F11/Alt+Enter, `--size`, ini keys | elephant | - |
| R-03 front-end present + mouse + pointer via fit | elephant | R-01 |
| R-04 battlefield view rect, Hor+, Widescreen=0 | elephant | R-01 |
| R-05 HUD inside view rect, crosshair focal | goldfish | R-04 |
| R-06 offscreen output for screenshots + RenderScale | elephant | R-03, R-04 |
| R-07 screenshot sweep script | goldfish | R-02, R-06 |
| R-08 verification review | planner (elephant runs the commands) | all |

## R-01 Fit math and unit test (goldfish)
- Goal: pure C helpers for SPEC-ENGINE-060 and the hFOV of SPEC-ENGINE-062.
- Inputs: SPEC-ENGINE-060, -062; `tests/ui/CMakeLists.txt` as the pattern for a test target; root `CMakeLists.txt` (`add_subdirectory(tests/...)` list).
- Output: `src/engine/view_fit.h`, `src/engine/view_fit.c` (no raylib include), `tests/engine/test_view_fit.c`, `tests/engine/CMakeLists.txt` (compile `src/engine/view_fit.c` directly into the test, `add_test(NAME view_fit ...)`), one `add_subdirectory(tests/engine)` line in `CMakeLists.txt`; add `view_fit.c` to the engine library sources where `gfx.c` is listed.
- API: `typedef struct { float s; int x, y, w, h; } ViewFit; ViewFit view_fit(int out_w, int out_h, int log_w, int log_h); void view_unfit(const ViewFit *f, float px, float py, float *lx, float *ly); float view_hfov_deg(float aspect);`
- Acceptance: `scripts/build.mjs` builds, `ctest` passes with these vectors (log 640x480): 640x480 -> s1 (0,0,640,480); 800x600 -> s1.25 (0,0,800,600); 1024x768 -> s1.6 (0,0,1024,768); 1280x720 -> s1.5 (160,0,960,720); 1366x768 -> s1.6 (171,0,1024,768); 1600x900 -> s1.875 (200,0,1200,900); 1920x1080 -> s2.25 (240,0,1440,1080); 2560x1440 -> s3 (320,0,1920,1440); 3840x2160 -> s4.5 (480,0,2880,2160); 1300x980 -> s2 (10,10,1280,960); 500x400 -> s0.78125 (0,12,500,375). Inverse at 1920x1080: (960,540) -> (320,240), (240,0) -> (0,0). hFOV: 4/3 -> 53.13, 16/10 -> 61.93, 16/9 -> 67.38 (+-0.01).

## R-02 Window modes (elephant)
- Goal: SPEC-ENGINE-061.
- Inputs: `src/main.c` (`SetConfigFlags`, `InitWindow(800,600)`, arg parsing), `src/ui/ui.c` (`RES`, `apply_settings`, `ui_init`), `src/ui/ui_data.c/.h` (obh.ini load/save), `tests/ui/test_ui.c`.
- Output: those files. Flags add `FLAG_WINDOW_RESIZABLE` (not HIGHDPI, SPEC-ENGINE-069); `SetWindowMinSize(640,480)`; `--size WxH` and `--widescreen 0|1` (plain `--screenshot` ignores the user's ini, so the sweep needs a switch); ini keys `Width`, `Height`, `Fullscreen`, `Widescreen`, `RenderScale` load/save (round-trip in test_ui); F11 and Alt+Enter call `ToggleBorderlessWindowed()` in both menu and play loops; Enter is not delivered to the UI while Alt is held.
- Acceptance: test_ui round-trips the new keys (unknown/invalid values fall back to defaults); manual: window resizes freely, F11 and Alt+Enter toggle borderless both ways in menu and in play, `--size 1366x768` opens at that size, options rows still resize the window when not fullscreen.

## R-03 Front-end present via fit (elephant)
- Goal: SPEC-ENGINE-065 (pointer, absolute mouse), -066, -067 (canvas filter).
- Inputs: `src/ui/ui.c` (`present`, `ui_pause_frame` duplicate present, `mouse_canvas`, `pointer`, `RT`), `src/engine/view_fit.h`.
- Output: `src/ui/ui.c` only. One fit per frame from `GetScreenWidth/Height`; `present` and the pause path share one function; nearest at integer s, sharp bilinear otherwise (second RenderTexture of `640*floor(s) x 480*floor(s)`, nearest prescale, bilinear final; recreate only when floor(s) changes); `mouse_canvas` uses `view_unfit`; pointer drawn at `64*s`.
- Acceptance: `--ui-screen main --screenshot` and `--ui-screen options --screenshot` at 800x600, 1366x768, 1920x1080 (via R-02 `--size`): art box matches R-01 rects, bars black; manual: hover/click lands on the right options rows at 1366x768 and fullscreen.

## R-04 Battlefield view rect (elephant)
- Goal: SPEC-ENGINE-062, -063.
- Inputs: `src/engine/gfx.c` (`gfx_frame`, camera at line ~509: fovy from W/H), `src/engine/engine.h`, `src/main.c` (frame loop calls `gfx_frame`, `hud_draw`), `Widescreen` from R-02 (default 1 if R-02 is not merged yet).
- Output: those files. `gfx_frame` gets the view rect (whole render area, or `view_fit(...,640,480)` when Widescreen=0); fovy constant `2*atan(0.375)` deg; clear the whole window black, then scissor to the rect and clear the sky colour; `rlViewport` to the rect and, because `BeginMode3D` takes its aspect from the whole framebuffer, set the projection from the rect aspect with `rlSetMatrixProjection(MatrixPerspective(...))` after `BeginMode3D` (keep `T_NEAR`/`T_FAR`); the rect is passed on to `hud_draw` (signature change; the only caller is `main.c`).
- Acceptance: build passes; `--screenshot` level 1 at 800x600 has the same framing as before (horizon row and gun position within 1 px); at 1920x1080 Widescreen=1 the horizon sits at the same fraction of H as at 800x600 and the view is wider; Widescreen=0 shows 1440x1080 at x=240 with black bars and a circle-shaped object (e.g. a wheel or the crosshair) is not stretched.

## R-05 HUD inside the view rect (goldfish)
- Goal: SPEC-ENGINE-064.
- Inputs: `src/engine/hud.c` `hud_draw` (k, W, H, dx, dy, crosshair `sz/ox/oy` use W), the view rect parameter added in R-04.
- Output: `src/engine/hud.c` only. k = max(1, view_h/600); W, H from the view rect / k; translate by the rect origin; crosshair `sz/ox/oy` use `F = view_h*4/3/k` in place of W.
- Acceptance: build passes; level 1 screenshots at 800x600 show the same HUD positions as before; at 1920x1080 Widescreen=0 all HUD panels lie inside x 240..1680; crosshair height / H equal at 800x600 and 1920x1080 (+-1 px).

## R-06 Offscreen output and RenderScale (elephant)
- Goal: SPEC-ENGINE-068 and SPEC-ENGINE-071(b).
- Inputs: `src/main.c` (`save_shot` uses `LoadImageFromScreen`, frame loop), `src/engine/gfx.c`, `src/ui/ui.c` present, R-01..R-05 code.
- Output: those files. The present code takes an output size instead of reading the window, so `--screenshot` with `--size` renders the final frame into a RenderTexture of exactly WxH and exports that; RenderScale != 1 renders the battlefield into an offscreen target of view size x RenderScale and draws it bilinear into the view rect.
- Acceptance: `--size 3840x2160 --screenshot out/shots/res/l1-2160.png` on a smaller desktop writes a 3840x2160 PNG; `RenderScale=0.5` at 1920x1080 looks softer but same framing; `--perf` at 1920x1080 RenderScale 1.0 shows no frame-time regression against 800x600 beyond fill cost.

## R-07 Screenshot sweep (goldfish)
- Goal: one command producing the SPEC-ENGINE-071(c) set.
- Inputs: `src/main.c` header comment (switches `--size`, `--screenshot FILE [ticks]`, `--ui-screen NAME`, level selection), `scripts/build.mjs` for how scripts locate the binary, ADR-0007 (node .mjs).
- Output: `scripts/shots-resolution.mjs`. For sizes 640x480, 800x600, 1024x768, 1280x720, 1366x768, 1600x900, 1920x1080, 2560x1440, 3840x2160, each `--widescreen 1` and `0`, shoot `main`, `options`, level 1, level 9 into `out/shots/res/<shot>-<W>x<H>-ws<0|1>.png`; check each PNG's IHDR width/height equals the requested size; non-zero exit on any mismatch.
- Acceptance: script runs to completion, prints a table, 72 PNGs exist with correct sizes.

## R-08 Verification review (planner; elephant runs commands)
- Goal: sign off SPEC-ENGINE-060..071; flip `spec/engine/resolution.md` status to IMPLEMENTED.
- Inputs: R-07 output, `--perf` logs at 1920x1080 and 3840x2160, diff of all R cards.
- Output: status line and any follow-up items in `spec/engine/resolution.md`; ROADMAP Future bullet moved to done.
- Acceptance: checklist of SPEC-ENGINE-071 (a)-(e) all pass; `jj diff --stat` over the R cards shows no change under `src/assets/` and no binary/asset files; grep shows no `ExportImage`/file writes outside `out/` or the config/save dirs.
