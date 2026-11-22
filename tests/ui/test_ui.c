/* Headless tests: config round trip, high scores, save slots, flow state machine (SPEC-UI-010..040). */
#include "ui_flow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../compat.h"
#include "../fuzz.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void click_id(UiFlow *f, UiConfig *c, int id, UiEvent *out) {
    UiBtn b[128]; int n = ui_buttons(f, c, b, 128);
    for (int i = 0; i < n; i++) if (b[i].id == id) { *out = ui_flow_click(f, c, b[i].x + b[i].w / 2, b[i].y + b[i].h / 2); return; }
    fprintf(stderr, "FAIL no button %d on screen %d\n", id, f->screen); fails++;
}

static void test_config(void) {
    UiConfig c, d; ui_config_default(&c);
    CHECK(c.progress == 1 && c.hs_score[0] == 50 && c.hs_score[9] == 5);
    c.resolution = 1; c.music = 0; c.mouse_mode = 1; c.progress = 17; strcpy(c.name, "ACE");
    CHECK(ui_hs_insert(&c, "ZED", 60) == 0 && ui_hs_insert(&c, "MID", 27) == 3 && ui_hs_insert(&c, "LOW", 5) == -1);
    char buf[2048]; CHECK(ui_config_format(&c, buf, sizeof buf) > 0);
    ui_config_parse(&d, buf);
    CHECK(d.resolution == 1 && !d.music && d.mouse_mode && d.progress == 17 && !strcmp(d.name, "ACE"));
    CHECK(!strcmp(d.hs_name[0], "ZED") && d.hs_score[0] == 60 && !strcmp(d.hs_name[3], "MID") && d.hs_score[3] == 27 && d.hs_score[9] == 9);
    ui_config_parse(&d, "[SETTINGS]\r\nResolution=9\r\nMusic=0\r\nbogus\r\nLevel=500\r\nScore01=-4\r\n");   /* clamps, CRLF, junk */
    CHECK(d.resolution == 2 && !d.music && d.progress == 99 && d.hs_score[0] == 0 && d.fx == 1);
    char path[256]; snprintf(path, sizeof path, "obh_ui_test_%d.ini", (int)getpid());
    CHECK(ui_config_save(&c, path) == 0 && ui_config_load(&d, path) == 0 && d.progress == 17); remove(path);
    CHECK(ui_config_load(&d, "/nonexistent/x.ini") == 0 && d.progress == 1);
}

/* garbage config/save text must never overflow or crash */
static void test_fuzz(void) {
    const char *seed = "[SETTINGS]\nResolution=1\nName=ACE\nLevel=17\nName01=ZED\nScore01=60\nName10=X\nScore99=1\n[SCORES]\n";
    size_t n = strlen(seed);
    for (int i = 0; i < 3000; i++) {
        unsigned char *b = fz_dup((const unsigned char *)seed, n + 1); b[n] = 0;
        if (i >= (int)n) fz_mutate(b, n); else b[i] = 0;   /* first n runs: every truncation */
        UiConfig c; ui_config_parse(&c, (char *)b);
        CHECK(c.progress >= 1 && c.progress <= UI_LEVELS && c.resolution >= 0 && c.resolution <= 2);
        free(b);
    }
    UiConfig c; char long_line[600]; memset(long_line, 'A', sizeof long_line - 1); long_line[sizeof long_line - 1] = 0;
    char big[700]; snprintf(big, sizeof big, "Name=%s\n%s=1\n", long_line, long_line); ui_config_parse(&c, big);
    CHECK(strlen(c.name) < UI_NAME_MAX);
}

static void test_highscore(void) {
    UiConfig c; ui_config_default(&c);
    CHECK(ui_hs_rank(&c, 5) == -1 && ui_hs_rank(&c, 6) == 9 && ui_hs_rank(&c, 100) == 0 && ui_hs_rank(&c, 50) == 1);   /* ties go below */
    ui_hs_insert(&c, "THIS NAME IS WAY TOO LONG", 12);
    CHECK(strlen(c.hs_name[6]) == 15 && c.hs_score[6] == 12 && c.hs_score[7] == 11 && c.hs_score[9] == 7);
    for (int i = 1; i < UI_HS; i++) CHECK(c.hs_score[i - 1] >= c.hs_score[i]);
}

