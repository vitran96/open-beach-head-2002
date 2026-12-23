#include "ui.h"
#include "ui_vehicle.h"
#include "engine/engine.h"
#include "engine/view_fit.h"
#include "audio/audio.h"
#include "obh/assets_rl.h"
#include "obh/platform.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>
#include <rlgl.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

static UiFlow F;
static UiConfig C;
static RenderTexture2D RT, RT2;                            /* canvas; its nearest-prescaled copy for sharp bilinear (SPEC-ENGINE-067) */
static char cfg_path[512], save_dir[512];
static struct { char name[96]; Texture2D t; } TC[200]; static int ntc;
static const int RES[3][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 } };

/* ---- list font (SPEC-UI-072b): the original draws slot names and score rows in GDI "Comic Sans MS" 12 pt (16 px); we ship Comic Relief (OFL, metric-compatible) ---- */
#define CR_PX 22   /* raylib sizes by line height (hhea 1.395 em); GDI -16 is an em of 16 px: 16 * 1.395 = 22 */
static Font CR; static int cr_ok;
static void font_load(void) {
    const char *x = obh_platform_exe_dir(); char p[3][1024];   /* package / web (next to the exe), repo root, dev build in out/build */
    snprintf(p[0], sizeof p[0], "%s/fonts/ComicRelief-Regular.ttf", x ? x : ".");
    snprintf(p[1], sizeof p[1], "data/fonts/ComicRelief-Regular.ttf");
    snprintf(p[2], sizeof p[2], "%s/../../data/fonts/ComicRelief-Regular.ttf", x ? x : ".");
    for (int i = 0; i < 3 && !cr_ok; i++) {
        if (!FileExists(p[i])) continue;
        CR = LoadFontEx(p[i], CR_PX, NULL, 0); cr_ok = CR.texture.id != 0 && CR.glyphCount > 0;
    }
    if (!cr_ok) TraceLog(LOG_WARNING, "ui: Comic Relief not found, list text uses the default font");
}
static void ftext(const char *s, int x, int y, Color c) { if (cr_ok) DrawTextEx(CR, s, (Vector2){ (float)x, (float)y }, CR_PX, 1, c); else DrawText(s, x, y, 16, c); }
static int fwidth(const char *s) { return cr_ok ? (int)(MeasureTextEx(CR, s, CR_PX, 1).x + 0.5f) : MeasureText(s, 16); }

/* ---- textures ---- */
static Texture2D tex(const char *rel) {
    for (int i = 0; i < ntc; i++) if (!strcmp(TC[i].name, rel)) return TC[i].t;
    Texture2D t = { 0 }; char p[512], r[128];
    snprintf(r, sizeof r, strchr(rel, '.') ? "%s" : "%s.tga", rel);
    if (obh_asset_find(r, p, sizeof p)) TraceLog(LOG_WARNING, "ui: missing art %s", r);   /* SPEC-UI-003: log once, draw nothing */
    else {
        Image im = LoadImage(p);
        if (im.data && !strncmp(rel, "TEXMENU/ini", 11)) ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8);   /* ini/fin TGAs carry alpha 0: RGB only (SPEC-UI-082a) */
        t = LoadTextureFromImage(im); UnloadImage(im);
        /* CLAMP stops REPEAT blending each edge row with the far edge (SPEC-UI-106) */
        if (t.id) { SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); SetTextureWrap(t, TEXTURE_WRAP_CLAMP); } }
    if (ntc < 200) { snprintf(TC[ntc].name, sizeof TC[ntc].name, "%s", rel); TC[ntc++].t = t; }
    return t;
}
/* All menu art goes through here: D3D7 pixel centres are at whole pixels, so the original's pictures sit half a pixel right and down (SPEC-UI-112); 0.49 keeps the first row and column inside the quad */
static void src_blit(Texture2D t, Rectangle s, Rectangle d, Color c) { if (t.id) DrawTexturePro(t, s, (Rectangle){ d.x + 0.49f, d.y + 0.49f, d.width, d.height }, (Vector2){ 0 }, 0, c); }
static void blit(Texture2D t, float x, float y, float w, float h, Color c) { src_blit(t, (Rectangle){ 0, 0, t.width, t.height }, (Rectangle){ x, y, w, h }, c); }

