/* Open Beach Head 2002: front-end (src/ui) -> game -> result -> front-end.
   Flags (web build: only --level --play --ui-screen --seed, passed from the page's query string): --level N, --play (start in the level at once, no menu), --static (render the level's units without the simulation),
          --no-dev (disarms the Ctrl+Shift+D cheat menu, armed by default in OBH_DEV builds), --seed N (level RNG seed instead of a random one),
          --control [PATH] (control socket for tools/obh-mcp, implies --dev, starts in play unless --ui), --hidden (hidden window), --ui (start in the front-end),
          --size WxH (window size, not saved to obh.ini), --widescreen 0|1 (override obh.ini Widescreen: 1 = Hor+ full window, 0 = centred 4:3 view, the default), --render-scale PERCENT (override RenderScale, 50/75/100/150/200),
          --screenshot FILE [ticks] (run N ticks, save PNG, exit),
          --ui-screen NAME [--screenshot FILE] (front-end screen: intro0..3 title main file options help save load audio video
          controls overview keys mouse interface gamescreen weapons vehicle0..8 credits scores name final), --perf [FRAMES] (level straight into play, no vsync/fps cap, prints frame-time + draw-call stats every 120 frames and a summary after FRAMES, default 600), --headless-check (= screenshot out/headless.png, hidden window). */
#include "engine/engine.h"
#include "engine/tune.h"
#include "audio/audio.h"
#include "engine/gfx_priv.h"
#include "ui/ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <raylib.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "obh/platform.h"
#endif
#ifdef OBH_DEV
#include "game/game_dev.h"
#include "ctl.h"
#endif

#ifndef OBH_HAVE_GAME     /* simulation library not linked: only --static works */
int game_init(Game *g, const GameWorld *w, int l, unsigned s) { (void)g; (void)w; (void)l; (void)s; return -1; }
void game_step(Game *g, const GameInput *i) { (void)g; (void)i; }
int game_world_load(GameWorld *w) { (void)w; return 0; }
void game_world_free(GameWorld *w) { (void)w; }
#endif

enum { ST_MENU, ST_PLAY };


static Game G;
static GameWorld W;
static int perf, ui_available, level = 1, static_mode, have_game, seed_set, use_ui, state;
static EngInput in;
static const char *shot;
static int shot_ticks = 60, ticks, settle, devopen;
static EngScene sc;
static double acc;
static unsigned seed_val;
static EngModel MODELS[GAME_MAX_ENTS + 16];
static EngSprite SPRITES[GAME_MAX_ENTS + 600];

/* --perf: timings in ms summed over a 120-frame window (sim = ticks, scene = entities->draw lists, submit = gfx_frame + HUD, swap = EndDrawing) */
static struct { double sim, scene, submit, swap, wall, max; int n; double tot_wall, tot_max; int tot_n; } PF;
static void perf_report(int final) {
    const GfxStats *g = gfx_stats(); int n = final ? PF.tot_n : PF.n; double w = final ? PF.tot_wall : PF.wall;
    if (!n) return;
    printf("perf%s: %d frames avg %.2f ms (%.0f fps) max %.2f", final ? " SUMMARY" : "", n, w * 1000 / n, n / w, (final ? PF.tot_max : PF.max) * 1000);
    if (!final) printf(" | sim %.2f scene %.2f submit %.2f swap %.2f ms", PF.sim * 1000 / n, PF.scene * 1000 / n, PF.submit * 1000 / n, PF.swap * 1000 / n);
    printf(" | last frame: %d models %d draws %d tris %d blend-switches %d sprites (%d tex-switches), mesh builds total %u\n", g->models, g->draws, g->tris, g->blends, g->sprites, g->sprite_tex, g->builds);
    if (!final) { PF.tot_wall += PF.wall; PF.tot_n += PF.n; if (PF.max > PF.tot_max) PF.tot_max = PF.max; PF.sim = PF.scene = PF.submit = PF.swap = PF.wall = PF.max = 0; PF.n = 0; }
}

