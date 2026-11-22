#include "ui.h"
#include "engine/engine.h"
#include "obh/assets_rl.h"
#include "obh/platform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>

static UiFlow F;
static UiConfig C;
static RenderTexture2D RT;
static char cfg_path[512], save_dir[512];
static struct { char name[96]; Texture2D t; } TC[200]; static int ntc;
static Music MU[2]; static int mu_ok[2], mu_cur = -1;
static Sound SND[5]; static int snd_ok[5];
static const int RES[3][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 } };

/* ---- textures ---- */
static Texture2D tex(const char *rel) {
    for (int i = 0; i < ntc; i++) if (!strcmp(TC[i].name, rel)) return TC[i].t;
    Texture2D t = { 0 }; char p[512], r[128];
    snprintf(r, sizeof r, "%s.tga", rel);
    if (obh_asset_find(r, p, sizeof p)) TraceLog(LOG_WARNING, "ui: missing art %s", r);   /* SPEC-UI-003: log once, draw nothing */
    else { t = LoadTexture(p); if (t.id) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); }
    if (ntc < 200) { snprintf(TC[ntc].name, sizeof TC[ntc].name, "%s", rel); TC[ntc++].t = t; }
    return t;
}
static void blit(Texture2D t, float x, float y, float w, float h, Color c) {
    if (t.id) DrawTexturePro(t, (Rectangle){ 0, 0, t.width, t.height }, (Rectangle){ x, y, w, h }, (Vector2){ 0 }, 0, c);
}
static void sprite(const char *rel, float x, float y, float s, Color c) { Texture2D t = tex(rel); blit(t, x, y, t.width * s, t.height * s, c); }

/* SPEC-UI-002: four tiles NN -> one page, stretched to the canvas (square pages: rows 16..495 only) */
static void page(const char *base, Color c) {
    char n[96]; Texture2D t[4];
    for (int i = 0; i < 4; i++) { snprintf(n, sizeof n, "%s%02d", base, i + 1); t[i] = tex(n); }
    if (!t[0].id || !t[1].id) return;
    int w = t[0].width + t[1].width, h = t[0].height + (t[2].id ? t[2].height : 0);
    float sx = (float)UI_W / w, sy = h > 384 ? (float)UI_H / 480 : (float)UI_H / h, oy = h > 384 ? 16 : 0;
    int ox[4] = { 0, t[0].width, 0, t[0].width }, oyy[4] = { 0, 0, t[0].height, t[0].height };
    for (int i = 0; i < 4; i++) if (t[i].id)
        DrawTexturePro(t[i], (Rectangle){ 0, 0, t[i].width, t[i].height },
                       (Rectangle){ ox[i] * sx, (oyy[i] - oy) * sy, t[i].width * sx, t[i].height * sy }, (Vector2){ 0 }, 0, c);
}

/* ---- audio ---- */
static void play(int s) { if (C.fx && s >= 0 && s < 5 && snd_ok[s]) PlaySound(SND[s]); }
static void music_update(void) {
    int want = (F.screen == US_PLAYING || F.screen == US_PAUSE || !C.music) ? -1 : F.screen == US_INTRO ? 0 : 1;
    if (want != mu_cur) {
        if (mu_cur >= 0 && mu_ok[mu_cur]) StopMusicStream(MU[mu_cur]);
        mu_cur = want;
        if (mu_cur >= 0 && mu_ok[mu_cur]) PlayMusicStream(MU[mu_cur]);
    }
    if (mu_cur >= 0 && mu_ok[mu_cur]) UpdateMusicStream(MU[mu_cur]);
}

/* ---- settings ---- */
static void apply_settings(void) {
    int r = C.resolution; if (r < 0 || r > 2) r = 2;
    if (GetScreenWidth() != RES[r][0] && !IsWindowFullscreen()) SetWindowSize(RES[r][0], RES[r][1]);
    ui_config_save(&C, cfg_path);
}
static void rescan(void) { ui_slots_scan(save_dir, F.slots); }

