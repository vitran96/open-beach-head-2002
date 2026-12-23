#include "ui_flow.h"
#include <ctype.h>
#include <string.h>

const char *const UI_DECKS[DECK_COUNT][6] = {
    [DECK_CONTROLS]  = { "controls/rat", "controls/key", "controls/joy" },                     /* sub_page 0..2 = MOUSE KEY JOY icons */
    [DECK_OVERVIEW]  = { "overview/overview", "overview/tips", "overview/weapons1", "overview/weapons2", "overview/weapons3" },
    [DECK_INTERFACE] = { "controls/interface", "controls/gamescreen" },                        /* sub_page 0..1 = INTERFACE GAME icons */
    [DECK_CREDITS]   = { "creditos/credA", "creditos/credB", "creditos/credC", "creditos/credD", "creditos/credE" },
};
/* cell order of the 3x3 thumbnails in listavehiculos01.tga (read from the art) */
const char *const UI_VEH_PAGES[9] = { "data/APC1", "data/APC2", "data/APC3", "data/MBT70", "data/B58", "data/F104", "data/CH53", "data/C130", "data/Cobra" };
int ui_deck_len(int d) { int n = 0; while (n < 6 && UI_DECKS[d][n]) n++; return n; }

/* ---- timings, from the bh2.ews frame loop (SPEC-UI-011, 081) ---- */
#define FADE_RATE 100.f                       /* alpha units/s, 0..255 */
static const float HOLD[4] = { 1.5f, 2.5f, 2.0f, 3.0f };   /* infogrames, digital, title, disclaimer */
#define BLANK_SECS 2.5f
#define FRAME_RATE 0.8f                       /* frame b per second, 0..0.2 */
#define DOOR_RATE 1.0f                        /* door offset per second, 0..0.5 */
#define PASS_SECS 0.041f                      /* one front-end loop pass, 1000/24 ms (0x40b0b0, SPEC-UI-084b) */
#define TR_IN_FRAME_PASSES 7                  /* passes of the frame slide (phase 0); the table is first read in pass 8 (0x402f6e) */
#define TR_IN_EPS 1e-4f                       /* float slack so k steps of PASS_SECS count as k passes */
#define TR_IN_SECS ((TR_IN_FRAME_PASSES + 17) * PASS_SECS - TR_IN_EPS)   /* 24 passes = 0.984 s */
#define TITLE_PLAY_SECS 0.5f
#define FINAL_SECS 3.0f
static const float DOOR_EASE[17] = { .041f, .082f, .123f, .164f, .205f, .246f, .287f, .328f, .364634f, .396901f, .424801f, .448335f,
                                     .467503f, .482304f, .492304f, .499304f, .500304f };      /* per frame, TR_IN */

#define PX(fx, fy, fw, fh) (int)((fx) * UI_W + .5f), (int)((fy) * UI_H + .5f), (int)((fw) * UI_W + .5f), (int)((fh) * UI_H + .5f)

