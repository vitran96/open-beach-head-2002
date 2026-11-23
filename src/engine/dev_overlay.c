/* Cheat menu (SPEC-DEBUG-004/005): Ctrl+Shift+D, drawn over everything. Items only call dev_action (SPEC-DEBUG-006).
   Inert unless dev_overlay_enable() was called (default in OBH_DEV builds, SPEC-DEBUG-050). */
#include "engine.h"
#include "game/game_dev.h"
#include "game/game_int.h"
#include "tune.h"
#include <raylib.h>
#include <rlgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAXI 64
static int enabled, open, sel, hint;
static DevArgs args[MAXI];
static char result[96];
static Game *game;

/* ---- view actions: time control (012), counters (014), effect toggles (017). Called through dev_view_hook. ---- */
static struct { int paused, steps, counters, boxes, fly; double exp; unsigned hide; float cx, cy, cz, yaw, pitch; } V;

/* SPEC-DEBUG-013: ShapeData polygons in the unit's yaw-only frame (exactly what the hit test uses; part 0 yellow, others green),
   projectiles as their last-tick segment. Drawn through gfx_overlay3d inside the 3D pass. */
static void draw_boxes(void) {
    const ObhShapeData *sd = game->world && game->world->have_shapes ? &game->world->shapes : NULL;
    rlDisableDepthTest();
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        const GameEnt *e = &game->ents[i];
        if (!e->kind || !e->active) continue;
        if (e->kind >= GK_EBULLET) { DrawLine3D((Vector3){ e->pos[0], e->pos[1], e->pos[2] }, (Vector3){ e->pos[0] - e->vel[0], e->pos[1] - e->vel[1], e->pos[2] - e->vel[2] }, RED); continue; }
        int si = shape_of(e->kind);
        if (!sd || si < 0 || si >= sd->n_shapes) continue;
        float cy = cosf(e->yaw * DEG2RAD), sy = sinf(e->yaw * DEG2RAD);
        const ObhShape *s = &sd->shapes[si];
        for (int p = s->first_poly; p < s->first_poly + s->n_poly; p++) {
            const ObhShapePoly *pl = &sd->polys[p]; Vector3 w[2]; Color c = pl->part <= 0 ? YELLOW : GREEN;
            if (pl->n < 2) continue;
            for (int k = 0; k <= pl->n; k++) {   /* closed outline */
                const float *v = &sd->verts[3 * (pl->first + k % pl->n)];
                w[1] = (Vector3){ e->pos[0] + v[0] * cy + v[2] * sy, e->pos[1] + v[1], e->pos[2] - v[0] * sy + v[2] * cy };
                if (k) DrawLine3D(w[0], w[1], c);
                w[0] = w[1];
            }
        }
    }
    rlEnableDepthTest();
}

