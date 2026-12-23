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
    /* [COMFORT] (SPEC-GAME-070..072): defaults off, not written at defaults, clamped, round trip */
    CHECK(d.soldier_speed == 100 && d.ground_min == 0 && d.flash_scale == 100 && !strstr(buf, "COMFORT"));
    ui_config_parse(&d, "[COMFORT]\nSoldierSpeed=10\nGroundMinDist=99999\nFlashScale=50\n");
    CHECK(d.soldier_speed == 25 && d.ground_min == 5000 && d.flash_scale == 50);
    CHECK(ui_config_format(&d, buf, sizeof buf) > 0); ui_config_parse(&c, buf);
    CHECK(c.soldier_speed == 25 && c.ground_min == 5000 && c.flash_scale == 50);
}

/* SPEC-ENGINE-061/062/068 keys: defaults, round trip, invalid values fall back */
static void test_display_keys(void) {
    UiConfig c, d; ui_config_default(&c);
    CHECK(c.width == 0 && c.height == 0 && !c.fullscreen && c.widescreen == 0 && c.render_pct == 100);
    c.width = 1366; c.height = 768; c.fullscreen = 1; c.widescreen = 0; c.render_pct = 50;
    char buf[2048]; CHECK(ui_config_format(&c, buf, sizeof buf) > 0); ui_config_parse(&d, buf);
    CHECK(d.width == 1366 && d.height == 768 && d.fullscreen && !d.widescreen && d.render_pct == 50);
    ui_config_parse(&d, "Width=100\nHeight=99999\nRenderScale=3\nWidescreen=0\n");
    CHECK(d.width == 0 && d.height == 0 && d.render_pct == 100 && !d.widescreen);
    ui_config_parse(&d, "RenderScale=0.75\n"); CHECK(d.render_pct == 75);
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
    CHECK(strlen(c.name) < UI_NAME_MAX);   /* 600-char name clipped to 29 */
}

static void test_highscore(void) {
    UiConfig c; ui_config_default(&c);
    CHECK(ui_hs_rank(&c, 5) == -1 && ui_hs_rank(&c, 6) == 9 && ui_hs_rank(&c, 100) == 0 && ui_hs_rank(&c, 50) == 1);   /* ties go below */
    ui_hs_insert(&c, "THIS NAME IS WAY TOO LONG", 12);
    CHECK(strlen(c.hs_name[6]) == 25 && c.hs_score[6] == 12 && c.hs_score[7] == 11 && c.hs_score[9] == 7);
    for (int i = 1; i < UI_HS; i++) CHECK(c.hs_score[i - 1] >= c.hs_score[i]);
}

/* SPEC-UI-109 a,b: score 0 (Esc) and <= lowest of an all-equal chart never enter; strictly beating enters */
static void test_highscore_strict(void) {
    UiConfig c; ui_config_default(&c);
    UiFlow f;
    for (int i = 0; i < UI_HS; i++) c.hs_score[i] = 0;
    ui_flow_init(&f); ui_flow_game_over(&f, &c, 0, 0);
    CHECK(f.rank == -1); while (f.trans != TR_NONE) ui_flow_tick(&f, .05f); CHECK(f.screen == US_MAIN);
    ui_flow_init(&f); ui_flow_game_over(&f, &c, 0, 1);
    CHECK(ui_hs_rank(&c, 0) == -1 && f.rank == -1); while (f.trans != TR_NONE) ui_flow_tick(&f, .05f); CHECK(f.screen == US_MAIN);

    for (int eq = 1; eq <= 2; eq++) {
        for (int i = 0; i < UI_HS; i++) c.hs_score[i] = eq;
        CHECK(ui_hs_rank(&c, 1) == -1);
        ui_flow_init(&f); ui_flow_game_over(&f, &c, 1, 1);
        CHECK(f.rank == -1); while (f.trans != TR_NONE) ui_flow_tick(&f, .05f); CHECK(f.screen == US_MAIN);
    }

    for (int i = 0; i < UI_HS; i++) c.hs_score[i] = 1;
    CHECK(ui_hs_rank(&c, 2) == 0);
    ui_flow_init(&f); ui_flow_game_over(&f, &c, 2, 1);
    CHECK(f.rank == 0); while (f.trans != TR_NONE) ui_flow_tick(&f, .05f); CHECK(f.screen == US_SCORES);
}

