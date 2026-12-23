/* Front-end flow state machine + recovered button geometry (SPEC-UI-010..090). Plain C, no raylib: drawing is in ui.c.
   Rectangles, timings and transitions come from static RE of bh2.ews (spec/re/menu-flow.md); canvas = 640x480. */
#ifndef OBH_UI_FLOW_H
#define OBH_UI_FLOW_H
#include "ui_data.h"

#define UI_W 640
#define UI_H 480
/* SPEC-UI-105: canvas rect {x,y,w,h} of page tile i (0..3): 256x256, 256x256, 256x128, 256x128 the half pixel is added where it is drawn (SPEC-UI-112) */
void ui_page_tile(int i, float r[4]);

typedef enum { US_INTRO, US_TITLE, US_MAIN, US_SAVE, US_LOAD, US_OPT_AUDIO, US_OPT_VIDEO, US_OPT_CONTROLS,
               US_SLIDES, US_VEHLIST, US_VEHDATA, US_SCORES, US_FINAL, US_PLAYING,
               US_LOADING /* one black frame with "LOADING" between the start request and the level load (SPEC-UI-097) */ } UiScreen;
typedef enum { UA_NONE, UA_START /* arg = level */, UA_QUIT, UA_SETTINGS /* config changed: apply + persist */,
               UA_SAVE /* arg = slot: caller writes it */, UA_SCORES /* table changed: persist */ } UiAct;
/* arg of UiEvent.snd = sonidos.dat entry (SPEC-UI-051): 0 sub-screen/arrow click, 2 main button click, 3 vehicle list hover */
enum { SND_NONE = -1, SND_CLICK = 0, SND_MAIN = 2, SND_LIST = 3 };
typedef struct { int act, arg, snd; } UiEvent;
typedef enum { UK_ESC, UK_ENTER, UK_LEFT, UK_RIGHT, UK_BACKSPACE, UK_OTHER } UiKey;

/* Button ids. Dropdown rows: DD_BASE + 10*menu + row. Slots: SLOT_BASE + i. Vehicle cells: CELL_BASE + i. Title: TITLE_BASE + i. */
enum { B_FILE = 1, B_OPTIONS, B_CREDITS, B_HELP, B_QUIT, B_PLAY, B_WEAPONS, B_SCORES,
       B_ARROW_L = 10, B_ARROW_R,
       B_ICON = 20,                       /* + UiIcon: the four corner icons of a sub-screen */
       DD_BASE = 100, OPT_BASE = 200, SLOT_BASE = 300, CELL_BASE = 400, TITLE_BASE = 500 };
enum { DD_NONE, DD_FILE, DD_OPTIONS, DD_HELP };
/* Icon labels in botones interior ALPHA.tga (3 per row, label text 80x15; hover row is 16 px lower) */
typedef enum { I_SAVE, I_LOAD, I_CANCEL, I_YES, I_NO, I_EXIT, I_JOY, I_KEY, I_MOUSE, I_SCHEMATIC, I_TESTIMONIALS, I_DATA,
               I_INTERFACE, I_GAME, I_COUNT } UiIcon;
enum { DECK_CONTROLS, DECK_OVERVIEW, DECK_INTERFACE, DECK_CREDITS, DECK_COUNT };
enum { TR_NONE, TR_IN /* title -> main: frame then doors close */, TR_OPEN /* doors open onto a sub-screen */,
       TR_CLOSE /* doors close, then main */, TR_PLAY /* doors open, frame retracts, game starts */,
       TR_QUIT /* same, then FINAL */, TR_TITLE_PLAY /* 0.5 s then game */ };

