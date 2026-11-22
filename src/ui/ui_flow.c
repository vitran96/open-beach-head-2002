#include "ui_flow.h"
#include <string.h>

const char *const UI_DECKS[DECK_COUNT][14] = {
    [DECK_OVERVIEW]  = { "overview/overview", "overview/tips" },
    [DECK_CONTROLS]  = { "controls/key", "controls/rat", "controls/joy" },
    [DECK_INTERFACE] = { "controls/interface", "controls/gamescreen" },
    [DECK_WEAPONS]   = { "overview/weapons1", "overview/weapons2", "overview/weapons3", "data/MBT70", "data/APC1", "data/APC2",
                         "data/APC3", "data/Cobra", "data/CH53", "data/C130", "data/F104", "data/B58" },
    [DECK_CREDITS]   = { "creditos/credA", "creditos/credB", "creditos/credC", "creditos/credD", "creditos/credE" },
};
int ui_deck_len(int d) { int n = 0; while (n < 14 && UI_DECKS[d][n]) n++; return n; }

#define INTRO_CARDS 4
#define INTRO_SECS 2.5f
#define OPT_X 192
#define OPT_Y 100            /* option label sheets are drawn at this canvas offset */

/* Option label sheets: first row top (inside the 256x256 sheet), 26 px pitch, text spans x0..x1 (measured). */
typedef struct { int n, y0, x0, x1; } Sheet;
static const Sheet SH_OPT[3] = { { 4, 65, 60, 200 } /* audio */, { 3, 92, 6, 254 } /* video: 3 rows in one box */, { 4, 65, 26, 234 } /* controls */ };
/* Pull-down rows, recovered from bh2.ews (SPEC-UI-060): hit box x 174..463 (0.2718/0.4515 of 640), pitch 26, hit height 29,
   first row top 172 (File) / 198 (Options, Help). Label sheet is centred at x=192; its y puts the measured first row on the hit row. */
static const int DD_N[4] = { 0, 5, 3, 3 }, DD_ROW_Y[4] = { 0, 172, 198, 198 }, DD_SHEET_Y[4] = { 0, 106, 106, 112 };
#define DD_X 174
#define DD_W 289
#define DD_H 29
#define SHEET_X 192

/* Main buttons, recovered from the Exelib button table in bh2.ews (SPEC-UI-060): top bar y=6, bottom bar y=448 on the 640x480
   canvas; art rects in botones.tga (256x256; hover art 78 px lower). */
static const UiBtn MAIN[] = {
    { B_FILE,    130,   6,  71, 26,   0,  0,  71, 26 }, { B_OPTIONS, 207,   6,  70, 26,  71,  0,  70, 26 },
    { B_CREDITS, 284,   6,  71, 26, 141,  0,  71, 26 }, { B_HELP,    361,   6,  71, 26,   0, 26,  71, 26 },
    { B_QUIT,    438,   6,  71, 26,  71, 26,  70, 26 }, { B_WEAPONS, 155, 448, 128, 26,   0, 52, 128, 25 },
    { B_PLAY,    289, 448,  66, 26, 142, 26,  66, 26 }, { B_SCORES,  361, 448, 128, 26, 129, 52, 127, 25 },
};
#define NMAIN (int)(sizeof MAIN / sizeof *MAIN)

static int put(UiBtn *o, int n, int max, UiBtn b) { if (n < max) o[n] = b; return n + 1; }
static UiBtn rect(int id, int x, int y, int w, int h) { return (UiBtn){ id, x, y, w, h, 0, 0, 0, 0 }; }

static int dd_rows(UiBtn *o, int n, int max, int m) {
    for (int i = 0; i < DD_N[m]; i++) n = put(o, n, max, rect(DD_BASE + 10 * m + i, DD_X, DD_ROW_Y[m] + 26 * i, DD_W, DD_H));
    return n;
}

static int rows(UiBtn *o, int n, int max, const Sheet *s, int base, int ox, int oy) {
    for (int i = 0; i < s->n; i++) n = put(o, n, max, rect(base + i, ox + s->x0, oy + s->y0 + 26 * i, s->x1 - s->x0, 25));
    return n;
}

