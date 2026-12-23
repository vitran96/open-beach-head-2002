/* Engine public interface: raylib renderer, HUD, input, sound. Coordinates are the game.h axes
   used directly in raylib (no axis flip: mouse-right = yaw decreasing then turns right on screen). */
#ifndef OBH_ENGINE_H
#define OBH_ENGINE_H
#include "obh/game.h"
#include "view_fit.h"
#include <raylib.h>

typedef struct { int slot; float x, y, z, yaw, yaw2; int bare; float ramp, pitch, roll, gun_pitch; } EngModel;  /* slot = Geometry.3D hull slot; yaw2 = turret / rotor angle; bare = hull without children; ramp/pitch/roll/gun_pitch = 3D poses */
enum { FX_TRACER, FX_EXPLODE_V, FX_EXPLODE_F, FX_EXPLODE_A, FX_FIRE, FX_DIRT, FX_BLOOD, FX_SMOKE,
       FX_SOLDIER, FX_SOLDIER2, FX_SHADOW, FX_FLARE, FX_GRENADE, FX_SMOKEB, FX_COUNT };
typedef struct { int kind; float x, y, z, size; int frame; float size_y, alpha; int row; float roll, hang, hang_yaw; } EngSprite;   /* frame: animation frame (wraps), FX_SMOKE: 1 = missile; alpha: smoke only; row: ring row = quad orientation (SPEC-ENGINE-097); roll, hang (carrier pitch), hang_yaw (carrier yaw): soldiers only, degrees. ExplodeV, DirtHit and fire: x y z = the middle of the bottom edge */
enum { HIDE_FLASH = 1, HIDE_SHADOWS = 2, HIDE_PARTICLES = 4, HIDE_HUD = 8, HIDE_GUN = 16, HIDE_SKY = 32 };   /* dev toggles (SPEC-DEBUG-017) */
typedef struct { float yaw, pitch, cannon_recoil, kick[4]; int weapon, altgun, spot, no_crosshair, hide; int fly; float fx, fy, fz, fyaw, fpitch; float shake; } EngView;   /* weapon 0 MG / 1 cannon / 2 pistol, altgun 0..2: picks the in-view gun models (SPEC-GAME-047); spot: night searchlight on; fly: dev free-fly camera at (fx,fy,fz) with fyaw/fpitch instead of the gun's eye (SPEC-DEBUG-015) */
typedef struct { int shield, ammo, ammo_max, enemy, enemy_total, level, flares, night, weapon;
                 int missiles, rail[2], bomber; } EngHud;   /* trailing fields: weapon group state (SPEC-ENGINE-006) */

