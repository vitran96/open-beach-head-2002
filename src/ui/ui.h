/* Front-end (raylib): drawing, input, music, config persistence. Logic lives in ui_flow.c / ui_data.c. */
#ifndef OBH_UI_H
#define OBH_UI_H
#include "ui_flow.h"
#include "obh/game.h"

void ui_init(void);                          /* after InitWindow + sfx_init */
void ui_shutdown(void);
UiScreen ui_screen(void);
/* One menu frame (own Begin/EndDrawing) for every screen except PLAYING. Returns UA_START / UA_QUIT / UA_NONE. */
UiEvent ui_frame(void);
void ui_set_overlay(void (*draw)(void));    /* drawn over the front-end just before EndDrawing (dev menu) */
void ui_abort_start(void);                   /* a start request failed: back to MAIN */
void ui_game_started(Game *g);               /* apply settings to the sim, stop music */
void ui_level_won(const Game *g, int level);
void ui_game_over(const Game *g, int level, int died);   /* persists settings; died = lost (not an Esc quit); moves to MAIN (FILE open) or SCORES */
void ui_pin_window(void);                     /* --size / screenshot runs: keep Width/Height/Fullscreen of obh.ini as they are */
void ui_canvas_to_window(float cx, float cy, float *wx, float *wy);   /* 640x480 canvas coordinate -> window pixel (control-channel mouse) */
int  ui_widescreen(void);                     /* obh.ini Widescreen (SPEC-ENGINE-062) */
int  ui_render_pct(void);                     /* obh.ini RenderScale as percent (SPEC-ENGINE-068) */
int  ui_textures(void);                      /* always 1: the original Texturas ini value has no consumer (SPEC-UI-090) */
int  ui_debug_goto(const char *name);        /* --ui-screen NAME for screenshots; 0 = ok */
void ui_set_dt(float dt);                    /* >= 0: front-end frame time in seconds instead of the wall clock; < 0 = real (control channel, SPEC-DEBUG-085) */
const UiFlow *ui_flow_view(void);            /* read-only views for the control channel `state.ui` */
const UiConfig *ui_config_view(void);
int  ui_hover(void);                         /* button id under the mouse, 0 none */
#endif