/* Main buttons (SPEC-UI-060): top bar y=6, bottom bar y=448; art rects in botones.tga (hover art 78 px lower). */
static const UiBtn MAIN[] = {
    { B_FILE,    130,   6,  71, 26,   0,  0,  71, 26 }, { B_OPTIONS, 207,   6,  71, 26,  71,  0,  70, 26 },
    { B_CREDITS, 284,   6,  71, 26, 141,  0,  71, 26 }, { B_HELP,    361,   6,  71, 26,   0, 26,  71, 26 },
    { B_QUIT,    438,   6,  71, 26,  71, 26,  70, 26 }, { B_WEAPONS, 155, 448, 128, 26,   0, 52, 128, 25 },
    { B_PLAY,    289, 448,  66, 26, 142, 26,  66, 26 }, { B_SCORES,  361, 448, 128, 26, 129, 52, 127, 25 },
};
#define NMAIN (int)(sizeof MAIN / sizeof *MAIN)
/* Pull-down rows (SPEC-UI-060b); the label sheet is drawn at (189,112) for all three (SPEC-UI-081). */
static const int DD_N[4] = { 0, 5, 3, 3 }, DD_ROW_Y[4] = { 0, 172, 198, 198 };
#define DD_X 174
#define DD_W 289
#define DD_H 29
/* Option pages (SPEC-UI-070): rows x 174..463, pitch 26, h 29, where two overlap the lower one counts (0x408106, 0x408341); video 3 rows from y=198, audio/controls 4 rows from y=172. */
#define ROW_PITCH 26
/* Corner icon slots (SPEC-UI-071): label hit boxes 80x16; their bar art is 128x32 at (138|372, 45|403). */
static const int SLOT_X[4] = { 162, 398, 162, 398 }, SLOT_Y[4] = { 50, 50, 413, 413 };
/* Title buttons (SPEC-UI-082): draw rect 128x64; hit zones from table A, the play button also from the big gun body. */
static const int TITLE_ZONE[6][5] = { { 0, PX(.8f, .5395f, .2f, .1333f) }, { 1, PX(0.f, .8666f, .125f, .0625f) },
    { 2, PX(.1562f, .8666f, .2f, .1333f) }, { 3, PX(.4046f, .8666f, .2f, .1333f) }, { 4, PX(.6890625f, .8666f, .2f, .1333f) },
    { 3, PX(.47f, .497f, .18f, .503f) } };
/* Save/load slots (SPEC-UI-072): two columns of ten 194x20 rows. */
static const int SAVE_COLX[2] = { 126, 321 }, SAVE_ROWY[10] = { 124, 145, 166, 187, 208, 229, 250, 271, 292, 314 };
/* Vehicle list (SPEC-UI-073): 3x3 cells 113x95. */
static const int CELL_X[3] = { 141, 264, 387 }, CELL_Y[3] = { 87, 192, 298 };

static int put(UiBtn *o, int n, int max, UiBtn b) { if (n < max) o[n] = b; return n + 1; }
static UiBtn rect(int id, int x, int y, int w, int h) { return (UiBtn){ id, x, y, w, h, 0, 0, 0, 0 }; }

/* Page arrows exist on the overview and credits decks (0x406450) and the vehicle data page (0x4068c0). */
static int arrow_on(const UiFlow *f, int next) {
    if (f->screen == US_VEHDATA) return next ? f->vehicle < 8 : f->vehicle > 0;
    if (f->screen != US_SLIDES || (f->deck != DECK_OVERVIEW && f->deck != DECK_CREDITS)) return 0;
    return next ? f->page < ui_deck_len(f->deck) - 1 : f->page > 0;
}

/* Which icon sits in each of the four corner slots of the current screen (-1 = empty): BH2.exe state tables at 0x402050. */
static void icons(const UiFlow *f, int s[4]) {
    s[0] = s[1] = s[2] = -1; s[3] = I_EXIT;
    switch (f->screen) {
    case US_SAVE: s[2] = I_SAVE; s[3] = I_CANCEL; break;
    case US_LOAD: s[2] = I_LOAD; s[3] = I_CANCEL; break;
    case US_SCORES: s[2] = I_SAVE; break;                    /* original draws SAVE in view mode too (0x40376a: slot 2 = icon 0) */
    case US_SLIDES:
        if (f->deck == DECK_CONTROLS) { s[0] = I_MOUSE; s[1] = I_KEY; s[2] = I_JOY; }
        else if (f->deck == DECK_INTERFACE) { s[0] = I_INTERFACE; s[1] = I_GAME; }
        break;
    default: break;
    }
}

