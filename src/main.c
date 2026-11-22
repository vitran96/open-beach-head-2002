/* Open Beach Head 2002: front-end (src/ui) -> game -> result -> front-end.
   Flags: --level N, --static (render the level's units without the simulation),
          --screenshot FILE [ticks] (run N ticks, save PNG, exit),
          --ui-screen NAME [--screenshot FILE] (front-end screen: intro main file options help level save load audio video
          controls overview keys weapons credits scores name quit end), --headless-check (= screenshot out/headless.png, hidden window). */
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

#ifndef OBH_HAVE_GAME     /* simulation library not linked: only --static works */
int game_init(Game *g, const GameWorld *w, int l, unsigned s) { (void)g; (void)w; (void)l; (void)s; return -1; }
void game_step(Game *g, const GameInput *i) { (void)g; (void)i; }
int game_world_load(GameWorld *w) { (void)w; return 0; }
void game_world_free(GameWorld *w) { (void)w; }
#endif

enum { ST_MENU, ST_PLAY };


static Game G;
static GameWorld W;
static int ui_available, level = 1, static_mode, have_game;
static EngModel MODELS[GAME_MAX_ENTS + 16];
static EngSprite SPRITES[GAME_MAX_ENTS + 600];

static void save_shot(const char *shot, int ticks, int nm, int ns) {
    Image img = LoadImageFromScreen(); ExportImage(img, shot); UnloadImage(img);
    printf("obh: wrote %s (level %d, %d ticks, %d models, %d sprites)\n", shot, level, ticks, nm, ns);
}

/* Texturas option (ui_textures): smooth vs nearest filtering on every model texture; also forces the lazy loads once. */
static void apply_textures(int smooth) {
    for (int s = 0; s < 256; s++) { Texture2D t = gfx_tex(s, NULL); if (t.id) SetTextureFilter(t, smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT); }
}

static int start_level(int n) {
    if (game_init(&G, &W, n, (unsigned)GetRandomValue(1, 1 << 30))) return -1;
    level = n; eng_fx_reset(); sfx_silence(); apply_textures(ui_available ? ui_textures() : 1);
    return 0;
}

/* --static: place the level's declared units on a ring so the renderer can be checked without the sim */
static int static_scene(int n, EngScene *sc) {
    ObhLevel lv; sc->nm = sc->ns = 0;
    if (obh_level_load(n, &lv)) return 1;
    for (int s = 0; s < OBH_LEVEL_SLOTS; s++) {
        if (!obh_unit_exists(&lv, s)) continue;
        int air = s >= 0x75;
        float a = s * 0.9f, r = air ? 5000 + (s % 7) * 600 : 2500 + (s % 11) * 450;
        float x = r * sinf(a), z = -r * cosf(a), y = air ? 1800 + (s % 5) * 300 : gfx_ground(x, z);
        if (sc->nm < sc->mcap) sc->m[sc->nm++] = (EngModel){ s, x, y, z, a * 57.3f + 180, 0 };
        if (!air && sc->ns < sc->scap) sc->s[sc->ns++] = (EngSprite){ FX_SHADOW, x, y, z, 0, 0 };
    }
    return lv.daytime;
}

static const char *banner(void) {
    if (static_mode) return NULL;
    if (G.state == GS_WON_COUNT || G.state == GS_END_WON) return "LEVEL COMPLETE";
    if (G.state == GS_LOST_COUNT || G.state == GS_END_LOST) return "GAME OVER";
    return G.paused ? "PAUSED" : NULL;
}

int main(int argc, char **argv) {
    const char *shot = NULL, *ui_shot = NULL; int shot_ticks = 60, hidden = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--level") && i + 1 < argc) level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--static")) static_mode = 1;
        else if (!strcmp(argv[i], "--ui-screen") && i + 1 < argc) ui_shot = argv[++i];
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) { shot = argv[++i]; if (i + 1 < argc && argv[i + 1][0] != '-') shot_ticks = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--headless-check")) { shot = "out/headless.png"; hidden = 1; }
    }
    if (level < 1 || level > 99) level = 1;
#ifdef OBH_HAVE_GAME
    have_game = 1;
#else
    static_mode = 1;