/* Original art in the title screen is a 3-plane RLE .pcx with a .gif mask (SPEC-UI-082): decode it by hand, raylib has no PCX. */
static Texture2D pcx_masked(const char *pcx, const char *gif) {
    Texture2D out = { 0 }; char p[512], q[512];
    if (obh_asset_find(pcx, p, sizeof p) || obh_asset_find(gif, q, sizeof q)) return out;
    FILE *f = fopen(p, "rb"); if (!f) return out;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = n > 128 ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) == (size_t)n && b[0] == 10 && b[2] == 1 && b[3] == 8 && b[65] == 3) {
        int w = (b[8] | b[9] << 8) - (b[4] | b[5] << 8) + 1, h = (b[10] | b[11] << 8) - (b[6] | b[7] << 8) + 1, bpl = b[66] | b[67] << 8;
        Image m = LoadImage(q);
        if (w > 0 && h > 0 && w <= 1024 && h <= 1024 && bpl >= w && m.data) {
            unsigned char *px = calloc((size_t)w * h, 4), *row = malloc((size_t)bpl * 3); long o = 128;
            for (int y = 0; y < h && px && row; y++) {
                for (int k = 0; k < bpl * 3 && o < n;) { int c = b[o++], v = c; if ((c & 0xC0) == 0xC0) { c &= 0x3F; v = o < n ? b[o++] : 0; } else c = 1; while (c-- && k < bpl * 3) row[k++] = (unsigned char)v; }
                for (int x = 0; x < w; x++) {
                    Color mk = x < m.width && y < m.height ? GetImageColor(m, x, y) : BLACK; unsigned char *d = px + ((size_t)y * w + x) * 4;
                    d[0] = row[x]; d[1] = row[bpl + x]; d[2] = row[2 * bpl + x]; d[3] = (unsigned char)((mk.r + mk.g + mk.b) / 3);   /* white = opaque */
                }
            }
            if (px) { Image im = { px, w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 }; out = LoadTextureFromImage(im); SetTextureFilter(out, TEXTURE_FILTER_BILINEAR); }
            free(px); free(row);
        }
        UnloadImage(m);
    }
    free(b); fclose(f); return out;
}
static Texture2D mg_tex(int on) {          /* title-screen machine gun: metralletaoff / metralletaon */
    static Texture2D t[2]; static int tried[2];
    if (!tried[on]) { tried[on] = 1; t[on] = pcx_masked(on ? "TEXMENU/metralletaon.pcx" : "TEXMENU/metralletaoff.pcx", "TEXMENU/metralletaa.gif"); }
    return t[on];
}

/* SPEC-UI-081: a page is four tiles at fixed canvas rects, 1:1 (top 256x256, bottom 256x128: 512x512 art is squashed vertically). */
static void tiles(const char *base, const Rectangle r[4], Color c) {
    char n[96];
    for (int i = 0; i < 4; i++) { snprintf(n, sizeof n, "%s%02d", base, i + 1); Texture2D t = tex(n); blit(t, r[i].x, r[i].y, r[i].width, r[i].height, c); }
}
static void page(const char *base, Color c) {
    Rectangle R[4]; for (int i = 0; i < 4; i++) { float r[4]; ui_page_tile(i, r); R[i] = (Rectangle){ r[0], r[1], r[2], r[3] }; }
    tiles(base, R, c);
}
static void page512(const char *base, Color c) {            /* fondo / interface: 512x512 shown 16 px off the top and bottom */
    static const Rectangle R[4] = { { 64, -16, 256, 256 }, { 320, -16, 256, 256 }, { 64, 240, 256, 256 }, { 320, 240, 256, 256 } };
    tiles(base, R, c);
}
static void fullpage(const char *base, Color c) {           /* ini / fin: 2x2 tiles over the whole canvas */
    static const Rectangle R[4] = { { 0, 0, 320, 240 }, { 320, 0, 320, 240 }, { 0, 240, 320, 240 }, { 320, 240, 320, 240 } };
    tiles(base, R, c);
}

/* ---- audio ---- */
static void play(int s) { audio_bank_play(s); }
static void music_update(void) {
    float fade = 1.0f;
    if (F.screen == US_FINAL) fade = audio_music_fade(2, F.tt);
    else if (F.trans == TR_PLAY || F.trans == TR_TITLE_PLAY) fade = audio_music_fade(1, F.tt);
    audio_music_enable(C.music);
    audio_music_volume(fade);
    audio_music(ui_flow_music(&F));
    audio_update();
}

/* ---- settings ---- */
static int last_res, pinned;                                      /* Resolution row last applied: other settings must not snap a resized window back */
void ui_pin_window(void) { pinned = 1; }
/* SPEC-UI-020: like the original menu, the ini is written when the front-end ends (quit, or leaving for a run), not on every change.
   Web never returns from the main loop, so UA_QUIT / UA_START flush as well as ui_shutdown. */
static int cfg_dirty;
static void save_cfg(void) { cfg_dirty = 1; }
static void flush_cfg(void) {
    if (!cfg_dirty) return;
    cfg_dirty = 0;
    if (!IsWindowHidden() && !pinned) { C.fullscreen = win_fullscreen(); if (!C.fullscreen) { C.width = GetScreenWidth(); C.height = GetScreenHeight(); } }
    ui_config_save(&C, cfg_path);
}
static void apply_settings(void) {
    int r = C.resolution; if (r < 0 || r > 2) r = 2;
#ifndef __EMSCRIPTEN__   /* EmscriptenResizeCallback (100vw x 100vh) owns web canvas backing size (SPEC-PLAT-030) */
    if (r != last_res && !win_fullscreen() && !IsWindowHidden()) SetWindowSize(RES[r][0], RES[r][1]);
#endif
    last_res = r;
    save_cfg();
}
static void rescan(void) { ui_slots_scan(save_dir, F.slots); }

void ui_init(void) {
    const char *cd = obh_platform_config_dir(), *sd = obh_platform_save_dir();
    snprintf(cfg_path, sizeof cfg_path, "%s/obh.ini", cd ? cd : ".");
    snprintf(save_dir, sizeof save_dir, "%s", sd ? sd : ".");
    ui_config_load(&C, cfg_path);
    ui_flow_init(&F); rescan();
    RT = LoadRenderTexture(UI_W, UI_H); SetTextureFilter(RT.texture, TEXTURE_FILTER_BILINEAR);
    last_res = C.resolution;
#ifdef __EMSCRIPTEN__
    SetWindowSize(emscripten_run_script_int("window.innerWidth"), emscripten_run_script_int("window.innerHeight"));
#else
    if (!IsWindowHidden()) {   /* a hidden window keeps its real 800x600 surface (--hidden, control runs) */
        if (C.width && C.height) SetWindowSize(C.width, C.height); else SetWindowSize(RES[C.resolution][0], RES[C.resolution][1]);
        if (C.fullscreen) win_toggle_fullscreen();
    }
#endif
    audio_fx(C.fx); font_load();
#ifndef __EMSCRIPTEN__   /* rcore_web HideCursor() sets cursorHidden, freezing MouseCursorPosCallback; CSS cursor:none hides it on web */
    HideCursor();
#endif
}