/* SPEC-DEBUG-015: view-only camera. Arrows move/turn, PgUp/PgDn climb, Home/End pitch, Shift fast. */
static void fly_start(float x, float y, float z, float yaw, float pitch) { V.cx = x; V.cy = y; V.cz = z; V.yaw = yaw; V.pitch = pitch; }
static void fly_update(void) {
    float dt = GetFrameTime(), sp = (in_key_down(KEY_LEFT_SHIFT) || in_key_down(KEY_RIGHT_SHIFT) ? 12000 : 3000) * dt, tr = 90 * dt;
    float f[3]; eng_view_dir(&(EngView){ .yaw = V.yaw }, f);
    float m = (float)(in_key_down(KEY_UP) - in_key_down(KEY_DOWN));
    V.cx += f[0] * sp * m; V.cz += f[2] * sp * m; V.cy += sp * (float)(in_key_down(KEY_PAGE_UP) - in_key_down(KEY_PAGE_DOWN));
    V.yaw += tr * (float)(in_key_down(KEY_LEFT) - in_key_down(KEY_RIGHT)); V.pitch += tr * (float)(in_key_down(KEY_HOME) - in_key_down(KEY_END));
    V.pitch = fminf(fmaxf(V.pitch, -89), 89);
}
static int view_action(int id, const DevArgs *a, char *out, size_t n) {
    const char *name = DEV_ITEMS[id].name;
    static const struct { const char *name; unsigned bit; } HIDE[] = { { "hide_flash", HIDE_FLASH }, { "hide_shadows", HIDE_SHADOWS }, { "hide_particles", HIDE_PARTICLES },
        { "hide_hud", HIDE_HUD }, { "hide_gun", HIDE_GUN }, { "hide_sky", HIDE_SKY } };
    for (size_t i = 0; i < sizeof HIDE / sizeof *HIDE; i++) if (!strcmp(name, HIDE[i].name)) {
        V.hide = a->on ? V.hide | HIDE[i].bit : V.hide & ~HIDE[i].bit; snprintf(out, n, "%s %s", name, a->on ? "on" : "off"); return 0;
    }
    if (!strcmp(name, "time_pause")) { V.paused = a->on; snprintf(out, n, "time %s", a->on ? "paused" : "running"); return 0; }
    if (!strcmp(name, "time_step")) { V.steps += a->value >= 1 ? (int)a->value : 1; V.paused = 1; snprintf(out, n, "stepping, %d ticks queued", V.steps); return 0; }
    if (!strcmp(name, "time_scale")) { V.exp = fmin(fmax(a->value, -2), 2); snprintf(out, n, "time scale %g", pow(2, V.exp)); return 0; }
    if (!strcmp(name, "counters")) { V.counters = a->on; snprintf(out, n, "counters %s", a->on ? "on" : "off"); return 0; }
    if (!strcmp(name, "hitboxes")) { V.boxes = a->on; gfx_overlay3d = a->on ? draw_boxes : NULL; snprintf(out, n, "hitboxes %s", a->on ? "on" : "off"); return 0; }
    if (!strcmp(name, "free_fly")) {
        if (a->on && !V.fly) fly_start(0, T_EYE_Y, 0, game->yaw, game->pitch);
        if (a->on && a->has_pos) fly_start((float)a->x, game_ground(game, (float)a->x, (float)a->z) + 600, (float)a->z, (float)a->value, -10);   /* value = yaw */
        V.fly = a->on; snprintf(out, n, "free-fly %s", a->on ? "on" : "off"); return 0;
    }
    if (!strcmp(name, "fly_to")) {   /* behind the unit in slot `value`, looking at it */
        int i = (int)a->value; const GameEnt *e = i >= 0 && i < GAME_MAX_ENTS ? &game->ents[i] : NULL;
        if (!e || !e->kind) { snprintf(out, n, "no entity in slot %d", i); return -1; }
        float len = sqrtf(e->pos[0] * e->pos[0] + e->pos[2] * e->pos[2]); if (len < 1) len = 1;   /* behind = on the gun's side of it */
        float bx = e->pos[0] - e->pos[0] / len * 1500, bz = e->pos[2] - e->pos[2] / len * 1500, by = e->pos[1] + 500;
        fly_start(bx, by, bz, atan2f(-(e->pos[0] - bx), -(e->pos[2] - bz)) * RAD2DEG, atan2f(e->pos[1] - by, 1500) * RAD2DEG);
        V.fly = 1; snprintf(out, n, "camera behind slot %d", i); return 0;
    }
    snprintf(out, n, "not implemented"); return -1;
}

void dev_overlay_enable(Game *g, int h) { enabled = 1; hint = h; game = g; dev_view_hook = view_action; }
int dev_overlay_is_open(void) { return open; }
int dev_overlay_time_paused(void) { return V.paused; }
int dev_overlay_take_steps(void) { int s = V.steps; V.steps = 0; return s; }
double dev_overlay_time_scale(void) { return pow(2, V.exp); }
int dev_overlay_hidden(void) { return (int)V.hide; }
void dev_overlay_view(EngView *v) {
    v->hide = (int)V.hide; v->fly = V.fly;
    if (V.fly && !open) fly_update();
    v->fx = V.cx; v->fy = V.cy; v->fz = V.cz; v->fyaw = V.yaw; v->fpitch = V.pitch;
}
void dev_overlay_filter(EngScene *sc) {
    if (!(V.hide & (HIDE_FLASH | HIDE_SHADOWS | HIDE_PARTICLES))) return;
    int k = 0;
    for (int i = 0; i < sc->ns; i++) {
        int f = sc->s[i].kind;
        unsigned bit = f == FX_EXPLODE_F ? HIDE_FLASH : f == FX_SHADOW ? HIDE_SHADOWS
            : f == FX_EXPLODE_V || f == FX_EXPLODE_A || f == FX_FIRE || f == FX_DIRT || f == FX_BLOOD || f == FX_SMOKE ? HIDE_PARTICLES : 0;
        if (!(V.hide & bit)) sc->s[k++] = sc->s[i];
    }
    sc->ns = k;
}