int ui_buttons(const UiFlow *f, const UiConfig *c, UiBtn *o, int max) {
    int n = 0;
    switch (f->screen) {
    case US_MAIN:
        for (int i = 0; i < NMAIN; i++) n = put(o, n, max, MAIN[i]);
        if (f->dd) n = dd_rows(o, n, max, f->dd);
        break;
    case US_OPT_AUDIO: n = rows(o, n, max, &SH_OPT[0], OPT_BASE, OPT_X, OPT_Y); n = put(o, n, max, rect(B_BACK, 270, 400, 100, 30)); break;
    case US_OPT_VIDEO: n = rows(o, n, max, &SH_OPT[1], OPT_BASE + 10, OPT_X, OPT_Y); n = put(o, n, max, rect(B_BACK, 270, 400, 100, 30)); break;
    case US_OPT_CONTROLS: n = rows(o, n, max, &SH_OPT[2], OPT_BASE + 20, OPT_X, OPT_Y); n = put(o, n, max, rect(B_BACK, 270, 400, 100, 30)); break;
    case US_LEVEL:
        for (int l = 1; l <= c->progress; l++) n = put(o, n, max, rect(LVL_BASE + l, 70 + ((l - 1) % 10) * 50, 90 + ((l - 1) / 10) * 32, 46, 28));
        n = put(o, n, max, rect(B_BACK, 270, 440, 100, 30));
        break;
    case US_SAVE: case US_LOAD:   /* 2 columns x 10 rows over the 512x384 page stretched by 1.25 */
        for (int i = 0; i < UI_SLOTS; i++) n = put(o, n, max, rect(SLOT_BASE + i, 80 + (i / 10) * 242, 96 + (i % 10) * 26, 240, 26));
        if (f->screen == US_SAVE) n = put(o, n, max, rect(B_SAVE, 500, 430, 90, 30));
        n = put(o, n, max, rect(B_BACK, 40, 440, 100, 30));
        break;
    case US_CONFIRM_QUIT: n = put(o, n, max, rect(B_YES, 230, 250, 80, 36)); n = put(o, n, max, rect(B_NO, 330, 250, 80, 36)); break;
    case US_PAUSE: n = put(o, n, max, rect(B_RESUME, 220, 190, 200, 40)); n = put(o, n, max, rect(B_QUIT_GAME, 220, 250, 200, 40)); break;
    case US_NAME: n = put(o, n, max, rect(B_NAME_OK, 270, 330, 100, 36)); break;
    case US_SCORES: case US_END: case US_SLIDES: n = put(o, n, max, rect(B_NEXT, 0, 0, UI_W, UI_H)); break;   /* any click advances */
    default: break;
    }
    return n;
}

void ui_flow_init(UiFlow *f) { *f = (UiFlow){ .screen = US_INTRO, .rank = -1, .slot_sel = -1 }; }

static void go(UiFlow *f, int s) { f->screen = s; f->dd = 0; f->page = 0; f->slot_sel = -1; }
static UiEvent ev(int act, int arg, int snd) { return (UiEvent){ act, arg, snd }; }
static void slides(UiFlow *f, int deck) { go(f, US_SLIDES); f->deck = deck; }

static UiEvent start(UiFlow *f, int level) { go(f, US_PLAYING); return ev(UA_START, level, SND_PLAY); }

static UiEvent slide_step(UiFlow *f, int d) {
    f->page += d;
    if (f->page < 0) f->page = 0;
    if (f->page >= ui_deck_len(f->deck)) go(f, US_MAIN);
    return ev(UA_NONE, 0, SND_CLICK);
}

static UiEvent after_run(UiFlow *f, UiConfig *c) {      /* END dismissed, or run over: NAME if the score qualifies */
    if (ui_hs_rank(c, f->score) >= 0) { go(f, US_NAME); strcpy(f->text, c->name); f->text_len = (int)strlen(f->text); }
    else go(f, US_MAIN);
    return ev(UA_NONE, 0, SND_NONE);
}

