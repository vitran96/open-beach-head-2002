#include "engine.h"
#include "tune.h"
#include <math.h>
#include <raylib.h>

void input_recentre(EngInput *s) { s->ox = s->oy = s->last_oy = 0; }

void input_poll(EngInput *s) {
    Vector2 d = GetMouseDelta();
    s->ox = fminf(fmaxf(s->ox + d.x * T_MOUSE_PX_SCALE, -320), 319);
    s->oy = fminf(fmaxf(s->oy + d.y * T_MOUSE_PX_SCALE, -240), 239);
    GameInput *i = &s->in;
    i->fire = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    i->next_weapon |= IsKeyPressed(KEY_SPACE); i->missile |= IsKeyPressed(KEY_M); i->flare |= IsKeyPressed(KEY_F);
    i->bomber |= IsKeyPressed(KEY_B); i->pistol |= IsKeyPressed(KEY_G); i->loose_toggle |= IsKeyPressed(KEY_A);
    i->invert |= IsKeyPressed(KEY_I) || IsKeyPressed(KEY_R); i->sound_toggle |= IsKeyPressed(KEY_S);
    i->cheat_ammo |= IsKeyPressed(KEY_ONE); i->cheat_shield |= IsKeyPressed(KEY_TWO);
    i->pause |= IsKeyPressed(KEY_P); i->clear_enemy |= IsKeyPressed(KEY_EQUAL); i->quit |= IsKeyPressed(KEY_ESCAPE);
    if (IsKeyPressed(KEY_BACKSPACE)) input_recentre(s);       /* port addition: relative mouse needs a way back to neutral */
}

void input_take(EngInput *s, GameInput *out) {
    *out = s->in;
    out->mouse_x = s->ox; out->mouse_dy = s->oy - s->last_oy; s->last_oy = s->oy;
    unsigned char f = s->in.fire;
    s->in = (GameInput){ .fire = f };
}
