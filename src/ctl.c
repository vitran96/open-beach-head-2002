#include "ctl.h"
#include "engine/jsonl.h"
#include "audio/audio.h"
#include "game/game_dev.h"
#include "obh/platform.h"
#include "ui/ui.h"
#include "ui/ui_flow.h"
#include <ctype.h>
#include <math.h>
#include <raylib.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static CtlHost H;
static int is_open, paused, quit, defer;
static enum { P_NONE, P_STEP, P_SHOT, P_STATE } pend;
static JsonObj pend_o; static int pend_all;   /* a deferred `state` with colors (SPEC-DEBUG-084) */
static struct { int on, every; JsonObj o; } sub;   /* `subscribe` (SPEC-DEBUG-082) */
static long long cur_id, pend_id; static int cur_has, pend_has;
static int steps_left, step_done, hold_fire;   /* hold_fire: ticks of injected fire left */
static char shot_path[256];

/* event ring (SPEC-DEBUG-039): the last 4096 game events with the tick they were emitted on (g->tick after the step) */
enum { RING = 4096 };
typedef struct { unsigned tick; int type, arg, slot; float pos[3]; } Rec;
static Rec ring[RING]; static unsigned ring_n;
static const char *EVNAME[] = { "snd_mg", "snd_pistol", "snd_cannon", "snd_missile", "snd_rifle", "snd_exclose", "snd_exfar", "snd_exmuffle", "snd_hitplayer",
    "snd_crash", "snd_prize", "snd_soldead", "snd_flare", "snd_armour", "snd_cannonfar", "fx_explosion", "fx_smoke", "fx_dust", "fx_muzzle", "fx_spark", "fx_blood",
    "fx_debris", "fx_brass", "fx_puff", "level_start", "level_won", "game_over" };
enum { NEV = sizeof EVNAME / sizeof *EVNAME };
static unsigned ev_count[NEV], last_tick;   /* stats: events per type since the level (re)started */
/* log rings (SPEC-DEBUG-060): per-tick hash with its slice of the event ring, and the last 512 command lines */
typedef struct { unsigned tick, hash, ev0, ev1; } TickRec;
static TickRec tring[RING]; static unsigned tring_n;
enum { CRING = 512, CLEN = 1024 };
static struct { unsigned tick; char line[CLEN]; } cring[CRING]; static unsigned cring_n;
static int rec_on; static unsigned rec_every, rec_last, rec_n, frames; static char rec_dir[200];
static JsonW W; static char OUT[1 << 18], LINE[JSON_MAX_LINE + 8];   /* replies up to 256 KiB (a full `state` is about 150 KiB) */

/* ---- replies ---- */
static void begin(int has, long long id, int ok) { jw_begin(&W, OUT, sizeof OUT); if (has) jw_int(&W, "id", id); jw_bool(&W, "ok", ok); }
static void send_reply(void) {
    if (jw_end(&W)) { begin(cur_has, cur_id, 0); jw_str(&W, "error", "reply too large"); jw_end(&W); }
    obh_ctl_send(OUT, W.len);
}
static void fail(const char *msg) { begin(cur_has, cur_id, 0); jw_str(&W, "error", msg); send_reply(); }

/* ---- argument checks (SPEC-DEBUG-023): wrong type or out of range is an error, absent takes the default ---- */
static const char *num(const JsonObj *o, const char *k, double def, double lo, double hi, double *v) {
    const JsonField *f = json_get(o, k, 0);
    if (!f) { *v = def; return NULL; }
    if (f->type != J_NUM || f->num < lo || f->num > hi) return "bad number argument";
    *v = f->num; return NULL;
}
static const char *flag(const JsonObj *o, const char *k, int def, int *v) {
    const JsonField *f = json_get(o, k, 0);
    if (!f) { *v = def; return NULL; }
    if (f->type != J_BOOL) return "bad boolean argument";
    *v = (int)f->num; return NULL;
}

/* ---- commands: write result fields into W (already begun with ok:true), return an error text or NULL ---- */
typedef const char *(*Fn)(const JsonObj *);
typedef struct { const char *name; Fn fn; } Cmd;
static const Cmd CMDS[];
static const char *screen_name(void) { return *H.screen == CTL_MENU ? "menu" : H.g->paused ? "pause" : "play"; }

static const char *c_hello(const JsonObj *o) {
    (void)o;
    jw_str(&W, "version", "1"); jw_int(&W, "tick", H.g->tick); jw_str(&W, "screen", screen_name());
    jw_int(&W, "level", H.g->level); jw_int(&W, "seed", H.g->seed);
    jw_open(&W, "cmds", '[');
    for (int i = 0; CMDS[i].name; i++) jw_str(&W, NULL, CMDS[i].name);
    jw_close(&W, ']');
    return NULL;
}
static const char *c_pause(const JsonObj *o) { int on; const char *e = flag(o, "on", 1, &on); if (e) return e; paused = on; jw_bool(&W, "paused", on); return NULL; }
static const char *c_step(const JsonObj *o) {
    double n; const char *e = num(o, "n", 1, 1, 100000, &n); if (e) return e;
    steps_left = (int)n; step_done = 0; pend = P_STEP; defer = 1; return NULL;
}
static const char *c_quit(const JsonObj *o) { (void)o; quit = 1; return NULL; }


