/* Front-end (raylib): drawing, input, music, config persistence. Logic lives in ui_flow.c / ui_data.c. */
#ifndef OBH_UI_H
#define OBH_UI_H
#include "ui_flow.h"
#include "obh/game.h"

void ui_init(void);                          /* after InitWindow + sfx_init */
void ui_shutdown(void);
UiScreen ui_screen(void);
/* One menu frame (own Begin/EndDrawing) for every screen except PAUSE/PLAYING. Returns UA_START / UA_QUIT / UA_NONE. */
UiEvent ui_frame(void);
void ui_set_overlay(void (*draw)(void));    /* drawn over the front-end just before EndDrawing (dev menu) */
/* Call inside BeginDrawing, after drawing the game, while screen == US_PAUSE. Returns UA_RESUME / UA_QUIT_GAME / UA_NONE. */
UiEvent ui_pause_frame(void);
void ui_pause(void);
void ui_abort_start(void);                   /* a start request failed: back to MAIN */
void ui_game_started(Game *g);               /* apply settings to the sim, stop music */
void ui_level_won(const Game *g, int level);
void ui_game_over(const Game *g, int level, int died, int completed);   /* persists settings; died = lost (not an Esc quit); moves to MAIN/SCORES/END */
int  ui_textures(void);                      /* always 1: the original Texturas ini value has no consumer (SPEC-UI-090) */
int  ui_debug_goto(const char *name);        /* --ui-screen NAME for screenshots; 0 = ok */
#endif