void ui_init(void) {
    const char *cd = obh_platform_config_dir(), *sd = obh_platform_save_dir();
    snprintf(cfg_path, sizeof cfg_path, "%s/obh.ini", cd ? cd : ".");
    snprintf(save_dir, sizeof save_dir, "%s", sd ? sd : ".");
    ui_config_load(&C, cfg_path);
    ui_flow_init(&F); rescan();
    RT = LoadRenderTexture(UI_W, UI_H); SetTextureFilter(RT.texture, TEXTURE_FILTER_BILINEAR);
    if (!IsWindowFullscreen()) SetWindowSize(RES[C.resolution][0], RES[C.resolution][1]);
    static const char *const MF[2] = { "sfx/preludio.xm", "sfx/Menu.xm" }; char p[512];
    for (int i = 0; i < 2; i++) if (IsAudioDeviceReady() && !obh_asset_find(MF[i], p, sizeof p)) {
        MU[i] = LoadMusicStream(p); mu_ok[i] = MU[i].frameCount > 0; if (mu_ok[i]) SetMusicVolume(MU[i], 0.6f);
    }
    size_t len; unsigned char *buf = IsAudioDeviceReady() ? obh_asset_read("sfx/sonidos.dat", &len) : NULL;
    ObhPcm pcm[OBH_SONIDOS_MAX]; int n = 0;
    if (buf && !obh_sonidos_parse(buf, len, pcm, &n))
        for (int i = 0; i < n && i < 5; i++) { Wave w = obh_pcm_to_wave(&pcm[i]); if (w.frameCount) { SND[i] = LoadSoundFromWave(w); snd_ok[i] = 1; } UnloadWave(w); }
    free(buf);       /* obh_pcm_to_wave copied the samples */
    HideCursor();
}

void ui_shutdown(void) {
    ui_config_save(&C, cfg_path);
    for (int i = 0; i < 2; i++) if (mu_ok[i]) UnloadMusicStream(MU[i]);
    for (int i = 0; i < 5; i++) if (snd_ok[i]) UnloadSound(SND[i]);
    for (int i = 0; i < ntc; i++) if (TC[i].t.id) UnloadTexture(TC[i].t);
    UnloadRenderTexture(RT);
}

UiScreen ui_screen(void) { return (UiScreen)F.screen; }
void ui_abort_start(void) { F.screen = US_MAIN; ShowCursor(); EnableCursor(); }
void ui_pause(void) { ui_flow_pause(&F); EnableCursor(); }

/* ---- game hand-off ---- */
void ui_game_started(Game *g) {
    g->invert = C.mouse_invert; g->loose = C.mouse_mode; g->sound_on = C.fx;
    if (sfx_on() != C.fx) sfx_toggle();
    HideCursor(); music_update();
}
void ui_level_won(const Game *g, int level) {
    C.fx = sfx_on(); C.mouse_invert = g->invert; C.mouse_mode = g->loose;      /* in-game toggles carry to the next level */
    ui_flow_level_won(&C, level); ui_config_save(&C, cfg_path); }
void ui_game_over(const Game *g, int level, int completed) {
    C.fx = sfx_on(); C.mouse_invert = g->invert; C.mouse_mode = g->loose;      /* in-game S / A / I toggles persist */
    ui_flow_game_over(&F, &C, level, completed);
    ShowCursor(); EnableCursor(); ui_config_save(&C, cfg_path);
}

/* ---- input (canvas coordinates) ---- */
static Vector2 mouse_canvas(void) {
    float sw = GetScreenWidth(), sh = GetScreenHeight(), s = fminf(sw / UI_W, sh / UI_H);
    Vector2 m = GetMousePosition();
    return (Vector2){ (m.x - (sw - UI_W * s) / 2) / s, (m.y - (sh - UI_H * s) / 2) / s };
}