/* ---- state / dump / events ---- */
/* The entity list of `state` and of subscription pushes. img: the drawn frame, or NULL for no colours. */
static void write_ents(const JsonObj *o, int all, const Image *img) {
    const Game *g = H.g;
    int nk = json_count(o, "kinds");
    jw_open(&W, "entities", '[');
    for (int i = 0; i < GAME_MAX_ENTS; i++) {
        const GameEnt *e = &g->ents[i];
        if (!e->kind || (!all && !e->active)) continue;
        if (e->kind == GK_SOLDIER && i >= 0x1d6) continue;
        const char *kname = (e->kind == GK_SOLDIER && i >= 0x1c6) ? "crate" : dev_kind_name(e->kind);
        if (nk) { int hit = 0; for (int k = 0; k < nk; k++) hit |= !strcmp(json_get(o, "kinds", k)->str, kname); if (!hit) continue; }
        jw_open(&W, NULL, '{');
        jw_int(&W, "slot", i); jw_str(&W, "kind", kname); jw_bool(&W, "active", e->active); jw_int(&W, "state", e->state);
        jw_int(&W, "hp", e->hp); jw_int(&W, "timer", e->timer); jw_int(&W, "delay", e->delay);
        float wp[3]; game_ent_pos(e, wp);
        jw_open(&W, "pos", '['); for (int k = 0; k < 3; k++) jw_num(&W, NULL, wp[k]); jw_close(&W, ']');
        jw_num(&W, "yaw", e->yaw);
        jw_int(&W, "anim", e->anim); jw_int(&W, "sub", e->sub); jw_int(&W, "parent", e->parent >= 0 && (e->kind == GK_CRATE || (e->kind == GK_SOLDIER && (e->state == SO_FALL || i >= 0x1c6))) ? 0x126 + e->parent : e->parent); jw_num(&W, "speed", e->speed);   /* carrier children: original carrier slot 0x126 + ring index */
        jw_num(&W, "turret_yaw", e->turret_yaw); jw_num(&W, "gun_pitch", e->gun_pitch); jw_num(&W, "ramp", e->ramp);
        if ((e->kind == GK_COBRA || e->kind == GK_CH53 || e->kind == GK_JET) && e->state == GU_DEAD_FALL) jw_int(&W, "crash_init", e->i[3]);
        float sp[2];
        if (img && gfx_project(wp, sp)) {   /* where it is on screen and the colour really drawn there (SPEC-DEBUG-084) */
            jw_open(&W, "screen", '['); jw_int(&W, NULL, (long long)sp[0]); jw_int(&W, NULL, (long long)sp[1]); jw_close(&W, ']');
            const unsigned char *px = (const unsigned char *)img->data + ((size_t)(int)sp[1] * img->width + (int)sp[0]) * 3;
            jw_open(&W, "color", '['); for (int c = 0; c < 3; c++) jw_int(&W, NULL, px[c]); jw_close(&W, ']');
        }
        jw_close(&W, '}');
    }
    for (int i = 0; i < 12; i++) {   /* SPEC-GAME-127: tank turrets, entity slot 0x31 + i, kind tank_turret */
        if (!all && !g->turret[i].active) continue;
        if (nk) { int hit = 0; for (int k = 0; k < nk; k++) hit |= !strcmp(json_get(o, "kinds", k)->str, "tank_turret"); if (!hit) continue; }
        jw_open(&W, NULL, '{');
        jw_int(&W, "slot", 0x31 + i); jw_str(&W, "kind", "tank_turret"); jw_bool(&W, "active", g->turret[i].active); jw_int(&W, "state", 0);
        jw_open(&W, "pos", '['); for (int k = 0; k < 3; k++) jw_num(&W, NULL, g->turret[i].pos[k]); jw_close(&W, ']');   /* SPEC-DEBUG-117 */
        jw_close(&W, '}');
    }
    jw_close(&W, ']');
}

/* SPEC-DEBUG-085: front-end state, read from the data the screen draws from. */
static void write_ui(void) {
    static const char *const NM[] = { "intro", "title", "main", "save", "load", "audio", "video", "controls", "slides", "vehlist", "vehdata", "scores", "final", "playing", "loading" };
    static const char *const DK[] = { "controls", "overview", "interface", "credits" };
    const UiFlow *f = ui_flow_view(); const UiConfig *c = ui_config_view();
    jw_open(&W, "ui", '{');
    jw_str(&W, "screen", NM[f->screen]); jw_int(&W, "dropdown", f->dd);
    jw_str(&W, "deck", f->screen == US_SLIDES ? DK[f->deck] : ""); jw_int(&W, "page", f->page); jw_int(&W, "sub_page", f->sub_page);
    jw_int(&W, "vehicle", f->vehicle); jw_int(&W, "trans", f->trans); jw_num(&W, "trans_t", f->tt);
    jw_num(&W, "frame", ui_flow_frame(f)); jw_num(&W, "door", ui_flow_door(f)); jw_num(&W, "fade", f->fade); jw_num(&W, "alpha", f->alpha);
    jw_int(&W, "card", f->card); jw_int(&W, "sel", f->sel); jw_int(&W, "hover", ui_hover());
    jw_int(&W, "slot_sel", f->slot_sel); jw_int(&W, "rank", f->rank); jw_str(&W, "text", f->text);
    jw_int(&W, "resolution", c->resolution); jw_int(&W, "music", c->music); jw_int(&W, "fx", c->fx);
    jw_int(&W, "mouse_mode", c->mouse_mode); jw_int(&W, "mouse_invert", c->mouse_invert); jw_int(&W, "progress", c->progress);
    jw_close(&W, '}');
}

