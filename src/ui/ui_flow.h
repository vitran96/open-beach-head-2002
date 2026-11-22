/* Front-end flow state machine + button geometry (SPEC-UI-010..033). Plain C, no raylib: drawing is in ui.c. */
#ifndef OBH_UI_FLOW_H
#define OBH_UI_FLOW_H
#include "ui_data.h"

#define UI_W 640
#define UI_H 480

typedef enum { US_INTRO, US_MAIN, US_LEVEL, US_SAVE, US_LOAD, US_OPT_AUDIO, US_OPT_VIDEO, US_OPT_CONTROLS,
               US_SLIDES, US_SCORES, US_NAME, US_CONFIRM_QUIT, US_END, US_PAUSE, US_PLAYING } UiScreen;
typedef enum { UA_NONE, UA_START /* arg = level */, UA_QUIT, UA_SETTINGS /* config changed: apply + persist */,
               UA_SAVE /* arg = slot: caller writes it */, UA_RESUME, UA_QUIT_GAME, UA_SCORES /* table changed: persist */ } UiAct;
typedef enum { SND_NONE, SND_CLICK, SND_BACK, SND_PLAY } UiSnd;
typedef struct { int act, arg, snd; } UiEvent;
typedef enum { UK_ESC, UK_ENTER, UK_LEFT, UK_RIGHT, UK_BACKSPACE, UK_OTHER } UiKey;

/* Button ids. Dropdown rows: DD_BASE + 10*menu + row. Slots/levels: SLOT_BASE + i, LVL_BASE + level. */
enum { B_FILE = 1, B_OPTIONS, B_CREDITS, B_HELP, B_QUIT, B_PLAY, B_WEAPONS, B_SCORES, B_BACK, B_YES, B_NO,
       B_SAVE, B_RESUME, B_QUIT_GAME, B_NAME_OK, B_NEXT,
       DD_BASE = 100, OPT_BASE = 200, SLOT_BASE = 300, LVL_BASE = 400 };
enum { DD_NONE, DD_FILE, DD_OPTIONS, DD_HELP };
enum { DECK_OVERVIEW, DECK_CONTROLS, DECK_INTERFACE, DECK_WEAPONS, DECK_CREDITS, DECK_COUNT };

typedef struct { int id, x, y, w, h; int sx, sy, sw, sh; /* sw == 0: no sprite from botones.tga; hover art is at sy + 78 */ } UiBtn;
typedef struct {
    int screen, dd, deck, page;
    int card; float t;                  /* intro */
    int slot_sel; char text[UI_NAME_MAX]; int text_len;   /* save/name entry */
    UiSlot slots[UI_SLOTS];             /* caller refreshes (ui_slots_scan) when entering SAVE/LOAD */
    int score, rank, back;              /* NAME: pending score, resulting rank; back = screen to return to */
} UiFlow;

void ui_flow_init(UiFlow *f);
int  ui_buttons(const UiFlow *f, const UiConfig *c, UiBtn *out, int max);
UiEvent ui_flow_click(UiFlow *f, UiConfig *c, int x, int y);
UiEvent ui_flow_key(UiFlow *f, UiConfig *c, UiKey k);
void ui_flow_char(UiFlow *f, int ch);
void ui_flow_tick(UiFlow *f, float dt);
void ui_flow_pause(UiFlow *f);
void ui_flow_level_won(UiConfig *c, int level);                       /* SPEC-UI-040 */
/* A run ended: level reached, completed = cleared level 99. Moves to NAME / END / MAIN. */
void ui_flow_game_over(UiFlow *f, UiConfig *c, int level, int completed);

const char *ui_sheet(const UiFlow *f, int *x, int *y);   /* NULL if the screen has no label sheet */
extern const char *const UI_DECKS[DECK_COUNT][14];   /* NULL terminated page names "<dir>/<name>" (tiles NN appended) */
int ui_deck_len(int deck);
#endif