int ui_buttons(const UiFlow *f, const UiConfig *c, UiBtn *o, int max) {
    int n = 0, ic[4];
    (void)c;
    switch (f->screen) {
    case US_TITLE:
        for (int i = 0; i < 6; i++) n = put(o, n, max, rect(TITLE_BASE + TITLE_ZONE[i][0], TITLE_ZONE[i][1], TITLE_ZONE[i][2], TITLE_ZONE[i][3], TITLE_ZONE[i][4]));
        return n;
    case US_MAIN:
        for (int i = 0; i < NMAIN; i++) n = put(o, n, max, MAIN[i]);
        for (int i = 0; f->dd && i < DD_N[f->dd]; i++)
            n = put(o, n, max, rect(DD_BASE + 10 * f->dd + i, DD_X, DD_ROW_Y[f->dd] + ROW_PITCH * i, DD_W, DD_H));
        return n;
    case US_OPT_AUDIO: for (int i = 0; i < 4; i++) n = put(o, n, max, rect(OPT_BASE + i, DD_X, 172 + ROW_PITCH * i, DD_W, i < 3 ? ROW_PITCH : DD_H)); break;
    case US_OPT_VIDEO: for (int i = 0; i < 3; i++) n = put(o, n, max, rect(OPT_BASE + 10 + i, DD_X, 198 + ROW_PITCH * i, DD_W, i < 2 ? ROW_PITCH : DD_H)); break;
    case US_OPT_CONTROLS: for (int i = 0; i < 4; i++) n = put(o, n, max, rect(OPT_BASE + 20 + i, DD_X, 172 + ROW_PITCH * i, DD_W, i < 3 ? ROW_PITCH : DD_H)); break;
    case US_SAVE: case US_LOAD:
        for (int i = 0; i < UI_SLOTS; i++) n = put(o, n, max, rect(SLOT_BASE + i, SAVE_COLX[i / 10], SAVE_ROWY[i % 10], 194, 20));
        break;
    case US_VEHLIST:
        for (int i = 0; i < 9; i++) n = put(o, n, max, rect(CELL_BASE + i, CELL_X[i % 3], CELL_Y[i / 3], 113, 95));
        break;
    case US_SLIDES: case US_VEHDATA:
        if (arrow_on(f, 0)) n = put(o, n, max, rect(B_ARROW_L, PX(.1f, .46875f, .05f, .0667f)));
        if (arrow_on(f, 1)) n = put(o, n, max, rect(B_ARROW_R, PX(.8484375f, .46875f, .05f, .0667f)));
        break;
    case US_SCORES: break;
    default: return 0;
    }
    for (int i = 0; i < NMAIN; i++) n = put(o, n, max, MAIN[i]);     /* the bar is clickable wherever it is drawn (SPEC-UI-096a) */
    icons(f, ic);
    for (int i = 0; i < 4; i++) if (ic[i] >= 0) n = put(o, n, max, rect(B_ICON + ic[i], SLOT_X[i], SLOT_Y[i], 80, 16));
    return n;
}

void ui_flow_init(UiFlow *f) { *f = (UiFlow){ .screen = US_INTRO, .card = -1, .rank = -1, .slot_sel = -1, .hover_cell = -1 }; }

int ui_flow_hover(UiFlow *f, int x, int y) {   /* 0x407f62..0x408057: also under the moving doors; never reset, so the same cell stays silent on a later visit */
    if (f->screen != US_VEHLIST && !(f->trans == TR_CLOSE && f->prev == US_VEHLIST)) return SND_NONE;
    for (int i = 0; i < 9; i++) {
        int cx = CELL_X[i % 3], cy = CELL_Y[i / 3];
        if (x < cx || x >= cx + 113 || y < cy || y >= cy + 95 || i == f->hover_cell) continue;
        f->hover_cell = i; return SND_LIST;
    }
    return SND_NONE;
}

static UiEvent ev(int act, int arg, int snd) { return (UiEvent){ act, arg, snd }; }
static int sub_screen(int s) { return s != US_MAIN && s != US_INTRO && s != US_TITLE && s != US_FINAL && s != US_PLAYING && s != US_LOADING; }