static UiEvent update(void) {
    UiEvent e = { 0 }, t;
    ui_flow_tick(&F, GetFrameTime());
    int ch; while ((ch = GetCharPressed())) ui_flow_char(&F, ch);
    int key = IsKeyPressed(KEY_ESCAPE) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) ? UK_ESC
            : IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ? UK_ENTER
            : IsKeyPressed(KEY_LEFT) ? UK_LEFT : IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_SPACE) ? UK_RIGHT
            : IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE) ? UK_BACKSPACE : GetKeyPressed() ? UK_OTHER : -1;
    int before = F.screen;
    if (key >= 0) { t = ui_flow_key(&F, &C, (UiKey)key); if (t.act) e = t; if (t.snd) play(t.snd); }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = mouse_canvas();
        t = ui_flow_click(&F, &C, (int)m.x, (int)m.y); if (t.act) e = t; if (t.snd) play(t.snd);
    }
    if (e.act == UA_SETTINGS) apply_settings();
    else if (e.act == UA_SAVE) { ui_slot_write(save_dir, e.arg, C.progress, C.name); rescan(); ui_config_save(&C, cfg_path); }
    else if (e.act == UA_SCORES) ui_config_save(&C, cfg_path);
    if (F.screen != before && (F.screen == US_SAVE || F.screen == US_LOAD)) rescan();
    return e;
}

/* ---- drawing ---- */
static void text(const char *s, int x, int y, int sz, Color c) { DrawText(s, x + 1, y + 1, sz, (Color){ 0, 0, 0, 160 }); DrawText(s, x, y, sz, c); }
static void ctext(const char *s, int cx, int y, int sz, Color c) { text(s, cx - MeasureText(s, sz) / 2, y, sz, c); }
static const Color UI_GOLD = { 255, 214, 90, 255 }, UI_PALE = { 240, 235, 220, 255 };

static int selected(int id) {
    switch (id) {
    case OPT_BASE: return C.music;          case OPT_BASE + 1: return !C.music;
    case OPT_BASE + 2: return C.fx;         case OPT_BASE + 3: return !C.fx;
    case OPT_BASE + 10: case OPT_BASE + 11: case OPT_BASE + 12: return C.resolution == id - OPT_BASE - 10;
    case OPT_BASE + 20: return !C.mouse_invert; case OPT_BASE + 21: return C.mouse_invert;
    case OPT_BASE + 22: return C.mouse_mode;    case OPT_BASE + 23: return !C.mouse_mode;
    }
    return 0;
}

static void draw_buttons(Vector2 m) {
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128);
    Texture2D bt = tex("TEXMENU/botones");
    for (int i = 0; i < n; i++) {
        UiBtn *k = &b[i];
        int hov = m.x >= k->x && m.x < k->x + k->w && m.y >= k->y && m.y < k->y + k->h;
        if (k->sw) {            /* main button: normal art, hover art 78 px lower in the sheet */
            Rectangle s = { (float)k->sx, (float)(k->sy + (hov ? 78 : 0)), (float)k->sw, (float)k->sh };
            if (bt.id) DrawTexturePro(bt, s, (Rectangle){ (float)k->x, (float)k->y, (float)k->w, (float)k->h }, (Vector2){ 0 }, 0, WHITE);
        } else if (k->id >= DD_BASE && k->id < SLOT_BASE) {
            if (selected(k->id)) DrawRectangle(k->x - 4, k->y, k->w + 8, k->h, (Color){ 70, 120, 255, 110 });
            else if (hov) DrawRectangle(k->x - 4, k->y, k->w + 8, k->h, (Color){ 255, 255, 255, 50 });
        }
    }
}

