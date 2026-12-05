/* spec/re/day-night.md section 3: night soldier tint 0x282828 (40), grenade tint 0x404040 (64), through sprite_tint. */
#include "engine/engine.h"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
#define IS_RGB(c, v) ((c).r == (v) && (c).g == (v) && (c).b == (v))

int main(void) {
    CHECK(IS_RGB(sprite_tint(FX_SOLDIER, 1), 0x28));
    CHECK(IS_RGB(sprite_tint(FX_SOLDIER2, 1), 0x28));
    CHECK(IS_RGB(sprite_tint(FX_GRENADE, 1), 0x40));
    CHECK(IS_RGB(sprite_tint(FX_SOLDIER, 0), 215));
    CHECK(IS_RGB(sprite_tint(FX_GRENADE, 0), 255));
    puts("sprite tint ok"); return 0;
}