/* Enter a sub-screen from the main menu: doors slide open onto it. */
static void enter(UiFlow *f, int s) {
    f->screen = s; f->dd = 0; f->page = 0; f->sub_page = 0;
    f->trans = TR_OPEN; f->tt = 0;
}
/* Leave a sub-screen: doors slide shut over it, then the main menu is current. */
static void leave(UiFlow *f) {
    if (!sub_screen(f->screen)) { f->screen = US_MAIN; return; }
    f->prev = f->screen; f->screen = US_MAIN; f->dd = 0; f->rank = -1; f->trans = TR_CLOSE; f->tt = 0;
}
static UiEvent play(UiFlow *f, int level) {                /* doors open, frame retracts, then UA_START from the tick */
    f->start_level = level; f->dd = 0; f->trans = TR_PLAY; f->tt = 0;
    return ev(UA_NONE, 0, SND_NONE);
}
static int bar_dd(int id) { return id == B_FILE ? DD_FILE : id == B_OPTIONS ? DD_OPTIONS : id == B_HELP ? DD_HELP : 0; }
/* Light a main button (0x4013a0): a pull-down that was not the lit one starts to fade in from 0. */
static void light(UiFlow *f, int id) { if (f->sel != id) f->fade = FILE_FADE_SECS; f->sel = id; }
/* The main screen acts on its lit button as soon as nothing moves (0x401660..0x401806). */
static void arrive(UiFlow *f) {
    f->trans = TR_NONE; f->dd = bar_dd(f->sel);
    switch (f->sel) {
    case B_CREDITS: f->deck = DECK_CREDITS; enter(f, US_SLIDES); break;
    case B_WEAPONS: enter(f, f->open_cell ? US_VEHDATA : US_VEHLIST); f->open_cell = 0; break;
    case B_SCORES: enter(f, US_SCORES); break;
    case B_PLAY: play(f, f->start_level); break;
    case B_QUIT: f->trans = TR_QUIT; f->tt = 0; break;
    default: break;
    }
}
/* EXIT / CANCEL / SAVE: credits, vehicle list and score chart light FILE (0x4076cf, 0x4076e4, 0x4076f8), the others keep their button. */
static void exit_page(UiFlow *f) {
    if (f->screen == US_VEHLIST || f->screen == US_SCORES || (f->screen == US_SLIDES && f->deck == DECK_CREDITS)) light(f, B_FILE);
    leave(f);
}
static void after_title(UiFlow *f, int id) { f->sel = id; f->fade = FILE_FADE_SECS; f->screen = US_MAIN; f->trans = TR_IN; f->tt = 0; }

static void set_text(UiFlow *f, const char *s) {
    for (f->text_len = 0; s[f->text_len] && f->text_len < UI_NAME_MAX - 1; f->text_len++) f->text[f->text_len] = (char)toupper((unsigned char)s[f->text_len]);
    f->text[f->text_len] = 0;
}
static void backspace(UiFlow *f) { if (f->text_len) f->text[--f->text_len] = 0; strcpy(f->row, f->text); }

static UiEvent commit_score(UiFlow *f, UiConfig *c) {
    if (f->rank >= 0) { ui_name_set(c->name, f->text); ui_hs_insert(c, c->name, f->score); f->rank = -1; }
    c->progress = 1;   /* original also resets the level (0x42aa88 = 1) */
    return ev(UA_SCORES, 0, SND_CLICK);
}