/* SPEC-UI-084: byte layout of the original .sav, built by hand */
static void test_slots(void) {
    char dir[64]; snprintf(dir, sizeof dir, "obh_ui_slots_%d", (int)getpid());
    CHECK(mkdir(dir, 0700) == 0);
    UiSlot s[UI_SLOTS]; ui_slots_scan(dir, s);
    CHECK(!s[0].used);
    UiConfig c; ui_config_default(&c); c.progress = 41; c.resolution = 1; c.mouse_mode = 1; c.mouse_invert = 0;
    CHECK(ui_slot_write(dir, 2, &c, "BOB") == 0);
    CHECK(ui_slot_write(dir, 20, &c, "x") < 0 && ui_slot_write("/nonexistent", 0, &c, "x") < 0);
    ui_slots_scan(dir, s);
    CHECK(s[2].used && s[2].level == 41 && s[2].res == 1 && !strcmp(s[2].name, "BOB") && !s[3].used);
    char p[128]; ui_slot_path(dir, 2, p, sizeof p); CHECK(strstr(p, "00000003.sav"));
    unsigned char rec[64]; FILE *f = fopen(p, "rb"); size_t n = fread(rec, 1, sizeof rec, f); fclose(f);
    CHECK(n == 54 && !memcmp(rec, "BOB", 4) && rec[3] == 0 && rec[29] == 0 && !strcmp((char *)rec + 30, "41") && !strcmp((char *)rec + 40, "800")
          && !strcmp((char *)rec + 50, "1") && !strcmp((char *)rec + 52, "0") && rec[33] == 0 && rec[49] == 0);   /* name[30] level[10] width[10] flag[2] flag[2] */
    unsigned char orig[54] = { 0 }; memcpy(orig, "ORIGINAL PLAYER ONE", 19); memcpy(orig + 30, "12", 2); memcpy(orig + 40, "1024", 4); orig[50] = '0'; orig[52] = '1';
    f = fopen(p, "wb"); fwrite(orig, 1, sizeof orig, f); fclose(f);     /* a file as the original menu writes it */
    CHECK(ui_slot_read(dir, 2, &s[2]) == 0 && s[2].level == 12 && s[2].res == 2 && !strcmp(s[2].name, "ORIGINAL PLAYER ONE"));
    f = fopen(p, "wb"); fputs("garbage", f); fclose(f);                  /* short / corrupt file = empty slot */
    CHECK(ui_slot_read(dir, 2, &s[2]) < 0 && !s[2].used);
    memcpy(orig + 30, "500", 3); f = fopen(p, "wb"); fwrite(orig, 1, sizeof orig, f); fclose(f);
    CHECK(ui_slot_read(dir, 2, &s[2]) < 0);                              /* level out of range */
    remove(p); rmdir(dir);
}

static void settle(UiFlow *f, UiConfig *c) { (void)c; for (int i = 0; i < 20; i++) ui_flow_tick(f, 0.1f); }
static UiEvent tick_until(UiFlow *f, int act) { UiEvent e = { 0 }; for (int i = 0; i < 400 && e.act != act; i++) e = ui_flow_tick(f, 0.05f); return e; }

/* SPEC-UI-081/083: intro order, hold times, skip */
static void test_intro(void) {
    UiFlow f; UiConfig c; ui_config_default(&c); ui_flow_init(&f);
    CHECK(f.screen == US_INTRO && f.card == -1);
    ui_flow_tick(&f, 2.4f); CHECK(f.card == -1); ui_flow_tick(&f, 0.2f); CHECK(f.card == 0);
    float t = 0; int last = 0, seen[4] = { 0 };
    while (f.screen == US_INTRO && t < 60) { ui_flow_tick(&f, 0.05f); t += 0.05f; if (f.card >= 0 && f.card < 4) seen[f.card] = 1; if (f.card != last) last = f.card; }
    CHECK(f.screen == US_TITLE && seen[0] && seen[1] && seen[2] && seen[3]);
    CHECK(t > 28 && t < 32);                                              /* 2.5 blank + 4 cards of (2.55 in + hold + 2.55 out) = ~31.9 s total */
    ui_flow_init(&f); ui_flow_click(&f, &c, 1, 1); CHECK(f.screen == US_TITLE);     /* click skips straight to the title buttons */
    ui_flow_init(&f); ui_flow_key(&f, &c, UK_ESC); CHECK(f.screen == US_TITLE);
}