typedef struct { int id, x, y, w, h; int sx, sy, sw, sh; /* sw == 0: no sprite; hover art is at sy + 78 (main buttons) */ } UiBtn;
#define ARROW_ALPHA_MAX 150.0f               /* 0x406450: arrow alpha ramps 0..150 of 255 at 400/s (SPEC-UI-092) */
#define FILE_FADE_SECS 1.7f                  /* pull-down sheet alpha ramps 150/255 per second from 0 each time a pull-down opens (SPEC-UI-095, bh2.ews 0x4012a2) */
typedef struct {
    int screen, dd, deck, page;
    int card; float t, alpha; int phase;                    /* intro: card 0..3, phase 0 fade in / 1 hold / 2 fade out, t = hold timer; card == -1 initial 2.5 s blank */
    int trans, open_cell; /* open_cell: VEHDATA instead of VEHLIST next (menu+0x9e4) */ float tt, fade;  /* fade: seconds of pull-down sheet fade-in left (SPEC-UI-095) */              /* transition animation (blocks clicks, like the original's [9c8] flag) */
    int prev;                                               /* screen being left during TR_CLOSE */
    int slot_sel; char text[UI_NAME_MAX]; int text_len;     /* save slot / score name entry (0x42aaac) */
    char row[UI_NAME_MAX];                                  /* what the picked slot row shows (0x42aa8c): follows text, but keeps the name after SAVE */
    UiSlot slots[UI_SLOTS];                                 /* caller refreshes (ui_slots_scan) when entering SAVE/LOAD */
    int score, rank;                                        /* SCORES: pending score and its row (-1 = just viewing) */
    int hover_cell;                                         /* VEHLIST: last cell that played the hover sound, -1 none yet (bh2.ews 0x427a50) */
    int vehicle, tab;                                       /* VEHDATA: 0..8 list cell, tab 0 data 1 testimonials 2 schematic */
    int sub_page;                                           /* controls help (rat key joy) / interface help (interface gamescreen) */
    int start_level;
    float arrow_a[2];                                       /* page-arrow alpha 0..ARROW_ALPHA_MAX, prev/next (bh2.ews 0x406450 +0xa0c/+0xa10) */
    int sel;                                                /* selected main-bar button id (drawn with the lit art), last clicked (bh2.ews 0x4013a0, SPEC-UI-096) */
    int seek;                                               /* 1 after a run: Menu.xm was started seeked to (12,31) at Run entry (bh2.ews 0x402351) */
} UiFlow;

void ui_flow_init(UiFlow *f);
int  ui_buttons(const UiFlow *f, const UiConfig *c, UiBtn *out, int max);
UiEvent ui_flow_click(UiFlow *f, UiConfig *c, int x, int y);
UiEvent ui_flow_key(UiFlow *f, UiConfig *c, UiKey k);
void ui_flow_char(UiFlow *f, int ch);
int  ui_flow_hover(UiFlow *f, int x, int y);                /* sound of the mouse being at x, y this frame (SPEC-UI-051), SND_NONE = none */
UiEvent ui_flow_tick(UiFlow *f, float dt);                  /* advances intro / transitions; may return UA_START or UA_QUIT */
void ui_flow_started(UiFlow *f);                            /* the level is loaded: LOADING -> PLAYING */
void ui_flow_level_won(UiConfig *c, int level);             /* SPEC-UI-040 */
/* A run ended: level reached; died = BeachheadOut end state 0 (only a death offers a score, Esc quit does not). */
void ui_flow_abort(UiFlow *f);                             /* a level start failed: back to the main screen */
void ui_flow_game_over(UiFlow *f, UiConfig *c, int level, int died);
/* Frame/doors for drawing: frame b (0 off screen .. .2 at rest) and door offset d (0 open .. .5 closed). */
float ui_flow_frame(const UiFlow *f);
float ui_flow_door(const UiFlow *f);
int  ui_flow_in_game_ui(const UiFlow *f);                   /* 1 when the camo frame is on screen */
int  ui_flow_music(const UiFlow *f);                        /* -1 none, 0 preludio, 1 Menu.xm (0,0), 2 Menu.xm (12,31) */

int  ui_main_bar(UiBtn out[8]);                             /* the eight main-bar buttons (drawn on every screen with the frame, SPEC-UI-096) */
const char *ui_sheet(const UiFlow *f, int *x, int *y);      /* label sheet (256x256) under Fichas/, canvas origin; NULL if none */
extern const char *const UI_DECKS[DECK_COUNT][6];           /* NULL terminated page names "<dir>/<name>" (tiles NN appended) */
extern const char *const UI_VEH_PAGES[9];                    /* list cell -> data page name */
int ui_deck_len(int deck);
#endif
