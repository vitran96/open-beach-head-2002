#include "obh/assets.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

#define GROW(arr, n, cap) do { if ((n) >= (cap)) { (cap) = (cap) ? (cap) * 2 : 64; \
    void *q_ = realloc((arr), (size_t)(cap) * sizeof *(arr)); if (!q_) goto oom; (arr) = q_; } } while (0)

int obh_shape_parse(const char *buf, size_t len, ObhShapeData *s) {
    memset(s, 0, sizeof *s);
    Tok t = { buf, buf + len }; char w[64];
    int cs = 0, cp = 0, cv = 0, in = 0, part = -1;
    float scale = 1, tr[3] = {0};
    while (tok_word(&t, w, sizeof w)) {
        if (!strcmp(w, "End")) break;
        else if (!strcmp(w, "Object")) {
            GROW(s->shapes, s->n_shapes, cs);
            s->shapes[s->n_shapes++] = (ObhShape){ s->n_polys, 0, 0 };
            in = 1; part = -1; scale = 1; memset(tr, 0, sizeof tr);
        }
        else if (!strcmp(w, "ObjectEnd")) in = 0;
        else if (in && !strcmp(w, "Part")) { char n[64]; tok_word(&t, n, sizeof n); part = s->shapes[s->n_shapes - 1].n_parts++; }
        else if (in && !strcmp(w, "Scale")) tok_flt(&t, &scale);
        else if (in && !strcmp(w, "Translate")) { for (int i = 0; i < 3; i++) tok_flt(&t, &tr[i]); }
        else if (in && !strcmp(w, "P")) {
            int n; if (!tok_int(&t, &n) || n < 0 || n > 64) { obh_seterr("bad P", ""); goto fail; }
            GROW(s->polys, s->n_polys, cp);
            s->polys[s->n_polys++] = (ObhShapePoly){ s->n_verts, n, part };
            s->shapes[s->n_shapes - 1].n_poly++;
            for (int i = 0; i < n; i++) {
                float f[3];
                for (int j = 0; j < 3; j++) if (!tok_flt(&t, &f[j])) { obh_seterr("bad vertex", ""); goto fail; }
                if (s->n_verts >= cv) { cv = cv ? cv * 2 : 256; float *q = realloc(s->verts, (size_t)cv * 3 * sizeof *q); if (!q) goto oom; s->verts = q; }
                for (int j = 0; j < 3; j++) s->verts[s->n_verts * 3 + j] = f[j] * scale + tr[j];
                s->n_verts++;
            }
        }
    }
    return 0;
oom: obh_seterr("out of memory", "");
fail: obh_shape_free(s); return -1;
}
int obh_shape_load(const char *rel, ObhShapeData *s) {
    size_t n; unsigned char *b = obh_asset_read(rel, &n);
    if (!b) return -1;
    int r = obh_shape_parse((char *)b, n, s); free(b); return r;
}
void obh_shape_free(ObhShapeData *s) { free(s->shapes); free(s->polys); free(s->verts); memset(s, 0, sizeof *s); }