static UiEvent press(UiFlow *f, UiConfig *c, int id) {
    if (id >= TITLE_BASE && id < TITLE_BASE + 5) {
        switch (id - TITLE_BASE) {
        case 0: after_title(f, B_CREDITS); break;
        case 1: f->prev = US_TITLE; f->screen = US_FINAL; f->tt = 0; break;
        case 2: after_title(f, B_HELP); break;
        case 3: f->trans = TR_TITLE_PLAY; f->tt = 0; f->start_level = c->progress; break;
        default: after_title(f, B_FILE);
        }
        return ev(UA_NONE, 0, SND_NONE);
    }
    if (id >= CELL_BASE) { f->vehicle = id - CELL_BASE; f->open_cell = 1; leave(f); return ev(UA_NONE, 0, SND_NONE); }   /* the doors close and open again on the data page (0x408001, 0x401766) */
    if (id >= SLOT_BASE) {
        int s = id - SLOT_BASE;
        f->slot_sel = s;
        strcpy(f->row, f->slots[s].used ? f->slots[s].name : ""); set_text(f, f->row);
        return ev(UA_NONE, 0, SND_NONE);                  /* the slot list makes no sound (0x408850) */
    }
    if (id >= OPT_BASE) {                                 /* audio rows 0..3, video 10..12, controls 20..23 */
        int k = id - OPT_BASE;
        if (k < 2) c->music = k == 0;
        else if (k < 4) c->fx = k == 2;
        else if (k >= 10 && k <= 12) c->resolution = k - 10;
        else if (k == 20 || k == 21) c->mouse_mode = k == 21;           /* normal / reverse: ini MouseMode = the game's pitch invert */
        else if (k == 22 || k == 23) c->mouse_invert = k == 22;         /* loose / tight: ini MouseInvert = the game's loose flag (SPEC-UI-023) */
        return ev(UA_SETTINGS, 0, SND_NONE);
    }
    if (id >= DD_BASE) {
        int m = (id - DD_BASE) / 10, r = (id - DD_BASE) % 10;
        f->dd = 0;
        if (m == DD_FILE) {
            switch (r) {
            case 0: enter(f, US_SAVE); break;
            case 1: enter(f, US_LOAD); break;
            case 2: return play(f, c->progress);
            case 3: c->progress = 1; return play(f, 1);
            default: f->trans = TR_QUIT; f->tt = 0;
            }
        } else if (m == DD_OPTIONS) { enter(f, r == 0 ? US_OPT_VIDEO : r == 1 ? US_OPT_AUDIO : US_OPT_CONTROLS); }
        else { f->deck = r == 0 ? DECK_CONTROLS : r == 1 ? DECK_OVERVIEW : DECK_INTERFACE; enter(f, US_SLIDES); }
        return ev(UA_NONE, 0, SND_NONE);
    }
    if (id >= B_ICON) {
        int ic = id - B_ICON; UiEvent e = ev(UA_NONE, 0, SND_CLICK);
        switch (ic) {
        case I_SAVE:
            if (f->screen == US_SAVE) {
                if (f->slot_sel >= 0) { ui_name_set(c->name, f->text); e = ev(UA_SAVE, f->slot_sel, SND_CLICK); }   /* without a slot the original writes a stray file; ours only leaves */
                set_text(f, ""); leave(f);   /* the field is cleared, the doors close (0x4075d6..0x407656) */
            } else if (f->screen == US_SCORES) {
                e = commit_score(f, c); exit_page(f);
            }
            break;
        case I_LOAD:
            if (f->slot_sel < 0 || !f->slots[f->slot_sel].used) { play(f, c->progress); break; }   /* nothing to load: the game starts all the same (0x407660) */
            c->progress = f->slots[f->slot_sel].level; c->resolution = f->slots[f->slot_sel].res;   /* a .sav carries level + width */
            play(f, c->progress); e = ev(UA_SETTINGS, 0, SND_CLICK); break;
        case I_MOUSE: case I_KEY: case I_JOY: f->sub_page = ic == I_MOUSE ? 0 : ic == I_KEY ? 1 : 2; break;
        case I_INTERFACE: f->sub_page = 0; break;
        case I_GAME: f->sub_page = 1; break;
        default: exit_page(f);                      /* CANCEL / EXIT; score edit is discarded */
        }
        return e;
    }
    if (id == B_ARROW_L || id == B_ARROW_R) {
        int d = id == B_ARROW_R ? 1 : -1;
        if (f->screen == US_VEHDATA) f->vehicle += d; else f->page += d;
        return ev(UA_NONE, 0, SND_CLICK);
    }
    if (id >= B_FILE && id <= B_SCORES) {
        /* 0x4018a5: the lit button is skipped by the hit loop; ours also lets a pull-down closed with Esc reopen */
        if (id == f->sel && (f->screen != US_MAIN || !bar_dd(id) || f->dd)) return ev(UA_NONE, 0, SND_NONE);
        light(f, id); f->start_level = c->progress;    /* 0x40193e: the clicked bar button becomes the lit one */
        if (f->screen != US_MAIN) leave(f);            /* 0x40194d: elsewhere the doors close first */
        else arrive(f);
        return ev(UA_NONE, 0, SND_MAIN);
    }
    return ev(UA_NONE, 0, SND_NONE);
}

