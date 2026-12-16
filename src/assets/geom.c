/* Geometry.3D text script -> ObhGeom. Lights/render states are skipped (their args are
   just unknown words). */
#include "obh/assets.h"
#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SLOT 4096
static const struct { const char *name; int k; } PT[OBH_PT_COUNT] = {
    {"BoundingVol", 3}, {"Smooth", 4}, {"SmoothL", 6}, {"Vertices", 3}, {"Textured", 6}, {"TxtrAlpha", 6},
    {"SortTxtr", 6}, {"TexturedL", 8}, {"ConvertTexturedL", 8}, {"Reflected", 6}, {"ReflectedL", 6} };

#define GROW(arr, n, cap) do { if ((n) >= (cap)) { (cap) = (cap) ? (cap) * 2 : 64; \
    void *q_ = realloc((arr), (size_t)(cap) * sizeof *(arr)); if (!q_) goto oom; (arr) = q_; } } while (0)

static int rel(int k, int cur) { return k < 0 ? cur + k : k; }

int obh_geom_parse(const char *buf, size_t len, ObhGeom *g) {
    memset(g, 0, sizeof *g);
    Tok t = { buf, buf + len }; char w[64];
    int cap_p = 0, cap_v = 0, cap_t = 0, cur = -1, last = -1, ptype = OBH_PT_TEXTUREDL;
    int tex = -1, tex_prev = -1, tscale = 255, tmode = 1, has_adj = 0, pre = 0;
    float adj_a = 0.0f, adj_b = 1.0f, adj_c = 1.0f;
    unsigned char col[3] = { 255, 255, 255 };
    g->objects = calloc(MAX_SLOT, sizeof *g->objects); if (!g->objects) goto oom;
    while (tok_word(&t, w, sizeof w)) {
        if (!strcmp(w, "End")) break;
        else if (!strcmp(w, "Object") || !strcmp(w, "ObjectInc")) {
            int n = last + 1;
            if (w[6] == 0 && !tok_int(&t, &n)) { obh_seterr("Object without number", ""); goto fail; }
            if (n < 0 || n >= MAX_SLOT) { obh_seterr("object slot out of range", ""); goto fail; }
            cur = last = n; pre = 0;
            ObhObject *o = &g->objects[n];
            memset(o, 0, sizeof *o);
            o->used = o->visible = 1; o->link = o->instance = o->copy = -1; o->first_poly = g->n_polys;
            if (n >= g->n_objects) g->n_objects = n + 1;
        }
        else if (!strcmp(w, "ObjectEnd")) cur = -1;
        else if (cur >= 0 && !strcmp(w, "Visible")) { int v; if (tok_int(&t, &v)) g->objects[cur].visible = v; }
        else if (cur >= 0 && !strcmp(w, "Translate")) { for (int i = 0; i < 3; i++) tok_flt(&t, &g->objects[cur].translate[i]); }
        else if (cur >= 0 && !strcmp(w, "Rotate")) { for (int i = 0; i < 3; i++) tok_flt(&t, &g->objects[cur].rotate[i]); }
        else if (cur >= 0 && (!strcmp(w, "Link") || !strcmp(w, "Instance") || !strcmp(w, "Copy"))) {
            int k; if (!tok_int(&t, &k)) continue;
            int *dst = w[0] == 'L' ? &g->objects[cur].link : w[0] == 'I' ? &g->objects[cur].instance : &g->objects[cur].copy;
            *dst = rel(k, cur);
        }
        else if (!strcmp(w, "Color")) { int c[3] = {255, 255, 255}; for (int i = 0; i < 3; i++) tok_int(&t, &c[i]); for (int i = 0; i < 3; i++) col[i] = (unsigned char)c[i]; pre++; }
        else if (!strcmp(w, "SetTexture")) { if (tok_int(&t, &tex)) { tex_prev = tex; int a; if (tok_int(&t, &a)) tok_int(&t, &tmode); } pre++; }
        else if (!strcmp(w, "SetTextureInc")) { tex = ++tex_prev; int a; if (tok_int(&t, &a)) tok_int(&t, &tmode); pre++; }
        else if (!strcmp(w, "DisableTexture")) { tex = -1; pre++; }
        else if (!strcmp(w, "TextureScale")) { int s; if (tok_int(&t, &s) && s > 0) tscale = s; }
        else if (!strcmp(w, "TxtrAdjust")) {
            float a, b, c;
            if (tok_flt(&t, &a) && tok_flt(&t, &b) && tok_flt(&t, &c)) { adj_a = a; adj_b = b; adj_c = c; has_adj = 1; }
        }
        else if (!strcmp(w, "PolyType")) {
            char n[64]; int i; if (!tok_word(&t, n, sizeof n)) goto fail;
            for (i = 0; i < OBH_PT_COUNT && strcmp(n, PT[i].name); i++);
            if (i == OBH_PT_COUNT) { obh_seterr("unknown PolyType", n); goto fail; }
            ptype = i;
        }
        else if (!strcmp(w, "Polygon")) {
            int n; if (cur < 0 || !tok_int(&t, &n) || n < 0 || n > 64) { obh_seterr("bad Polygon", ""); goto fail; }
            GROW(g->polys, g->n_polys, cap_p);
            ObhPoly *p = &g->polys[g->n_polys++];
            *p = (ObhPoly){ ptype, g->n_verts, n, tex, col[0], col[1], col[2], (unsigned char)tmode, (unsigned char)(pre > 255 ? 255 : pre) };
            pre = 0;
            int k = PT[ptype].k;
            for (int i = 0; i < n; i++) {
                float f[8] = {0};
                for (int j = 0; j < k; j++) if (!tok_flt(&t, &f[j])) { obh_seterr("bad vertex", ""); goto fail; }
                GROW(g->verts, g->n_verts, cap_v);
                ObhVert v = { f[0], f[1], f[2], 0, 0, 0, 0, 0, 0 };
                switch (ptype) {
                case OBH_PT_SMOOTH: v.intensity = f[3] / 255; break;
                case OBH_PT_SMOOTHL: case OBH_PT_REFLECTED: case OBH_PT_REFLECTEDL: v.nx = f[3]; v.ny = f[4]; v.nz = f[5]; break;
                case OBH_PT_TEXTURED: case OBH_PT_TXTRALPHA: case OBH_PT_SORTTXTR:
                    v.intensity = f[3] / 255; v.u = f[4] / tscale; v.v = f[5] / tscale; break;
                case OBH_PT_TEXTUREDL:
                    v.nx = f[3]; v.ny = f[4]; v.nz = f[5]; v.u = f[6] / tscale; v.v = f[7] / tscale; break;
                case OBH_PT_CONVERTTEXTUREDL:
                    v.nx = f[3]; v.ny = f[4]; v.nz = f[5];
                    if (has_adj) {
                        v.u = adj_b != 0.0f ? (f[6] + adj_a) / adj_b : 0.0f;
                        v.v = adj_c != 0.0f ? f[7] / adj_c : 0.0f;
                    } else {
                        v.u = f[6] / tscale; v.v = f[7] / tscale;
                    }
                    break;
                }
                g->verts[g->n_verts++] = v;
            }
            g->objects[cur].n_poly = g->n_polys - g->objects[cur].first_poly;
        }
        else if (!strcmp(w, "TextureMap") || !strcmp(w, "ColorKeyed") || !strcmp(w, "Animated") || !strcmp(w, "Film")) {
            ObhTexDecl d = {0}; int anim = w[0] == 'A' || w[0] == 'F';
            d.kind = w[0] == 'T' ? OBH_TEX_MAP : w[0] == 'C' ? OBH_TEX_COLORKEYED : w[0] == 'A' ? OBH_TEX_ANIMATED : OBH_TEX_FILM;
            d.frames = 1;
            char f[64]; int ok = 1;
            if (anim) ok = tok_int(&t, &d.slot);
            ok = ok && tok_word(&t, f, sizeof f);
            if (ok) snprintf(d.file, sizeof d.file, "%s", f);
            if (ok && anim) ok = tok_int(&t, &d.frames);
            if (ok && !anim) ok = tok_int(&t, &d.slot);
            ok = ok && tok_int(&t, &d.bpp) && tok_int(&t, &d.w) && tok_int(&t, &d.h);
            if (!ok) { obh_seterr("bad texture declaration", ""); goto fail; }
            GROW(g->texdecls, g->n_texdecls, cap_t);
            g->texdecls[g->n_texdecls++] = d;
        }
    }
    return 0;
oom: obh_seterr("out of memory", "");
fail: obh_geom_free(g); return -1;
}