/* The title screen's five buttons and where they lead (SPEC-UI-082) */
static void test_title(void) {
    UiFlow f; UiConfig c; UiEvent e; ui_config_default(&c); ui_flow_init(&f);
    CHECK(ui_flow_music(&f) == 1);
    f.screen = US_TITLE;
    CHECK(ui_flow_music(&f) == 1);
    UiBtn b[16]; int n = ui_buttons(&f, &c, b, 16); CHECK(n == 6 && b[3].id == TITLE_BASE + 3 && b[5].id == TITLE_BASE + 3 && b[5].w > 100);
    click_id(&f, &c, TITLE_BASE + 4, &e); CHECK(f.trans == TR_IN && f.sel == B_FILE && ui_flow_music(&f) == 1);   /* load game: no seek on a title event (0x402351 runs once at Run entry) */
    { int n = 0; while (f.trans == TR_IN && n < 100) { ui_flow_tick(&f, .0415f); n++; } CHECK(n == 24);   /* SPEC-UI-084b: 24 passes of 41 ms, about 0.98 s */
      UiFlow g; ui_flow_init(&g); g.screen = US_MAIN; g.trans = TR_IN;
      g.tt = .30f; CHECK(ui_flow_door(&g) == 0); g.tt = .33f; CHECK(ui_flow_door(&g) == .041f); g.tt = .538f; CHECK(ui_flow_door(&g) == .246f);   /* entry i is shown in pass 8+i */
      ui_flow_init(&g); g.screen = US_MAIN; g.trans = TR_IN; g.sel = B_FILE;   /* exact 41 ms passes: SPEC-UI-084b */
      for (int k = 1; k <= 24; k++) { ui_flow_tick(&g, .041f);
          if (k == 7) CHECK(ui_flow_door(&g) == 0); if (k == 8) CHECK(ui_flow_door(&g) == .041f);
          if (k == 24) CHECK(ui_flow_door(&g) == .5f && g.trans == TR_NONE); else CHECK(g.trans == TR_IN); }
      g.tt = 0; ui_flow_tick(&g, 5.f); CHECK(g.tt <= .1f); }   /* a hitch advances the transition by 100 ms only */
    settle(&f, &c); CHECK(f.screen == US_MAIN && f.dd == DD_FILE && f.trans == TR_NONE && ui_flow_music(&f) == 1);   /* main menu from the title: Menu.xm unseeked */
    ui_flow_init(&f); f.screen = US_TITLE; click_id(&f, &c, TITLE_BASE + 2, &e); CHECK(ui_flow_music(&f) == 1); settle(&f, &c); CHECK(f.dd == DD_HELP && f.sel == B_HELP);   /* HELP is the lit button */
    ui_flow_init(&f); f.screen = US_TITLE; click_id(&f, &c, TITLE_BASE, &e); settle(&f, &c); CHECK(f.screen == US_SLIDES && f.deck == DECK_CREDITS && f.sel == B_CREDITS);
    ui_flow_init(&f); f.screen = US_TITLE; click_id(&f, &c, TITLE_BASE + 0, &e); CHECK(ui_flow_music(&f) == 1); settle(&f, &c); CHECK(f.screen == US_SLIDES && f.deck == DECK_CREDITS);
    ui_flow_init(&f); f.screen = US_TITLE; click_id(&f, &c, TITLE_BASE + 1, &e); CHECK(f.screen == US_FINAL && ui_flow_music(&f) == 1);   /* title QUIT -> Menu.xm (0,0) */
    CHECK(ui_flow_tick(&f, 2.9f).act == UA_NONE && ui_flow_tick(&f, 0.2f).act == UA_QUIT);                  /* 'final' art for 3 s, then exit code 0 */
    ui_flow_init(&f); f.screen = US_TITLE; c.progress = 7;
    UiBtn *g = b; n = ui_buttons(&f, &c, b, 16); (void)g;
    e = ui_flow_click(&f, &c, 330, 300); CHECK(f.trans == TR_TITLE_PLAY && ui_flow_music(&f) == 1);           /* title PLAY -> unseeked Menu.xm */
    for (int i = 0; i < 4; i++) CHECK(ui_flow_tick(&f, 0.1f).act == UA_NONE); e = ui_flow_tick(&f, 0.11f); CHECK(e.act == UA_NONE && f.screen == US_LOADING && ui_flow_frame(&f) == 0);   /* SPEC-UI-097: the LOADING card is drawn for one frame first */
    e = ui_flow_tick(&f, 0.016f); CHECK(e.act == UA_START && e.arg == 7 && f.screen == US_LOADING && ui_flow_music(&f) == -1);   /* the card stays up while the caller loads (SPEC-UI-097) */
    ui_flow_started(&f); CHECK(f.screen == US_PLAYING);
    ui_flow_init(&f); f.screen = US_MAIN; click_id(&f, &c, B_QUIT, &e); CHECK(f.trans == TR_QUIT && ui_flow_music(&f) == 1);
    settle(&f, &c); CHECK(f.screen == US_FINAL && ui_flow_music(&f) == 1);                                    /* main QUIT without a prior run: unseeked */
    /* back from a run = launch without "intro": the one seek to (12,31) (bh2.ews 0x402351), kept until the front-end ends */
    ui_flow_init(&f); ui_flow_game_over(&f, &c, 2, 0); CHECK(ui_flow_music(&f) == 2);
    settle(&f, &c); CHECK(f.screen == US_MAIN && ui_flow_music(&f) == 2);
    click_id(&f, &c, B_QUIT, &e); settle(&f, &c); CHECK(f.screen == US_FINAL && ui_flow_music(&f) == 2);
}

