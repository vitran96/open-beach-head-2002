/* Front-end data: settings, high scores, save slots (SPEC-UI-020..040). Plain C, no raylib. */
#ifndef OBH_UI_DATA_H
#define OBH_UI_DATA_H
#include <stddef.h>

#define UI_NAME_MAX 30        /* 29 chars + NUL: the original name fields are 30 bytes (.sav, ini rows) */
#define UI_SLOTS 20
#define UI_HS 10
#define UI_LEVELS 99

typedef struct {
    int resolution, music, fx, mouse_mode, mouse_invert, texturas;   /* BH2002.ini [SETTINGS] */
    int width, height, fullscreen, widescreen, render_pct;           /* SPEC-ENGINE-061/062/068: 0x0 = use the Resolution row; render_pct 50/75/100/150/200 */
    char name[UI_NAME_MAX];
    int soldier_speed, ground_min, flash_scale;                      /* [COMFORT] (SPEC-GAME-070..072), defaults 100 / 0 / 100 */
    int progress;                                                    /* highest level reached, 1..99 */
    char hs_name[UI_HS][UI_NAME_MAX]; int hs_score[UI_HS];
} UiConfig;
typedef struct { int used, level, res; char name[UI_NAME_MAX]; } UiSlot;   /* res = 0..2 from the saved width 640/800/1024 */

void ui_config_default(UiConfig *c);
void ui_config_parse(UiConfig *c, const char *text);                 /* starts from defaults; clamps */
int  ui_config_format(const UiConfig *c, char *out, size_t n);       /* bytes written, <0 if too small */
int  ui_config_load(UiConfig *c, const char *path);                  /* missing file = defaults, returns 0 */
int  ui_config_save(const UiConfig *c, const char *path);            /* 0 ok */
int  ui_hs_rank(const UiConfig *c, int score);                       /* 0-based insert row, -1 if it does not qualify */
int  ui_hs_insert(UiConfig *c, const char *name, int score);         /* rank or -1 */
void ui_name_set(char *dst, const char *src);                        /* truncate to 15 printable chars */

int  ui_slot_path(const char *dir, int slot, char *out, size_t n);   /* slot 0..19 */
int  ui_slot_write(const char *dir, int slot, const UiConfig *c, const char *name);   /* original 54-byte .sav (SPEC-UI-084); 0 ok */
int  ui_slot_read(const char *dir, int slot, UiSlot *s);             /* 0 used, <0 empty/bad */
void ui_slots_scan(const char *dir, UiSlot out[UI_SLOTS]);
#endif