int obh_geom_load(const char *rel_, ObhGeom *g) {
    size_t n; unsigned char *b = obh_asset_read(rel_, &n);
    if (!b) return -1;
    int r = obh_geom_parse((char *)b, n, g); free(b); return r;
}
void obh_geom_free(ObhGeom *g) {
    free(g->objects); free(g->polys); free(g->verts); free(g->texdecls); memset(g, 0, sizeof *g);
}

static int collect(const ObhGeom *g, int slot, int *idx, int cap, int n, int depth) {
    if (slot < 0 || slot >= g->n_objects || !g->objects[slot].used || depth > 16) return n;   /* Copy chains run 12 deep (shadow objects 250..261) */
    const ObhObject *o = &g->objects[slot];
    int src = o->instance >= 0 ? o->instance : slot;   /* Instance reuses the other object's geometry */
    if (src != slot) return collect(g, src, idx, cap, n, depth + 1);
    for (int i = 0; i < o->n_poly; i++) { if (n < cap) idx[n] = o->first_poly + i; n++; }
    return o->copy >= 0 ? collect(g, o->copy, idx, cap, n, depth + 1) : n;
}
int obh_geom_collect(const ObhGeom *g, int slot, int *idx, int cap) { return collect(g, slot, idx, cap, 0, 0); }