#endif
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT | (hidden ? FLAG_WINDOW_HIDDEN : 0));
    InitWindow(1024, 768, "Open Beach Head 2002");
    if (!IsWindowReady()) { fputs("obh: no window (display/GL unavailable)\n", stderr); return 2; }
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    if (gfx_init()) { fprintf(stderr, "obh: cannot load assets (%s); run scripts/node scripts/extract-assets.mjs\n", obh_err()); return 3; }
    sfx_init();
    int use_ui = !shot || ui_shot;          /* plain --screenshot runs straight into a level, ignoring the user's settings */
    if (use_ui) { ui_init(); ui_available = 1; }
    if (ui_shot && ui_debug_goto(ui_shot)) { fprintf(stderr, "obh: unknown --ui-screen %s\n", ui_shot); return 1; }
    if (have_game) game_world_load(&W);

    int state = shot && !ui_shot ? ST_PLAY : ST_MENU;
    EngInput in = { 0 };
    double acc = 0; int ticks = 0, settle = 0;
    EngScene sc = { MODELS, 0, (int)(sizeof MODELS / sizeof *MODELS), SPRITES, 0, (int)(sizeof SPRITES / sizeof *SPRITES) };
    if (state == ST_PLAY && !static_mode && start_level(level)) { fprintf(stderr, "obh: cannot load level %d\n", level); return 3; }

    while (!WindowShouldClose()) {
        if (state == ST_MENU) {
            UiEvent e = ui_frame();
            if (e.act == UA_QUIT) break;
            if (e.act == UA_START) {
                int n = e.arg < 1 || e.arg > 99 ? 1 : e.arg;
                if (!static_mode && start_level(n)) { fprintf(stderr, "obh: cannot load level %d\n", n); ui_abort_start(); continue; }
                level = n; state = ST_PLAY; DisableCursor(); input_recentre(&in); acc = 0; ticks = 0;
                if (!static_mode) ui_game_started(&G);
            }
            if (shot && ++settle >= 3) { save_shot(shot, 0, 0, 0); break; }
            continue;
        }
        int paused = use_ui && ui_screen() == US_PAUSE;
        if (!shot && !paused) {
            input_poll(&in);
            in.in.quit = 0;                                     /* Esc opens the pause menu instead of ending the run */
            if (IsKeyPressed(KEY_ESCAPE)) { ui_pause(); paused = 1; }
        }
        EngView view = { 180, 0, 0, 0, 1 };
        EngHud h = { 100, 0, 1, 0, 1, level, 0, 0, 0 };
        int day = 1;
        if (!static_mode) {
            if (paused) acc = 0; else acc += GetFrameTime();
            for (; !paused && (shot ? ticks < shot_ticks : acc >= 1.0 / T_TICK_HZ); acc -= 1.0 / T_TICK_HZ) {
                GameInput gi; input_take(&in, &gi);
                if (gi.sound_toggle) sfx_toggle();
                game_step(&G, &gi); ticks++;
                eng_events(&G); eng_loops(&G);
            }
            view.yaw = G.yaw + G.shake; view.pitch = G.pitch; view.weapon = G.weapon; view.altgun = G.lv.altgun;
            view.spot = G.lv.spotlight && G.shield >= 26;      /* the searchlight drops below 26 shield (0x4021C4) */
            eng_scene(&G, &sc);
            day = G.lv.daytime;
            eng_hud(&G, &h);
            if (G.state >= GS_END_LOST && !shot) {              /* run over: next level on a win, else the front-end */
                int won = G.state == GS_END_WON, next = won ? level + 1 : 0;
                if (won) ui_level_won(&G, level);
                if (next >= 1 && next <= 99 && !start_level(next)) { ui_game_started(&G); continue; }
                ui_game_over(&G, level, won);                   /* won with no next level = game completed */
                state = ST_MENU; sfx_silence(); continue;
            }
        } else {
            day = static_scene(level, &sc);
            h.night = !day;
            input_take(&in, &(GameInput){ 0 });
        }
        audio_update();
        BeginDrawing();
        gfx_frame(&view, day, sc.m, sc.nm, sc.s, sc.ns);
        hud_draw(&h, 1, banner());
        DrawFPS(GetScreenWidth() / 2 - 30, GetScreenHeight() - 24);
        if (paused) {
            UiEvent e = ui_pause_frame();
            if (e.act == UA_RESUME) { DisableCursor(); input_recentre(&in); acc = 0; }
            else if (e.act == UA_QUIT_GAME) {
                if (static_mode) ui_abort_start(); else ui_game_over(&G, level, 0);
                state = ST_MENU; sfx_silence();
            }
        }
        EndDrawing();
        if (shot && ++settle >= 3) {                            /* a few frames so textures/meshes are uploaded */
            save_shot(shot, ticks, sc.nm, sc.ns);
            break;
        }
    }
    if (use_ui) ui_shutdown();
    sfx_shutdown(); gfx_shutdown();
    if (have_game) game_world_free(&W);
    CloseWindow();
    return 0;
}