static UiEvent press(UiFlow *f, UiConfig *c, int id) {
    if (id >= LVL_BASE) return start(f, id - LVL_BASE);
    if (id >= SLOT_BASE) {
        int s = id - SLOT_BASE;
        if (f->screen == US_SAVE) {
            f->slot_sel = s;
            if (f->slots[s].used) { strcpy(f->text, f->slots[s].name); f->text_len = (int)strlen(f->text); }
            return ev(UA_NONE, 0, SND_CLICK);
        }
        if (!f->slots[s].used) return ev(UA_NONE, 0, SND_NONE);
        c->progress = f->slots[s].level;
        return start(f, c->progress);
    }
    if (id >= OPT_BASE) {                        /* option rows: audio 0..3, video 10..12, controls 20..23 */
        int k = id - OPT_BASE;
        if (k < 2) c->music = k == 0;
        else if (k < 4) c->fx = k == 2;
        else if (k >= 10 && k <= 12) c->resolution = k - 10;
        else if (k == 20 || k == 21) c->mouse_invert = k == 21;
        else if (k == 22 || k == 23) c->mouse_mode = k == 22;
        return ev(UA_SETTINGS, 0, SND_CLICK);
    }
    if (id >= DD_BASE) {
        int m = (id - DD_BASE) / 10, r = (id - DD_BASE) % 10;
        f->dd = 0;
        if (m == DD_FILE) {
            switch (r) {
            case 0: go(f, US_SAVE); return ev(UA_NONE, 0, SND_CLICK);
            case 1: go(f, US_LOAD); return ev(UA_NONE, 0, SND_CLICK);
            case 2: return start(f, c->progress);
            case 3: c->progress = 1; return start(f, 1);
            default: go(f, US_CONFIRM_QUIT); return ev(UA_NONE, 0, SND_CLICK);
            }
        }
        if (m == DD_OPTIONS) { go(f, US_OPT_VIDEO + (r == 0 ? 0 : r == 1 ? -1 : 1)); return ev(UA_NONE, 0, SND_CLICK); }
        slides(f, r == 0 ? DECK_CONTROLS : r == 1 ? DECK_OVERVIEW : DECK_INTERFACE);
        return ev(UA_NONE, 0, SND_CLICK);
    }
    switch (id) {
    case B_FILE: case B_OPTIONS: case B_HELP: {
        int d = id == B_FILE ? DD_FILE : id == B_OPTIONS ? DD_OPTIONS : DD_HELP;
        f->dd = f->dd == d ? 0 : d; return ev(UA_NONE, 0, SND_CLICK);
    }
    case B_PLAY: go(f, US_LEVEL); return ev(UA_NONE, 0, SND_PLAY);
    case B_QUIT: go(f, US_CONFIRM_QUIT); return ev(UA_NONE, 0, SND_CLICK);
    case B_CREDITS: slides(f, DECK_CREDITS); return ev(UA_NONE, 0, SND_CLICK);
    case B_WEAPONS: slides(f, DECK_WEAPONS); return ev(UA_NONE, 0, SND_CLICK);
    case B_SCORES: go(f, US_SCORES); f->rank = -1; return ev(UA_NONE, 0, SND_CLICK);
    case B_YES: go(f, US_MAIN); return ev(UA_QUIT, 0, SND_CLICK);
    case B_NO: case B_BACK: go(f, US_MAIN); return ev(UA_NONE, 0, SND_BACK);
    case B_SAVE: {
        if (f->slot_sel < 0) return ev(UA_NONE, 0, SND_NONE);
        int s = f->slot_sel; ui_name_set(c->name, f->text); go(f, US_MAIN);
        return ev(UA_SAVE, s, SND_CLICK);
    }
    case B_RESUME: go(f, US_PLAYING); return ev(UA_RESUME, 0, SND_CLICK);
    case B_QUIT_GAME: go(f, US_MAIN); return ev(UA_QUIT_GAME, 0, SND_BACK);
    case B_NAME_OK: {
        ui_name_set(c->name, f->text);
        int r = ui_hs_insert(c, c->name, f->score);
        go(f, US_SCORES); f->rank = r;
        return ev(UA_SCORES, 0, SND_CLICK);
    }
    default: return ev(UA_NONE, 0, SND_NONE);
    }
}

UiEvent ui_flow_click(UiFlow *f, UiConfig *c, int x, int y) {
    if (f->screen == US_INTRO) { f->t = INTRO_SECS; return ev(UA_NONE, 0, SND_NONE); }
    UiBtn b[128]; int n = ui_buttons(f, c, b, 128), hit = -1;
    for (int i = 0; i < n; i++) if (x >= b[i].x && x < b[i].x + b[i].w && y >= b[i].y && y < b[i].y + b[i].h) { hit = i; break; }  /* first match, like the original */
    if (hit < 0) { f->dd = 0; return ev(UA_NONE, 0, SND_NONE); }
    int id = b[hit].id;
    if (id == B_NEXT) {                          /* full-screen "advance" pad */
        if (f->screen == US_SLIDES) return slide_step(f, x < UI_W / 3 ? -1 : 1);
        if (f->screen == US_END) return after_run(f, c);
        go(f, US_MAIN); return ev(UA_NONE, 0, SND_BACK);
    }
    return press(f, c, id);
}