/* SPEC-UI-096a: the main bar works on sub-screens (doors close, button lit, QUIT remembered); the lit button is ignored */
static void test_bar_click(void) {
    UiFlow f; UiConfig c; UiEvent e = { 0 }; UiBtn b[128]; ui_config_default(&c); ui_flow_init(&f); f.screen = US_MAIN; f.sel = B_FILE; f.dd = DD_FILE;
    click_id(&f, &c, B_WEAPONS, &e); settle(&f, &c); CHECK(f.screen == US_VEHLIST && f.sel == B_WEAPONS);
    int n = ui_buttons(&f, &c, b, 128), bar = 0; for (int i = 0; i < n; i++) bar += b[i].id >= B_FILE && b[i].id <= B_SCORES; CHECK(bar == 8);
    click_id(&f, &c, B_WEAPONS, &e); CHECK(e.snd == SND_NONE && f.trans == TR_NONE && f.screen == US_VEHLIST);       /* already lit: nothing */
    click_id(&f, &c, B_HELP, &e); CHECK(e.snd == SND_MAIN && f.trans == TR_CLOSE && f.sel == B_HELP);
    settle(&f, &c); CHECK(f.screen == US_MAIN && f.dd == DD_HELP && f.fade > 0 && f.trans == TR_NONE);                 /* the pull-down follows the lit button */
    click_id(&f, &c, B_SCORES, &e); settle(&f, &c); CHECK(f.screen == US_SCORES);
    click_id(&f, &c, B_CREDITS, &e); settle(&f, &c); CHECK(f.screen == US_SLIDES && f.deck == DECK_CREDITS && f.sel == B_CREDITS);    /* the doors close, then open on the credits (out/ref/menuback/bar-credits.png) */
    click_id(&f, &c, B_OPTIONS, &e); settle(&f, &c); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS + 1, &e); settle(&f, &c); CHECK(f.screen == US_OPT_AUDIO);
    click_id(&f, &c, B_QUIT, &e); CHECK(f.trans == TR_CLOSE); settle(&f, &c); CHECK(f.screen == US_FINAL);
}

/* Leaving a page: the main screen acts on the lit button (0x401660); credits, vehicle list and scores light FILE first (out/ref/menuback). */
static void test_leave(void) {
    UiFlow f; UiConfig c; UiEvent e = { 0 }; ui_config_default(&c); ui_flow_init(&f); f.screen = US_MAIN; f.sel = B_FILE; f.dd = DD_FILE;
    ui_flow_click(&f, &c, 320, 400); CHECK(f.dd == DD_FILE);                                     /* a click beside the rows does not close them */
    click_id(&f, &c, B_OPTIONS, &e); f.fade = 0; click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS, &e); settle(&f, &c);
    click_id(&f, &c, B_ICON + I_EXIT, &e); settle(&f, &c); CHECK(f.screen == US_MAIN && f.dd == DD_OPTIONS && f.sel == B_OPTIONS && f.fade <= 0);   /* open again, not faded in anew */
    static const int B[3] = { B_CREDITS, B_WEAPONS, B_SCORES };
    for (int i = 0; i < 3; i++) {
        click_id(&f, &c, B[i], &e); settle(&f, &c); CHECK(f.screen != US_MAIN && f.sel == B[i]);
        click_id(&f, &c, B_ICON + I_EXIT, &e); settle(&f, &c); CHECK(f.screen == US_MAIN && f.sel == B_FILE && f.dd == DD_FILE && f.fade > 0);
    }
    click_id(&f, &c, B_WEAPONS, &e); settle(&f, &c); click_id(&f, &c, CELL_BASE + 4, &e); CHECK(f.trans == TR_CLOSE);
    settle(&f, &c); CHECK(f.screen == US_VEHDATA && f.vehicle == 4);
    click_id(&f, &c, B_ICON + I_EXIT, &e); settle(&f, &c); CHECK(f.screen == US_VEHLIST && f.sel == B_WEAPONS);
    c.progress = 6; click_id(&f, &c, B_PLAY, &e); e = tick_until(&f, UA_START); CHECK(e.arg == 6);   /* PLAY from a page */
    ui_flow_abort(&f); CHECK(f.screen == US_MAIN && f.dd == DD_FILE);                            /* no level: PLAY can be clicked again */
    click_id(&f, &c, B_PLAY, &e); CHECK(f.trans == TR_PLAY);
}


