/* Every guessed or tunable engine value lives here (SPEC-ENGINE-004/005/006/007, SPEC-GAME-040..047). */
#ifndef OBH_TUNE_H
#define OBH_TUNE_H

/* camera (SPEC-ENGINE-003/004, SPEC-GAME-043) */
#define T_EYE_Y        820.0f
#define T_NEAR         10.0f
#define T_FAR          32700.0f
#define T_TICK_HZ      32.0f   /* SPEC-GAME-049: 31.25 ms per tick, what the original did on Windows (yt-tick-rate.md) */

/* input (SPEC-GAME-040..042); mouse is relative, accumulated and clamped to +-320/+-240 */
#define T_MOUSE_PX_SCALE 1.0f
#define T_YAW_TIGHT    0.02f
#define T_YAW_LOOSE    0.002f
#define T_PITCH_K      0.2f
#define T_PITCH_MIN   (-25.0f)
#define T_PITCH_MAX    80.0f

/* view-cone culling: models farther than R outside (half-diagonal FOV 33.5 deg + margin) are skipped */
#define T_CULL_R       2500.0f
#define T_CULL_ANG     40.0f

/* lighting: read from the display-list compiler, formulas live in gfx.c (lit_fs); no tunables left (SPEC-ENGINE-007) */

/* sprites: world sizes = Geometry.3D quad size x the per-effect scale in BH2.exe (SPEC-ENGINE-040); shadows are draped meshes (SPEC-ENGINE-073) */
#define T_SHADOW_LIFT  12.0f
#define T_FX_FPS       T_TICK_HZ   /* effect frames advance one per tick (frame counters in 0x4154B7) */
#define T_SOLDIER_W    128.0f   /* Geometry.3D objects 358..453: quad x -64..64, y 0..127 (SPEC-ENGINE-086) */
#define T_SOLDIER_H    127.0f

/* HUD (SPEC-ENGINE-006) base layout */
#define T_HUD_W        640
#define T_HUD_H        480
#define T_HUD_FONT     14.0f

/* sound (SPEC-ENGINE-030..033) */
#define T_SFX_LOOP_PERIOD_TICKS 1

/* texture mode overrides by Geometry.3D texture slot: 1 additive, 2 keyed(alpha), 3 multiply */
#endif