UiEvent ui_flow_key(UiFlow *f, UiConfig *c, UiKey k) {
    switch (f->screen) {
    case US_INTRO: f->t = INTRO_SECS; return ev(UA_NONE, 0, SND_NONE);
    case US_MAIN:
        if (k == UK_ESC) { if (f->dd) f->dd = 0; else go(f, US_CONFIRM_QUIT); }
        break;
    case US_PAUSE: if (k == UK_ESC) return press(f, c, B_RESUME); break;
    case US_SLIDES:
        if (k == UK_ESC) return press(f, c, B_BACK);
        if (k == UK_LEFT) return slide_step(f, -1);
        if (k == UK_RIGHT || k == UK_ENTER) return slide_step(f, 1);
        break;
    case US_END: if (k == UK_ESC || k == UK_ENTER) return after_run(f, c); break;
    case US_NAME:
        if (k == UK_ENTER || k == UK_ESC) return press(f, c, B_NAME_OK);
        if (k == UK_BACKSPACE && f->text_len) f->text[--f->text_len] = 0;
        break;
    case US_SAVE:
        if (k == UK_ENTER) return press(f, c, B_SAVE);
        if (k == UK_BACKSPACE && f->slot_sel >= 0 && f->text_len) f->text[--f->text_len] = 0;
        if (k == UK_ESC) return press(f, c, B_BACK);
        break;
    case US_CONFIRM_QUIT: case US_LEVEL: case US_LOAD: case US_SCORES: case US_OPT_AUDIO: case US_OPT_VIDEO: case US_OPT_CONTROLS:
        if (k == UK_ESC || (k == UK_ENTER && f->screen == US_SCORES)) return press(f, c, B_BACK);
        break;
    default: break;
    }
    return ev(UA_NONE, 0, SND_NONE);
}

void ui_flow_char(UiFlow *f, int ch) {
    int ok = f->screen == US_NAME || (f->screen == US_SAVE && f->slot_sel >= 0);
    if (ok && ch >= 32 && ch < 127 && f->text_len < UI_NAME_MAX - 1) { f->text[f->text_len++] = (char)ch; f->text[f->text_len] = 0; }
}

void ui_flow_tick(UiFlow *f, float dt) {
    if (f->screen != US_INTRO) return;
    f->t += dt;
    if (f->t >= INTRO_SECS) { f->t = 0; if (++f->card >= INTRO_CARDS) go(f, US_MAIN); }
}

void ui_flow_pause(UiFlow *f) { go(f, US_PAUSE); }

void ui_flow_level_won(UiConfig *c, int level) { if (level + 1 > c->progress) c->progress = level + 1 > UI_LEVELS ? UI_LEVELS : level + 1; }

void ui_flow_game_over(UiFlow *f, UiConfig *c, int level, int completed) {
    f->score = completed ? UI_LEVELS + 1 : level; f->rank = -1;
    if (completed) go(f, US_END); else after_run(f, c);
}

/* Label sheet drawn behind the rows of a pull-down / option screen (name under Fichas/, canvas origin). */
const char *ui_sheet(const UiFlow *f, int *x, int *y) {
    static const char *const DD[4] = { 0, "TEXMENU/menu1 file", "TEXMENU/menu2 opciones", "TEXMENU/menu3 help" };
    switch (f->screen) {
    case US_MAIN: if (!f->dd) return NULL; *x = SHEET_X; *y = DD_SHEET_Y[f->dd]; return DD[f->dd];
    case US_OPT_AUDIO: *x = OPT_X; *y = OPT_Y; return "TEXMENU/menuaudio";
    case US_OPT_VIDEO: *x = OPT_X; *y = OPT_Y; return "TEXMENU/menu2video";
    case US_OPT_CONTROLS: *x = OPT_X; *y = OPT_Y; return "TEXMENU/menucontrols";
    default: return NULL;
    }
}