static void draw_labels(void) {          /* text-only buttons and per-screen decoration */
    Vector2 m = mouse_canvas();
    UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128);
    for (int i = 0; i < n; i++) {
        UiBtn *k = &b[i]; int hov = m.x >= k->x && m.x < k->x + k->w && m.y >= k->y && m.y < k->y + k->h;
        const char *lab = k->id == B_BACK ? "BACK" : k->id == B_YES ? "YES" : k->id == B_NO ? "NO" : k->id == B_SAVE ? "SAVE"
                        : k->id == B_RESUME ? "RESUME" : k->id == B_QUIT_GAME ? "QUIT TO MENU" : k->id == B_NAME_OK ? "OK" : NULL;
        if (lab) { DrawRectangleRounded((Rectangle){ (float)k->x, (float)k->y, (float)k->w, (float)k->h }, 0.3f, 6, hov ? (Color){ 70, 90, 40, 230 } : (Color){ 30, 40, 20, 220 });
                   ctext(lab, k->x + k->w / 2, k->y + k->h / 2 - 9, 18, hov ? UI_GOLD : UI_PALE); }
    }
}

static void draw_slots(int saving) {
    page(saving ? "saveload/save" : "saveload/load", WHITE);
    for (int i = 0; i < UI_SLOTS; i++) {
        int x = 80 + (i / 10) * 242 + 6, y = 96 + (i % 10) * 26 + 5;
        char s[64];
        if (F.slots[i].used) snprintf(s, sizeof s, "%02d  L%02d  %s", i + 1, F.slots[i].level, F.slots[i].name); else snprintf(s, sizeof s, "%02d  EMPTY", i + 1);
        if (i == F.slot_sel) DrawRectangle(x - 6, y - 5, 240, 26, (Color){ 30, 60, 220, 120 });
        text(s, x, y, 14, F.slots[i].used ? UI_PALE : (Color){ 190, 190, 190, 255 });
    }
    if (saving) { text(F.slot_sel >= 0 ? TextFormat("%s_", F.text) : "(pick a slot)", 160, 388, 20, WHITE); }
}

static void draw_scores(void) {
    page("scores/score", WHITE);
    for (int i = 0; i < UI_HS; i++) {
        int y = 128 + i * 30; Color c = i == F.rank ? (Color){ 180, 0, 0, 255 } : (Color){ 40, 30, 20, 255 };
        DrawText(C.hs_name[i], 118, y, 18, c);
        const char *s = TextFormat("%d", C.hs_score[i]); DrawText(s, 380 - MeasureText(s, 18), y, 18, c);
    }
}

