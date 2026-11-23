#include "ui_data.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int HS_DEF[UI_HS] = { 50, 30, 25, 20, 15, 13, 11, 9, 7, 5 };   /* shipped BH2002.ini */

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void ui_name_set(char *dst, const char *src) {
    int n = 0;
    for (; *src && n < UI_NAME_MAX - 1; src++) if (isprint((unsigned char)*src)) dst[n++] = *src;
    dst[n] = 0;
}

void ui_config_default(UiConfig *c) {
    *c = (UiConfig){ .resolution = 2, .music = 1, .fx = 1, .mouse_mode = 0, .mouse_invert = 1, .texturas = 0, .widescreen = 1, .render_pct = 100, .progress = 1, .soldier_speed = 100, .flash_scale = 100 };
    strcpy(c->name, "BEACH HEAD");
    for (int i = 0; i < UI_HS; i++) { strcpy(c->hs_name[i], "BEACH HEAD"); c->hs_score[i] = HS_DEF[i]; }
}

static void set_kv(UiConfig *c, const char *k, const char *v) {
    int n = atoi(v), i;
    if (!strcmp(k, "Resolution")) c->resolution = clampi(n, 0, 2);
    else if (!strcmp(k, "Music")) c->music = n != 0;
    else if (!strcmp(k, "Fx")) c->fx = n != 0;
    else if (!strcmp(k, "MouseMode")) c->mouse_mode = n != 0;
    else if (!strcmp(k, "MouseInvert")) c->mouse_invert = n != 0;
    else if (!strcmp(k, "Texturas")) c->texturas = n != 0;
    else if (!strcmp(k, "Width")) c->width = n >= 640 && n <= 7680 ? n : 0;
    else if (!strcmp(k, "Height")) c->height = n >= 480 && n <= 4320 ? n : 0;
    else if (!strcmp(k, "Fullscreen")) c->fullscreen = n != 0;
    else if (!strcmp(k, "Widescreen")) c->widescreen = n != 0;
    else if (!strcmp(k, "RenderScale")) { int p = (int)(atof(v) * 100 + 0.5); c->render_pct = p == 50 || p == 75 || p == 100 || p == 150 || p == 200 ? p : 100; }
    else if (!strcmp(k, "SoldierSpeed")) c->soldier_speed = clampi(n, 25, 100);
    else if (!strcmp(k, "GroundMinDist")) c->ground_min = clampi(n, 0, 5000);
    else if (!strcmp(k, "FlashScale")) c->flash_scale = clampi(n, 25, 100);
    else if (!strcmp(k, "Name")) ui_name_set(c->name, v);
    else if (!strcmp(k, "Level")) c->progress = clampi(n, 1, UI_LEVELS);
    else if (sscanf(k, "Name%d", &i) == 1 && i >= 1 && i <= UI_HS) ui_name_set(c->hs_name[i - 1], v);
    else if (sscanf(k, "Score%d", &i) == 1 && i >= 1 && i <= UI_HS) c->hs_score[i - 1] = clampi(n, 0, 999);
}

void ui_config_parse(UiConfig *c, const char *text) {
    ui_config_default(c);
    char line[128];
    while (*text) {
        size_t n = strcspn(text, "\r\n"); if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, text, n); line[n] = 0;
        text += strcspn(text, "\r\n"); text += strspn(text, "\r\n");
        char *eq = strchr(line, '=');
        if (eq && line[0] != '[' && line[0] != ';') { *eq = 0; set_kv(c, line, eq + 1); }
    }
}

int ui_config_format(const UiConfig *c, char *out, size_t n) {
    int w = snprintf(out, n, "[SETTINGS]\nResolution=%d\nMusic=%d\nFx=%d\nMouseMode=%d\nMouseInvert=%d\nTexturas=%d\n"
                     "Width=%d\nHeight=%d\nFullscreen=%d\nWidescreen=%d\nRenderScale=%g\n[PLAYER]\nName=%s\nLevel=%d\n[NAMESCORES]\n", c->resolution, c->music, c->fx, c->mouse_mode,
                     c->mouse_invert, c->texturas, c->width, c->height, c->fullscreen, c->widescreen, c->render_pct / 100.0, c->name, c->progress);
    for (int i = 0; i < UI_HS && w >= 0 && (size_t)w < n; i++) w += snprintf(out + w, n - w, "Name%02d=%s\n", i + 1, c->hs_name[i]);
    if (w >= 0 && (size_t)w < n) w += snprintf(out + w, n - w, "[SCORES]\n");
    for (int i = 0; i < UI_HS && w >= 0 && (size_t)w < n; i++) w += snprintf(out + w, n - w, "Score%02d=%d\n", i + 1, c->hs_score[i]);
    if (w >= 0 && (size_t)w < n && (c->soldier_speed != 100 || c->ground_min || c->flash_scale != 100))   /* only written when changed */
        w += snprintf(out + w, n - w, "[COMFORT]\nSoldierSpeed=%d\nGroundMinDist=%d\nFlashScale=%d\n", c->soldier_speed, c->ground_min, c->flash_scale);
    return w >= 0 && (size_t)w < n ? w : -1;
}

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    char *b = malloc(8192); size_t n = b ? fread(b, 1, 8191, f) : 0;
    fclose(f); if (b) b[n] = 0;
    return b;
}