static void test_slots(void) {
    char dir[64]; snprintf(dir, sizeof dir, "obh_ui_slots_%d", (int)getpid());
    CHECK(mkdir(dir, 0700) == 0);
    UiSlot s[UI_SLOTS]; ui_slots_scan(dir, s);
    CHECK(!s[0].used);
    CHECK(ui_slot_write(dir, 2, 41, "BOB") == 0);
    CHECK(ui_slot_write(dir, 20, 1, "x") < 0 && ui_slot_write("/nonexistent", 0, 1, "x") < 0);
    ui_slots_scan(dir, s);
    CHECK(s[2].used && s[2].level == 41 && !strcmp(s[2].name, "BOB") && !s[3].used);
    char p[128]; ui_slot_path(dir, 2, p, sizeof p); CHECK(strstr(p, "00000003.sav"));
    FILE *f = fopen(p, "wb"); fputs("garbage", f); fclose(f);          /* corrupt file = empty slot */
    CHECK(ui_slot_read(dir, 2, &s[2]) < 0 && !s[2].used);
    remove(p); rmdir(dir);
}

static void test_flow(void) {
    UiFlow f; UiConfig c; UiEvent e = { 0 }; ui_config_default(&c); ui_flow_init(&f);
    CHECK(f.screen == US_INTRO);
    ui_flow_tick(&f, 2.6f); CHECK(f.card == 1);
    ui_flow_click(&f, &c, 5, 5); ui_flow_tick(&f, 0.01f); CHECK(f.card == 2);
    ui_flow_key(&f, &c, UK_ENTER); ui_flow_tick(&f, 0.01f); ui_flow_key(&f, &c, UK_ENTER); ui_flow_tick(&f, 0.01f);
    CHECK(f.screen == US_MAIN);

    click_id(&f, &c, B_FILE, &e); CHECK(f.dd == DD_FILE);
    click_id(&f, &c, B_FILE, &e); CHECK(f.dd == 0);
    click_id(&f, &c, B_OPTIONS, &e); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS + 1, &e); CHECK(f.screen == US_OPT_AUDIO);
    click_id(&f, &c, OPT_BASE + 1, &e); CHECK(e.act == UA_SETTINGS && !c.music);
    click_id(&f, &c, OPT_BASE + 3, &e); CHECK(!c.fx);
    ui_flow_key(&f, &c, UK_ESC); CHECK(f.screen == US_MAIN);
    click_id(&f, &c, B_OPTIONS, &e); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS, &e); CHECK(f.screen == US_OPT_VIDEO);
    click_id(&f, &c, OPT_BASE + 10, &e); CHECK(c.resolution == 0); click_id(&f, &c, B_BACK, &e);
    click_id(&f, &c, B_OPTIONS, &e); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS + 2, &e); CHECK(f.screen == US_OPT_CONTROLS);
    click_id(&f, &c, OPT_BASE + 22, &e); CHECK(c.mouse_mode == 1); click_id(&f, &c, OPT_BASE + 21, &e); CHECK(c.mouse_invert == 1);
    click_id(&f, &c, OPT_BASE + 20, &e); CHECK(c.mouse_invert == 0); ui_flow_key(&f, &c, UK_ESC);

    click_id(&f, &c, B_CREDITS, &e); CHECK(f.screen == US_SLIDES && f.deck == DECK_CREDITS);
    for (int i = 0; i < 5; i++) ui_flow_key(&f, &c, UK_RIGHT);
    CHECK(f.screen == US_MAIN);
    click_id(&f, &c, B_WEAPONS, &e); ui_flow_key(&f, &c, UK_RIGHT); ui_flow_key(&f, &c, UK_LEFT); CHECK(f.page == 0 && f.deck == DECK_WEAPONS);
    ui_flow_key(&f, &c, UK_ESC); CHECK(f.screen == US_MAIN);

    c.progress = 3;                                           /* level select: only unlocked levels are buttons */
    click_id(&f, &c, B_PLAY, &e); CHECK(f.screen == US_LEVEL);
    UiBtn b[128]; int n = ui_buttons(&f, &c, b, 128), lv = 0;
    for (int i = 0; i < n; i++) lv += b[i].id >= LVL_BASE; CHECK(lv == 3);
    click_id(&f, &c, LVL_BASE + 2, &e); CHECK(e.act == UA_START && e.arg == 2 && f.screen == US_PLAYING);

    ui_flow_pause(&f); CHECK(f.screen == US_PAUSE);
    ui_flow_key(&f, &c, UK_ESC); CHECK(f.screen == US_PLAYING);
    ui_flow_pause(&f); click_id(&f, &c, B_QUIT_GAME, &e); CHECK(e.act == UA_QUIT_GAME && f.screen == US_MAIN);

    ui_flow_level_won(&c, 3); CHECK(c.progress == 4); ui_flow_level_won(&c, 1); CHECK(c.progress == 4);
    c.progress = 99; ui_flow_level_won(&c, 99); CHECK(c.progress == 99);

    click_id(&f, &c, B_FILE, &e); click_id(&f, &c, DD_BASE + 10 * DD_FILE + 3, &e);          /* new game resets */
    CHECK(e.act == UA_START && e.arg == 1 && c.progress == 1); c.progress = 9;
    ui_flow_game_over(&f, &c, 9, 0); CHECK(f.screen == US_NAME && f.score == 9);               /* 9 > lowest (5) */
    ui_flow_char(&f, 'x'); ui_flow_key(&f, &c, UK_BACKSPACE); ui_flow_key(&f, &c, UK_BACKSPACE); ui_flow_char(&f, 'Z');
    ui_flow_key(&f, &c, UK_ENTER); CHECK(f.screen == US_SCORES && f.rank == 8);
    CHECK(c.hs_score[8] == 9);
    ui_flow_key(&f, &c, UK_ESC); CHECK(f.screen == US_MAIN);
    ui_flow_game_over(&f, &c, 2, 0); CHECK(f.screen == US_MAIN);                                  /* does not qualify */
    ui_flow_game_over(&f, &c, 99, 1); CHECK(f.screen == US_END && f.score == 100);
    ui_flow_key(&f, &c, UK_ENTER); CHECK(f.screen == US_NAME); ui_flow_key(&f, &c, UK_ENTER); CHECK(f.screen == US_SCORES && f.rank == 0 && c.hs_score[0] == 100);

    f.screen = US_MAIN; ui_flow_key(&f, &c, UK_ESC); CHECK(f.screen == US_CONFIRM_QUIT);
    click_id(&f, &c, B_NO, &e); CHECK(f.screen == US_MAIN && e.act == UA_NONE);
    click_id(&f, &c, B_QUIT, &e); click_id(&f, &c, B_YES, &e); CHECK(e.act == UA_QUIT);

    f.screen = US_LOAD; memset(f.slots, 0, sizeof f.slots); f.slots[4] = (UiSlot){ 1, 12, "K" };    /* load/save */
    click_id(&f, &c, SLOT_BASE + 0, &e); CHECK(e.act == UA_NONE && f.screen == US_LOAD);
    click_id(&f, &c, SLOT_BASE + 4, &e); CHECK(e.act == UA_START && e.arg == 12 && c.progress == 12);
    f.screen = US_SAVE; f.slot_sel = -1; int tl = f.text_len; ui_flow_char(&f, 'q'); CHECK(f.text_len == tl);          /* text ignored without a slot */
    click_id(&f, &c, B_SAVE, &e); CHECK(e.act == UA_NONE && f.screen == US_SAVE);
    click_id(&f, &c, SLOT_BASE + 4, &e); CHECK(!strcmp(f.text, "K")); ui_flow_char(&f, '!');
    click_id(&f, &c, B_SAVE, &e); CHECK(e.act == UA_SAVE && e.arg == 4 && !strcmp(c.name, "K!") && f.screen == US_MAIN);
}