UiEvent ui_flow_click(UiFlow *f, UiConfig *c, int x, int y) {
    if (f->screen == US_INTRO) { f->screen = US_TITLE; f->trans = TR_NONE; return ev(UA_NONE, 0, SND_NONE); }       /* click skips to the title buttons */
    if (f->trans != TR_NONE || f->screen == US_FINAL || f->screen == US_PLAYING || f->screen == US_LOADING) return ev(UA_NONE, 0, SND_NONE);   /* clicks blocked mid-animation */
    UiBtn b[128]; int n = ui_buttons(f, c, b, 128), hit = -1;
    for (int i = 0; i < n; i++) if (x >= b[i].x && x < b[i].x + b[i].w && y >= b[i].y && y < b[i].y + b[i].h) { hit = i; break; }  /* first match, like the original */
    if (hit < 0) return ev(UA_NONE, 0, SND_NONE);
    return press(f, c, b[hit].id);
}

UiEvent ui_flow_key(UiFlow *f, UiConfig *c, UiKey k) {
    if (f->screen == US_INTRO) { f->screen = US_TITLE; f->trans = TR_NONE; return ev(UA_NONE, 0, SND_NONE); }       /* original: Esc only; any key is a harmless extension */
    if (f->trans != TR_NONE || f->screen == US_FINAL || f->screen == US_LOADING) return ev(UA_NONE, 0, SND_NONE);
    switch (f->screen) {
    case US_MAIN: if (k == UK_ESC) { if (f->dd) f->dd = 0; else { f->trans = TR_QUIT; f->tt = 0; } } break;
    case US_SCORES:
        if (f->rank >= 0) {
            if (k == UK_ENTER) return commit_score(f, c);   /* MD-4A / SPEC-UI-108: commit in place, stay in US_SCORES view mode */
            if (k == UK_BACKSPACE) backspace(f);
        }
        if (k == UK_ESC) return press(f, c, B_ICON + I_EXIT);
        break;
    case US_SAVE:
        if (k == UK_ENTER) return press(f, c, B_ICON + I_SAVE);
        if (k == UK_BACKSPACE && f->slot_sel >= 0) backspace(f);
        if (k == UK_ESC) return press(f, c, B_ICON + I_CANCEL);
        break;
    case US_SLIDES:                                       /* arrow decks: keys step pages (extension) */
        if (f->deck == DECK_OVERVIEW || f->deck == DECK_CREDITS) {
            if (k == UK_LEFT && f->page > 0) { f->page--; return ev(UA_NONE, 0, SND_CLICK); }
            if ((k == UK_RIGHT || k == UK_ENTER) && f->page < ui_deck_len(f->deck) - 1) { f->page++; return ev(UA_NONE, 0, SND_CLICK); }
        }
        if (k == UK_ESC) return press(f, c, B_ICON + I_EXIT);
        break;
    case US_LOAD: case US_VEHLIST: case US_OPT_AUDIO: case US_OPT_VIDEO: case US_OPT_CONTROLS:
        if (k == UK_ESC) return press(f, c, B_ICON + I_EXIT);
        break;
    case US_VEHDATA:
        if (k == UK_LEFT && f->vehicle > 0) { f->vehicle--; return ev(UA_NONE, 0, SND_CLICK); }
        if ((k == UK_RIGHT || k == UK_ENTER) && f->vehicle < 8) { f->vehicle++; return ev(UA_NONE, 0, SND_CLICK); }
        if (k == UK_ESC) return press(f, c, B_ICON + I_EXIT);
        break;
    default: break;
    }
    return ev(UA_NONE, 0, SND_NONE);
}

