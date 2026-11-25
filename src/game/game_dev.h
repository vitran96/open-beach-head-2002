/* Dev action table (SPEC-DEBUG-006): the one list the cheat menu and the control channel's `cheat` command both use.
   Compiled only with OBH_DEV (SPEC-DEBUG-001). Sim actions live in game_dev.c (no raylib); view actions are
   handled through dev_view_hook, set by src/engine/dev_overlay.c. */
#ifndef OBH_GAME_DEV_H
#define OBH_GAME_DEV_H
#include "obh/game.h"
#include <stddef.h>

typedef enum { DK_RUN, DK_TOGGLE, DK_VALUE } DevKind;
typedef struct { const char *name, *label; DevKind kind; int view; } DevItem;   /* view: handled by the engine, not the sim */
typedef struct { int on; double value; double x, z, dist; int has_pos; int which;
    int slot, has_slot; int has_yaw; double yaw; int has_pitch; double pitch; int has_y; double y;   /* optional (SPEC-DEBUG-101..104): has_slot = unset (menu leaves it 0) */
    int hold; int all; int kind_filter; } DevArgs;   /* hold 0/1/2 for spawn; all, kind_filter (GameKind or 0) pick the units of `hold` */
/* value: item value (spawn: kind index, level_set: level, seed_restart: seed, time_scale: exponent of 2, time_step: ticks);
   spawn at world x,z when has_pos, else dist (default 3000) in front of the gun; which: set_ammo weapon (0 all, 1 bullets .. 4 flares). */

extern const DevItem DEV_ITEMS[];
int dev_nitems(void);
int dev_find(const char *name);   /* index or -1 */
const char *dev_kind_name(int kind);   /* GameKind name for state dumps and counters */
int dev_spawn_kind(const char *name);
int dev_spawn_kind_gk(int index);       /* GameKind of a spawn kind index */   /* spawn kind index from its name (case-insensitive) or -1 */
extern unsigned dev_restarts;   /* bumped when an action restarted the sim (the engine resets its effects) */
extern int (*dev_view_hook)(int id, const DevArgs *a, char *out, size_t n);
/* Run action id. 0 = ok, <0 = error; out gets a one-line result (also logged as "obh-dev: ..."). g may be NULL for view actions. */
int dev_action(Game *g, int id, const DevArgs *a, char *out, size_t n);
unsigned dev_state_hash(const Game *g);   /* FNV-1a of the evolving sim state (SPEC-DEBUG-057) */
#endif
