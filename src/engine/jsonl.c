#include "jsonl.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *p, *e; char *err; size_t en; } P;
static int fail(P *p, const char *m) { if (p->err && p->en) snprintf(p->err, p->en, "%s", m); return -1; }
static void ws(P *p) { while (p->p < p->e && (*p->p == ' ' || *p->p == '\t' || *p->p == '\r' || *p->p == '\n')) p->p++; }

static int hex4(P *p, unsigned *v) {
    if (p->e - p->p < 4) return -1;
    *v = 0;
    for (int i = 0; i < 4; i++) { int c = (unsigned char)*p->p++; if (!isxdigit(c)) return -1; *v = *v * 16 + (unsigned)(isdigit(c) ? c - '0' : (tolower(c) - 'a' + 10)); }
    return 0;
}

static int str(P *p, char *out, size_t cap) {     /* after the opening quote is expected at p->p */
    size_t n = 0;
    if (p->p >= p->e || *p->p != '"') return fail(p, "expected string");
    p->p++;
    for (;;) {
        if (p->p >= p->e) return fail(p, "unterminated string");
        unsigned char c = (unsigned char)*p->p++; unsigned u = c; int k = 1;
        if (c == '"') break;
        if (c < 0x20) return fail(p, "control char in string");
        if (c == '\\') {
            if (p->p >= p->e) return fail(p, "bad escape");
            c = (unsigned char)*p->p++; u = c;
            switch (c) {
            case '"': case '\\': case '/': break;
            case 'b': u = '\b'; break; case 'f': u = '\f'; break; case 'n': u = '\n'; break;
            case 'r': u = '\r'; break; case 't': u = '\t'; break;
            case 'u': if (hex4(p, &u) || !u || (u >= 0xD800 && u < 0xE000)) return fail(p, "bad \\u escape"); break;   /* shortcut: no surrogate pairs (non-BMP), reject */
            default: return fail(p, "bad escape");
            }
            if (c == 'u') k = u < 0x80 ? 1 : u < 0x800 ? 2 : 3;
        }
        if (n + (size_t)k >= cap) return fail(p, "string too long");
        if (k == 1) out[n] = (char)u;       /* raw bytes >= 0x80 (UTF-8 input) pass through */
        else if (k == 2) { out[n] = (char)(0xC0 | u >> 6); out[n + 1] = (char)(0x80 | (u & 63)); }
        else { out[n] = (char)(0xE0 | u >> 12); out[n + 1] = (char)(0x80 | (u >> 6 & 63)); out[n + 2] = (char)(0x80 | (u & 63)); }
        n += (size_t)k;
    }
    out[n] = 0;
    return 0;
}

static JsonField *add(P *p, JsonObj *o, const char *key) {
    if (o->n >= JSON_MAX_FIELDS) { fail(p, "too many fields"); return NULL; }
    JsonField *f = &o->f[o->n++]; memset(f, 0, sizeof *f);
    snprintf(f->key, sizeof f->key, "%s", key);
    return f;
}

static int scalar(P *p, JsonObj *o, const char *key) {
    ws(p);
    if (p->p >= p->e) return fail(p, "unexpected end");
    JsonField *f = add(p, o, key); if (!f) return -1;
    if (*p->p == '"') { f->type = J_STR; return str(p, f->str, sizeof f->str); }
    size_t left = (size_t)(p->e - p->p);
    if (left >= 4 && !strncmp(p->p, "true", 4)) { f->type = J_BOOL; f->num = 1; p->p += 4; return 0; }
    if (left >= 5 && !strncmp(p->p, "false", 5)) { f->type = J_BOOL; p->p += 5; return 0; }
    char t[40]; size_t n = 0;
    while (p->p < p->e && n < sizeof t - 1 && strchr("+-0123456789.eE", *p->p)) t[n++] = *p->p++;
    t[n] = 0;
    char *end; f->type = J_NUM; f->num = strtod(t, &end);
    if (!n || *end || !isfinite(f->num)) return fail(p, "bad value");
    return 0;
}

