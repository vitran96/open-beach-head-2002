/* Open Beach Head 2002: menu -> game -> level complete / game over.
   Flags: --level N, --static (render the level's units without the simulation),
          --screenshot FILE [ticks] (run N ticks, save PNG, exit), --headless-check (= screenshot out/headless.png, hidden window). */
#include "engine/engine.h"
#include "engine/tune.h"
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
static int level = 1, static_mode, have_game;
static EngModel MODELS[GAME_MAX_ENTS + 16];
static EngSprite SPRITES[GAME_MAX_ENTS + 600];

static int start_level(int n) {
    if (game_init(&G, &W, n, (unsigned)GetRandomValue(1, 1 << 30))) return -1;
    level = n; eng_fx_reset(); sfx_silence();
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
    const char *shot = NULL; int shot_ticks = 60, hidden = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--level") && i + 1 < argc) level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--static")) static_mode = 1;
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
    if (gfx_init()) { fprintf(stderr, "obh: cannot load assets (%s); run scripts/extract-assets.mjs\n", obh_err()); return 3; }
    sfx_init();
    if (have_game) game_world_load(&W);

    int state = shot ? ST_PLAY : ST_MENU;
    EngInput in = { 0 };
    double acc = 0; int ticks = 0, menu_level = level, settle = 0;
    EngScene sc = { MODELS, 0, (int)(sizeof MODELS / sizeof *MODELS), SPRITES, 0, (int)(sizeof SPRITES / sizeof *SPRITES) };
    if (shot && !static_mode && start_level(level)) { fprintf(stderr, "obh: cannot load level %d\n", level); return 3; }

    while (!WindowShouldClose()) {
        if (state == ST_MENU) {
            if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_RIGHT)) menu_level = menu_level % 99 + 1;
            if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_LEFT)) menu_level = (menu_level + 97) % 99 + 1;
            if (IsKeyPressed(KEY_ESCAPE)) break;
            if (IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                if (!static_mode && start_level(menu_level)) continue;
                level = menu_level; state = ST_PLAY; DisableCursor(); input_recentre(&in); acc = 0;
            }
            BeginDrawing();
            ClearBackground((Color){ 20, 24, 20, 255 });
            DrawText("OPEN BEACH HEAD 2002", 250, 200, 40, RAYWHITE);
            DrawText(TextFormat("Level  < %d >   (arrows to change, Enter / click to start, Esc quits)", menu_level), 160, 300, 20, LIGHTGRAY);
            if (static_mode) DrawText("static preview (no simulation)", 160, 340, 20, GRAY);
            EndDrawing();
            continue;
        }
        if (!shot) input_poll(&in);
        EngView view = { 180, 0 };
        EngHud h = { 100, 0, 1, 0, 1, level, 0, 0, 0 };
        int day = 1;
        if (!static_mode) {
            acc += GetFrameTime();
            for (; shot ? ticks < shot_ticks : acc >= 1.0 / T_TICK_HZ; acc -= 1.0 / T_TICK_HZ) {
                GameInput gi; input_take(&in, &gi);
                if (gi.sound_toggle) sfx_toggle();
                game_step(&G, &gi); ticks++;
                eng_events(&G); eng_loops(&G);
            }
            view.yaw = G.yaw + G.shake; view.pitch = G.pitch;
            eng_scene(&G, &sc);
            day = G.lv.daytime;
            h = (EngHud){ G.shield, G.weapon == 0 ? G.bullets : G.weapon == 1 ? G.shells : G.clip,
                          G.weapon == 0 ? 500 : G.weapon == 1 ? 20 : 15, G.enemy, G.enemy_total, G.level, G.flares, !day, G.weapon };
            if (G.state >= GS_END_LOST && !shot) {              /* run over: next level on a win, else back to the menu */
                int next = G.state == GS_END_WON ? level + 1 : 0;
                if (next >= 1 && next <= 99 && !start_level(next)) continue;
                menu_level = next >= 1 && next <= 99 ? next : level; state = ST_MENU; EnableCursor(); sfx_silence(); continue;
            }
        } else {
            day = static_scene(level, &sc);
            h.night = !day;
            input_take(&in, &(GameInput){ 0 });
            if (IsKeyPressed(KEY_ESCAPE) && !shot) { state = ST_MENU; EnableCursor(); continue; }
        }
        BeginDrawing();
        gfx_frame(&view, day, sc.m, sc.nm, sc.s, sc.ns);
        hud_draw(&h, 1, banner());
        DrawFPS(GetScreenWidth() / 2 - 30, GetScreenHeight() - 24);
        EndDrawing();
        if (shot && ++settle >= 3) {                            /* a few frames so textures/meshes are uploaded */
            Image img = LoadImageFromScreen(); ExportImage(img, shot); UnloadImage(img);
            printf("obh: wrote %s (level %d, %d ticks, %d models, %d sprites)\n", shot, level, ticks, sc.nm, sc.ns);
            break;
        }
    }
    sfx_shutdown(); gfx_shutdown();
    if (have_game) game_world_free(&W);
    CloseWindow();
    return 0;
}
