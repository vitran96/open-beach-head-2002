/* Input seam: no injection = raylib only; injected press lasts exactly one frame, down until up. */
#include "engine/engine.h"
#include <raylib.h>
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void) {
    float x, y;
    CHECK(!in_key_pressed(KEY_ENTER) && !in_key_down(KEY_ENTER) && !in_mouse_pressed(MOUSE_BUTTON_LEFT) && !in_mouse_down(MOUSE_BUTTON_LEFT));
    CHECK(!in_char() && !in_any_key());
    in_mouse_pos(&x, &y); CHECK(x == 0 && y == 0);        /* no window: raylib reports 0,0 */
    in_inject_begin_frame();
    in_inject_key(KEY_ENTER, IN_PRESS);
    CHECK(in_key_pressed(KEY_ENTER) && !in_key_down(KEY_ENTER) && in_any_key() == KEY_ENTER);
    in_inject_begin_frame();
    CHECK(!in_key_pressed(KEY_ENTER) && !in_any_key());
    in_inject_key(KEY_A, IN_DOWN);
    CHECK(in_key_pressed(KEY_A) && in_key_down(KEY_A) && in_char() == 'A' && !in_char());
    in_inject_begin_frame();
    CHECK(!in_key_pressed(KEY_A) && in_key_down(KEY_A));  /* held */
    in_inject_key(KEY_A, IN_UP);
    CHECK(!in_key_down(KEY_A));
    in_inject_key(-1, IN_PRESS); in_inject_key(9999, IN_PRESS);   /* out of range ignored */
    in_inject_mouse(320, 240, MOUSE_BUTTON_LEFT, IN_PRESS);
    in_mouse_pos(&x, &y);
    CHECK(x == 320 && y == 240 && in_mouse_pressed(MOUSE_BUTTON_LEFT) && !in_mouse_down(MOUSE_BUTTON_LEFT));
    in_inject_begin_frame();
    CHECK(!in_mouse_pressed(MOUSE_BUTTON_LEFT));
    GameEnt so = { 0 };                                   /* SPEC-ENGINE-010a counters */
    so.state = SO_WALK; so.anim = 82; CHECK(eng_soldier_frame(&so) == 82);
    so.state = SO_DYING; so.sub = 0; so.timer = 14; CHECK(eng_soldier_frame(&so) == 162);
    so.timer = 1; CHECK(eng_soldier_frame(&so) == 175);
    so.sub = 2; so.timer = 14; CHECK(eng_soldier_frame(&so) == 192);
    so.state = SO_BLAST; so.anim = 150; CHECK(eng_soldier_frame(&so) == 150);
    so.state = SO_FALL; CHECK(eng_soldier_frame(&so) == 230);
    so.state = SO_LAND; so.timer = 10; CHECK(eng_soldier_frame(&so) == 231);
    so.timer = 1; CHECK(eng_soldier_frame(&so) == 239);
    /* ADR-0014 / RUL-17: physical KEY_* triggers regardless of Shift/case (BH2.exe @ 0x40216b checks lowercase WM_CHAR only) */
    in_inject_only(1);
    in_inject_begin_frame();
    in_inject_key(KEY_LEFT_SHIFT, IN_DOWN);
    in_inject_key(KEY_A, IN_PRESS);
    EngInput ei = { 0 }; GameInput gi = { 0 };
    input_poll(&ei); input_take(&ei, &gi);
    CHECK(gi.loose_toggle == 1);
    in_inject_key(KEY_LEFT_SHIFT, IN_UP);
    puts("input seam ok");
    return 0;
}
