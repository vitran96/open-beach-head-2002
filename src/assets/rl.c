#include "obh/assets_rl.h"
#include <stdlib.h>
#include <string.h>

Image obh_image_to_rl(ObhImage *img) {
    Image r = { img->rgb, img->w, img->h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8 };
    img->rgb = NULL;                       /* ownership moves to raylib (UnloadImage frees) */
    return r;
}
void obh_image_black_to_alpha(Image *img) {
    if (img->format != PIXELFORMAT_UNCOMPRESSED_R8G8B8) return;
    size_t n = (size_t)img->width * img->height;
    unsigned char *s = img->data, *d = malloc(n * 4);
    if (!d) return;
    for (size_t i = 0; i < n; i++) {
        memcpy(d + i * 4, s + i * 3, 3);
        d[i * 4 + 3] = (s[i * 3] | s[i * 3 + 1] | s[i * 3 + 2]) ? 255 : 0;
    }
    free(img->data); img->data = d; img->format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
}
Image obh_map_to_rl(ObhMap *m) {
    Image r = { m->v, m->w, m->h, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE };
    m->v = NULL;
    return r;
}

/* The collision box and bare vertex lists are never drawn. */
static int visible(const ObhPoly *p) { return p->n >= 3 && p->type != OBH_PT_BOUNDINGVOL && p->type != OBH_PT_VERTICES; }
Mesh obh_geom_mesh(const ObhGeom *g, int slot, int tex) {
    Mesh m = {0};
    int cap = obh_geom_collect(g, slot, NULL, 0);
    if (cap <= 0) return m;
    int *idx = malloc((size_t)cap * sizeof *idx);
    if (!idx) return m;
    obh_geom_collect(g, slot, idx, cap);
    int tris = 0;
    for (int i = 0; i < cap; i++) {
        const ObhPoly *p = &g->polys[idx[i]];
        if (visible(p) && (tex == -2 || p->tex == tex)) tris += p->n - 2;
    }
    if (tris) {
        m.triangleCount = tris; m.vertexCount = tris * 3;
        m.vertices = calloc((size_t)m.vertexCount * 3, sizeof(float));
        m.normals = calloc((size_t)m.vertexCount * 3, sizeof(float));
        m.texcoords = calloc((size_t)m.vertexCount * 2, sizeof(float));
        m.colors = calloc((size_t)m.vertexCount * 4, 1);
        if (!m.vertices || !m.normals || !m.texcoords || !m.colors) {   /* OOM: return an empty mesh */
            free(m.vertices); free(m.normals); free(m.texcoords); free(m.colors); free(idx);
            return (Mesh){0};
        }
        int o = 0;
        for (int i = 0; i < cap; i++) {
            const ObhPoly *p = &g->polys[idx[i]];
            if (!visible(p) || !(tex == -2 || p->tex == tex)) continue;
            for (int f = 1; f + 1 < p->n; f++) {            /* fan-triangulate the convex polygon */
                const int k[3] = { 0, f, f + 1 };
                for (int c = 0; c < 3; c++, o++) {
                    const ObhVert *v = &g->verts[p->first + k[c]];
                    m.vertices[o * 3] = v->x; m.vertices[o * 3 + 1] = v->y; m.vertices[o * 3 + 2] = v->z;
                    m.normals[o * 3] = v->nx; m.normals[o * 3 + 1] = v->ny; m.normals[o * 3 + 2] = v->nz;
                    m.texcoords[o * 2] = v->u; m.texcoords[o * 2 + 1] = v->v;
                    m.colors[o * 4] = p->r; m.colors[o * 4 + 1] = p->g; m.colors[o * 4 + 2] = p->b; m.colors[o * 4 + 3] = 255;
                }
            }
        }
    }
    free(idx);
    return m;
}

Wave obh_pcm_to_wave(const ObhPcm *p) {
    Wave w = { 0 };
    w.sampleRate = (unsigned)p->rate; w.sampleSize = (unsigned)p->bits; w.channels = 1;
    w.frameCount = (unsigned)(p->bytes / (p->bits / 8));
    w.data = malloc(p->bytes);
    if (!w.data) { w.frameCount = 0; return w; }
    memcpy(w.data, p->data, p->bytes);
    if (p->bits == 8) for (size_t i = 0; i < p->bytes; i++) ((unsigned char *)w.data)[i] ^= 0x80; /* signed -> raylib unsigned */
    return w;
}
Wave obh_wave_load(const char *rel) {
    char p[1024]; Wave w = { 0 };
    return obh_asset_find(rel, p, sizeof p) ? w : LoadWave(p);
}