static void save_shot(const char *shot, int ticks, int nm, int ns) {
    Image img = eng_output_image(); ExportImage(img, shot); UnloadImage(img);
    printf("obh: wrote %s (level %d, %d ticks, %d models, %d sprites)\n", shot, level, ticks, nm, ns);
}

/* Texturas option (ui_textures): smooth vs nearest filtering on every model texture; also forces the lazy loads once. */
static void apply_textures(int smooth) {
    for (int s = 0; s < 256; s++) { Texture2D t = gfx_tex(s, NULL); if (t.id) SetTextureFilter(t, smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT); }
}

static int start_level(int n) {
    if (game_init(&G, &W, n, seed_set ? seed_val : (unsigned)GetRandomValue(1, 1 << 30))) return -1;
    level = n; eng_fx_reset(); sfx_silence(); gfx_warm(); apply_textures(ui_available ? ui_textures() : 1);
    return 0;
}

#ifdef OBH_DEV
/* control channel: start a run from any screen (SPEC-DEBUG-030/031) */
static int host_start(int n, int has_seed, unsigned seed) {
    if (static_mode) return -1;
    if (has_seed) { seed_set = 1; seed_val = seed; }
    if (start_level(n)) return -1;
    if (use_ui) ui_game_started(&G);
    state = ST_PLAY; DisableCursor(); input_recentre(&in); acc = 0;
    return 0;
}
static int host_ui(const char *name) {   /* a `ui` command during play leaves the run first, as Esc does (KNOWN-GAPS 24) */
    if (state == ST_PLAY) { ui_game_over(&G, level, 0); state = ST_MENU; sfx_silence(); }
    return ui_debug_goto(name);
}
#endif

/* --static: place the level's declared units on a ring so the renderer can be checked without the sim */
static int static_scene(int n, EngScene *sc) {
    ObhLevel lv; sc->nm = sc->ns = 0;
    static int warm; if (!warm) { gfx_warm(); warm = 1; }
    if (obh_level_load(n, &lv)) return 1;
    for (int s = 0; s < OBH_LEVEL_SLOTS; s++) {
        if (!obh_unit_exists(&lv, s)) continue;
        int air = s >= 0x75;
        float a = s * 0.9f, r = air ? 5000 + (s % 7) * 600 : 2500 + (s % 11) * 450;
        float x = r * sinf(a), z = -r * cosf(a), y = air ? 1800 + (s % 5) * 300 : gfx_ground(x, z);
        if (sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ s, x, y, z, a * 57.3f + 180, 0 };
    }
    return lv.daytime;
}