static void write_state(const JsonObj *o, int all, const Image *img) {
    const Game *g = H.g;
    if (*H.screen == CTL_MENU) write_ui();
    jw_int(&W, "tick", g->tick); jw_str(&W, "screen", screen_name()); jw_int(&W, "level", g->level);
    jw_int(&W, "game_state", g->state); jw_int(&W, "countdown", g->countdown); jw_int(&W, "seed", g->seed); jw_int(&W, "rng", g->rng);
    jw_int(&W, "enemy", g->enemy); jw_int(&W, "enemy_total", g->enemy_total);
    jw_bool(&W, "daytime", g->lv.daytime); jw_bool(&W, "spotlight", g->lv.spotlight); jw_bool(&W, "spot_on", game_spot_on(g));
    if (img) { ViewFit v = gfx_view_rect(); jw_open(&W, "view", '['); jw_int(&W, NULL, v.x); jw_int(&W, NULL, v.y); jw_int(&W, NULL, v.w); jw_int(&W, NULL, v.h); jw_close(&W, ']'); jw_int(&W, "image_w", img->width); jw_int(&W, "image_h", img->height); }
    { char h[12]; snprintf(h, sizeof h, "%08x", dev_state_hash(g)); jw_str(&W, "hash", h); }
    jw_open(&W, "player", '{');
    jw_num(&W, "yaw", g->yaw); jw_num(&W, "pitch", g->pitch); jw_int(&W, "shield", g->shield); jw_int(&W, "weapon", g->weapon);
    jw_int(&W, "bullets", g->bullets); jw_int(&W, "shells", g->shells); jw_int(&W, "missiles", g->missiles); jw_int(&W, "flares", g->flares); jw_int(&W, "clip", g->clip);
    jw_bool(&W, "cheat_ammo", g->cheat_ammo); jw_bool(&W, "cheat_shield", g->cheat_shield);
    { int sh = 0; flag(o, "shake", 0, &sh); if (sh) jw_num(&W, "shake", g->shake); }   /* optional (VF-14): the camera shake the port keeps apart from yaw */
    jw_close(&W, '}');
    write_ents(o, all, img);
}
static const char *state_args(const JsonObj *o, int *all) {
    for (int i = 0; i < json_count(o, "kinds"); i++) {
        const JsonField *f = json_get(o, "kinds", i); int ok = 0;
        for (int k = 1; k < GK_COUNT && f->type == J_STR; k++) ok |= !strcmp(f->str, dev_kind_name(k));
        if (!ok) return "unknown kind";
    }
    return flag(o, "all", 0, all);
}
static const char *c_state(const JsonObj *o) {
    int all, colors; const char *e = state_args(o, &all); if (!e) e = flag(o, "colors", 0, &colors);
    if (e) return e;
    if (colors) {   /* the colours come from the next drawn frame, so the reply waits for it (like `screenshot`) */
        if (*H.screen != CTL_PLAY) return "colors needs a running game";
        pend_o = *o; pend_all = all; pend = P_STATE; pend_id = cur_id; pend_has = cur_has; defer = 1; return NULL;
    }
    write_state(o, all, NULL); return NULL;
}