static void draw_screen(void) {
    Vector2 m = mouse_canvas();
    switch (F.screen) {
    case US_INTRO: {
        static const char *const CARD[4] = { "TEXMENU/Disclaimer", "TEXMENU/infogrames", "TEXMENU/digital", "TEXMENU/beachhead titulo" };
        ClearBackground(BLACK);
        float a = fminf(1, fminf(F.t / 0.4f, (2.5f - F.t) / 0.4f)); a = a < 0 ? 0 : a;
        Texture2D t = tex(CARD[F.card]); float s = 1.6f;
        blit(t, (UI_W - t.width * s) / 2, (UI_H - t.height * s) / 2, t.width * s, t.height * s, Fade(WHITE, a));
        break; }
    case US_MAIN: case US_CONFIRM_QUIT:
        page("TEXMENU/fondo", WHITE);
        sprite("TEXMENU/beachhead titulo", 372, 60, 1, WHITE);
        sprite("TEXMENU/radio", 10, 220, 1, WHITE); sprite("TEXMENU/metralletita", 300, 224, 1, WHITE);
        text(TextFormat("LEVEL REACHED: %d", C.progress), 24, 160, 18, UI_PALE);
        { int x, y; const char *sh = ui_sheet(&F, &x, &y);
          if (sh) {                       /* backing panel hugging the pull-down rows, then highlights, then the label art */
              UiBtn b[128]; int n = ui_buttons(&F, &C, b, 128), x0 = 9999, y0 = 9999, x1 = 0, y1 = 0;
              for (int i = 0; i < n; i++) if (b[i].id >= DD_BASE && b[i].id < SLOT_BASE) {
                  x0 = b[i].x < x0 ? b[i].x : x0; y0 = b[i].y < y0 ? b[i].y : y0;
                  x1 = b[i].x + b[i].w > x1 ? b[i].x + b[i].w : x1; y1 = b[i].y + b[i].h > y1 ? b[i].y + b[i].h : y1; }
              DrawRectangle(x0 - 10, y0 - 6, x1 - x0 + 20, y1 - y0 + 12, (Color){ 20, 25, 15, 215 }); } }
        draw_buttons(m);
        { int x, y; const char *sh = ui_sheet(&F, &x, &y); if (sh) sprite(sh, (float)x, (float)y, 1, WHITE); }
        if (F.screen == US_CONFIRM_QUIT) {
            DrawRectangle(0, 0, UI_W, UI_H, (Color){ 0, 0, 0, 150 });
            DrawRectangleRounded((Rectangle){ 180, 190, 280, 120 }, 0.1f, 6, (Color){ 30, 40, 20, 240 });
            ctext("QUIT BEACH HEAD 2002?", 320, 205, 20, UI_GOLD); draw_labels();
        }
        break;
    case US_LEVEL: {
        page("TEXMENU/fondo", WHITE); ctext("SELECT LEVEL", 320, 40, 28, UI_PALE);
        for (int l = 1; l <= UI_LEVELS; l++) {
            int x = 70 + ((l - 1) % 10) * 50, y = 90 + ((l - 1) / 10) * 32, ok = l <= C.progress;
            int hov = ok && m.x >= x && m.x < x + 46 && m.y >= y && m.y < y + 28;
            DrawRectangleRounded((Rectangle){ (float)x, (float)y, 46, 28 }, 0.3f, 6, !ok ? (Color){ 60, 55, 45, 150 } : hov ? (Color){ 90, 120, 50, 240 } : (Color){ 45, 65, 30, 230 });
            ctext(TextFormat("%d", l), x + 23, y + 6, 18, ok ? UI_PALE : (Color){ 130, 125, 110, 255 });
        }
        draw_labels(); break; }
    case US_SAVE: case US_LOAD: draw_slots(F.screen == US_SAVE); draw_labels(); break;
    case US_OPT_AUDIO: case US_OPT_VIDEO: case US_OPT_CONTROLS: {
        page(F.screen == US_OPT_AUDIO ? "Options/Audio" : F.screen == US_OPT_VIDEO ? "Options/Video" : "Options/Controls", WHITE);
        ctext(F.screen == US_OPT_AUDIO ? "AUDIO SETTINGS" : F.screen == US_OPT_VIDEO ? "VIDEO SETTINGS" : "GAME CONTROLS", 320, 40, 28, UI_PALE);
        DrawRectangleRounded((Rectangle){ 180, 110, 280, 190 }, 0.08f, 6, (Color){ 25, 30, 20, 215 });
        int x, y; const char *sh = ui_sheet(&F, &x, &y); draw_buttons(m); sprite(sh, (float)x, (float)y, 1, WHITE);
        draw_labels(); break; }
    case US_SLIDES: page(UI_DECKS[F.deck][F.page], WHITE); text(TextFormat("%d / %d", F.page + 1, ui_deck_len(F.deck)), 580, 456, 14, DARKGRAY); break;
    case US_SCORES: draw_scores(); break;
    case US_END:
        page("TEXMENU/fondo", WHITE); sprite("TEXMENU/beachhead titulo", 192, 20, 1, WHITE); page("TEXMENU/Fin", WHITE);
        ctext("CONGRATULATIONS", 320, 300, 30, UI_GOLD); ctext("ALL LEVELS CLEARED", 320, 340, 22, UI_PALE); break;
    case US_NAME:
        page("scores/score", (Color){ 255, 255, 255, 120 });
        DrawRectangleRounded((Rectangle){ 150, 180, 340, 200 }, 0.08f, 6, (Color){ 30, 40, 20, 240 });
        ctext("HIGH SCORE!", 320, 195, 26, UI_GOLD); ctext(TextFormat("LEVEL REACHED: %d", F.score), 320, 235, 18, UI_PALE);
        ctext("ENTER YOUR NAME", 320, 270, 18, UI_PALE); ctext(TextFormat("%s_", F.text), 320, 295, 22, WHITE); draw_labels(); break;
    default: break;
    }
}

