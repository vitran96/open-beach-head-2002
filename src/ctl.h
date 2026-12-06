/* Control channel (SPEC-DEBUG-020..042): JSON lines over the platform socket, served from the main loop. OBH_DEV builds only. */
#ifndef OBH_CTL_H
#define OBH_CTL_H
#include "engine/engine.h"

enum { CTL_MENU, CTL_PLAY };
typedef struct {
    Game *g; EngInput *in; const int *screen;      /* screen: CTL_MENU / CTL_PLAY */
    int (*start)(int level, int has_seed, unsigned seed);   /* new run from any screen; 0 = ok */
    int (*ui_goto)(const char *name);              /* front-end screen jump; 0 = ok */
} CtlHost;

int  ctl_open(const CtlHost *h, const char *path);   /* 0 = ok; call after the window exists */
void ctl_close(void);
void ctl_frame(void);                 /* top of every frame: ends last frame's injected presses, finishes a step, reads commands */
int  ctl_take_steps(int play);        /* ticks a pending `step` wants this frame (play), or counts one front-end frame (!play) */
float ctl_menu_dt(void);              /* front-end frame time: 1/60 per stepped frame, 0 when paused and idle, -1 = wall clock (SPEC-DEBUG-085) */
int  ctl_paused(void);                /* `pause` on: the wall-clock accumulator is ignored */
void ctl_tick_input(GameInput *gi);   /* once per tick: held injected fields */
void ctl_tick_done(const Game *g);    /* once per tick, after game_step: event ring */
void ctl_after_draw(void);            /* after EndDrawing (or the front-end frame): completes a pending screenshot */
int  ctl_quit(void);                  /* `quit` was received */
#endif