/* Output paths (SPEC-DEBUG-023): relative, under out/, no "..", a .png/.json name. shortcut: symlinks inside out/ are followed, upgrade if out/ is ever shared. */
static const char *out_path(const JsonObj *o, const char *def, const char *ext, char *dst, size_t n) {
    const JsonField *f = json_get(o, "path", 0);
    const char *p = f ? f->str : def;
    if (f && f->type != J_STR) return "bad path";
    size_t l = strlen(p), el = strlen(ext);
    if (l >= n || l < el + 5 || strncmp(p, "out/", 4) || strcmp(p + l - el, ext) || strstr(p, "..") || strchr(p, '\\') || strchr(p, ':')) return "path must be out/....";
    memcpy(dst, p, l + 1); return NULL;
}
static const char *c_dump(const JsonObj *o) {
    char path[256]; int all; const char *e = out_path(o, "out/ctl/state.json", ".json", path, sizeof path);
    if (!e) e = state_args(o, &all);
    if (e) return e;
    jw_begin(&W, OUT, sizeof OUT); write_state(o, all, NULL);
    if (jw_end(&W)) return "state too large";
    MakeDirectory(GetDirectoryPath(path));
    FILE *f = fopen(path, "wb"); if (!f) return "cannot write file";
    int ok = fwrite(OUT, 1, W.len, f) == W.len; ok &= fclose(f) == 0;
    begin(cur_has, cur_id, 1); jw_str(&W, "path", path);
    return ok ? NULL : "write failed";
}
static const char *c_events(const JsonObj *o) {
    double since; const char *e = num(o, "since", 0, 0, 4294967295.0, &since); if (e) return e;
    jw_open(&W, "events", '[');
    unsigned first = ring_n > RING ? ring_n - RING : 0; int trunc = 0;
    for (unsigned i = first; i < ring_n; i++) {
        const Rec *r = &ring[i % RING];
        if (r->tick <= since) continue;
        if (W.len > sizeof OUT - 2048) { trunc = 1; break; }   /* the rest: ask again with since = the last tick shown */
        jw_open(&W, NULL, '{'); jw_int(&W, "tick", r->tick); jw_str(&W, "type", EVNAME[r->type]); jw_int(&W, "arg", r->arg);
        if (r->slot >= 0) jw_int(&W, "slot", r->slot);
        jw_open(&W, "pos", '['); for (int k = 0; k < 3; k++) jw_num(&W, NULL, r->pos[k]); jw_close(&W, ']'); jw_close(&W, '}');
    }
    jw_close(&W, ']'); jw_bool(&W, "truncated", trunc);
    return NULL;
}

/* ---- screenshot / ui / level / seed ---- */
static const char *c_screenshot(const JsonObj *o) {
    char def[64]; snprintf(def, sizeof def, "out/ctl/shot-%u.png", H.g->tick);
    const char *e = out_path(o, def, ".png", shot_path, sizeof shot_path); if (e) return e;
    pend = P_SHOT; defer = 1; return NULL;
}
static const char *c_ui(const JsonObj *o) {
    const JsonField *f = json_get(o, "screen", 0);
    if (!f || f->type != J_STR) return "missing screen";
    return H.ui_goto(f->str) ? "unknown screen" : NULL;
}
static const char *c_level(const JsonObj *o) {
    double n, seed; const char *e = num(o, "n", 0, -1, 99, &n); if (!e && n == 0) e = "bad number argument"; if (!e) e = num(o, "seed", 0, 0, 4294967295.0, &seed);
    if (e) return e;
    if (!json_get(o, "n", 0)) return "missing n";
    if (H.start((int)n, json_get(o, "seed", 0) != NULL, (unsigned)seed)) return "cannot start level";
    jw_int(&W, "level", H.g->level); jw_int(&W, "seed", H.g->seed); return NULL;
}
static char RES[96];
static const char *c_seed(const JsonObj *o) {
    double v; int restart; const char *e = num(o, "value", 0, 0, 4294967295.0, &v); if (!e) e = flag(o, "restart", 1, &restart);
    if (e) return e;
    if (!json_get(o, "value", 0)) return "missing value";
    if (!restart) return "restart=false is not supported";   /* shortcut: the seed only applies by restarting; upgrade if a test needs it deferred */
    if (*H.screen != CTL_PLAY) return "no game running";
    if (dev_action(H.g, dev_find("seed_restart"), &(DevArgs){ .value = v }, RES, sizeof RES) < 0) return RES;
    jw_int(&W, "seed", H.g->seed); jw_int(&W, "tick", H.g->tick); return NULL;
}