/* One iteration of the main loop; returns 1 when the program should end. Desktop loops on it, the web build hands it to the browser (SPEC-PLAT-017). */
static int frame(void) {
        double t0 = GetTime(), t1, t2, t3;
#ifdef OBH_DEV
        ctl_frame(); if (ctl_quit()) return 1;
        { static unsigned seen; if (dev_restarts != seen) { seen = dev_restarts; level = G.level; eng_fx_reset(); sfx_silence(); } }   /* a dev action restarted the sim */
        int was_open = devopen; devopen = dev_overlay_update();
        if (state == ST_PLAY && devopen != was_open) {   /* open: show the cursor; close: as after a P pause */
            if (devopen) EnableCursor(); else { DisableCursor(); input_recentre(&in); acc = 0; }
        }
#endif
        in_window_hotkeys();
        if (state == ST_MENU) {
#ifdef OBH_DEV
            ui_set_dt(ctl_menu_dt());
#endif
            UiEvent e = ui_frame();
            if (e.act == UA_QUIT) return 1;
            if (e.act == UA_START) {
                int n = e.arg < 1 || e.arg > 99 ? 1 : e.arg;
                if (!static_mode && start_level(n)) { fprintf(stderr, "obh: cannot load level %d\n", n); ui_abort_start(); return 0; }
                level = n; state = ST_PLAY;
#ifdef __EMSCRIPTEN__
                obh_platform_pointer_mode(1);
#endif
                DisableCursor(); input_recentre(&in); acc = 0; ticks = 0;
                ui_game_started(&G);
            }
            if (shot && ++settle >= 3) { save_shot(shot, 0, 0, 0); return 1; }
#ifdef OBH_DEV
            ctl_take_steps(0); ctl_after_draw();
#endif
            return 0;
        }
        if (!shot && !devopen) input_poll(&in);                 /* Esc sets in.quit: the sim ends the run at once (SPEC-GAME-061) */
        EngView view = { .yaw = 180, .altgun = 1 };
        EngHud h = { 100, 0, 1, 0, 1, level, 0, 0, 0 };
        int day = 1; t1 = t0;
        int extra = 0, frozen = 0;                              /* extra: ticks owed to a control `step`; frozen: control pause */
#ifdef OBH_DEV
        extra = ctl_take_steps(1) + dev_overlay_take_steps(); frozen = ctl_paused() || dev_overlay_time_paused();
#endif
        if (!static_mode) {
            double scale = 1;
#ifdef OBH_DEV
            scale = dev_overlay_time_scale();
#endif
            if (devopen || frozen) acc = 0; else acc += GetFrameTime() * scale;
#ifdef __EMSCRIPTEN__
            if (acc > 0.25) acc = 0.25;                         /* background tab: do not replay a burst of ticks on return */
#endif
            for (; extra > 0 || (!devopen && !frozen && (shot ? ticks < shot_ticks : acc >= 1.0 / T_TICK_HZ)); ) {
                GameInput gi; input_take(&in, &gi);
#ifdef OBH_DEV
                ctl_tick_input(&gi);
#endif
#ifdef __EMSCRIPTEN__
                gi.quit |= obh_platform_pointer_lost();           /* the browser's Esc leaves pointer lock and eats the key: same as Esc */
#endif
                game_step(&G, &gi); ticks++;
                if (G.sound_on != sfx_on()) audio_fx(G.sound_on);   /* keep audio_fx in lockstep with sim (S key, paused S, level restart) */
                if (!G.paused) eng_events(&G);
                eng_loops(&G);
#ifdef OBH_DEV
                ctl_tick_done(&G);
#endif
                if (extra > 0) extra--; else acc -= 1.0 / T_TICK_HZ;
            }
            t1 = GetTime();
            if (G.level != level) { if (use_ui) ui_level_won(&G, level); level = G.level; }   /* the sim moved on to the next level itself */
            view.yaw = G.yaw - G.view_shake;   /* 0x403d3d..0x403d9b: angle = -yaw*k + shake*k = -(yaw - shake) */ view.shake = G.view_shake; view.pitch = G.pitch; view.cannon_recoil = game_cannon_recoil(&G); game_gun_kick(&G, view.kick); view.weapon = G.weapon; view.altgun = G.lv.altgun;
            view.spot = game_spot_on(&G); view.no_crosshair = !G.lv.crosshair;   /* the level's Crosshair line (0x429F3D); all shipped levels have it */
#ifdef OBH_DEV
            dev_overlay_view(&view);
#endif
            eng_scene(&G, &sc);
#ifdef OBH_DEV
            dev_overlay_filter(&sc);
#endif
            day = G.lv.daytime;
            eng_hud(&G, &h);
            if (G.state >= GS_END_LOST && !shot && !perf) {   /* --perf has no front-end to return to */              /* run over: next level on a win, else the front-end */
                ui_game_over(&G, level, G.state == GS_END_LOST);        /* died offers a score; an Esc quit does not */
                state = ST_MENU; sfx_silence(); return 0;
            }
        } else {
            day = static_scene(level, &sc);
            h.night = !day;
            input_take(&in, &(GameInput){ 0 });
        }
        t2 = GetTime();
        audio_pause(state == ST_PLAY && G.paused); audio_update();
        BeginDrawing();
        eng_output_begin();
        gfx_frame(&view, day, sc.m, sc.nm, sc.s, sc.ns);
#ifdef OBH_DEV
        if (!(dev_overlay_hidden() & HIDE_HUD))
#endif
        hud_draw(&h, static_mode ? 0 : eng_banners(&G));
#ifdef OBH_DEV
        dev_overlay_draw();
#endif
        if (perf) DrawFPS(GetScreenWidth() / 2 - 30, GetScreenHeight() - 24);   /* debug overlay hid the weapon icons */
        t3 = GetTime();
        eng_output_end();
        EndDrawing();
#ifdef OBH_DEV
        ctl_after_draw();
#endif
        if (perf) {
            double t4 = GetTime();
            PF.sim += t1 - t0; PF.scene += t2 - t1; PF.submit += t3 - t2; PF.swap += t4 - t3; PF.wall += t4 - t0; PF.n++;
            if (t4 - t0 > PF.max) PF.max = t4 - t0;
            if (PF.n == 120) perf_report(0);
            if (PF.tot_n + PF.n >= perf) return 1;
        }
        if (shot && ++settle >= 3) {                            /* a few frames so textures/meshes are uploaded */
            save_shot(shot, ticks, sc.nm, sc.ns);
            return 1;
        }
        return 0;
}