void ui_shutdown(void) {
    cfg_dirty = 1; flush_cfg();      /* always: the window size may have changed since the last setting */
    for (int i = 0; i < ntc; i++) if (TC[i].t.id) UnloadTexture(TC[i].t);
    if (cr_ok) { UnloadFont(CR); cr_ok = 0; }
    ui_vehicle_shutdown(); UnloadRenderTexture(RT); if (RT2.id) UnloadRenderTexture(RT2);
}

int ui_widescreen(void) { return C.widescreen; }
int ui_render_pct(void) { return C.render_pct; }
UiScreen ui_screen(void) { return (UiScreen)F.screen; }
void ui_abort_start(void) {
    F.screen = US_MAIN; F.trans = TR_NONE;
#ifndef __EMSCRIPTEN__
    ShowCursor();
#else
    obh_platform_pointer_mode(0);
#endif
    EnableCursor();
}

/* ---- game hand-off ---- */
void ui_game_started(Game *g) {
    ui_flow_started(&F);
    g->loose = C.mouse_invert; g->invert = C.mouse_mode; g->sound_on = C.fx;   /* BeachheadIn order: ini MouseInvert -> loose flag, MouseMode -> pitch invert (SPEC-UI-023) */
    g->soldier_pct = C.soldier_speed; g->ground_min = C.ground_min; g->flash_pct = C.flash_scale;   /* [COMFORT] */
    audio_fx(C.fx);
    flush_cfg();
#ifndef __EMSCRIPTEN__
    HideCursor();
#endif
    music_update();
}
void ui_level_won(const Game *g, int level) {
    C.fx = audio_fx_on(); C.mouse_invert = g->loose; C.mouse_mode = g->invert;      /* in-game toggles carry to the next level */
    ui_flow_level_won(&C, level); save_cfg(); }
void ui_game_over(const Game *g, int level, int died) {
    C.fx = audio_fx_on(); C.mouse_invert = g->loose; C.mouse_mode = g->invert;      /* in-game S / A / I toggles persist */
    ui_flow_game_over(&F, &C, level, died);
#ifndef __EMSCRIPTEN__
    ShowCursor();
#else
    obh_platform_pointer_mode(0);
#endif
    EnableCursor(); save_cfg();
}

/* ---- input (canvas coordinates) ---- */
static ViewFit window_fit(void) { return view_fit(GetScreenWidth(), GetScreenHeight(), UI_W, UI_H); }
static Vector2 mouse_canvas(void) {
    ViewFit f = window_fit(); Vector2 m, c; in_mouse_pos(&m.x, &m.y);
    view_unfit(&f, m.x, m.y, &c.x, &c.y); return c;
}
void ui_canvas_to_window(float cx, float cy, float *wx, float *wy) { ViewFit f = window_fit(); *wx = cx * f.s + f.x; *wy = cy * f.s + f.y; }

static int hold_loading;                 /* --ui-screen loading: keep the card up for a capture instead of starting a level */
static float dt_fixed = -1;   /* >= 0: control-channel step frame time (SPEC-DEBUG-085) */
static UiEvent update(void) {
    UiEvent e = { 0 }, t = { 0 };
    if (!hold_loading) t = ui_flow_tick(&F, dt_fixed >= 0 ? dt_fixed : GetFrameTime());
    if (t.act) e = t;
    int ch; while ((ch = in_char())) if (ch < 128 && fwidth(TextFormat("%s%c", F.text, toupper(ch))) <= (F.screen == US_SAVE ? 200 : 135)) ui_flow_char(&F, ch);   /* widest name: 0x408E53, 0x409DAE */
    int hk = IsKeyPressed(KEY_F11) || (in_alt_down() && IsKeyPressed(KEY_ENTER));   /* window hotkeys are not menu keys */
    int key = hk ? -1 : in_key_pressed(KEY_ESCAPE) || in_mouse_pressed(MOUSE_BUTTON_RIGHT) ? UK_ESC
            : in_key_pressed(KEY_ENTER) || in_key_pressed(KEY_KP_ENTER) ? UK_ENTER
            : in_key_pressed(KEY_LEFT) ? UK_LEFT : in_key_pressed(KEY_RIGHT) || in_key_pressed(KEY_SPACE) ? UK_RIGHT
            : in_key_pressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE) ? UK_BACKSPACE : in_any_key() ? UK_OTHER : -1;
    if (key >= 0) { t = ui_flow_key(&F, &C, (UiKey)key); if (t.act) e = t; if (t.snd >= 0) play(t.snd); }
    if (in_mouse_pressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = mouse_canvas();
        t = ui_flow_click(&F, &C, (int)m.x, (int)m.y); if (t.act) e = t; if (t.snd >= 0) play(t.snd);
    }
    Vector2 hm = mouse_canvas(); int hs = ui_flow_hover(&F, (int)hm.x, (int)hm.y); if (hs >= 0) play(hs);
    if (e.act == UA_QUIT) flush_cfg();
    if (e.act == UA_SETTINGS) apply_settings();
    else if (e.act == UA_SAVE) { ui_slot_write(save_dir, e.arg, &C, C.name); rescan(); save_cfg(); }
    else if (e.act == UA_SCORES) save_cfg();
    if (F.trans == TR_OPEN && F.tt == 0 && (F.screen == US_SAVE || F.screen == US_LOAD)) rescan();
    return e;
}