/* ---- input / key / mouse / cheat ---- */
static const struct { const char *name; size_t off; } GI[] = {
#define F(n) { #n, offsetof(GameInput, n) }
    F(fire), F(next_weapon), F(missile), F(flare), F(bomber), F(pistol), F(loose_toggle), F(invert), F(sound_toggle), F(cheat_ammo), F(cheat_shield), F(pause), F(clear_enemy), F(quit),
#undef F
};
static const char *c_input(const JsonObj *o) {
    double ticks, ax, ay; const char *e = num(o, "ticks", 1, 1, 100000, &ticks);
    if (!e) e = num(o, "game.aim_x", 0, -320, 319, &ax);
    if (!e) e = num(o, "game.aim_y", 0, -240, 239, &ay);
    if (e) return e;
    for (int i = 0; i < o->n; i++) {
        const char *k = o->f[i].key;
        if (strncmp(k, "game.", 5) || !strcmp(k, "game.aim_x") || !strcmp(k, "game.aim_y")) continue;
        int known = 0; for (size_t j = 0; j < sizeof GI / sizeof *GI; j++) known |= !strcmp(k + 5, GI[j].name);
        if (!known) return "unknown input field";
        if (o->f[i].type != J_BOOL) return "bad boolean argument";
    }
    for (size_t j = 0; j < sizeof GI / sizeof *GI; j++) {
        char k[JSON_KEY_LEN]; snprintf(k, sizeof k, "game.%s", GI[j].name);
        const JsonField *f = json_get(o, k, 0);
        if (!f) continue;
        if (!strcmp(GI[j].name, "fire")) hold_fire = f->num ? (int)ticks : 0;
        else if (f->num) ((unsigned char *)&H.in->in)[GI[j].off] = 1;   /* one-shot edge, consumed by the next tick */
    }
    if (json_get(o, "game.aim_x", 0)) H.in->ox = (float)ax;
    if (json_get(o, "game.aim_y", 0)) H.in->oy = (float)ay;
    return NULL;
}
static int key_code(const char *n) {
    if (n[0] && !n[1] && ((n[0] >= 'A' && n[0] <= 'Z') || (n[0] >= '0' && n[0] <= '9'))) return n[0];
    static const char *D[] = { "ZERO", "ONE", "TWO", "THREE", "FOUR", "FIVE", "SIX", "SEVEN", "EIGHT", "NINE" };
    for (int i = 0; i < 10; i++) if (!strcmp(n, D[i])) return '0' + i;
    static const struct { const char *n; int k; } T[] = {
#define K(x) { #x, KEY_##x }
        K(ENTER), K(KP_ENTER), K(ESCAPE), K(SPACE), K(TAB), K(BACKSPACE), K(UP), K(DOWN), K(LEFT), K(RIGHT), K(EQUAL), K(MINUS), K(PERIOD),
        K(LEFT_CONTROL), K(RIGHT_CONTROL), K(LEFT_SHIFT), K(RIGHT_SHIFT), K(LEFT_ALT), K(RIGHT_ALT), K(CAPS_LOCK),
        K(F1), K(F2), K(F3), K(F4), K(F5), K(F6), K(F7), K(F8), K(F9), K(F10), K(F11), K(F12),
#undef K
    };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(n, T[i].n)) return T[i].k;
    return -1;
}
static const char *act_arg(const JsonObj *o, int *a) {
    const JsonField *f = json_get(o, "action", 0);
    if (!f) { *a = IN_PRESS; return NULL; }
    if (f->type == J_STR && !strcmp(f->str, "press")) *a = IN_PRESS;
    else if (f->type == J_STR && !strcmp(f->str, "down")) *a = IN_DOWN;
    else if (f->type == J_STR && !strcmp(f->str, "up")) *a = IN_UP;
    else if (f->type == J_STR && !strcmp(f->str, "move")) *a = -1;
    else return "bad action";
    return NULL;
}
static const char *c_key(const JsonObj *o) {
    const JsonField *f = json_get(o, "key", 0); int a;
    if (!f || f->type != J_STR) return "missing key";
    int k = key_code(f->str); const char *e = act_arg(o, &a);
    if (e) return e;
    if (k < 0 || a < 0) return "unknown key or action";
    in_inject_key(k, a); return NULL;
}
static const char *c_mouse(const JsonObj *o) {
    double x, y; int a = -1; const char *e = num(o, "x", 0, -100000, 100000, &x); if (!e) e = num(o, "y", 0, -100000, 100000, &y);
    if (!e && json_get(o, "action", 0)) e = act_arg(o, &a);
    if (e) return e;
    int b = -1; const JsonField *f = json_get(o, "button", 0);
    if (f) { if (f->type == J_STR && !strcmp(f->str, "left")) b = 0; else if (f->type == J_STR && !strcmp(f->str, "right")) b = 1; else return "bad button"; }
    else if (a >= 0) b = 0;
    if (*H.screen == CTL_MENU) {   /* menu coordinates are the 640x480 canvas, fitted into the window like ui.c does */
        float wx, wy; ui_canvas_to_window((float)x, (float)y, &wx, &wy); x = wx; y = wy;
    }
    in_inject_mouse((float)x, (float)y, b, a < 0 ? IN_PRESS : a); return NULL;
}
static const char *c_cheat(const JsonObj *o) {
    const JsonField *f = json_get(o, "action", 0);
    if (!f || f->type != J_STR) return "missing action";
    int id = dev_find(f->str); if (id < 0) return "unknown action";
    DevArgs a = { 0 }; double x, z, d; int on; const char *e = flag(o, "on", 1, &on);
    if (!e) e = num(o, "value", 0, -4294967296.0, 4294967296.0, &a.value);
    if (!e) e = num(o, "x", 0, -15000, 15000, &x);
    if (!e) e = num(o, "z", 0, -15000, 15000, &z);
    if (!e) e = num(o, "dist", 0, 0, 15000, &d);
    if (e) return e;
    a.on = on; a.x = x; a.z = z; a.dist = d; a.has_pos = json_get(o, "x", 0) || json_get(o, "z", 0);
    /* optional controlled-play arguments (SPEC-DEBUG-101..104); absent = the action behaves exactly as before */
    double sl, yw, pt, yy; int hd, aim, all;
    e = num(o, "slot", -1, -1, 4095, &sl); if (!e) e = num(o, "yaw", 0, -3600, 3600, &yw); if (!e) e = num(o, "pitch", 0, -90, 90, &pt);
    if (!e) e = num(o, "y", 0, -100000, 100000, &yy); if (!e) e = flag(o, "hold", 0, &hd); if (!e) e = flag(o, "aim_only", 0, &aim); if (!e) e = flag(o, "all", 0, &all);
    if (e) return e;
    a.slot = (int)sl; a.has_slot = json_get(o, "slot", 0) != NULL; a.yaw = yw; a.pitch = pt; a.y = yy; a.has_yaw = json_get(o, "yaw", 0) != NULL; a.has_pitch = json_get(o, "pitch", 0) != NULL; a.has_y = json_get(o, "y", 0) != NULL;
    a.hold = hd ? (aim ? 2 : 1) : 0; a.all = all;
    if (!strcmp(f->str, "hold")) a.hold = aim ? 2 : 1;   /* the hold action: `on` switches it, aim_only picks the mode */
    const JsonField *wp = json_get(o, "weapon", 0);
    if (wp) {
        static const char *WN[] = { "bullets", "shells", "missiles", "flares" };
        for (int i = 0; i < 4 && wp->type == J_STR; i++) if (!strcmp(wp->str, WN[i])) a.which = i + 1;
        if (!a.which) return "unknown weapon";
    }
    const JsonField *kd = json_get(o, "kind", 0);
    if (kd) { if (kd->type != J_STR || (a.value = dev_spawn_kind(kd->str)) < 0) return "unknown kind"; }
    if (kd && !strcmp(f->str, "hold")) a.kind_filter = dev_spawn_kind_gk((int)a.value);
    if (dev_action(H.g, id, &a, RES, sizeof RES) < 0) return RES;
    jw_str(&W, "result", RES); return NULL;
}