#ifdef __EMSCRIPTEN__
static void web_frame(void) {
    if (frame())   /* raylib web: WindowShouldClose sleeps (needs ASYNCIFY), never true here */
        emscripten_cancel_main_loop();
    float mx = 0, my = 0; in_mouse_pos(&mx, &my);
    EM_ASM({
        if (window.__obh) Object.assign(window.__obh, {
            state: $0, hover: $1, mx: $2, my: $3, yaw: $4, pitch: $5,
            locked: Boolean(document.pointerLockElement),
            cursorStyle: document.getElementById("canvas")?.style.cursor || ""
        });
    }, state, state == ST_MENU && ui_available ? ui_hover() : 0, (double)mx, (double)my, (double)G.yaw, (double)G.pitch);
}
#endif

int main(int argc, char **argv) {
    const char *ui_shot = NULL, *ctl_path = NULL; int play_flag = 0, hidden = 0, dev = 1, control = 0, ui_flag = 0, size_w = 0, size_h = 0, ws_flag = -1, rs_flag = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--level") && i + 1 < argc) level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--play")) play_flag = 1;
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) { seed_val = (unsigned)strtoul(argv[++i], NULL, 10); seed_set = 1; }
        else if (!strcmp(argv[i], "--ui-screen") && i + 1 < argc) ui_shot = argv[++i];
#ifndef __EMSCRIPTEN__
        else if (!strcmp(argv[i], "--static")) static_mode = 1;
        else if (!strcmp(argv[i], "--dev")) dev = 1;   /* kept for old scripts: the default */
        else if (!strcmp(argv[i], "--no-dev")) dev = 0;
        else if (!strcmp(argv[i], "--control")) { control = dev = 1; ctl_path = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : "out/ctl/obh.sock"; }
        else if (!strcmp(argv[i], "--hidden")) hidden = 1;
        else if (!strcmp(argv[i], "--ui")) ui_flag = 1;
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) { shot = argv[++i]; if (i + 1 < argc && argv[i + 1][0] != '-') shot_ticks = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--perf")) { perf = 600; if (i + 1 < argc && argv[i + 1][0] != '-') perf = atoi(argv[++i]); if (perf < 1) perf = 600; }
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) { if (sscanf(argv[++i], "%dx%d", &size_w, &size_h) != 2 || size_w < 640 || size_h < 480) { fprintf(stderr, "obh: --size needs WxH >= 640x480\n"); return 1; } }
        else if (!strcmp(argv[i], "--render-scale") && i + 1 < argc) rs_flag = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--widescreen") && i + 1 < argc) ws_flag = atoi(argv[++i]) != 0;
        else if (!strcmp(argv[i], "--headless-check")) { shot = "out/headless.png"; hidden = 1; }
#endif
    }
    if (level != GAME_DEBUG_LEVEL && (level < 1 || level > 99)) level = 1;
#ifdef OBH_HAVE_GAME
    have_game = 1;
#else
    static_mode = 1;