/* ---- drawing ---- */
static int inside(Vector2 m, const UiBtn *k) { return m.x >= k->x && m.x < k->x + k->w && m.y >= k->y && m.y < k->y + k->h; }
static void quad(Texture2D t, float fx, float fy, float fw, float fh, Color c) { blit(t, fx * UI_W, fy * UI_H, fw * UI_W, fh * UI_H, c); }   /* fractions of the canvas, like FUN_00405120 */

/* SPEC-UI-080: camo sliding doors (d: 0 open .. .5 closed) and camo frame (b: 0 off screen .. .2 at rest), bh2.ews 0x405440 / 0x405600 */
static void doors(float d) {
    Texture2D l = tex("TEXMENU/puertaizq"), r = tex("TEXMENU/puertader");     /* puertafresca*: named by the code, never loaded, absent on the disc */
    quad(l, d - .4f, .0875f, .4f, .825f, WHITE); quad(r, 1 - d, .0875f, .4f, .825f, WHITE);
}
static void frame(float b) {
    quad(tex("TEXMENU/bordesup1"), 0, b - .2f, .5f, .2666f, WHITE); quad(tex("TEXMENU/bordesup2"), .5f, b - .2f, .5f, .2666f, WHITE);
    quad(tex("TEXMENU/bordeizq"), b - .2f, 0, .2f, 1, WHITE); quad(tex("TEXMENU/bordeder"), 1 - b, 0, .2f, 1, WHITE);
    quad(tex("TEXMENU/bordeinf1"), 0, .9333f - b, .5f, .2666f, WHITE); quad(tex("TEXMENU/bordeinf2"), .5f, .9333f - b, .5f, .2666f, WHITE);
}

static int selected(int id) {
    switch (id) {
    case OPT_BASE: return C.music;          case OPT_BASE + 1: return !C.music;
    case OPT_BASE + 2: return C.fx;         case OPT_BASE + 3: return !C.fx;
    case OPT_BASE + 10: case OPT_BASE + 11: case OPT_BASE + 12: return C.resolution == id - OPT_BASE - 10;
    case OPT_BASE + 20: return !C.mouse_mode; case OPT_BASE + 21: return C.mouse_mode;
    case OPT_BASE + 22: return C.mouse_invert; case OPT_BASE + 23: return !C.mouse_invert;
    }
    return 0;
}

/* Rows of a label-sheet screen: hover bar (botones.tga v .609..730) under the mouse, bullet (flechita) on the selected rows. */
static void draw_rows(Vector2 m, int lo, int hi, int y_bias) {
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128); Texture2D bt = tex("TEXMENU/botones"), dot = tex("TEXMENU/flechita");
    for (int i = 0; i < n; i++) if (b[i].id >= lo && b[i].id < hi && inside(m, &b[i]))
        src_blit(bt, (Rectangle){ 0, 156, 256, 31 }, (Rectangle){ (float)b[i].x, (float)b[i].y, (float)b[i].w, 29 }, WHITE);
    for (int i = 0; i < n; i++) if (b[i].id >= lo && b[i].id < hi && selected(b[i].id)) blit(dot, 157, (float)(b[i].y + y_bias), 29, 28, WHITE);
}

static void draw_main_buttons(float fb) {       /* 0x401130: the lit art (78 px lower) belongs to the last clicked button, there is no hover art */
    UiBtn b[8]; int n = ui_main_bar(b); Texture2D bt = tex("TEXMENU/botones");
    for (int i = 0; i < n; i++) {                  /* the bars ride with the frame */
        UiBtn *k = &b[i]; float dy = k->y < 100 ? (fb - .2f) * UI_H : (.2f - fb) * UI_H;
        src_blit(bt, (Rectangle){ (float)k->sx, (float)(k->sy + (k->id == F.sel ? 78 : 0)), (float)k->sw, (float)k->sh }, (Rectangle){ (float)k->x, k->y + dy, (float)k->w, (float)k->h }, WHITE);
    }
}
static void draw_dropdown(Vector2 m) {
    int x, y; const char *sh = ui_sheet(&F, &x, &y);
    if (!sh) return;
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128); Texture2D bt = tex("TEXMENU/botones"); int shown = 0;
    for (int i = 0; i < n; i++) if (b[i].id >= DD_BASE && b[i].id < OPT_BASE && inside(m, &b[i]) && !shown++)
        src_blit(bt, (Rectangle){ 0, 156, 256, 31 }, (Rectangle){ (float)b[i].x, (float)b[i].y, (float)b[i].w, (float)b[i].h }, WHITE);
    blit(tex(sh), (float)x, (float)y, 256, 256, (Color){ 255, 255, 255, (unsigned char)(255 * (1 - fmaxf(F.fade, 0) / FILE_FADE_SECS)) });   /* the text goes over the hover bar (0x40127C, then 0x401369) */
}

