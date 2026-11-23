/* Dev action table (SPEC-DEBUG-006): the one list the cheat menu and the control channel's `cheat` command both use.
   Compiled only with OBH_DEV (SPEC-DEBUG-001). Sim actions live in game_dev.c (no raylib); view actions are
   handled through dev_view_hook, set by src/engine/dev_overlay.c. */
#ifndef OBH_GAME_DEV_H
#define OBH_GAME_DEV_H
#include "obh/game.h"
#include <stddef.h>

typedef enum { DK_RUN, DK_TOGGLE, DK_VALUE } DevKind;
typedef struct { const char *name, *label; DevKind kind; int view; } DevItem;   /* view: handled by the engine, not the sim */
typedef struct { int on; double value; } DevArgs;   /* shortcut: spawn kind/x/z args are added by its own card (DBG-05) */

extern const DevItem DEV_ITEMS[];
int dev_nitems(void);
int dev_find(const char *name);   /* index or -1 */
extern int (*dev_view_hook)(int id, const DevArgs *a, char *out, size_t n);
/* Run action id. 0 = ok, <0 = error; out gets a one-line result (also logged as "obh-dev: ..."). g may be NULL for view actions. */
int dev_action(Game *g, int id, const DevArgs *a, char *out, size_t n);
#endif
