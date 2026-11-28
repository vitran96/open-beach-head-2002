# 0011. Logical canvases with native-resolution output for upscaling
- Status: accepted (deferred by ADR-0012 until Phase F exited; released, WP7)
- Date: 2026-11-22
## Context
Players want common sizes up to 3840x2160 and borderless fullscreen. The original assets are fixed-size: 640x480 4:3 front-end TGA art, raw `.t24` textures, fixed sprite strips; the original renders at 640x480..1024x768. The port already draws the front-end into a 640x480 canvas and letterboxes it; the battlefield draws straight to the window with a fixed hFOV. Spec: `spec/engine/resolution.md` (SPEC-ENGINE-060..071).

Options considered:
1. **One fixed 1920x1080 canvas for everything, scaled to the window.** Simple single present. But 640x480 art inside it is 2.25x (non-integer anyway), 1366x768/1600x900/2560x1440 get a non-integer rescale of the whole frame including 3D (blur), 4:3 windows get a 16:9 box with a 4:3 box inside it, 3840x2160 shows a 1080p image (2x, soft for 3D), and every frame pays an extra full-screen copy.
2. **Original-size canvas (800x600 or 640x480) for everything, scaled.** Most faithful, but 3D at 4K is a 4.8x..6x blow-up of a 2002 frame.
3. **Logical canvases, native output.** Front-end stays a 640x480 canvas presented with one fit rule (integer when close, else sharp bilinear). The battlefield renders at the view rect's native pixels (x optional RenderScale), with fixed vertical FOV (Hor+) and the HUD laid out on the 640x480 base inside the view rect.
## Decision
Option 3. One pure fit function (SPEC-ENGINE-060) is shared by present, mouse mapping and screenshots. Widescreen (Hor+) is the default; `Widescreen=0` pillarboxes the battlefield to 4:3 for the original look. RenderScale covers weak GPUs (0.5 at 4K = exact 2x of 1080p) and supersampling. At RenderScale 1.0 there is no offscreen pass for 3D, so MSAA and the current cost stay as they are.

Cost at 4K: 8.3 Mpx x MSAA 4x for a scene of a few hundred draw calls (`spec/engine/perf.md` measures ~1.1-1.4 ms at 800x600, CPU bound); fill rate is fine on discrete GPUs, integrated GPUs set RenderScale 0.5. Option 1 would cost a fixed 1080p render plus a 4K copy, but looks worse at every non-1080p size.

Assets are never modified: all scaling is GPU draw-time; any future derived cache lives under `out/` only (ADR-0002, ADR-0006).
## Consequences
- Two presentation paths (canvas, battlefield view) instead of one, both driven by the same fit math; a unit test pins it.
- Screenshots at arbitrary sizes need an offscreen output target (R-06), which lacks MSAA, so test shots differ slightly from on-screen frames.
- HiDPI: the OS scales the window (HIGHDPI flag not requested); native HiDPI is a later item.
- The video options page keeps its three original rows; other sizes are reached by resize, F11/Alt+Enter, `--size` or `obh.ini`.
- **Front-end display mode (`UI-16`, deliberate difference):** `bh2.ews` (`0x40d6a5..0x40d6d8`, `0x401ae4..0x401b5c`, `0x40c2b0..0x40c301`) creates a `WS_POPUP | WS_VISIBLE` window and calls `IDirectDraw7::SetDisplayMode(ResX, ResY, 16, 0, 0)` from `BH2002.ini [SCREEN]` (defaulting to `640x480`, independent of `[SETTINGS] Resolution` which only `BH2.exe` uses). Our single-process port keeps the `640x480` front-end canvas upscaled into the shared window via `view_fit` (`src/main.c`, `src/ui/ui.c`) rather than resizing the desktop/window to `640x480` between menu and gameplay (pending maintainer confirmation).