/* gfx.c */
int  gfx_load_data(void);
void gfx_child_point(int child, float turret_yaw, float ramp, const float in[3], float out[3]);   /* child-local point -> parent model space with the pose draw_tree uses (tests) */
void gfx_hull_point(float roll, float pitch, float yaw, const float pos[3], const float in[3], float out[3]);   /* model-local point -> world with the hull pose gfx_frame draws (tests) */
void gfx_gun_point(int child, float gun_pitch, const float in[3], float out[3]);
int  gfx_drape(int obj, float x, float z, float yaw, const float *eye, float (*out)[5], int cap, int *tex);   /* SPEC-ENGINE-073 shadow triangles (x,y,z,u,v) */
int  gfx_init(void);                           /* loads Geometry.3D + maps; 0 = ok */
void gfx_shutdown(void);
void gfx_warm(void);                           /* build all meshes/materials/strips now (call at level load; idempotent) */
void eng_set_output(int w, int h);             /* final output size (screenshots at any size): all drawing goes to an offscreen WxH target; 0 0 = the window */
void eng_output_begin(void);                   /* inside BeginDrawing: redirect drawing to that target (no-op for the window) */
void eng_output_end(void);
Image eng_output_image(void);                  /* the finished frame as RGB (offscreen target, else the screen); caller UnloadImage */
void eng_out_size(int *w, int *h);
int  gfx_project(const float world[3], float out[2]);   /* world point -> pixel of the last drawn frame (output image coords); 0 when behind the camera or outside the view */
ViewFit gfx_view_rect(void);                   /* battlefield view in output pixels (SPEC-ENGINE-062); .s = view_h / 480 */
extern int gfx_widescreen, gfx_render_pct;     /* SPEC-ENGINE-062 (1 = whole window, 0 = centred 4:3), SPEC-ENGINE-068 (50/75/100/150/200) */
void gfx_frame(const EngView *v, int daytime, const EngModel *m, int nm, const EngSprite *s, int ns);
int  gfx_light_mask(int slot, float x, float z, int daytime, int spot_on, const float (*flares)[3], int nflares);   /* SPEC-ENGINE-078 per-object night light bitmask */
void gfx_spot(const EngView *v, float pos[3], float dir[3]);   /* player spotlight pose (SPEC-ENGINE-098) */
void sprite_axes(const EngSprite *s, Vector3 fwd, Vector3 *r, Vector3 *u);   /* right and up axis of a soldier quad (SPEC-ENGINE-105/107) */
Vector3 sprite_yaw_right(Vector3 fwd);        /* horizontal right axis of a soldier quad (SPEC-ENGINE-087) */
const float (*gfx_effect_uv(int kind, int row))[2];   /* corner UVs (TL, BL, BR, TR) of a ring row (SPEC-ENGINE-097) */
Color sprite_tint(int kind, int night);        /* billboard tint for a sprite kind (spec/re/day-night.md section 3) */
int  gfx_weapon_slots(int weapon, int altgun, int out[3]);   /* Geometry.3D slots of the in-view gun models */
void gfx_shatter(int slot, const float at[3], float pitch, float yaw, float roll, int chunk, const float (*pv)[6], int npv);   /* SPEC-ENGINE-091: hull display list cut into chunks of `chunk` records -> spinning pieces; pv = per piece rates + velocity */
int  eng_puffs_live(void);                     /* live ground-impact smoke puffs (tests) */
void gfx_shatter_step(void);                   /* one game tick of piece physics */
int  gfx_shatter_live(void);
float gfx_ground_cell(float x, float z);       /* nearest cell * 8 (shadow vertices, S3) */
float gfx_ground(float x, float z);            /* terrain height (SPEC-ENGINE-010), 0 outside */
void eng_view_dir(const EngView *v, float out[3]);   /* unit forward vector in original axes (for firing) */

/* Per-frame draw statistics of the last gfx_frame (for --perf); builds = lazy mesh builds so far. */
typedef struct { int models, draws, tris, blends, sprites, sprite_tex; unsigned builds; } GfxStats;
const GfxStats *gfx_stats(void);
extern void (*gfx_overlay3d)(void);   /* dev: called inside the 3D pass after the scene (hitboxes, SPEC-DEBUG-013) */

/* hud.c */
enum { HUD_BANNER_WON = 1, HUD_BANNER_LOST = 2 };
void hud_draw(const EngHud *h, int banners);
int  eng_banners(const Game *g);

/* input.c: mouse + keys -> GameInput (SPEC-GAME-040..046). Mouse is relative, accumulated and clamped to the neutral-point offset. */
typedef struct { float ox, oy, last_oy; GameInput in; } EngInput;
void input_poll(EngInput *s);                   /* every frame: accumulates deltas, latches key presses */
void input_take(EngInput *s, GameInput *out);   /* once per game tick: fills + clears the latched edges */
void input_recentre(EngInput *s);

/* Input seam (SPEC-DEBUG-032..034): every key/mouse read goes through these; each ORs raylib with an injection buffer that is
   empty unless the control channel fills it. Keys are raylib KEY_* codes, buttons MOUSE_BUTTON_* (0 left, 1 right).
   Mouse positions are window pixels (the caller converts menu canvas coordinates). */
int  in_key_pressed(int key);
int  in_key_down(int key);
int  in_mouse_pressed(int btn);
int  in_mouse_down(int btn);
void in_mouse_pos(float *x, float *y);
int  in_char(void);                             /* next typed character (0 = none): raylib's queue, then injected key presses */
int  in_any_key(void);                          /* a key pressed this frame (0 = none), as raylib GetKeyPressed */
enum { IN_PRESS, IN_DOWN, IN_UP };
int  in_gate(int on);                           /* on: key/mouse reads return nothing (a modal overlay owns input); returns the previous state */
void in_inject_only(int on);                    /* on: ignore the real mouse movement in input_poll (deterministic control runs) */
void in_inject_begin_frame(void);               /* call once per frame before injecting: ends last frame's one-frame presses */
void in_inject_key(int key, int action);        /* PRESS = down for one frame; DOWN = held until UP */
void in_inject_mouse(float x, float y, int btn, int action);   /* btn < 0: move only */