/* SPEC-UI-060: rectangles recovered from bh2.ews */
static void test_recovered_rects(void) {
    UiFlow f; UiConfig c; ui_flow_init(&f); ui_config_default(&c); f.screen = US_MAIN;
    UiBtn b[64]; int n = ui_buttons(&f, &c, b, 64);
    CHECK(n == 8);
    for (int i = 0; i < n; i++) CHECK(b[i].y == 6 || b[i].y == 448);
    UiEvent e = ui_flow_click(&f, &c, 140, 10); CHECK(f.dd == DD_FILE && e.snd == SND_CLICK);   /* File on the top bar */
    n = ui_buttons(&f, &c, b, 64); CHECK(n == 8 + 5);
    CHECK(b[8].x == 174 && b[8].y == 172 && b[8].w == 289 && b[9].y == 198);
    e = ui_flow_click(&f, &c, 300, 172 + 26 * 4 + 10); CHECK(f.screen == US_CONFIRM_QUIT);       /* row 4 = exit */
    ui_flow_init(&f); f.screen = US_MAIN; f.dd = DD_OPTIONS; n = ui_buttons(&f, &c, b, 64); CHECK(n == 8 + 3 && b[8].y == 198);
    ui_flow_click(&f, &c, 300, 198 + 26 + 27); CHECK(f.screen == US_OPT_AUDIO);                  /* overlap zone: the first row wins (original loop) */
}

int main(void) {
    test_recovered_rects();
    test_config(); test_fuzz(); test_highscore(); test_slots(); test_flow();
    puts(fails ? "ui: FAILED" : "ui: ok");
    return fails != 0;
}