void ui_flow_char(UiFlow *f, int ch) {
    int ok = (f->screen == US_SCORES && f->rank >= 0) || (f->screen == US_SAVE && f->slot_sel >= 0);
    if (ok && ch < 128 && (isalnum(ch) || ch == '.' || ch == ' ') && f->text_len < UI_NAME_MAX - 1) { f->text[f->text_len++] = (char)toupper(ch); f->text[f->text_len] = 0; strcpy(f->row, f->text); }   /* capitals only (0x41ade7) */
}

float ui_flow_frame(const UiFlow *f) {
    switch (f->screen) {
    case US_INTRO: case US_TITLE: case US_FINAL: case US_PLAYING: case US_LOADING: return 0;
    default: break;
    }
    if (f->trans == TR_IN) { float b = f->tt * FRAME_RATE; return b > .2f ? .2f : b; }
    if (f->trans == TR_PLAY || f->trans == TR_QUIT) { float b = .2f - (f->tt - .5f) * FRAME_RATE; return f->tt <= .5f ? .2f : b < 0 ? 0 : b; }
    if (f->trans == TR_TITLE_PLAY) return 0;
    return .2f;
}

float ui_flow_door(const UiFlow *f) {
    float d;
    switch (f->trans) {
    case TR_IN: { float t = f->tt + TR_IN_EPS - (TR_IN_FRAME_PASSES + 1) * PASS_SECS; int i = t < 0 ? -1 : (int)(t / PASS_SECS); return i < 0 ? 0 : i > 16 ? .5f : DOOR_EASE[i] > .5f ? .5f : DOOR_EASE[i]; }
    case TR_OPEN: d = .5f - f->tt * DOOR_RATE; return d < 0 ? 0 : d;
    case TR_CLOSE: d = f->tt * DOOR_RATE; return d > .5f ? .5f : d;
    case TR_PLAY: case TR_QUIT: d = .5f - f->tt * DOOR_RATE; return d < 0 ? 0 : d;
    default: return f->screen == US_MAIN ? .5f : 0;
    }
}
int ui_flow_in_game_ui(const UiFlow *f) { return ui_flow_frame(f) > 0; }
int ui_flow_music(const UiFlow *f) {
    if (f->screen == US_PLAYING || f->screen == US_LOADING) return -1;
    return f->seek ? 2 : 1;   /* MD-5A / SPEC-UI-050: Menu.xm plays from launch (0x401fbf..0x401fca); seeked only after a run (0x402351) */
}