int ui_config_load(UiConfig *c, const char *path) {
    char *t = slurp(path);
    ui_config_parse(c, t ? t : "");     /* missing/unreadable = defaults */
    free(t); return 0;
}

int ui_config_save(const UiConfig *c, const char *path) {
    char buf[2048]; int n = ui_config_format(c, buf, sizeof buf);
    if (n < 0) return -1;
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    int ok = fwrite(buf, 1, n, f) == (size_t)n;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}

int ui_hs_rank(const UiConfig *c, int score) {
    if (score <= c->hs_score[UI_HS - 1]) return -1;
    int r = 0; while (r < UI_HS && c->hs_score[r] >= score) r++;   /* ties rank after existing */
    return r;
}

int ui_hs_insert(UiConfig *c, const char *name, int score) {
    int r = ui_hs_rank(c, score); if (r < 0) return -1;
    for (int i = UI_HS - 1; i > r; i--) { c->hs_score[i] = c->hs_score[i - 1]; memcpy(c->hs_name[i], c->hs_name[i - 1], UI_NAME_MAX); }
    c->hs_score[r] = score; ui_name_set(c->hs_name[r], name);
    return r;
}

int ui_slot_path(const char *dir, int slot, char *out, size_t n) {
    if (slot < 0 || slot >= UI_SLOTS) return -1;
    return snprintf(out, n, "%s/%08d.sav", dir, slot + 1) < (int)n ? 0 : -1;
}

/* Original .sav (SPEC-UI-084): name[30], then level, width, MouseMode, MouseInvert as NUL-padded decimal text of 10, 10, 2, 2 bytes. */
#define SAV_LEN 54
static const int RES_W[3] = { 640, 800, 1024 };
static void put_num(char *dst, int width, int v) { char t[16]; snprintf(t, sizeof t, "%d", v); memset(dst, 0, width); memcpy(dst, t, strlen(t) < (size_t)width ? strlen(t) : (size_t)width - 1); }

int ui_slot_write(const char *dir, int slot, const UiConfig *c, const char *name) {
    char p[512]; if (ui_slot_path(dir, slot, p, sizeof p)) return -1;
    char rec[SAV_LEN]; memset(rec, 0, sizeof rec);
    char nm[UI_NAME_MAX]; ui_name_set(nm, name); memcpy(rec, nm, strlen(nm));
    put_num(rec + 30, 10, clampi(c->progress, 1, UI_LEVELS)); put_num(rec + 40, 10, RES_W[clampi(c->resolution, 0, 2)]);
    put_num(rec + 50, 2, c->mouse_mode != 0); put_num(rec + 52, 2, c->mouse_invert != 0);
    FILE *f = fopen(p, "wb"); if (!f) return -1;
    int ok = fwrite(rec, 1, sizeof rec, f) == sizeof rec;
    return (fclose(f) == 0 && ok) ? 0 : -1;
}

int ui_slot_read(const char *dir, int slot, UiSlot *s) {
    char p[512]; *s = (UiSlot){ 0 };
    if (ui_slot_path(dir, slot, p, sizeof p)) return -1;
    FILE *f = fopen(p, "rb"); if (!f) return -1;
    char rec[SAV_LEN + 1]; size_t n = fread(rec, 1, SAV_LEN, f); fclose(f);
    if (n < SAV_LEN) return -1;
    rec[SAV_LEN] = 0; rec[29] = rec[39] = rec[49] = 0;                  /* fields are NUL-terminated text */
    int lv = atoi(rec + 30), w = atoi(rec + 40);
    if (lv < 1 || lv > UI_LEVELS) return -1;
    s->used = 1; s->level = lv; s->res = w == 800 ? 1 : w == 1024 ? 2 : 0;
    ui_name_set(s->name, rec);
    return 0;
}

void ui_slots_scan(const char *dir, UiSlot out[UI_SLOTS]) { for (int i = 0; i < UI_SLOTS; i++) ui_slot_read(dir, i, &out[i]); }
