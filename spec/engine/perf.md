# Renderer performance (SPEC-PERF)
Measured with `obh --perf [FRAMES]` (src/main.c; no vsync, no FPS cap, straight into the level, ignores user settings).
Every 120 frames it prints avg/max frame ms, a split (sim = game ticks, scene = entity -> draw lists + HUD fill,
submit = `gfx_frame` + HUD CPU time, swap = `EndDrawing`) and the last frame's counters from `gfx_stats()`.

- **SPEC-PERF-001** Draw-call budget: <= 1000 `DrawMesh` calls and <= 150 blend-state switches per frame (a 60 FPS GL 3.3 frame on a mid GPU spends ~3 ms CPU in the driver at that count). Counters: `draws`, `blends`, `sprite_tex` in `GfxStats`.
- **SPEC-PERF-002** No frame may build a mesh, material, texture or effect strip: `gfx_warm()` (called by `start_level`, and once in `--static`) builds all 536 Geometry.3D object meshes, their materials, the 256 texture slots and all FX strips. `builds` in the `--perf` output must stay at the object count (536) during play.
- **SPEC-PERF-003** No heap allocation per frame in the renderer: the sprite sort buffer is a grown static array.

## Measurements (2026-11-22, Intel Iris Xe via Mesa 26.2, 1024x768, MSAA 4x, Release-ish dev build)
| scene | models | draws | tris | blend switches | avg frame | max frame |
|---|---|---|---|---|---|---|
| level 1 start (no units in view) | 0 | 39 | 40.6k | 0 | ~1.1 ms (~900 FPS) | 9.8 ms |
| `--static` level 3 (units on a ring) | 9 | 65 | 44.9k | 9 | ~1.1 ms | first frame only (warm-up ~90 ms) |
| `--static` level 17 (most units seen) | 20 | 85 | 48.6k | 21 | ~1.4 ms | first frame only |
Terrain + sky + foliage cost 39 draws / 40.6k triangles; a model costs ~2.3 draws (one per texture group); sprites are batched by raylib and only
flush on texture/blend change (`sprite_tex`). Extrapolating 300 models + 300 sprites gives ~750 draws, inside SPEC-PERF-001, so 60 FPS on a real GPU is
met by budget; **draw merging and instancing were deliberately not done** (no measured need; revisit if `draws` > 1000 or CPU `submit` > 4 ms).
Before `gfx_warm`, the max frame time was 11-27 ms (first sight of each unit type built its mesh in the middle of a frame; builds grew 15 -> 25 in 4 s).
After: max 9.8 ms (first frame / window setup) and builds flat at 536.
Level load now pays the ~90 ms warm-up once (inside `start_level`).

Wine (MinGW build, host Mesa through `LD_LIBRARY_PATH=/usr/lib64`): headless render works, ~49 FPS reported by `DrawFPS` with the Wine GL translation layer; not a target.

## Not measured
Other GPUs, Windows/macOS native, long play sessions with many simultaneous effects (the sim only spawns units late; run `obh --level N --perf 20000` to see them), GPU time (only CPU submit and swap are timed).
