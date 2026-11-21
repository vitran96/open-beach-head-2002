/* t24/r24, hmap/mmap, sonidos.dat, BeachheadIn/Out */
#include "obh/assets.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

int obh_name_dims(const char *path, int *w, int *h) {
    const char *b = strrchr(path, '/'); b = b ? b + 1 : path;
    const char *bs = strrchr(b, '\\'); if (bs) b = bs + 1;
    int found = 0;
    for (const char *p = b; *p; p++) {
        if (!isdigit((unsigned char)*p) || (p > b && isdigit((unsigned char)p[-1]))) continue;
        char *e; long a = strtol(p, &e, 10);
        if (*e == '.') e++;
        if (*e != 'x' || !isdigit((unsigned char)e[1])) continue;
        long c = strtol(e + 1, &e, 10);
        if (a > 0 && c > 0 && a < 65536 && c < 65536) { *w = (int)a; *h = (int)c; found = 1; }
    }
    return found ? 0 : -1;
}

int obh_t24_parse(const char *name, const unsigned char *buf, size_t len, ObhImage *out) {
    int w = 256, h = 256;
    obh_name_dims(name, &w, &h);                       /* no dims in name -> 256x256 */
    if ((size_t)w * h * 3 != len) { obh_seterr("t24 size != W*H*3", name); return -1; }
    out->rgb = malloc(len); if (!out->rgb) return -1;
    memcpy(out->rgb, buf, len); out->w = w; out->h = h;
    return 0;
}
int obh_t24_load(const char *rel, ObhImage *out) {
    size_t n; unsigned char *b = obh_asset_read(rel, &n);
    if (!b) return -1;
    int r = obh_t24_parse(rel, b, n, out); free(b); return r;
}
void obh_image_free(ObhImage *i) { free(i->rgb); i->rgb = NULL; }

int obh_map_parse(const char *name, const unsigned char *buf, size_t len, ObhMap *out) {
    int w, h;
    if (obh_name_dims(name, &w, &h)) { obh_seterr("map name has no WxH", name); return -1; }
    if ((size_t)w * h != len) { obh_seterr("map size != W*H", name); return -1; }
    out->v = malloc(len); if (!out->v) return -1;
    memcpy(out->v, buf, len); out->w = w; out->h = h;
    return 0;
}
int obh_map_load(const char *rel, ObhMap *out) {
    size_t n; unsigned char *b = obh_asset_read(rel, &n);
    if (!b) return -1;
    int r = obh_map_parse(rel, b, n, out); free(b); return r;
}
void obh_map_free(ObhMap *m) { free(m->v); m->v = NULL; }

static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
int obh_sonidos_parse(const unsigned char *buf, size_t len, ObhPcm *out, int *n) {
    if (len < 4) { obh_seterr("sonidos too short", ""); return -1; }
    unsigned tbl = rd32(buf);
    int cnt = (int)(tbl / 4);
    if (tbl % 4 || cnt < 1 || cnt > OBH_SONIDOS_MAX || tbl > len) { obh_seterr("sonidos bad table", ""); return -1; }
    for (int i = 0; i < cnt; i++) {
        size_t o = rd32(buf + 4 * i), end = i + 1 < cnt ? rd32(buf + 4 * (i + 1)) : len;
        if (o + 24 > len || end > len || end < o + 24) { obh_seterr("sonidos bad entry", ""); return -1; }
        size_t bytes = rd32(buf + o);
        if (bytes != end - o - 24) { obh_seterr("sonidos size mismatch", ""); return -1; }
        unsigned bits = rd32(buf + o + 16);
        out[i].rate = (int)rd32(buf + o + 12);
        out[i].bits = bits == 16 ? 16 : 8;            /* bits==0 -> signed 8-bit (likely) */
        out[i].data = buf + o + 24; out[i].bytes = bytes;
    }
    *n = cnt;
    return 0;
}

int obh_ints_parse(const char *buf, size_t len, int *out, int max) {
    Tok t = { buf, buf + len }; int n = 0;
    while (n < max && tok_int(&t, &out[n])) n++;
    return n;
}
