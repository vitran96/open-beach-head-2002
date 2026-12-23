/* spec/re/day-night.md section 3: night soldier tint 0x282828 (40), grenade tint 0x404040 (64), through sprite_tint. */
#include "engine/engine.h"
#include <math.h>
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
#define IS_RGB(c, v) ((c).r == (v) && (c).g == (v) && (c).b == (v))

int main(void) {
    CHECK(IS_RGB(sprite_tint(FX_SOLDIER, 1), 0x28));
    CHECK(IS_RGB(sprite_tint(FX_SOLDIER2, 1), 0x28));
    CHECK(IS_RGB(sprite_tint(FX_GRENADE, 1), 0x40));
    CHECK(IS_RGB(sprite_tint(FX_SOLDIER, 0), 215));
    CHECK(IS_RGB(sprite_tint(FX_GRENADE, 0), 255));
    /* SPEC-ENGINE-087: the soldier quad's right axis ignores pitch (unit, horizontal) */
    for (float pitch = -1.2f; pitch <= 1.2f; pitch += 0.4f) {
        Vector3 r = sprite_yaw_right((Vector3){ 0.6f * cosf(pitch), sinf(pitch), 0.8f * cosf(pitch) });
        CHECK(r.y == 0 && fabsf(r.x * r.x + r.z * r.z - 1) < 1e-5f && fabsf(r.x * 0.6f + r.z * 0.8f) < 1e-5f);
    }
    CHECK(sprite_yaw_right((Vector3){ 0, 1, 0 }).x == 1);
    { /* SPEC-ENGINE-107: lock-squad-long-s3 t225 slot 0x166, carrier pitch 44.64 yaw 78.75, camera yaw 180 (looks along +Z): the original's stored axes */
      EngSprite h = { .hang = 44.64f, .hang_yaw = 78.75f }; Vector3 r, u; sprite_axes(&h, (Vector3){ 0, 0, 1 }, &r, &u);
      CHECK(fabsf(r.x + 0.723f) < 2e-3f && fabsf(r.y - 0.689f) < 2e-3f && fabsf(r.z - 0.055f) < 2e-3f);
      CHECK(fabsf(u.x - 0.689f) < 2e-3f && fabsf(u.y - 0.712f) < 2e-3f && fabsf(u.z - 0.137f) < 2e-3f);
      EngSprite b = { .roll = 90 }; sprite_axes(&b, (Vector3){ 0, 0, -1 }, &r, &u); CHECK(fabsf(r.y - 1) < 1e-5f && fabsf(u.x + 1) < 1e-5f); }
    puts("sprite tint ok"); return 0;
}
