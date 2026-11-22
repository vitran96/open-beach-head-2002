/* Front-end data: settings, high scores, save slots (SPEC-UI-020..040). Plain C, no raylib. */
#ifndef OBH_UI_DATA_H
#define OBH_UI_DATA_H
#include <stddef.h>

#define UI_NAME_MAX 16        /* 15 chars + NUL */
#define UI_SLOTS 20
#define UI_HS 10
#define UI_LEVELS 99

typedef struct {
    int resolution, music, fx, mouse_mode, mouse_invert, texturas;   /* BH2002.ini [SETTINGS] */
    char name[UI_NAME_MAX];
    int progress;                                                    /* highest level reached, 1..99 */
    char hs_name[UI_HS][UI_NAME_MAX]; int hs_score[UI_HS];
} UiConfig;
typedef struct { int used, level; char name[UI_NAME_MAX]; } UiSlot;

void ui_config_default(UiConfig *c);
void ui_config_parse(UiConfig *c, const char *text);                 /* starts from defaults; clamps */
int  ui_config_format(const UiConfig *c, char *out, size_t n);       /* bytes written, <0 if too small */
int  ui_config_load(UiConfig *c, const char *path);                  /* missing file = defaults, returns 0 */
int  ui_config_save(const UiConfig *c, const char *path);            /* 0 ok */
int  ui_hs_rank(const UiConfig *c, int score);                       /* 0-based insert row, -1 if it does not qualify */
int  ui_hs_insert(UiConfig *c, const char *name, int score);         /* rank or -1 */
void ui_name_set(char *dst, const char *src);                        /* truncate to 15 printable chars */

int  ui_slot_path(const char *dir, int slot, char *out, size_t n);   /* slot 0..19 */
int  ui_slot_write(const char *dir, int slot, int level, const char *name);   /* 0 ok */
int  ui_slot_read(const char *dir, int slot, UiSlot *s);             /* 0 used, <0 empty/bad */
void ui_slots_scan(const char *dir, UiSlot out[UI_SLOTS]);
#endif