static void test_flow(void) {
    UiFlow f; UiConfig c; UiEvent e = { 0 }; ui_config_default(&c); ui_flow_init(&f); f.screen = US_MAIN;
    CHECK(ui_flow_door(&f) == .5f && ui_flow_frame(&f) == .2f);
    click_id(&f, &c, B_FILE, &e); CHECK(f.dd == DD_FILE && e.snd == SND_MAIN && f.fade == FILE_FADE_SECS);   /* every opening restarts the ramp */
    click_id(&f, &c, B_FILE, &e); CHECK(f.dd == DD_FILE && e.snd == SND_NONE);   /* the lit button is skipped by the hit loop (0x4018a5) */
    /* options: rows -> pages, transitions block input, doors open then close */
    click_id(&f, &c, B_OPTIONS, &e); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS + 1, &e); CHECK(f.screen == US_OPT_AUDIO && f.trans == TR_OPEN);
    CHECK(ui_flow_door(&f) == .5f); ui_flow_tick(&f, .1f); ui_flow_tick(&f, .1f); ui_flow_tick(&f, .05f); CHECK(ui_flow_door(&f) > .24f && ui_flow_door(&f) < .26f);
    UiBtn b[128]; int n = ui_buttons(&f, &c, b, 128), icons = 0, rows = 0;
    for (int i = 0; i < n; i++) { icons += b[i].id >= B_ICON && b[i].id < B_ICON + I_COUNT; rows += b[i].id >= OPT_BASE && b[i].id < SLOT_BASE; }
    CHECK(icons == 1 && rows == 4);                                                                           /* EXIT in the bottom-right slot + 4 rows */
    ui_flow_click(&f, &c, b[0].x + 5, b[0].y + 5); CHECK(c.music == 1);                                       /* ignored while the doors move */
    settle(&f, &c); CHECK(ui_flow_door(&f) == 0);
    click_id(&f, &c, OPT_BASE + 1, &e); CHECK(e.act == UA_SETTINGS && !c.music && e.snd == SND_NONE);
    click_id(&f, &c, OPT_BASE + 3, &e); CHECK(!c.fx);
    click_id(&f, &c, B_ICON + I_EXIT, &e); CHECK(f.screen == US_MAIN && f.trans == TR_CLOSE && ui_flow_door(&f) == 0); settle(&f, &c); CHECK(ui_flow_door(&f) == .5f);
    click_id(&f, &c, B_OPTIONS, &e); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS, &e); CHECK(f.screen == US_OPT_VIDEO); settle(&f, &c);
    n = ui_buttons(&f, &c, b, 128); CHECK(b[0].y == 198 && b[1].y == 224 && b[2].y == 250);
    click_id(&f, &c, OPT_BASE + 10, &e); CHECK(c.resolution == 0); ui_flow_key(&f, &c, UK_ESC); settle(&f, &c);
    click_id(&f, &c, B_OPTIONS, &e); click_id(&f, &c, DD_BASE + 10 * DD_OPTIONS + 2, &e); CHECK(f.screen == US_OPT_CONTROLS); settle(&f, &c);
    click_id(&f, &c, OPT_BASE + 21, &e); CHECK(c.mouse_mode == 1);        /* reverse = ini MouseMode = BeachheadIn 4th int (game pitch invert) */
    click_id(&f, &c, OPT_BASE + 22, &e); CHECK(c.mouse_invert == 1);      /* loose = ini MouseInvert = BeachheadIn 3rd int (game loose flag) */
    click_id(&f, &c, OPT_BASE + 23, &e); CHECK(c.mouse_invert == 0); click_id(&f, &c, OPT_BASE + 20, &e); CHECK(c.mouse_mode == 0);
    ui_flow_key(&f, &c, UK_ESC); settle(&f, &c);

    /* help decks: controls icons, overview arrows, interface icons */
    click_id(&f, &c, B_HELP, &e); click_id(&f, &c, DD_BASE + 10 * DD_HELP, &e); settle(&f, &c); CHECK(f.screen == US_SLIDES && f.deck == DECK_CONTROLS && f.sub_page == 0);
    click_id(&f, &c, B_ICON + I_JOY, &e); CHECK(f.sub_page == 2); click_id(&f, &c, B_ICON + I_KEY, &e); CHECK(f.sub_page == 1);
    click_id(&f, &c, B_ICON + I_EXIT, &e); settle(&f, &c);
    click_id(&f, &c, B_HELP, &e); click_id(&f, &c, DD_BASE + 10 * DD_HELP + 1, &e); settle(&f, &c); CHECK(f.deck == DECK_OVERVIEW && ui_deck_len(DECK_OVERVIEW) == 5);
    CHECK(f.arrow_a[0] == 0 && f.arrow_a[1] == ARROW_ALPHA_MAX);                                                         /* prev absent on page 0, next capped at 150 of 255 (0x406450) */
    click_id(&f, &c, B_ARROW_R, &e); ui_flow_tick(&f, .1f); CHECK(f.arrow_a[0] == 40.f); click_id(&f, &c, B_ARROW_L, &e);   /* a new arrow ramps at 400/s */
    n = ui_buttons(&f, &c, b, 128); int arrows = 0; for (int i = 0; i < n; i++) arrows += b[i].id == B_ARROW_L || b[i].id == B_ARROW_R; CHECK(arrows == 1);   /* no prev on page 0 */
    for (int i = 0; i < 4; i++) click_id(&f, &c, B_ARROW_R, &e); CHECK(f.page == 4);
    n = ui_buttons(&f, &c, b, 128); arrows = 0; for (int i = 0; i < n; i++) arrows += b[i].id == B_ARROW_L || b[i].id == B_ARROW_R; CHECK(arrows == 1);  /* no next on the last */
    ui_flow_key(&f, &c, UK_ESC); settle(&f, &c);
    click_id(&f, &c, B_HELP, &e); click_id(&f, &c, DD_BASE + 10 * DD_HELP + 2, &e); settle(&f, &c); CHECK(f.deck == DECK_INTERFACE);
    click_id(&f, &c, B_ICON + I_GAME, &e); CHECK(f.sub_page == 1); ui_flow_key(&f, &c, UK_ESC); settle(&f, &c);
    click_id(&f, &c, B_CREDITS, &e); CHECK(e.snd == SND_MAIN && f.deck == DECK_CREDITS); settle(&f, &c);
    for (int i = 0; i < 4; i++) ui_flow_key(&f, &c, UK_RIGHT);
    CHECK(f.page == 4); ui_flow_key(&f, &c, UK_RIGHT); CHECK(f.page == 4); ui_flow_key(&f, &c, UK_ESC); settle(&f, &c);

    /* weapons chart: list cells -> data page */
    CHECK(ui_flow_hover(&f, 197, 134) == SND_NONE);            /* other screens: silent (SPEC-UI-051) */
    click_id(&f, &c, B_WEAPONS, &e); CHECK(f.screen == US_VEHLIST); settle(&f, &c);
    CHECK(ui_flow_hover(&f, 197, 134) == SND_LIST && ui_flow_hover(&f, 198, 135) == SND_NONE);   /* once per cell change */
    CHECK(ui_flow_hover(&f, 320, 134) == SND_LIST && ui_flow_hover(&f, 256, 134) == SND_NONE);   /* the gap between cells: silent, keeps the cell */
    CHECK(ui_flow_hover(&f, 320, 134) == SND_NONE && ui_flow_hover(&f, 197, 134) == SND_LIST);
    n = ui_buttons(&f, &c, b, 128); int cells = 0; for (int i = 0; i < n; i++) cells += b[i].id >= CELL_BASE;
    CHECK(cells == 9 && b[0].x == 141 && b[0].y == 87 && b[0].w == 113 && b[0].h == 95 && b[4].x == 264 && b[4].y == 192);
    click_id(&f, &c, CELL_BASE + 5, &e); settle(&f, &c); CHECK(f.screen == US_VEHDATA && f.vehicle == 5 && !strcmp(UI_VEH_PAGES[3], "data/MBT70"));
    /* US_VEHDATA arrows: PREV (64,225,32,32) and NEXT (543,225,32,32) step 0..8, absent at ends (SPEC-UI-092, SPEC-UI-109d) */
    for (int i = 5; i < 8; i++) {
        e = ui_flow_click(&f, &c, 559, 241); CHECK(e.snd == SND_CLICK && f.vehicle == i + 1);
    }
    n = ui_buttons(&f, &c, b, 128); arrows = 0;
    for (int i = 0; i < n; i++) if (b[i].id == B_ARROW_L || b[i].id == B_ARROW_R) { CHECK(b[i].id == B_ARROW_L && b[i].x == 64 && b[i].y == 225 && b[i].w == 32 && b[i].h == 32); arrows++; }
    CHECK(arrows == 1);                                                                                                  /* cell 8: no NEXT */
    e = ui_flow_click(&f, &c, 559, 241); CHECK(e.snd == SND_NONE && f.vehicle == 8);
    e = ui_flow_key(&f, &c, UK_RIGHT); CHECK(e.snd == SND_NONE && f.vehicle == 8);
    for (int i = 8; i > 0; i--) {
        e = ui_flow_click(&f, &c, 80, 241); CHECK(e.snd == SND_CLICK && f.vehicle == i - 1);
    }
    n = ui_buttons(&f, &c, b, 128); arrows = 0;
    for (int i = 0; i < n; i++) if (b[i].id == B_ARROW_L || b[i].id == B_ARROW_R) { CHECK(b[i].id == B_ARROW_R && b[i].x == 543 && b[i].y == 225 && b[i].w == 32 && b[i].h == 32); arrows++; }
    CHECK(arrows == 1);                                                                                                  /* cell 0: no PREV */
    e = ui_flow_click(&f, &c, 80, 241); CHECK(e.snd == SND_NONE && f.vehicle == 0);
    e = ui_flow_key(&f, &c, UK_LEFT); CHECK(e.snd == SND_NONE && f.vehicle == 0);
    e = ui_flow_key(&f, &c, UK_RIGHT); CHECK(e.snd == SND_CLICK && f.vehicle == 1);
    f.arrow_a[0] = f.arrow_a[1] = 0; ui_flow_tick(&f, .1f); CHECK(f.arrow_a[0] == 40.f && f.arrow_a[1] == 40.f);
    ui_flow_key(&f, &c, UK_ESC); settle(&f, &c); CHECK(f.screen == US_VEHLIST); ui_flow_key(&f, &c, UK_ESC); settle(&f, &c); CHECK(f.screen == US_MAIN);

    /* PLAY: doors open, frame retracts, then UA_START at the saved level; no level grid in the original */
    c.progress = 3; click_id(&f, &c, B_PLAY, &e); CHECK(e.snd == SND_MAIN && f.trans == TR_PLAY && ui_flow_frame(&f) == .2f);
    ui_flow_click(&f, &c, 300, 460); CHECK(f.trans == TR_PLAY);
    e = tick_until(&f, UA_START); CHECK(e.act == UA_START && e.arg == 3 && f.screen == US_LOADING); ui_flow_started(&f);

    ui_flow_game_over(&f, &c, 9, 0); while (f.trans != TR_NONE) ui_flow_tick(&f, .01f);
    CHECK(f.screen == US_MAIN && f.rank == -1 && f.dd == DD_FILE && f.fade > 0);   /* Esc quit: never a score, FILE open, text fading in */
    for (int i = 0; i < 100; i++) ui_flow_tick(&f, .01f); CHECK(f.fade > 0 && f.dd == DD_FILE);   /* the ramp lasts 255/150 = 1.7 s (SPEC-UI-095) */
    for (int i = 0; i < 100; i++) ui_flow_tick(&f, .01f); CHECK(f.fade <= 0 && f.dd == DD_FILE);
    f.fade = FILE_FADE_SECS; ui_flow_tick(&f, 5.f); CHECK(f.fade > FILE_FADE_SECS - .11f);   /* a 5 s hitch advances the ramp by one 100 ms frame only (0x40cc1c) */

    ui_flow_level_won(&c, 3); CHECK(c.progress == 4); ui_flow_level_won(&c, 1); CHECK(c.progress == 4);
    c.progress = 99; ui_flow_level_won(&c, 99); CHECK(c.progress == 99);

    click_id(&f, &c, DD_BASE + 10 * DD_FILE + 3, &e);          /* FILE is already open after the run: new game resets, then starts */
    CHECK(f.trans == TR_PLAY && c.progress == 1); e = tick_until(&f, UA_START); CHECK(e.arg == 1); c.progress = 9;

    /* death with a qualifying score: frame slides in, the score chart opens in edit mode; name typed in the row; SAVE commits and resets the level */
    ui_flow_game_over(&f, &c, 9, 1); CHECK(f.screen == US_MAIN && f.trans == TR_IN && f.score == 9 && f.rank == 8);   /* 9 > lowest (5) */
    CHECK(ui_flow_frame(&f) == 0); ui_flow_tick(&f, .1f); CHECK(ui_flow_frame(&f) > 0 && ui_flow_door(&f) == 0);
    settle(&f, &c); CHECK(f.screen == US_SCORES && f.rank == 8);
    CHECK(!f.text[0]); ui_flow_key(&f, &c, UK_BACKSPACE); ui_flow_char(&f, 'x'); ui_flow_key(&f, &c, UK_BACKSPACE); ui_flow_char(&f, 'a'); ui_flow_char(&f, 'Z');   /* empty row, capitals only */
    e = ui_flow_key(&f, &c, UK_ENTER); CHECK(e.act == UA_SCORES && f.screen == US_SCORES && f.trans == TR_NONE && f.rank == -1 && c.hs_score[8] == 9 && !strcmp(c.hs_name[8], "AZ") && c.progress == 1);   /* MD-4A: ENTER commits in place */
    click_id(&f, &c, B_ICON + I_SAVE, &e); CHECK(e.act == UA_SCORES && c.progress == 1);
    settle(&f, &c); CHECK(f.screen == US_MAIN);
    ui_flow_game_over(&f, &c, 2, 1); settle(&f, &c); CHECK(f.screen == US_MAIN);                           /* does not qualify */
    ui_flow_game_over(&f, &c, 9, 1); settle(&f, &c); CHECK(f.screen == US_SCORES);                         /* 9 ties the table's 9: ranks after it */
    click_id(&f, &c, B_ICON + I_EXIT, &e); settle(&f, &c); CHECK(f.screen == US_MAIN && c.hs_score[9] == 7);  /* EXIT discards the edit */
    click_id(&f, &c, B_SCORES, &e); settle(&f, &c); CHECK(f.screen == US_SCORES && f.rank == -1);
    n = ui_buttons(&f, &c, b, 128); icons = 0; for (int i = 0; i < n; i++) icons += b[i].id >= B_ICON && b[i].id < B_ICON + I_COUNT; CHECK(icons == 2);   /* view mode: SAVE (bottom-left) + EXIT, like the original (0x40376a) */
    c.progress = 12; click_id(&f, &c, B_ICON + I_SAVE, &e); CHECK(e.act == UA_SCORES && c.progress == 1);   /* view-mode SAVE resets the level too (0x4075fd) */
    settle(&f, &c); CHECK(f.screen == US_MAIN);
    click_id(&f, &c, B_SCORES, &e); settle(&f, &c); ui_flow_key(&f, &c, UK_ESC); settle(&f, &c);

    /* quit: doors, frame, 'final' for 3 s, then UA_QUIT (no confirmation dialog in the original) */
    click_id(&f, &c, B_QUIT, &e); CHECK(f.trans == TR_QUIT); e = tick_until(&f, UA_NONE); for (int i = 0; i < 40 && f.screen != US_FINAL; i++) ui_flow_tick(&f, .05f);
    CHECK(f.screen == US_FINAL); e = tick_until(&f, UA_QUIT); CHECK(e.act == UA_QUIT);

    /* save / load */
    ui_flow_init(&f); f.screen = US_LOAD; memset(f.slots, 0, sizeof f.slots); f.slots[4] = (UiSlot){ 1, 12, 2, "K" };
    click_id(&f, &c, SLOT_BASE + 0, &e); CHECK(f.slot_sel == 0);
    click_id(&f, &c, B_ICON + I_LOAD, &e); CHECK(e.act == UA_NONE && f.trans == TR_PLAY && f.start_level == c.progress);   /* empty slot: the game starts all the same (out/ref/menuback/load-empty.png) */
    f.trans = TR_NONE;
    click_id(&f, &c, SLOT_BASE + 4, &e); click_id(&f, &c, B_ICON + I_LOAD, &e);
    CHECK(e.act == UA_SETTINGS && c.progress == 12 && c.resolution == 2 && f.trans == TR_PLAY);
    e = tick_until(&f, UA_START); CHECK(e.arg == 12);
    ui_flow_init(&f); f.screen = US_SAVE; f.slot_sel = -1; int tl = f.text_len; ui_flow_char(&f, 'q'); CHECK(f.text_len == tl);   /* text ignored without a slot */
    click_id(&f, &c, B_ICON + I_SAVE, &e); CHECK(e.act == UA_NONE && f.trans == TR_CLOSE);   /* no slot: leaves without writing */
    f.screen = US_SAVE; f.trans = TR_NONE;
    f.slots[4] = (UiSlot){ 1, 3, 0, "K" }; click_id(&f, &c, SLOT_BASE + 4, &e); CHECK(!strcmp(f.text, "K") && !strcmp(f.row, "K")); ui_flow_char(&f, '!'); ui_flow_char(&f, 0x1EA1); ui_flow_char(&f, '.');   /* letters, digits, '.' and space only */
    click_id(&f, &c, B_ICON + I_SAVE, &e); CHECK(e.act == UA_SAVE && e.arg == 4 && !strcmp(c.name, "K.") && f.trans == TR_CLOSE);
    CHECK(!f.text[0] && !strcmp(f.row, "K.") && f.slot_sel == 4);   /* leaves the page; the field is cleared, the row keeps the name, the slot stays picked */
}

