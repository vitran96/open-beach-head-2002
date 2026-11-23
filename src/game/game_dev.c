#include "game_dev.h"
#include <stdio.h>
#include <string.h>

/* name, menu label, kind, view. Bodies are filled by DBG-02..12. */
#define ITEMS(X) \
    X(invulnerable, "Invulnerable", DK_TOGGLE, 0) X(infinite_ammo, "Infinite ammo", DK_TOGGLE, 0) \
    X(kill_next, "Kill next", DK_RUN, 0) X(kill_all, "Kill all", DK_RUN, 0) X(spawn, "Spawn", DK_RUN, 0) \
    X(level_set, "Level: set", DK_VALUE, 0) X(level_skip, "Level: skip", DK_RUN, 0) \
    X(time_pause, "Time: pause", DK_TOGGLE, 1) X(time_step, "Time: step", DK_VALUE, 1) X(time_scale, "Time: scale", DK_VALUE, 1) \
    X(hitboxes, "Show hitboxes", DK_TOGGLE, 1) X(counters, "Overlay counters", DK_TOGGLE, 1) X(free_fly, "Free-fly camera", DK_TOGGLE, 1) \
    X(force_game_over, "Force game over", DK_RUN, 0) \
    X(hide_flash, "Hide muzzle flash", DK_TOGGLE, 1) X(hide_shadows, "Hide shadows", DK_TOGGLE, 1) X(hide_particles, "Hide particles", DK_TOGGLE, 1) \
    X(hide_hud, "Hide HUD", DK_TOGGLE, 1) X(hide_gun, "Hide gun model", DK_TOGGLE, 1) X(hide_sky, "Hide sky", DK_TOGGLE, 1) \
    X(seed_restart, "Seed + restart", DK_VALUE, 0)

#define ROW(n, l, k, v) { #n, l, k, v },
const DevItem DEV_ITEMS[] = { ITEMS(ROW) };
int dev_nitems(void) { return (int)(sizeof DEV_ITEMS / sizeof *DEV_ITEMS); }

int dev_find(const char *name) {
    for (int i = 0; i < dev_nitems(); i++) if (!strcmp(DEV_ITEMS[i].name, name)) return i;
    return -1;
}

int (*dev_view_hook)(int, const DevArgs *, char *, size_t);

int dev_action(Game *g, int id, const DevArgs *a, char *out, size_t n) {
    (void)g;
    int r = -1;
    if (id < 0 || id >= dev_nitems()) snprintf(out, n, "unknown action");
    else if (DEV_ITEMS[id].view && dev_view_hook) r = dev_view_hook(id, a, out, n);
    else snprintf(out, n, "not implemented");   /* empty body until its DBG card */
    printf("obh-dev: %s -> %s\n", id >= 0 && id < dev_nitems() ? DEV_ITEMS[id].name : "?", out);
    return r;
}