/* ---- stats / record / log_export (SPEC-DEBUG-056, 058..060) ---- */
static const char *c_stats(const JsonObj *o) {
    (void)o; const Game *g = H.g; int cnt[GK_COUNT] = { 0 };
    for (int i = 0; i < GAME_MAX_ENTS; i++) if (g->ents[i].kind && g->ents[i].active) cnt[g->ents[i].kind]++;
    jw_int(&W, "tick", g->tick); jw_int(&W, "level", g->level); jw_int(&W, "game_state", g->state);
    jw_int(&W, "enemy", g->enemy); jw_int(&W, "enemy_total", g->enemy_total); jw_int(&W, "killed", g->enemy_total - g->enemy); jw_int(&W, "shield", g->shield);
    jw_int(&W, "bullets", g->bullets); jw_int(&W, "shells", g->shells); jw_int(&W, "missiles", g->missiles); jw_int(&W, "flares", g->flares);
    jw_open(&W, "active", '{'); for (int k = 1; k < GK_COUNT; k++) if (cnt[k]) jw_int(&W, dev_kind_name(k), cnt[k]); jw_close(&W, '}');
    jw_open(&W, "events", '{'); for (int k = 0; k < NEV; k++) if (ev_count[k]) jw_int(&W, EVNAME[k], ev_count[k]); jw_close(&W, '}');
    return NULL;
}
static const char *out_dir(const JsonObj *o, const char *def, char *dst, size_t n) {   /* SPEC-DEBUG-023 for a directory */
    const JsonField *f = json_get(o, "dir", 0);
    if (f && f->type != J_STR) return "bad dir";
    const char *p = f ? f->str : def; size_t l = strlen(p);
    if (l + 16 >= n || l < 5 || strncmp(p, "out/", 4) || strstr(p, "..") || strchr(p, '\\') || strchr(p, ':')) return "dir must be out/....";
    memcpy(dst, p, l + 1); return NULL;
}
static const char *c_record_start(const JsonObj *o) {
    char def[64], dir[sizeof rec_dir]; snprintf(def, sizeof def, "out/rec/%u", H.g->tick); double every;
    const char *e = out_dir(o, def, dir, sizeof dir); if (!e) e = num(o, "every", 1, 1, 1000, &every);
    if (e) return e;
    MakeDirectory(dir); if (!DirectoryExists(dir)) return "cannot create dir";
    memcpy(rec_dir, dir, sizeof dir); rec_on = 1; rec_every = (unsigned)every; rec_n = 0; jw_str(&W, "dir", rec_dir); return NULL;
}
static const char *c_record_stop(const JsonObj *o) {
    (void)o; if (!rec_on) return "not recording";
    rec_on = 0; jw_str(&W, "dir", rec_dir); jw_int(&W, "frames", rec_n); return NULL;
}
static const char *c_audio_record_start(const JsonObj *o) {
    char def[64], p[256]; snprintf(def, sizeof def, "out/audio/rec-%u.wav", H.g->tick);
    const char *e = out_path(o, def, ".wav", p, sizeof p); if (e) return e;
    MakeDirectory(GetDirectoryPath(p));
    if (audio_record_start(p)) return "cannot record (no audio device, already recording or cannot write)";
    jw_str(&W, "path", p); return NULL;
}
static const char *c_audio_record_stop(const JsonObj *o) {
    (void)o; int rate = 0; long n = audio_record_stop(&rate); if (n < 0) return "not recording";
    jw_int(&W, "frames", n); jw_int(&W, "rate", rate); return NULL;
}
static const char *c_log_export(const JsonObj *o) {
    char def[64], path[256]; snprintf(def, sizeof def, "out/logs/ctl-%u.jsonl", H.g->tick); double last;
    const char *e = out_path(o, def, ".jsonl", path, sizeof path); if (!e) e = num(o, "last", 600, 1, RING, &last);
    if (e) return e;
    MakeDirectory(GetDirectoryPath(path));
    FILE *f = fopen(path, "wb"); if (!f) return "cannot write file";
    int lines = 0, ok = 1;
#define LINE_OUT() do { jw_end(&W); ok &= fwrite(OUT, 1, W.len, f) == W.len; lines++;   /* jw_end ends the line */ } while (0)
    jw_begin(&W, OUT, sizeof OUT); jw_str(&W, "kind", "meta"); jw_int(&W, "level", H.g->level); jw_int(&W, "seed", H.g->seed); jw_int(&W, "tick", H.g->tick); LINE_OUT();
    for (unsigned i = cring_n > CRING ? cring_n - CRING : 0; i < cring_n; i++) {
        jw_begin(&W, OUT, sizeof OUT); jw_str(&W, "kind", "cmd"); jw_int(&W, "tick", cring[i % CRING].tick); jw_str(&W, "line", cring[i % CRING].line); LINE_OUT();
    }
    for (unsigned i = tring_n > (unsigned)last ? tring_n - (unsigned)last : 0; i < tring_n; i++) {
        const TickRec *t = &tring[i % RING]; char h[12]; snprintf(h, sizeof h, "%08x", t->hash);
        jw_begin(&W, OUT, sizeof OUT); jw_str(&W, "kind", "tick"); jw_int(&W, "tick", t->tick); jw_str(&W, "hash", h);
        jw_open(&W, "events", '[');
        for (unsigned k = t->ev0 + RING >= ring_n ? t->ev0 : ring_n - RING; k < t->ev1; k++) jw_str(&W, NULL, EVNAME[ring[k % RING].type]);   /* older events were overwritten */
        jw_close(&W, ']'); LINE_OUT();
    }
#undef LINE_OUT
    ok &= fclose(f) == 0;
    begin(cur_has, cur_id, 1); jw_str(&W, "path", path); jw_int(&W, "lines", lines);
    return ok ? NULL : "write failed";
}