#endif
    SetConfigFlags((perf || control ? 0 : FLAG_VSYNC_HINT) | FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | (hidden ? FLAG_WINDOW_HIDDEN : 0));
    InitWindow(800, 600, "Open Beach Head 2002");
    if (!IsWindowReady()) { fputs("obh: no window (display/GL unavailable)\n", stderr); return 2; }
    SetWindowMinSize(640, 480);
    SetExitKey(KEY_NULL);
#ifndef __EMSCRIPTEN__   /* the browser's rAF paces the loop; raylib's frame wait would need ASYNCIFY */
    SetTargetFPS(perf ? 0 : control && hidden ? 240 : 60);
#endif   /* control: no vsync, so a paused game answers fast */
    if (gfx_init()) { fprintf(stderr, "obh: cannot load assets (%s); run scripts/node scripts/extract-assets.mjs\n", obh_err()); return 3; }
    sfx_init();
    use_ui = (!shot && !perf) || ui_shot;          /* plain --screenshot runs straight into a level, ignoring the user's settings */
    if (use_ui) { ui_init(); ui_available = 1; }
#ifndef __EMSCRIPTEN__
    if (size_w) { if (use_ui) ui_pin_window(); if (win_fullscreen()) win_toggle_fullscreen(); SetWindowSize(size_w, size_h); }
    else
#endif
    if (shot && use_ui) ui_pin_window();
    if ((shot || control) && size_w) eng_set_output(size_w, size_h);   /* screenshots and control sessions are exactly WxH whatever the window got (SPEC-ENGINE-071b) */
    gfx_widescreen = ws_flag >= 0 ? ws_flag : use_ui ? ui_widescreen() : 0; gfx_render_pct = rs_flag ? rs_flag : use_ui ? ui_render_pct() : 100;
    if (gfx_render_pct < 25 || gfx_render_pct > 200) gfx_render_pct = 100;
    if (ui_shot && ui_debug_goto(ui_shot)) { fprintf(stderr, "obh: unknown --ui-screen %s\n", ui_shot); return 1; }
    if (have_game) game_world_load(&W);
#ifdef OBH_DEV
    if (dev || control) {
        dev_overlay_enable(&G, !shot && !control && !perf); ui_set_overlay(dev_overlay_menu_draw);   /* hint only for a human at the keyboard (SPEC-DEBUG-051) */
        if (!shot && !control && !perf) puts("obh: dev build, Ctrl+Shift+D opens the dev menu");
    }
#else
    (void)dev;
#endif
    state = ((shot || perf || play_flag) && !ui_shot) || (control && !ui_flag) ? ST_PLAY : ST_MENU;
    sc = (EngScene){ MODELS, 0, (int)(sizeof MODELS / sizeof *MODELS), SPRITES, 0, (int)(sizeof SPRITES / sizeof *SPRITES) };
    if (state == ST_PLAY && !static_mode && start_level(level)) { fprintf(stderr, "obh: cannot load level %d\n", level); return 3; }
#ifdef OBH_DEV
    if (control) {
        static const CtlHost host = { &G, &in, &state, host_start, host_ui };
        if (ctl_open(&host, ctl_path)) return 4;
        if (state == ST_PLAY && use_ui) { ui_game_started(&G); DisableCursor(); }
    }
#else
    if (control) fputs("obh: built without OBH_DEV, --control ignored\n", stderr);
#endif

#ifdef __EMSCRIPTEN__
    obh_platform_pointer_mode(state == ST_PLAY);
    emscripten_set_main_loop(web_frame, 0, 1);   /* rAF-driven; never returns */
#else
    while (!WindowShouldClose() && !frame()) {}
#endif
    if (perf) { PF.tot_wall += PF.wall; PF.tot_n += PF.n; if (PF.max > PF.tot_max) PF.tot_max = PF.max; perf_report(1); }
#ifdef OBH_DEV
    ctl_close();
#endif
    if (use_ui) ui_shutdown();
    sfx_shutdown(); gfx_shutdown();
    if (have_game) game_world_free(&W);
    CloseWindow();
    return 0;
}
