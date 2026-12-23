/* HUD at the 640x480 base layout, drawn unscaled with dX/dY offsets (SPEC-ENGINE-006). */
#include "engine.h"
#include "gfx_priv.h"
#include "tune.h"
#include <raylib.h>
#include <rlgl.h>
#include <math.h>
#include <string.h>

/* SPEC-ENGINE-006: exact colours from the HUD routine (0x8000, 0xA09000, 0xFF0000). */
static Color bar_color(int v) { return v > 50 ? (Color){ 0, 128, 0, 255 } : v > 25 ? (Color){ 160, 144, 0, 255 } : (Color){ 255, 0, 0, 255 }; }

/* Icons128x128 sub-rects in the original's units: it divides them by 127, and D3D7 samples at the pixel's corner: nearest texel, smooth only when stretched (SPEC-ENGINE-104). dw x dh = size on screen. */
static void icon(int sx, int sy, int sw, int sh, int x, int y, int dw, int dh) {
    Texture2D t = gfx_tex(19, NULL);
    if (!t.id) return;
    float k = 128.0f / 127, ox = sw * k / dw / 2 + 0.01f, oy = sh * k / dh / 2 - 0.01f;   /* half a pixel in texels; the 0.01 puts texel edges on the side D3D7 takes: left, but not up */
    rlDrawRenderBatchActive(); SetTextureFilter(t, dw > sw ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT);
    /* observed (Wine): opaque, the icon art carries its own dark background; additive washed it out */
    DrawTexturePro(t, (Rectangle){ sx * k - ox, sy * k - oy, sw * k, sh * k }, (Rectangle){ x, y, dw, dh }, (Vector2){ 0 }, 0, WHITE);
    rlDrawRenderBatchActive();
}
/* observed (rec1 f100): solid light-grey (232,228,232) caps ~10 px high, centred over the panel, on top of the bar */
static void label(int x, int y, int w, const char *txt, Color c) {
    Font f = GetFontDefault();
    static int crisp; if (!crisp) { SetTextureFilter(f.texture, TEXTURE_FILTER_POINT); crisp = 1; }
    Vector2 m = MeasureTextEx(f, txt, T_HUD_FONT, 1);
    DrawTextEx(f, txt, (Vector2){ x + (w - m.x) / 2, y + (22 - m.y) / 2 }, T_HUD_FONT, 1, c);
}
static void panel(int x, int y, int w, int pct, Color c, const char *txt) {
    DrawRectangle(x, y, w, 22, BLACK);
    pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    DrawRectangle(x + 4, y + 4, pct, 14, c);
    label(x, y, w, txt, (Color){ 232, 228, 232, 255 });
}

void hud_draw(const EngHud *h, int banners) {
    ViewFit vr = gfx_view_rect(); int k = vr.h / 600 > 1 ? vr.h / 600 : 1;   /* whole-number scale: 1 up to 1199 px high (SPEC-ENGINE-006/064), crisp icons */
    int W = vr.w / k, H = vr.h / k, dx = W - T_HUD_W, dy = H - T_HUD_H;
    rlDrawRenderBatchActive(); rlPushMatrix(); rlTranslatef((float)vr.x, (float)vr.y, 0); rlScalef((float)k, (float)k, 1);
    panel(4, 4, 108, h->shield, bar_color(h->shield), "SHIELD");
    int rem = h->enemy_total ? h->enemy * 100 / h->enemy_total : 0;
    panel(528 + dx, 4, 108, rem, (Color){ 255, 64, 0, 255 }, "ENEMY");
    int am = h->ammo_max ? h->ammo * 100 / h->ammo_max : 0;
    panel(4, 454 + dy, 108, am, bar_color(am), TextFormat("AMMO %d", h->ammo));
    if (h->night && h->flares > 0) { int fw = (h->flares > 20 ? 20 : h->flares) * 80 / 20; DrawRectangle(116, 454 + dy, 88, 22, BLACK); DrawRectangle(120, 458 + dy, fw, 14, bar_color(h->flares * 100 / 20)); DrawText(TextFormat("FLARES %d", h->flares), 122, 458 + dy, 12, WHITE); }
    DrawRectangle(W / 2 - 44, 4, 88, 22, (Color){ 0, 0, 64, 255 });
    { Font f = GetFontDefault(); const char *t = TextFormat("Level %d", h->level); DrawTextEx(f, t, (Vector2){ W / 2 - 34, 4 + (22 - T_HUD_FONT) / 2 }, T_HUD_FONT, 1, (Color){ 255, 32, 32, 255 }); }
    if (h->missiles > 0) {      /* missile launcher group: only drawn while missiles remain (0x4026FD) */
        icon(0, 0, 39, 31, W / 2 - 20, 446 + dy, 39, 31);
        if (h->rail[0]) icon(56, 0, 7, 31, W / 2 - 18, 446 + dy, 7, 31);
        if (h->rail[1]) icon(56, 0, 7, 31, W / 2 + 10, 446 + dy, 7, 31);
        for (int i = 0; i < h->missiles - h->rail[0] - h->rail[1]; i++) icon(56, 0, 7, 31, W / 2 + 32 + 12 * i, 446 + dy, 7, 31);   /* pips = stock beyond the loaded pair */
    }
    if (h->bomber) icon(63, 32, 64, 31, W / 2 - 96, 446 + dy, 63, 31);   /* 64 texels on 63 pixels (0x402F67) */
    if (banners & HUD_BANNER_WON) icon(0, 64, 127, 31, W / 2 - 64, H / 2 - 16, 127, 31);
    if (banners & HUD_BANNER_LOST) icon(0, 96, 127, 31, W / 2 - 128, H / 2 - 24, 255, 48);
    rlDrawRenderBatchActive(); rlPopMatrix();
}

int eng_banners(const Game *g) {
    int b = 0;
    if ((g->level != GAME_DEBUG_LEVEL && g->enemy <= 0) || g->state == GS_WON_COUNT || g->state == GS_END_WON) b |= HUD_BANNER_WON;
    if (g->shield <= 0 || g->state == GS_LOST_COUNT || g->state == GS_END_LOST) b |= HUD_BANNER_LOST;
    return b;
}

void eng_hud(const Game *g, EngHud *h) {
    *h = (EngHud){ g->shield, g->weapon == 0 ? g->bullets : g->weapon == 1 ? g->shells : g->clip,
                   g->weapon == 0 ? 500 : g->weapon == 1 ? 20 : 15, g->enemy, g->enemy_total, g->level, g->flares,
                   !g->lv.daytime, g->weapon, g->missiles, { g->rail_loaded[0], g->rail_loaded[1] }, g->bomber_ready };
}