/* The four corner icon slots (0x406d40): bars are always drawn, labels only where the screen assigns an icon. */
static void draw_icons(Vector2 m) {
    static const int BX[4] = { 138, 372, 138, 372 }, BY[4] = { 45, 45, 403, 403 };
    static const float V0[5] = { 65, 97, 129, 161, 192 };
    Texture2D sh = tex("TEXMENU/botones interior ALPHA");
    for (int i = 0; i < 4; i++) src_blit(sh, (Rectangle){ i % 2 ? 127.f : 0.f, i < 2 ? 0.f : 33.f, i % 2 ? 129.f : 128.f, i < 2 ? 32.f : 31.f }, (Rectangle){ (float)BX[i], (float)BY[i], 128, 32 }, WHITE);
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128);
    for (int i = 0; i < n; i++) if (b[i].id >= B_ICON && b[i].id < B_ICON + I_COUNT) {
        int ic = b[i].id - B_ICON, row = ic / 3, hov = inside(m, &b[i]);     /* also while the doors move */
        float u = 80.f * (ic % 3), w = ic == I_SCHEMATIC || ic == I_INTERFACE ? 78 : 80;   /* cuts 0x407001..0x407467 */
        if (ic == (hov ? I_DATA : I_MOUSE)) { u++; w--; }
        src_blit(sh, (Rectangle){ u, V0[row] + (hov ? row == 4 ? 17 : 16 : 0), w, row == 4 && !hov ? 16 : 15 }, (Rectangle){ (float)b[i].x, (float)b[i].y, 80, 16 }, WHITE);
    }
}
static void draw_arrows(Vector2 m) {   /* 0x406450: flecha.tga 32x32 at (64,225) mirrored / (543,225), alpha F.arrow_a (0..150), a second pass at 150 under the mouse */
    static const float X[2] = { 64, 543 };
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128); Texture2D t = tex("TEXMENU/flecha");
    for (int i = 0; i < 2; i++) {
        Rectangle src = { 0.f, 0, i ? 32.f : -32.f, 32 }, dst = { X[i], 225, 32, 32 };
        if (F.arrow_a[i] > 0) src_blit(t, src, dst, (Color){ 255, 255, 255, (unsigned char)F.arrow_a[i] });
        for (int k = 0; k < n; k++) if (b[k].id == B_ARROW_L + i && inside(m, &b[k])) src_blit(t, src, dst, (Color){ 255, 255, 255, (unsigned char)ARROW_ALPHA_MAX });
    }
}

static int caret_on;             /* toggled every frame, in both name editors */
static void draw_slots(Vector2 m, int saving) {
    page(saving ? "saveload/save" : "saveload/load", WHITE);
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128);
    for (int i = 0; i < n; i++) if (b[i].id >= SLOT_BASE && b[i].id < CELL_BASE) {
        int s = b[i].id - SLOT_BASE;
        if (inside(m, &b[i])) DrawRectangle(b[i].x, b[i].y, b[i].w, b[i].h, (Color){ 160, 33, 33, 191 });    /* hover (240,50,50), selected (50,50,240): dst x 0.25 + colour x 0.5 (0x40D520, as in the score chart) */
        if (s == F.slot_sel) DrawRectangle(b[i].x, b[i].y, b[i].w, b[i].h, (Color){ 33, 33, 160, 191 });
        int sel = s == F.slot_sel;      /* 0x408c7a: the selected row shows the edit buffer in yellow, the others their names in white, at the row origin (0x408b20); + 2 as in the score chart */
        ftext(sel ? F.row : F.slots[s].used ? F.slots[s].name : "", b[i].x, b[i].y + 2, sel ? (Color){ 255, 255, 0, 255 } : WHITE);
    }
    if (saving && F.slot_sel >= 0) {            /* the field in the art: same text, bold (weight 600) and a caret (0x408CE0) */
        ftext(F.text, 185, 355, WHITE); ftext(F.text, 186, 355, WHITE);
        if (caret_on) { ftext("|", 185 + fwidth(F.text), 355, WHITE); ftext("|", 186 + fwidth(F.text), 355, WHITE); }
    }
}

static void draw_scores(void) {      /* rows y=148 + 24 i, name x=154, score right edge x=369 (0x409850, 0x409B70) */
    page("scores/score", WHITE);
    for (int i = 0; i < UI_HS; i++) {
        int y = 148 + 24 * i; int edit = F.rank == i;
        const char *nm = edit ? F.text : (F.rank >= 0 && i > F.rank ? C.hs_name[i - 1] : C.hs_name[i]);
        int sc = edit ? F.score : (F.rank >= 0 && i > F.rank ? C.hs_score[i - 1] : C.hs_score[i]);
        if (edit) DrawRectangle(154, y, 139, 22, (Color){ 33, 33, 160, 191 });   /* dst' = 0.25*dst + 0.50*(50,50,240) */
        ftext(nm, 154, y + 2, WHITE);          /* + 2: Comic Relief sits 2 px higher than the original's Comic Sans in every row (SPEC-UI-108) */
        if (edit && caret_on) ftext("|", 154 + fwidth(F.text), y + 2, WHITE);
        const char *s = TextFormat("%d", sc); ftext(s, 369 - fwidth(s), y + 2, WHITE);
    }
}