/* Window modes (SPEC-ENGINE-061): borderless fullscreen toggle, F11 / Alt+Enter handled by in_window_hotkeys once per frame. */
int  win_fullscreen(void);
void win_toggle_fullscreen(void);
void in_window_hotkeys(void);
int  in_alt_down(void);

/* dev_overlay.c: cheat menu (SPEC-DEBUG-004/005), only compiled with OBH_DEV; the main loop calls these under #ifdef OBH_DEV. */
void dev_overlay_enable(Game *g, int hint);     /* arms the Ctrl+Shift+D chord (default in OBH_DEV builds, --no-dev skips); hint: front-end shows how to open it */
int  dev_overlay_update(void);                  /* once per frame at the top: handles keys, returns 1 while open (sim paused, input gated) */
void dev_overlay_draw(void);                    /* between BeginDrawing and EndDrawing */
void dev_overlay_menu_draw(void);               /* front-end overlay: dev_overlay_draw plus the hint line (SPEC-DEBUG-051) */
int  dev_overlay_is_open(void);
int  dev_overlay_time_paused(void);             /* SPEC-DEBUG-012: dev time pause */
int  dev_overlay_take_steps(void);              /* ticks owed to the dev step action (consumed) */
double dev_overlay_time_scale(void);            /* 2^exponent, 1 = normal */
int  dev_overlay_hidden(void);                  /* HIDE_* bits */
void dev_overlay_view(EngView *v);              /* fills hide + free-fly camera; moves the camera by this frame's keys */

/* events.c: game events -> sounds + effect sprites; looping emitters */
int  eng_soldier_frame(const GameEnt *e);       /* sheet frame 0..305 (strip 0 = 0..206, strip 1 = 207..) */
void eng_hud(const Game *g, EngHud *h);         /* fills every HUD field from the game state */
void eng_events(const Game *g);                 /* call after each game_step */
void eng_loops(const Game *g);
typedef struct { EngModel *m; int nm, mcap; EngSprite *s; int ns, scap; } EngScene;
void dev_overlay_filter(EngScene *sc);          /* OBH_DEV: drops the sprites hidden by the toggles (SPEC-DEBUG-017); after eng_scene */
void eng_scene(const Game *g, EngScene *sc);   /* entities + live effects -> draw lists (caller provides arrays) */
void eng_fx_reset(void);
int  eng_armour_sound(int arg);

/* sfx.c */
enum { S_ANTIAIR, S_MACHINEGUN, S_TANK, S_TRUCK, S_JET, S_BOMBER, S_COBRA, S_CH53, S_C130, S_PRIZE,
       S_METALBIG, S_METALSHORT, S_RICOCHT1, S_RICOCHT2, S_RICOCHT3, S_RICOCHT4, S_PISTOL, S_RIFLE, S_MISSILE,
       S_CANNONCLOSE, S_CANNONFAR, S_EXCLOSE, S_EXFAR, S_EXMUFFLE, S_EXHIT, S_EXBIG,
       S_SOLDEAD1, S_SOLDEAD2, S_SOLDEAD3, S_SOLDEAD4, S_COUNT };
void sfx_init(void);
void sfx_shutdown(void);
void sfx_play(int s);                           /* one-shot, round-robin voices */
void sfx_explosion(float z);                    /* ExClose/ExFar/ExMuffle by |Z| (SPEC-ENGINE-034) */
void sfx_crash(float z);                        /* ExBig attenuated by |z| (SPEC-AUDIO-014) */
void sfx_toggle(void);
int  sfx_on(void);
/* loops: group 0 tank 1 apc 2 jet 3 bomber 4 cobra 5 ch53 6 c130; d = nearest active Chebyshev distance, <0 = none */
void sfx_loop(int group, float d);
void sfx_silence(void);
#endif