/* ---- subscribe (SPEC-DEBUG-082): pushed lines carry no id and an "event" key ---- */
static const char *c_subscribe(const JsonObj *o) {
    double every; int all; const char *e = num(o, "every", 1, 1, 1000, &every); if (!e) e = state_args(o, &all);
    if (e) return e;
    sub.o = *o; sub.every = (int)every; sub.on = 1; jw_int(&W, "every", sub.every); return NULL;
}
static const char *c_unsubscribe(const JsonObj *o) { (void)o; sub.on = 0; return NULL; }
static void push_entities(const Game *g) {
    int all = 0; flag(&sub.o, "all", 0, &all);
    jw_begin(&W, OUT, sizeof OUT); jw_str(&W, "event", "entities"); jw_int(&W, "tick", g->tick);
    jw_open(&W, "player", '{'); jw_num(&W, "yaw", g->yaw); jw_num(&W, "pitch", g->pitch); jw_int(&W, "shield", g->shield); jw_int(&W, "weapon", g->weapon);
    jw_int(&W, "bullets", g->bullets); jw_int(&W, "shells", g->shells); jw_int(&W, "missiles", g->missiles); jw_close(&W, '}');
    write_ents(&sub.o, all, NULL);
    jw_open(&W, "events", '[');
    for (int i = 0; i < g->n_events; i++) {
        const GameEvent *ev = &g->events[i]; if (ev->type < 0 || ev->type >= NEV) continue;
        jw_open(&W, NULL, '{'); jw_str(&W, "type", EVNAME[ev->type]); jw_int(&W, "arg", ev->arg); if (ev->slot >= 0) jw_int(&W, "slot", ev->slot);
        jw_open(&W, "pos", '['); for (int k = 0; k < 3; k++) jw_num(&W, NULL, ev->pos[k]); jw_close(&W, ']'); jw_close(&W, '}');
    }
    jw_close(&W, ']');
    if (jw_end(&W)) return;   /* shortcut: a push that does not fit in 256 KiB is dropped, use `every` or `kinds` to shrink it */
    if (obh_ctl_send(OUT, W.len) < 0) sub.on = 0;   /* the client is gone: stop building pushes for nobody */
}

static const Cmd CMDS[] = {
    { "hello", c_hello }, { "pause", c_pause }, { "step", c_step }, { "seed", c_seed }, { "level", c_level }, { "input", c_input }, { "key", c_key },
    { "mouse", c_mouse }, { "ui", c_ui }, { "screenshot", c_screenshot }, { "state", c_state }, { "dump", c_dump }, { "events", c_events }, { "cheat", c_cheat },
    { "stats", c_stats }, { "record_start", c_record_start }, { "record_stop", c_record_stop }, { "log_export", c_log_export }, { "audio_record_start", c_audio_record_start }, { "audio_record_stop", c_audio_record_stop },
    { "subscribe", c_subscribe }, { "unsubscribe", c_unsubscribe }, { "quit", c_quit }, { NULL, NULL },
};