static const Texture2D *VT;      /* this frame's rendered vehicle (or NULL) */
#define VEH_X 116
#define VEH_Y 117
#define VEH_W 270
#define VEH_H 201     /* grey box of the data pages, in page pixels (68,86,338,251 on the old stretched canvas) / 1.25 + (62,48) */

static void draw_vehlist(Vector2 m) {   /* 0x407880: fondo, frame square + thumbnail per cell, hover highlight */
    page512("TEXMENU/fondo", WHITE);
    static const int CX[3] = { 134, 257, 379 }, CY[3] = { 80, 186, 292 }; /* frame squares .209375/.4016/.5922 x .1667/.3875/.6083 (0x4078FB) */
    static const float SX[3] = { 0, 86, 171 }, SW[3] = { 85, 84, 85 };      /* thumbnail cuts in the 256 sheet (0x407D5B) */
    Texture2D sq = tex("TEXMENU/cuadrados"), th = tex("TEXMENU/listavehiculos01"), hl = tex("TEXMENU/highlight azul");
    for (int i = 0; i < 9; i++) {
        src_blit(sq, (Rectangle){ 128, 0, 64, 64 }, (Rectangle){ (float)CX[i % 3], (float)CY[i / 3], 133, 116 }, WHITE);
        if (th.id) src_blit(th, (Rectangle){ SX[i % 3], SX[i / 3], SW[i % 3], SW[i / 3] }, (Rectangle){ (float)(141 + 123 * (i % 3)), (float)(i < 3 ? 87 : i < 6 ? 192 : 298), 113, 95 }, WHITE);
    }
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128);
    for (int i = 0; i < n; i++) if (b[i].id >= CELL_BASE && inside(m, &b[i])) {   /* added to the picture (0x4051C0: both blend factors ONE) */
        BeginBlendMode(BLEND_ADD_COLORS); blit(hl, b[i].x, b[i].y, b[i].w, b[i].h, WHITE); EndBlendMode(); }
}

static void draw_slide(void) {
    const char *pg = UI_DECKS[F.deck][F.deck == DECK_CONTROLS || F.deck == DECK_INTERFACE ? F.sub_page : F.page];
    if (F.deck == DECK_INTERFACE && F.sub_page == 0) page512("TEXMENU/fondo", WHITE);
    else page(pg, WHITE);
}

/* title screen (SPEC-UI-082): machine gun, five 128x64 buttons, hover extras */
static void draw_title(Vector2 m) {
    static const float R[5][4] = { { .8f, .5395f, .2f, .1333f }, { 0, .8666f, .2f, .1333f }, { .1562f, .8666f, .2f, .1333f }, { .4046f, .8666f, .2f, .1333f }, { .6890625f, .8666f, .2f, .1333f } };
    static const char *const ART[5] = { "TEXMENU/credits", "TEXMENU/exit", "TEXMENU/help", "TEXMENU/play", "TEXMENU/load game" };
    UiBtn b[16]; int n = ui_buttons(&F, &C, b, 16), hov = -1;
    for (int i = 0; i < n && hov < 0; i++) if (inside(m, &b[i])) hov = b[i].id - TITLE_BASE;
    quad(mg_tex(hov == 3), .33f, .497f, .349f, .503f, WHITE);
    if (hov == 0) quad(tex("TEXMENU/espejito"), .8406f, .5125f, .1f, .2666f, WHITE);
    if (hov == 1) quad(tex("TEXMENU/metralletita"), 0, .4479f, .17f, .552f, WHITE);
    if (hov == 2) quad(tex("TEXMENU/radio"), 0, .4666f, .4f, .5333f, WHITE);
    for (int i = 0; i < 5; i++) quad(tex(ART[i]), R[i][0], R[i][1], R[i][2], R[i][3], hov == i ? WHITE : (Color){ 255, 255, 255, 50 });   /* 0x405270: alpha 255 hovered, 50 at rest */
}

static void draw_intro(void) {
    static const char *const CARD[4] = { "TEXMENU/infogrames", "TEXMENU/digital", "TEXMENU/beachhead titulo", "TEXMENU/Disclaimer" };
    static const float P[4][4] = { { .234f, .2f, .5f, .5f }, { .203f, .21f, .6f, .5333f }, { .14625f, .2125f, .6953f, .5333f }, { .1703125f, .2125f, .6734f, .5291f } };
    if (F.card < 0 || F.card > 3) return;
    quad(tex(CARD[F.card]), P[F.card][0], P[F.card][1], P[F.card][2], P[F.card][3], (Color){ 255, 255, 255, (unsigned char)F.alpha });
}

