/* Input seam: no injection = raylib only; injected press lasts exactly one frame, down until up. */
#include "engine/engine.h"
#include <raylib.h>
#include <stdio.h>
#include <stddef.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static GameInput poll(void) {
    EngInput ei = { 0 }; GameInput gi = { 0 };
    input_poll(&ei); input_take(&ei, &gi);
    return gi;
}

static GameInput poll_key(int key) {
    in_inject_begin_frame();
    in_inject_key(key, IN_PRESS);
    return poll();
}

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
    /* RUL-17: lower-case letter keys and modifiers */
    in_inject_only(1);
    /* all 9 letters (KEY_A, B, F, G, I, R, M, P, S) act when lower-case */
    CHECK(poll_key(KEY_A).loose_toggle == 1);
    CHECK(poll_key(KEY_B).bomber == 1);
    CHECK(poll_key(KEY_F).flare == 1);
    CHECK(poll_key(KEY_G).pistol == 1);
    CHECK(poll_key(KEY_I).invert == 1);
    CHECK(poll_key(KEY_R).invert == 1);
    CHECK(poll_key(KEY_M).missile == 1);
    CHECK(poll_key(KEY_P).pause == 1);
    CHECK(poll_key(KEY_S).sound_toggle == 1);

    /* KEY_LEFT_SHIFT held suppresses all 9 letters */
    in_inject_begin_frame();
    in_inject_key(KEY_LEFT_SHIFT, IN_DOWN);
    {
        int letters[] = { KEY_A, KEY_B, KEY_F, KEY_G, KEY_I, KEY_R, KEY_M, KEY_P, KEY_S };
        for (size_t idx = 0; idx < sizeof(letters)/sizeof(letters[0]); idx++) {
            in_inject_key(letters[idx], IN_PRESS);
            GameInput gi = poll();
            CHECK(gi.loose_toggle == 0 && gi.bomber == 0 && gi.flare == 0 && gi.pistol == 0 && gi.invert == 0 && gi.missile == 0 && gi.pause == 0 && gi.sound_toggle == 0);
        }
    }
    in_inject_key(KEY_LEFT_SHIFT, IN_UP);

    /* KEY_RIGHT_SHIFT held suppresses KEY_A and KEY_P, release restores KEY_A */
    in_inject_begin_frame();
    in_inject_key(KEY_RIGHT_SHIFT, IN_DOWN);
    in_inject_key(KEY_A, IN_PRESS);
    in_inject_key(KEY_P, IN_PRESS);
    CHECK(poll().loose_toggle == 0 && poll().pause == 0);
    in_inject_key(KEY_RIGHT_SHIFT, IN_UP);
    CHECK(poll_key(KEY_A).loose_toggle == 1);

    /* KEY_CAPS_LOCK pressed (toggled ON) suppresses all 9 letters */
    in_inject_begin_frame();
    in_inject_key(KEY_CAPS_LOCK, IN_PRESS);
    {
        int letters[] = { KEY_A, KEY_B, KEY_F, KEY_G, KEY_I, KEY_R, KEY_M, KEY_P, KEY_S };
        for (size_t idx = 0; idx < sizeof(letters)/sizeof(letters[0]); idx++) {
            in_inject_key(letters[idx], IN_PRESS);
            GameInput gi = poll();
            CHECK(gi.loose_toggle == 0 && gi.bomber == 0 && gi.flare == 0 && gi.pistol == 0 && gi.invert == 0 && gi.missile == 0 && gi.pause == 0 && gi.sound_toggle == 0);
        }
    }
    CHECK(poll_key(KEY_SPACE).next_weapon == 1);
    CHECK(poll_key(KEY_ONE).cheat_ammo == 1);
    CHECK(poll_key(KEY_TWO).cheat_shield == 1);
    CHECK(poll_key(KEY_EQUAL).clear_enemy == 1);
    CHECK(poll_key(KEY_ESCAPE).quit == 1);
    in_inject_begin_frame();
    in_inject_key(KEY_LEFT_SHIFT, IN_DOWN);
    in_inject_key(KEY_B, IN_PRESS);
    { EngInput ei = { 0 }; GameInput gi = { 0 }; input_poll(&ei); input_take(&ei, &gi); CHECK(gi.bomber == 1); }
    in_inject_key(KEY_LEFT_SHIFT, IN_UP);

    /* KEY_CAPS_LOCK pressed again (toggled OFF) restores KEY_P, and in_char() still returns 'P' then 0 */
    in_inject_key(KEY_CAPS_LOCK, IN_PRESS);
    in_inject_begin_frame();
    in_inject_key(KEY_P, IN_PRESS);
    { EngInput ei = { 0 }; GameInput gi = { 0 }; input_poll(&ei); input_take(&ei, &gi); CHECK(gi.pause == 1); }
    CHECK(in_char() == 'P' && !in_char());

    puts("input seam ok");
    return 0;
}