static void dispatch(const char *line, int len) {
    JsonObj o; char err[64];
    cur_has = 0;
    { int l = len < CLEN - 1 ? len : CLEN - 1; cring[cring_n % CRING].tick = H.g->tick; memcpy(cring[cring_n % CRING].line, line, (size_t)l); cring[cring_n++ % CRING].line[l] = 0; }   /* shortcut: lines over 1 KiB are cut in the log */
    if (json_parse(line, (size_t)len, &o, err, sizeof err)) { fail(err); return; }
    const JsonField *id = json_get(&o, "id", 0);
    if (id && id->type == J_NUM && id->num == (long long)id->num) { cur_has = 1; cur_id = (long long)id->num; }
    const JsonField *c = json_get(&o, "cmd", 0);
    if (!c || c->type != J_STR) { fail("missing cmd"); return; }
    for (int i = 0; CMDS[i].name; i++) {
        if (strcmp(CMDS[i].name, c->str)) continue;
        begin(cur_has, cur_id, 1); defer = 0;
        const char *e = CMDS[i].fn(&o);
        if (e) fail(e);
        else if (defer) { pend_id = cur_id; pend_has = cur_has; }
        else send_reply();
        return;
    }
    fail("unknown cmd");
}

/* ---- main-loop hooks ---- */
int ctl_open(const CtlHost *h, const char *path) { H = *h; in_inject_only(1); is_open = obh_ctl_open(path) == 0; return is_open ? 0 : -1; }
void ctl_close(void) { obh_ctl_close(); is_open = 0; }
int ctl_paused(void) { return paused; }
float ctl_menu_dt(void) { return is_open && paused ? (pend == P_STEP && !step_done ? 1 / 60.f : 0) : -1; }   /* SPEC-DEBUG-085 */
int ctl_quit(void) { return quit; }

void ctl_frame(void) {
    if (!is_open) return;
    in_inject_begin_frame();
    if (pend == P_STEP && step_done) {
        char h[12]; snprintf(h, sizeof h, "%08x", dev_state_hash(H.g));
        begin(pend_has, pend_id, 1); jw_int(&W, "tick", H.g->tick); jw_str(&W, "hash", h); send_reply(); pend = P_NONE;
    }
    int n;
    while (pend == P_NONE && !quit && (n = obh_ctl_poll(LINE, sizeof LINE)) > 0) dispatch(LINE, n);
    if (!obh_ctl_connected()) sub.on = 0;   /* a subscription belongs to its client: the next one starts without it (SPEC-DEBUG-082) */
}

int ctl_take_steps(int play) {
    if (pend != P_STEP || step_done) return 0;
    if (!play) { if (--steps_left <= 0) step_done = 1; return 0; }
    int n = steps_left; steps_left = 0; step_done = 1; return n;
}
void ctl_tick_input(GameInput *gi) { if (hold_fire > 0) { gi->fire = 1; hold_fire--; } }
void ctl_tick_done(const Game *g) {
    if (!is_open) return;   /* called every tick of every dev run: no hashing without --control */
    if (g->tick <= last_tick) memset(ev_count, 0, sizeof ev_count);   /* the level restarted */
    last_tick = g->tick;
    unsigned ev0 = ring_n;
    for (int i = 0; i < g->n_events; i++) {
        const GameEvent *e = &g->events[i];
        ring[ring_n++ % RING] = (Rec){ g->tick, e->type, e->arg, e->slot, { e->pos[0], e->pos[1], e->pos[2] } };
        if (e->type >= 0 && e->type < NEV) ev_count[e->type]++;
    }
    tring[tring_n++ % RING] = (TickRec){ g->tick, dev_state_hash(g), ev0, ring_n };
    if (sub.on && g->tick % (unsigned)sub.every == 0) push_entities(g);
}
void ctl_after_draw(void) {
    if (!is_open) return;
    unsigned now = *H.screen == CTL_PLAY ? H.g->tick : frames++;   /* recording counts ticks in play, frames in the front-end */
    if (rec_on && (!rec_n || now - rec_last >= rec_every)) {
        char p[256]; snprintf(p, sizeof p, "%s/f%06u.png", rec_dir, rec_n);
        Image img = eng_output_image(); ExportImage(img, p); UnloadImage(img);
        rec_last = now; rec_n++;
    }
    if (pend == P_STATE) {
        Image img = eng_output_image(); pend = P_NONE;
        begin(pend_has, pend_id, 1); write_state(&pend_o, pend_all, &img); UnloadImage(img); send_reply(); return;
    }
    if (pend != P_SHOT) return;
    MakeDirectory(GetDirectoryPath(shot_path));
    Image img = eng_output_image(); int ok = ExportImage(img, shot_path), w = img.width, h = img.height; UnloadImage(img);
    pend = P_NONE;
    if (!ok) { begin(pend_has, pend_id, 0); jw_str(&W, "error", "cannot write screenshot"); send_reply(); return; }
    begin(pend_has, pend_id, 1); jw_str(&W, "path", shot_path); jw_int(&W, "w", w); jw_int(&W, "h", h); jw_int(&W, "tick", H.g->tick); send_reply();
}
