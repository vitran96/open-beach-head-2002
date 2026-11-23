#include "ctl.h"
#include "engine/jsonl.h"
#include "game/game_dev.h"
#include "obh/platform.h"
#include <raylib.h>
#include <stdio.h>
#include <string.h>

static CtlHost H;
static int is_open, paused, quit, defer;
static enum { P_NONE, P_STEP, P_SHOT } pend;
static long long cur_id, pend_id; static int cur_has, pend_has;
static int steps_left, step_done;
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

static const Cmd CMDS[] = {
    { "hello", c_hello }, { "pause", c_pause }, { "step", c_step }, { "quit", c_quit }, { NULL, NULL },
};

static void dispatch(const char *line, int len) {
    JsonObj o; char err[64];
    cur_has = 0;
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
int ctl_open(const CtlHost *h, const char *path) { H = *h; is_open = obh_ctl_open(path) == 0; return is_open ? 0 : -1; }
void ctl_close(void) { obh_ctl_close(); is_open = 0; }
int ctl_paused(void) { return paused; }
int ctl_quit(void) { return quit; }

void ctl_frame(void) {
    if (!is_open) return;
    in_inject_begin_frame();
    if (pend == P_STEP && step_done) {
        begin(pend_has, pend_id, 1); jw_int(&W, "tick", H.g->tick); send_reply(); pend = P_NONE;
    }
    int n;
    while (pend == P_NONE && !quit && (n = obh_ctl_poll(LINE, sizeof LINE)) > 0) dispatch(LINE, n);
}

int ctl_take_steps(int play) {
    if (pend != P_STEP || step_done) return 0;
    if (!play) { if (--steps_left <= 0) step_done = 1; return 0; }
    int n = steps_left; steps_left = 0; step_done = 1; return n;
}
void ctl_tick_input(GameInput *gi) { (void)gi; }
void ctl_tick_done(const Game *g) { (void)g; }
void ctl_after_draw(void) {}