UiEvent ui_flow_tick(UiFlow *f, float dt) {
    UiEvent none = ev(UA_NONE, 0, SND_NONE);
    if (f->screen == US_LOADING) return ev(UA_START, f->start_level, SND_NONE);   /* the card stays up during the blocking load: ui_flow_started ends it (SPEC-UI-097) */
    if (f->screen == US_INTRO) {
        f->tt += dt;
        if (f->card < 0) { if (f->tt >= BLANK_SECS) { f->card = 0; f->phase = 0; f->alpha = 0; f->t = 0; } return none; }
        if (f->phase == 0) { f->alpha += dt * FADE_RATE; if (f->alpha >= 255) { f->alpha = 255; f->phase = 1; f->t = 0; } }
        else if (f->phase == 1) { f->t += dt; if (f->t > HOLD[f->card]) f->phase = 2; }
        else { f->alpha -= dt * FADE_RATE; if (f->alpha < 0) { f->alpha = 0; f->phase = 0; if (++f->card >= 4) f->screen = US_TITLE; } }
        return none;
    }
    if (f->screen == US_FINAL) { f->tt += dt; return f->tt >= FINAL_SECS ? ev(UA_QUIT, 0, SND_NONE) : none; }
    /* the sheet alpha advances only on frames that draw the rows, with the frame time capped at 100 ms (0x40cc1c, SPEC-UI-095) */
    if (f->fade > 0 && f->screen == US_MAIN && f->trans == TR_NONE) f->fade -= dt > .1f ? .1f : dt;
    for (int i = 0; i < 2; i++) {      /* up only while idle and the arrow exists, else down (0x406450: [9c8]==0 and page test) */
        float a = f->arrow_a[i] + (f->trans == TR_NONE && arrow_on(f, i) ? 400.f : -400.f) * dt;
        f->arrow_a[i] = a < 0 ? 0 : a > ARROW_ALPHA_MAX ? ARROW_ALPHA_MAX : a;
    }
    if (f->trans == TR_NONE) return none;
    f->tt += dt > .1f ? .1f : dt;   /* frame time capped at 100 ms per pass (0x40cc1c, SPEC-UI-084b) */
    switch (f->trans) {
    case TR_IN:
        if (f->tt >= TR_IN_SECS) {
            arrive(f);
        }
        break;
    case TR_OPEN: if (f->tt >= .5f / DOOR_RATE) f->trans = TR_NONE; break;
    case TR_CLOSE:
        if (f->tt >= .5f / DOOR_RATE) {
            arrive(f);
        }
        break;
    case TR_PLAY: if (f->tt >= .5f / DOOR_RATE + .2f / FRAME_RATE) { f->trans = TR_NONE; f->screen = US_LOADING; } break;
    case TR_QUIT: if (f->tt >= .5f / DOOR_RATE + .2f / FRAME_RATE) { f->prev = US_MAIN; f->trans = TR_NONE; f->screen = US_FINAL; f->tt = 0; } break;
    case TR_TITLE_PLAY: if (f->tt >= TITLE_PLAY_SECS) { f->trans = TR_NONE; f->screen = US_LOADING; } break;
    }
    return none;
}

void ui_flow_started(UiFlow *f) { f->screen = US_PLAYING; }
void ui_flow_level_won(UiConfig *c, int level) { if (level + 1 > c->progress) c->progress = level + 1 > UI_LEVELS ? UI_LEVELS : level + 1; }

/* Back at the front-end after a run: the frame slides in again; a death (not an Esc quit) that beats the lowest score opens the score chart in edit mode. */
/* The level did not load: main screen with FILE lit, else a lit PLAY would ignore the next click. */
void ui_flow_abort(UiFlow *f) { f->screen = US_MAIN; light(f, B_FILE); arrive(f); }

void ui_flow_game_over(UiFlow *f, UiConfig *c, int level, int died) {
    f->score = level; f->rank = -1; f->trans = TR_NONE; f->dd = 0; f->seek = 1;
    int rank = died ? ui_hs_rank(c, level) : -1;
    after_title(f, rank >= 0 ? B_SCORES : B_FILE);   /* FILE pull-down open, rows fading in (SPEC-UI-088) */
    f->rank = rank; f->slot_sel = -1; set_text(f, "");   /* the original starts anew: no slot picked, the name row is empty (0x4099e0) */
}

int ui_main_bar(UiBtn out[8]) { memcpy(out, MAIN, sizeof MAIN); return NMAIN; }

const char *ui_sheet(const UiFlow *f, int *x, int *y) {
    static const char *const DD[4] = { 0, "TEXMENU/menu1 file", "TEXMENU/menu2 opciones", "TEXMENU/menu3 help" };
    *x = 189; *y = 112;                                   /* 0.2953, 0.2333 of the canvas, 256x256 (SPEC-UI-081) */
    switch (f->screen) {
    case US_MAIN: return f->dd ? DD[f->dd] : NULL;
    case US_OPT_AUDIO: return "TEXMENU/menuaudio";
    case US_OPT_VIDEO: return "TEXMENU/menu2video";
    case US_OPT_CONTROLS: return "TEXMENU/menucontrols";
    default: return NULL;
    }
}

void ui_page_tile(int i, float r[4]) {
    r[0] = 62.0f + 256 * (i & 1); r[1] = 48.0f + 256 * (i >> 1); r[2] = 256; r[3] = i < 2 ? 256 : 128;
}