/* SPEC-UI-060/070..073: rectangles recovered from bh2.ews */
static void test_recovered_rects(void) {
    UiFlow f; UiConfig c; ui_flow_init(&f); ui_config_default(&c); f.screen = US_MAIN;
    UiBtn b[64]; int n = ui_buttons(&f, &c, b, 64);
    CHECK(n == 8);
    for (int i = 0; i < n; i++) CHECK(b[i].y == 6 || b[i].y == 448);
    UiEvent e = ui_flow_click(&f, &c, 140, 10); CHECK(f.dd == DD_FILE && e.snd == SND_MAIN);   /* File on the top bar */
    n = ui_buttons(&f, &c, b, 64); CHECK(n == 8 + 5);
    CHECK(b[8].x == 174 && b[8].y == 172 && b[8].w == 289 && b[9].y == 198);
    e = ui_flow_click(&f, &c, 300, 172 + 26 * 4 + 10); CHECK(f.trans == TR_QUIT);                 /* row 4 = exit */
    ui_flow_init(&f); f.screen = US_MAIN; f.dd = DD_OPTIONS; n = ui_buttons(&f, &c, b, 64); CHECK(n == 8 + 3 && b[8].y == 198);
    ui_flow_click(&f, &c, 300, 198 + 26 + 27); CHECK(f.screen == US_OPT_AUDIO);                  /* overlap zone: the first row wins (original loop) */
    int x, y; ui_flow_init(&f); f.screen = US_MAIN; f.dd = DD_HELP; CHECK(ui_sheet(&f, &x, &y) && x == 189 && y == 112);
    /* corner icons: 80x16 label boxes at the four slots */
    f.screen = US_SAVE; n = ui_buttons(&f, &c, b, 64);
    int found = 0; for (int i = 0; i < n; i++) if (b[i].id == B_ICON + I_SAVE) { CHECK(b[i].x == 162 && b[i].y == 413 && b[i].w == 80 && b[i].h == 16); found++; }
    for (int i = 0; i < n; i++) if (b[i].id == B_ICON + I_CANCEL) { CHECK(b[i].x == 398 && b[i].y == 413); found++; }
    CHECK(found == 2);
    n = ui_buttons(&f, &c, b, 64); int slots = 0; for (int i = 0; i < n; i++) if (b[i].id >= SLOT_BASE) slots++;
    CHECK(slots == 20 + 0 || slots == 20);
    CHECK(b[0].x == 126 && b[0].y == 124 && b[0].w == 194 && b[0].h == 20 && b[9].y == 314 && b[10].x == 321 && b[10].y == 124);
}

/* SPEC-UI-105: page tiles cover the 512x(256+128) sheet exactly */
static void test_page_tiles(void) {
    float r[4][4]; for (int i = 0; i < 4; i++) ui_page_tile(i, r[i]);
    CHECK(r[0][0] == 62 && r[0][1] == 48 && r[1][0] == 318 && r[2][1] == 304 && r[3][0] == 318);
    CHECK(r[0][0] + r[0][2] == r[1][0] && r[0][1] + r[0][3] == r[2][1] && r[2][1] + r[2][3] == 432);
    /* SPEC-UI-106: the joins close exactly (no one-pixel gap); geometry only: clamp/repeat is GPU state a headless test cannot see */
    CHECK(r[1][1] + r[1][3] == r[3][1] && r[2][0] + r[2][2] == r[3][0] && r[3][1] + r[3][3] == 432);
}

int main(void) {
    test_page_tiles();
    test_recovered_rects();
    test_config(); test_display_keys(); test_fuzz(); test_highscore(); test_highscore_strict(); test_slots(); test_intro(); test_title(); test_flow(); test_bar_click(); test_leave();
    puts(fails ? "ui: FAILED" : "ui: ok");
    return fails != 0;
}