static int object(P *p, JsonObj *o, const char *prefix) {
    char key[JSON_KEY_LEN], full[JSON_KEY_LEN];
    ws(p);
    if (p->p >= p->e || *p->p != '{') return fail(p, "expected object");
    p->p++; ws(p);
    if (p->p < p->e && *p->p == '}') { p->p++; return 0; }
    for (;;) {
        ws(p);
        if (str(p, key, sizeof key)) return -1;
        if ((size_t)snprintf(full, sizeof full, "%s%s", prefix, key) >= sizeof full) return fail(p, "key too long");
        ws(p);
        if (p->p >= p->e || *p->p++ != ':') return fail(p, "expected ':'");
        ws(p);
        if (p->p < p->e && *p->p == '{') { if (*prefix) return fail(p, "nesting too deep"); if (strlen(full) + 2 > sizeof full) return fail(p, "key too long"); strcat(full, "."); if (object(p, o, full)) return -1; }
        else if (p->p < p->e && *p->p == '[') {
            p->p++; ws(p);
            if (p->p < p->e && *p->p == ']') p->p++;
            else for (;;) {
                if (p->p < p->e && (*p->p == '[' || *p->p == '{')) return fail(p, "nested array element");
                if (scalar(p, o, full)) return -1;
                ws(p);
                if (p->p < p->e && *p->p == ',') { p->p++; continue; }
                if (p->p < p->e && *p->p == ']') { p->p++; break; }
                return fail(p, "expected ',' or ']'");
            }
        } else if (scalar(p, o, full)) return -1;
        ws(p);
        if (p->p < p->e && *p->p == ',') { p->p++; continue; }
        if (p->p < p->e && *p->p == '}') { p->p++; return 0; }
        return fail(p, "expected ',' or '}'");
    }
}

int json_parse(const char *s, size_t len, JsonObj *o, char *err, size_t errn) {
    P p = { s, s + len, err, errn };
    o->n = 0;
    if (len > JSON_MAX_LINE) return fail(&p, "line too long");
    if (object(&p, o, "")) return -1;
    ws(&p);
    return p.p == p.e ? 0 : fail(&p, "trailing characters");
}

const JsonField *json_get(const JsonObj *o, const char *key, int idx) {
    for (int i = 0; i < o->n; i++) if (!strcmp(o->f[i].key, key) && idx-- == 0) return &o->f[i];
    return NULL;
}
int json_count(const JsonObj *o, const char *key) {
    int c = 0;
    for (int i = 0; i < o->n; i++) c += !strcmp(o->f[i].key, key);
    return c;
}

static void put(JsonW *w, const char *fmt, ...) {
    if (w->err) return;
    va_list a; va_start(a, fmt);
    int r = vsnprintf(w->buf + w->len, w->cap - w->len, fmt, a);
    va_end(a);
    if (r < 0 || (size_t)r >= w->cap - w->len) w->err = 1; else w->len += (size_t)r;
}
static void jstr(JsonW *w, const char *s) {
    put(w, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') put(w, "\\%c", c);
        else if (c < 0x20) put(w, "\\u%04x", c);
        else put(w, "%c", c);
    }
    put(w, "\"");
}
static void key(JsonW *w, const char *k) { put(w, w->n++ ? "," : ""); if (k) { jstr(w, k); put(w, ":"); } }   /* k NULL: array element */
void jw_begin(JsonW *w, char *buf, size_t cap) { *w = (JsonW){ buf, cap, 0, 0, 0 }; put(w, "{"); }
void jw_bool(JsonW *w, const char *k, int v) { key(w, k); put(w, v ? "true" : "false"); }
void jw_int(JsonW *w, const char *k, long long v) { key(w, k); put(w, "%lld", v); }
void jw_num(JsonW *w, const char *k, double v) { key(w, k); put(w, isfinite(v) ? "%.9g" : "null", v); }
void jw_str(JsonW *w, const char *k, const char *v) { key(w, k); jstr(w, v); }
void jw_open(JsonW *w, const char *k, char c) { key(w, k); put(w, "%c", c); w->n = 0; }
void jw_close(JsonW *w, char c) { put(w, "%c", c); w->n = 1; }
int jw_end(JsonW *w) { put(w, "}\n"); return w->err ? -1 : 0; }