static int is_sub(int s) { return s >= US_SAVE && s <= US_SCORES; }
static void draw_screen(void) {
    Vector2 m = mouse_canvas(); float b = ui_flow_frame(&F), d = ui_flow_door(&F);
    int closing = F.trans == TR_CLOSE, cover = F.trans == TR_PLAY || F.trans == TR_QUIT;   /* TR_PLAY/QUIT show only doors + frame over black */
    int scr = closing ? F.prev : F.screen;
    if (scr == US_INTRO || scr == US_TITLE || scr == US_FINAL || F.trans == TR_IN || (scr == US_SLIDES && F.deck == DECK_CREDITS)) fullpage("TEXMENU/ini", WHITE);   /* SPEC-UI-082a: also behind the credits cards and what shows through the closing doors */
    if (!cover) switch (scr) {
    case US_INTRO: draw_intro(); break;
    case US_TITLE: draw_title(m); break;
    case US_FINAL: quad(tex("TEXMENU/final"), .2765f, .4562f, .459f, .5436f, WHITE); break;
    case US_SAVE: case US_LOAD: caret_on = !caret_on; draw_slots(m, scr == US_SAVE); break;
    case US_OPT_AUDIO: page("Options/Audio", WHITE); break;
    case US_OPT_VIDEO: page("Options/Video", WHITE); break;
    case US_OPT_CONTROLS: page("Options/Controls", WHITE); break;
    case US_SLIDES: draw_slide(); break;
    case US_VEHLIST: draw_vehlist(m); break;
    case US_VEHDATA:
        page512("TEXMENU/fondo", WHITE); page(UI_VEH_PAGES[F.vehicle], WHITE);
        if (VT) DrawTexturePro(*VT, (Rectangle){ 0, 0, VEH_W, -VEH_H }, (Rectangle){ VEH_X, VEH_Y, VEH_W, VEH_H }, (Vector2){ 0 }, 0, WHITE);
        break;
    case US_SCORES: caret_on = !caret_on; draw_scores(); break;
    case US_LOADING: {   /* BH2.exe 0x42540a: GDI TextOut at (width/2-40, height/2-20) of the game window, a fixed ~60 px wide system font; scaled to the canvas here */
        int w = RES[C.resolution < 0 || C.resolution > 2 ? 2 : C.resolution][0], h = RES[C.resolution < 0 || C.resolution > 2 ? 2 : C.resolution][1];
        int sz = (int)(16.f * (60.f * UI_W / w) / MeasureText("LOADING", 16) + .5f);
        DrawText("LOADING", (int)((w / 2 - 40) * (float)UI_W / w), (int)((h / 2 - 20) * (float)UI_H / h), sz < 8 ? 8 : sz, WHITE); break; }
    default: break;
    }
    if (F.screen == US_PLAYING || F.trans == TR_TITLE_PLAY) return;
    if (!cover && is_sub(scr)) {                        /* icons, rows and sheets sit under the doors and frame (0x4054c0 is drawn last) */
        draw_icons(m);
        if (scr == US_OPT_AUDIO) draw_rows(m, OPT_BASE, OPT_BASE + 10, 0);
        if (scr == US_OPT_VIDEO) draw_rows(m, OPT_BASE + 10, OPT_BASE + 20, 2);
        if (scr == US_OPT_CONTROLS) draw_rows(m, OPT_BASE + 20, OPT_BASE + 30, 0);
        int x, y; const char *sh = ui_sheet(&F, &x, &y); if (sh) blit(tex(sh), (float)x, (float)y, 256, 256, WHITE);
    }
    if (b > 0) {
        doors(d); frame(b);
        if (!cover && scr == US_SLIDES && F.deck == DECK_INTERFACE && F.sub_page == 0 && F.trans == TR_NONE)
            page512(UI_DECKS[F.deck][F.sub_page], WHITE);   /* 0x405820: over borders/screws/corner bars, under main bars (SPEC-UI-107) */
        if (!cover && (scr == US_SLIDES || scr == US_VEHDATA)) draw_arrows(m);   /* after the frame, over it (0x4054c0 then 0x406450 / 0x4068c0) */
        if (scr == US_MAIN && F.trans == TR_NONE) { draw_main_buttons(b); draw_dropdown(m); }
        else if (!cover && is_sub(scr)) draw_main_buttons(b);              /* every screen with the frame draws the bar (0x4038aa -> 0x401130, rows only on main) */
    }
}

static void present(void) {                    /* canvas -> output through the shared fit (SPEC-ENGINE-066/067) */
    int ow, oh; eng_out_size(&ow, &oh);
    ViewFit f = view_fit(ow, oh, UI_W, UI_H); int n = (int)f.s;
    Texture2D src = RT.texture; Rectangle sr = { 0, 0, UI_W, -UI_H };
    if (f.s != n && n >= 2) {                    /* sharp bilinear: nearest up to floor(s)x, bilinear for the rest */
        static int rn;
        if (rn != n) { if (rn) UnloadRenderTexture(RT2); RT2 = LoadRenderTexture(UI_W * n, UI_H * n); SetTextureFilter(RT2.texture, TEXTURE_FILTER_BILINEAR); rn = n; }
        SetTextureFilter(RT.texture, TEXTURE_FILTER_POINT);
        BeginTextureMode(RT2); rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM);
        DrawTexturePro(RT.texture, sr, (Rectangle){ 0, 0, UI_W * n, UI_H * n }, (Vector2){ 0 }, 0, WHITE);
        EndBlendMode(); EndTextureMode();
        SetTextureFilter(RT.texture, TEXTURE_FILTER_BILINEAR);
        src = RT2.texture; sr = (Rectangle){ 0, 0, (float)UI_W * n, -(float)UI_H * n };
    } else SetTextureFilter(RT.texture, f.s == n ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
    ClearBackground(BLACK);
    rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM);
    DrawTexturePro(src, sr, (Rectangle){ (float)f.x, (float)f.y, (float)f.w, (float)f.h }, (Vector2){ 0 }, 0, WHITE);
    EndBlendMode();
}
static void pointer(void) {                  /* the cursor is the arrow in cuadrados.tga (u .754..1, v 0...25), 64 canvas px = 64*s output px (main loop tail of 0x402050) */
    Vector2 m; in_mouse_pos(&m.x, &m.y); Texture2D t = tex("TEXMENU/cuadrados"); float k = window_fit().s;
    src_blit(t, (Rectangle){ 193, 0, 63, 64 }, (Rectangle){ m.x, m.y, 64 * k, 64 * k }, WHITE);
}

