/* Cheat menu (SPEC-DEBUG-004/005): Ctrl+Shift+D, drawn over everything. Items only call dev_action (SPEC-DEBUG-006).
   Inert unless dev_overlay_enable() was called (--dev). */
#include "engine.h"
#include "game/game_dev.h"
#include <raylib.h>
#include <stdio.h>

#define MAXI 64
static int enabled, open, sel;
static DevArgs args[MAXI];
static char result[96];
static Game *game;

void dev_overlay_enable(Game *g) { enabled = 1; game = g; }
int dev_overlay_is_open(void) { return open; }

static void run(int id) {
    if (dev_action(game, id, &args[id], result, sizeof result) < 0 && DEV_ITEMS[id].kind == DK_TOGGLE) args[id].on = !args[id].on;   /* failed toggle: undo */
}

int dev_overlay_update(void) {
    if (!enabled) return 0;
    int was = open;
    in_gate(0);   /* read the keys ourselves even while the gate hides them from game and front-end */
    if ((in_key_down(KEY_LEFT_CONTROL) || in_key_down(KEY_RIGHT_CONTROL)) && (in_key_down(KEY_LEFT_SHIFT) || in_key_down(KEY_RIGHT_SHIFT)) && in_key_pressed(KEY_D)) {
        open = !open; sel = 0; result[0] = 0;
    } else if (open) {
        int n = dev_nitems(), id = sel;
        if (in_key_pressed(KEY_ESCAPE)) open = 0;
        else if (in_key_pressed(KEY_DOWN)) sel = (sel + 1) % n;
        else if (in_key_pressed(KEY_UP)) sel = (sel + n - 1) % n;
        else if (in_key_pressed(KEY_RIGHT) && DEV_ITEMS[id].kind == DK_VALUE) args[id].value += 1;
        else if (in_key_pressed(KEY_LEFT) && DEV_ITEMS[id].kind == DK_VALUE) args[id].value -= 1;
        else if (in_key_pressed(KEY_ENTER) || in_key_pressed(KEY_KP_ENTER)) {
            if (DEV_ITEMS[id].kind == DK_TOGGLE) args[id].on = !args[id].on;
            run(id);
        }
    }
    in_gate(was || open);   /* the closing frame stays gated so Esc / D do not reach the game or front-end */
    return open;
}

void dev_overlay_draw(void) {
    if (!open) return;
    int n = dev_nitems(), h = 24 + 18 * (n + 2);
    DrawRectangle(4, 4, 260, h, (Color){ 0, 0, 0, 200 });
    DrawText("DEV-MENU", 12, 10, 18, YELLOW);
    for (int i = 0; i < n; i++) {
        char b[96]; const DevItem *it = &DEV_ITEMS[i];
        if (it->kind == DK_TOGGLE) snprintf(b, sizeof b, "[%c] %s", args[i].on ? 'x' : ' ', it->label);
        else if (it->kind == DK_VALUE) snprintf(b, sizeof b, "%s: %g", it->label, args[i].value);
        else snprintf(b, sizeof b, "%s", it->label);
        if (i == sel) DrawRectangle(8, 32 + 18 * i, 252, 18, (Color){ 90, 90, 0, 220 });
        DrawText(b, 12, 34 + 18 * i, 14, i == sel ? WHITE : LIGHTGRAY);
    }
    DrawText(result, 12, 36 + 18 * n, 12, GREEN);
}