static void draw_counters(void) {
    const GfxStats *st = gfx_stats(); int cnt[GK_COUNT] = { 0 };
    for (int i = 0; i < GAME_MAX_ENTS; i++) if (game->ents[i].kind && game->ents[i].active) cnt[game->ents[i].kind]++;
    char l[4][260] = { "" }; int n = 4;
    snprintf(l[0], sizeof l[0], "fps %d tick %u level %d seed %u", GetFPS(), game->tick, game->level, game->seed);
    snprintf(l[1], sizeof l[1], "draw: %d models %d draws %d tris %d sprites", st->models, st->draws, st->tris, st->sprites);
    strcpy(l[2], "active:"); strcpy(l[3], "limit:");
    for (int k = 1; k < GK_COUNT; k++) {   /* snprintf at the current end: a too-long line is cut, never overrun */
        if (cnt[k]) snprintf(l[2] + strlen(l[2]), sizeof l[2] - strlen(l[2]), " %s %d", dev_kind_name(k), cnt[k]);
        if (eng_draw_limit(k)) snprintf(l[3] + strlen(l[3]), sizeof l[3] - strlen(l[3]), " %s %.0f", dev_kind_name(k), eng_draw_limit(k));
    }
    for (int i = 0; i < n; i++) { int w = MeasureText(l[i], 12), x = GetScreenWidth() - w - 8; if (x < 4) x = 4; DrawRectangle(x - 4, 40 + 14 * i, w + 8, 14, (Color){ 0, 0, 0, 170 }); DrawText(l[i], x, 41 + 14 * i, 12, WHITE); }
}

static void run(int id) {
    if (dev_action(game, id, &args[id], result, sizeof result) < 0 && DEV_ITEMS[id].kind == DK_TOGGLE) args[id].on = !args[id].on;   /* failed toggle: undo */
}

int dev_overlay_update(void) {
    if (!enabled) return 0;
    int was = open;
    in_gate(0);   /* read the keys ourselves even while the gate hides them from game and front-end */
    if ((in_key_down(KEY_LEFT_CONTROL) || in_key_down(KEY_RIGHT_CONTROL)) && (in_key_down(KEY_LEFT_SHIFT) || in_key_down(KEY_RIGHT_SHIFT)) && in_key_pressed(KEY_D)) {
        open = !open; sel = 0; result[0] = 0;
    } else if (open) {
        int n = dev_nitems(), id = sel;
        if (in_key_pressed(KEY_ESCAPE)) open = 0;
        else if (in_key_pressed(KEY_DOWN)) sel = (sel + 1) % n;
        else if (in_key_pressed(KEY_UP)) sel = (sel + n - 1) % n;
        else if (in_key_pressed(KEY_RIGHT) && DEV_ITEMS[id].kind == DK_VALUE) args[id].value += 1;
        else if (in_key_pressed(KEY_LEFT) && DEV_ITEMS[id].kind == DK_VALUE) args[id].value -= 1;
        else if (in_key_pressed(KEY_ENTER) || in_key_pressed(KEY_KP_ENTER)) {
            if (DEV_ITEMS[id].kind == DK_TOGGLE) args[id].on = !args[id].on;
            run(id);
        }
    }
    in_gate(was || open);   /* the closing frame stays gated so Esc / D do not reach the game or front-end */
    return open;
}

void dev_overlay_draw(void) {
    if (enabled && V.counters && game->level > 0) draw_counters();
    if (!open) return;
    int n = dev_nitems(), h = 24 + 18 * (n + 2);
    DrawRectangle(4, 4, 260, h, (Color){ 0, 0, 0, 200 });
    DrawText("DEV-MENU", 12, 10, 18, YELLOW);
    for (int i = 0; i < n; i++) {
        char b[96]; const DevItem *it = &DEV_ITEMS[i];
        if (it->kind == DK_TOGGLE) snprintf(b, sizeof b, "[%c] %s", args[i].on ? 'x' : ' ', it->label);
        else if (it->kind == DK_VALUE) snprintf(b, sizeof b, "%s: %g", it->label, args[i].value);
        else snprintf(b, sizeof b, "%s", it->label);
        if (i == sel) DrawRectangle(8, 32 + 18 * i, 252, 18, (Color){ 90, 90, 0, 220 });
        DrawText(b, 12, 34 + 18 * i, 14, i == sel ? WHITE : LIGHTGRAY);
    }
    DrawText(result, 12, 36 + 18 * n, 12, GREEN);
}

void dev_overlay_menu_draw(void) {
    dev_overlay_draw();
    if (enabled && hint && !open) DrawText("Ctrl+Shift+D: dev menu", 6, GetScreenHeight() - 16, 10, (Color){ 200, 200, 200, 110 });
}