static void (*overlay)(void);
void ui_set_overlay(void (*draw)(void)) { overlay = draw; }

UiEvent ui_frame(void) {
    UiEvent e = update(); music_update();
    int cur = F.screen; if (F.trans == TR_CLOSE) F.screen = F.prev;   /* the page being left stays drawn, with its labels and rows, until the doors are shut */
    VT = F.screen == US_VEHDATA ? ui_vehicle_render(F.vehicle, (float)GetTime(), VEH_W, VEH_H) : NULL;
    BeginTextureMode(RT); ClearBackground(BLACK); draw_screen(); EndTextureMode(); F.screen = cur;
    BeginDrawing(); eng_output_begin(); present(); pointer(); if (overlay) overlay(); eng_output_end(); EndDrawing();
    return e;
}

void ui_set_dt(float dt) { dt_fixed = dt; }
const UiFlow *ui_flow_view(void) { return &F; }
const UiConfig *ui_config_view(void) { return &C; }
int ui_hover(void) {   /* id of the first button under the mouse (table order, as the click test), 0 = none */
    UiBtn b[96]; int n = ui_buttons(&F, &C, b, 96); Vector2 m = mouse_canvas();
    for (int i = 0; i < n; i++) if (inside(m, &b[i])) return b[i].id;
    return 0;
}

int ui_debug_goto(const char *n) {
    static const struct { const char *n; int s, dd, deck, sub; } T[] = {
        { "main", US_MAIN }, { "file", US_MAIN, DD_FILE }, { "options", US_MAIN, DD_OPTIONS }, { "help", US_MAIN, DD_HELP },
        { "title", US_TITLE }, { "final", US_FINAL }, { "save", US_SAVE }, { "load", US_LOAD }, { "audio", US_OPT_AUDIO }, { "video", US_OPT_VIDEO },
        { "controls", US_OPT_CONTROLS }, { "overview", US_SLIDES, 0, DECK_OVERVIEW }, { "keys", US_SLIDES, 0, DECK_CONTROLS, 1 },
        { "mouse", US_SLIDES, 0, DECK_CONTROLS }, { "interface", US_SLIDES, 0, DECK_INTERFACE }, { "gamescreen", US_SLIDES, 0, DECK_INTERFACE, 1 },
        { "credits", US_SLIDES, 0, DECK_CREDITS }, { "weapons", US_VEHLIST }, { "scores", US_SCORES }, { "name", US_SCORES },
    };
    if (!strcmp(n, "loading")) { F.screen = US_LOADING; F.trans = TR_NONE; hold_loading = 1; return 0; }
    if (!strcmp(n, "introblank")) { F.screen = US_INTRO; F.card = -1; F.tt = 1; return 0; }                                         /* the 2.5 s blank stage */
    if (!strncmp(n, "intro", 5)) { F.screen = US_INTRO; F.card = atoi(n + 5) % 4; F.phase = 1; F.alpha = 255; return 0; }          /* intro0..3 */
    if (!strncmp(n, "vehicle", 7)) {
        F.screen = US_VEHDATA; F.vehicle = atoi(n + 7) % 9; F.trans = TR_NONE; F.sel = B_WEAPONS;
        F.arrow_a[0] = F.vehicle > 0 ? ARROW_ALPHA_MAX : 0; F.arrow_a[1] = F.vehicle < 8 ? ARROW_ALPHA_MAX : 0;
        return 0;
    } /* vehicle0..8 */
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(T[i].n, n)) {
        F.screen = T[i].s; F.dd = T[i].dd; F.deck = T[i].deck; F.sub_page = T[i].sub; F.trans = TR_NONE; F.score = 12;
        F.rank = !strcmp(n, "name") ? 0 : -1; F.arrow_a[0] = 0; F.arrow_a[1] = F.screen == US_SLIDES && (F.deck == DECK_OVERVIEW || F.deck == DECK_CREDITS) ? ARROW_ALPHA_MAX : 0;   /* page 0: next arrow only, already faded in */ strcpy(F.text, C.name); F.text_len = (int)strlen(F.text);
        F.sel = F.dd == DD_OPTIONS || (F.screen >= US_OPT_AUDIO && F.screen <= US_OPT_CONTROLS) ? B_OPTIONS : F.dd == DD_HELP ? B_HELP   /* the button that leads to the screen */
              : F.screen == US_SLIDES ? (F.deck == DECK_CREDITS ? B_CREDITS : B_HELP) : F.screen == US_VEHLIST || F.screen == US_VEHDATA ? B_WEAPONS : F.screen == US_SCORES ? B_SCORES : B_FILE;
        if (F.screen == US_SAVE || F.screen == US_LOAD) { F.slots[0] = (UiSlot){ 1, 7, 0, "AAAA" }; F.slot_sel = -1; }
        if (!strcmp(n, "name")) {   /* the original capture: COPY ini with all ten scores 0 (--seed-scores 0), level 1 scored 1, blank name */
            F.score = 1; F.text[0] = 0; F.text_len = 0; for (int k = 0; k < UI_HS; k++) C.hs_score[k] = 0;
        }
        return 0;
    }
    return 1;
}
