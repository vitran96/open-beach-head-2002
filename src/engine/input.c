#include "engine.h"
#include "tune.h"
#include <math.h>
#include <raylib.h>
#include <string.h>

/* ---- input seam: raylib reads OR injected state ---- */
enum { KEYS = 512, BTNS = 3, CHARQ = 16 };
static struct {
    unsigned char kpress[KEYS], kdown[KEYS], bpress[BTNS], bdown[BTNS];
    float mx, my; int mouse_set;
    int chars[CHARQ], nchars, anykey, caps;
} inj;

static int gated, inject_only;
void in_inject_only(int on) { inject_only = on; }
int in_gate(int on) { int p = gated; gated = on; return p; }
static int kok(int k) { return k >= 0 && k < KEYS; }
static int bok(int b) { return b >= 0 && b < BTNS; }
int in_key_pressed(int k) { return !gated && (IsKeyPressed(k) || (kok(k) && inj.kpress[k])); }
int in_key_down(int k) { return !gated && (IsKeyDown(k) || (kok(k) && inj.kdown[k])); }
int in_mouse_pressed(int b) { return !gated && (IsMouseButtonPressed(b) || (bok(b) && inj.bpress[b])); }
int in_mouse_down(int b) { return !gated && (IsMouseButtonDown(b) || (bok(b) && inj.bdown[b])); }
void in_mouse_pos(float *x, float *y) {
    Vector2 m = GetMousePosition();
    *x = inj.mouse_set ? inj.mx : m.x; *y = inj.mouse_set ? inj.my : m.y;   /* shortcut: injected position sticks until restart, no release */
}
int in_char(void) {
    int c = GetCharPressed();
    if (gated) return 0;
    if (c) return c;
    if (!inj.nchars) return 0;
    c = inj.chars[0]; memmove(inj.chars, inj.chars + 1, sizeof(int) * (size_t)--inj.nchars);
    return c;
}
int in_any_key(void) { int k = GetKeyPressed(); return gated ? 0 : k ? k : inj.anykey; }

void in_inject_begin_frame(void) { memset(inj.kpress, 0, sizeof inj.kpress); memset(inj.bpress, 0, sizeof inj.bpress); inj.nchars = inj.anykey = 0; }
void in_inject_key(int k, int a) {
    if (!kok(k)) return;
    if (a == IN_UP) { inj.kdown[k] = 0; return; }
    if (k == KEY_CAPS_LOCK && (a == IN_PRESS || !inj.kdown[k])) inj.caps ^= 1;
    if (a == IN_PRESS || !inj.kdown[k]) { inj.kpress[k] = 1; inj.anykey = k; if (k >= 32 && k < 127 && inj.nchars < CHARQ) inj.chars[inj.nchars++] = k; }   /* raylib KEY_A.. = ASCII capitals */
    if (a == IN_DOWN) inj.kdown[k] = 1;
}
void in_inject_mouse(float x, float y, int b, int a) {
    inj.mx = x; inj.my = y; inj.mouse_set = 1;
    if (!bok(b)) return;
    if (a == IN_UP) { inj.bdown[b] = 0; return; }
    if (a == IN_PRESS || !inj.bdown[b]) inj.bpress[b] = 1;
    if (a == IN_DOWN) inj.bdown[b] = 1;
}

void input_recentre(EngInput *s) { s->ox = s->oy = s->last_oy = 0; }

void input_poll(EngInput *s) {
    Vector2 d = inject_only ? (Vector2){ 0 } : GetMouseDelta();   /* control channel: the real pointer must not change the run */
    s->ox = fminf(fmaxf(s->ox + d.x * T_MOUSE_PX_SCALE, -320), 319);
    s->oy = fminf(fmaxf(s->oy + d.y * T_MOUSE_PX_SCALE, -240), 239);
    unsigned lower = 0;
    if (!gated) {   /* SPEC-GAME-046 / BH2.exe @ 0x40216b: physical letter actions only fire on lower-case WM_CHAR ('a'..'s') */
        int ch;
        while ((ch = GetCharPressed()) != 0)
            if (ch >= 'a' && ch <= 'z') lower |= 1u << (ch - 'a');
        int shift = inj.kdown[KEY_LEFT_SHIFT] || inj.kpress[KEY_LEFT_SHIFT] || inj.kdown[KEY_RIGHT_SHIFT] || inj.kpress[KEY_RIGHT_SHIFT];
        if (!(shift ^ inj.caps))
            for (int k = KEY_A; k <= KEY_Z; k++)
                if (inj.kpress[k]) lower |= 1u << (k - KEY_A);
    }
#define LKEY(k) ((lower >> ((k) - KEY_A)) & 1u)
    GameInput *i = &s->in;
    i->fire = in_mouse_down(MOUSE_BUTTON_LEFT);
    i->next_weapon |= in_key_pressed(KEY_SPACE); i->missile |= LKEY(KEY_M); i->flare |= LKEY(KEY_F);
    i->bomber |= LKEY(KEY_B); i->pistol |= LKEY(KEY_G); i->loose_toggle |= LKEY(KEY_A);
    i->invert |= LKEY(KEY_I) || LKEY(KEY_R); i->sound_toggle |= LKEY(KEY_S);
    i->cheat_ammo |= in_key_pressed(KEY_ONE); i->cheat_shield |= in_key_pressed(KEY_TWO);
    i->pause |= LKEY(KEY_P); i->clear_enemy |= in_key_pressed(KEY_EQUAL); i->quit |= in_key_pressed(KEY_ESCAPE);
#undef LKEY
}

void input_take(EngInput *s, GameInput *out) {
    *out = s->in;
    out->mouse_x = s->ox; out->mouse_dy = s->oy - s->last_oy; s->last_oy = s->oy;
    unsigned char f = s->in.fire;
    s->in = (GameInput){ .fire = f };
}

/* ---- window modes (SPEC-ENGINE-061) ---- */
#ifdef __EMSCRIPTEN__   /* the browser owns fullscreen (F11 or the page's button, SPEC-PLAT-023) */
int win_fullscreen(void) { return 0; }
void win_toggle_fullscreen(void) {}
#else
int win_fullscreen(void) { return IsWindowFullscreen() || IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE); }
void win_toggle_fullscreen(void) { if (!IsWindowHidden()) ToggleBorderlessWindowed(); }
#endif
int in_alt_down(void) { return IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT); }
void in_window_hotkeys(void) {
    if (!gated && (IsKeyPressed(KEY_F11) || (in_alt_down() && IsKeyPressed(KEY_ENTER)))) win_toggle_fullscreen();
}