static void present(void) {                    /* canvas -> window, letterboxed */
    float sw = GetScreenWidth(), sh = GetScreenHeight(), s = fminf(sw / UI_W, sh / UI_H);
    ClearBackground(BLACK);
    DrawTexturePro(RT.texture, (Rectangle){ 0, 0, UI_W, -UI_H }, (Rectangle){ (sw - UI_W * s) / 2, (sh - UI_H * s) / 2, UI_W * s, UI_H * s }, (Vector2){ 0 }, 0, WHITE);
}
static void pointer(void) {
    Vector2 m = GetMousePosition(); Texture2D t = tex("TEXMENU/flechita");
    blit(t, m.x - 4, m.y - 3, 32, 32, WHITE);
}

UiEvent ui_frame(void) {
    UiEvent e = update(); music_update();
    BeginTextureMode(RT); ClearBackground(BLACK); draw_screen(); EndTextureMode();
    BeginDrawing(); present(); pointer(); EndDrawing();
    return e;
}

UiEvent ui_pause_frame(void) {
    UiEvent e = update(); music_update();
    BeginTextureMode(RT); ClearBackground(BLANK);
    DrawRectangle(0, 0, UI_W, UI_H, (Color){ 0, 0, 0, 150 });
    DrawRectangleRounded((Rectangle){ 190, 150, 260, 170 }, 0.1f, 6, (Color){ 30, 40, 20, 240 });
    ctext("PAUSED", 320, 160, 26, UI_GOLD); draw_labels();
    EndTextureMode();
    float sw = GetScreenWidth(), sh = GetScreenHeight(), s = fminf(sw / UI_W, sh / UI_H);
    DrawTexturePro(RT.texture, (Rectangle){ 0, 0, UI_W, -UI_H }, (Rectangle){ (sw - UI_W * s) / 2, (sh - UI_H * s) / 2, UI_W * s, UI_H * s }, (Vector2){ 0 }, 0, WHITE);
    pointer();
    return e;
}

int ui_debug_goto(const char *n) {
    static const struct { const char *n; int s, dd, deck; } T[] = {
        { "intro", US_INTRO }, { "main", US_MAIN }, { "file", US_MAIN, DD_FILE }, { "options", US_MAIN, DD_OPTIONS }, { "help", US_MAIN, DD_HELP },
        { "level", US_LEVEL }, { "save", US_SAVE }, { "load", US_LOAD }, { "audio", US_OPT_AUDIO }, { "video", US_OPT_VIDEO },
        { "controls", US_OPT_CONTROLS }, { "overview", US_SLIDES, 0, DECK_OVERVIEW }, { "keys", US_SLIDES, 0, DECK_CONTROLS },
        { "weapons", US_SLIDES, 0, DECK_WEAPONS }, { "credits", US_SLIDES, 0, DECK_CREDITS }, { "scores", US_SCORES }, { "name", US_NAME },
        { "quit", US_CONFIRM_QUIT }, { "end", US_END },
    };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(T[i].n, n)) {
        F.screen = T[i].s; F.dd = T[i].dd; F.deck = T[i].deck; F.t = 1; F.score = 12; strcpy(F.text, C.name); F.text_len = (int)strlen(F.text);
        if (F.screen == US_SAVE || F.screen == US_LOAD) { F.slots[0] = (UiSlot){ 1, 7, "ACE" }; F.slot_sel = 0; }
        return 0;
    }
    return 1;
}
