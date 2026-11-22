/* Parser robustness: every parser gets every truncation and many mutations of a small synthetic seed. Must not crash/leak/overflow. */
#include "obh/assets_rl.h"
#include "../fuzz.h"
#include <stdio.h>

#define N_MUT 3000
static const char GEOM[] =
    "Object 2 Visible 1 Translate 1 2 3 Rotate 0 90 0 Color 10 20 30 SetTexture 7 TextureScale 100 PolyType TexturedL Polygon 4\n"
    "0 0 0 0 1 0 0 0 1 0 0 0 1 0 100 0 1 1 0 0 1 0 100 100 0 1 0 0 1 0 0 100 ObjectEnd\n"
    "ObjectInc Link -1 PolyType Smooth Polygon 3 0 0 0 255 1 0 0 0 0 1 0 51 ObjectEnd\n"
    "Object 5 Instance -3 ObjectEnd Object 6 Copy -1 ObjectEnd TextureMap Sky1.t24 3 24 256 256 Film 9 S.t24 207 24 128 128 End";
static const char SHAPE[] = "Object Part body P 3 0 0 0 1 0 0 0 1 0 P 3 0 0 1 1 0 1 0 1 1 Part e P 3 5 5 5 6 5 5 5 6 5 ObjectEnd "
                            "Object Part x Translate 1 1 1 Scale 2 P 3 1 1 1 1 1 1 1 1 1 ObjectEnd End";
static const char LEVEL[] = "Ammo 900 5 10 0\nAggression 3 4 5 6\nDaytime\nSpotlight\nObject TANK Delay 100 ObjectInc North\n"
                            "Object C130 passes 0 troops1 99 troops2 3 hdrop 2 ObjectInc far\nObject APC3 ObjectInc ObjectInc West\nEnd";

static int fails;
static void check_geom(const char *b, size_t n) {
    ObhGeom g;
    if (obh_geom_parse(b, n, &g)) return;
    for (int s = -2; s < g.n_objects + 2; s++) {
        int idx[8]; obh_geom_collect(&g, s, idx, 8);
        Mesh m = obh_geom_mesh(&g, s, -2);
        free(m.vertices); free(m.normals); free(m.texcoords); free(m.colors);
    }
    obh_geom_free(&g);
}
static void check_shape(const char *b, size_t n) { ObhShapeData d; if (!obh_shape_parse(b, n, &d)) obh_shape_free(&d); }
static void check_level(const char *b, size_t n) { ObhLevel l; obh_level_parse(b, n, &l); for (int s = -1; s < 0xdc; s++) obh_unit_exists(&l, s); }
static void check_ints(const char *b, size_t n) { int v[8]; obh_ints_parse(b, n, v, 8); }

static void text_fuzz(const char *name, const char *seed, void (*f)(const char *, size_t)) {
    size_t n = strlen(seed);
    for (size_t k = 0; k <= n; k++) { unsigned char *p = fz_dup((const unsigned char *)seed, k); f((char *)p, k); free(p); }
    for (int i = 0; i < N_MUT; i++) {
        unsigned char *p = fz_dup((const unsigned char *)seed, n); fz_mutate(p, n); f((char *)p, n); free(p);
    }
    printf("fuzz %s ok\n", name);
}

static void bin_fuzz(void) {
    unsigned char s[64] = { 0 };
    #define W32(o, v) do { unsigned x_ = (v); for (int i_ = 0; i_ < 4; i_++) s[(o) + i_] = (unsigned char)(x_ >> (8 * i_)); } while (0)
    W32(0, 8); W32(4, 32); W32(8, 4); W32(20, 44100); W32(24, 16); W32(32, 2); W32(44, 8000);
    for (int i = 0; i < N_MUT + (int)sizeof s; i++) {
        size_t n = i < (int)sizeof s ? (size_t)i : sizeof s;
        unsigned char *p = fz_dup(s, n); if (i >= (int)sizeof s) fz_mutate(p, n);
        ObhPcm pcm[OBH_SONIDOS_MAX]; int c = 0;
        if (!obh_sonidos_parse(p, n, pcm, &c)) for (int k = 0; k < c; k++) { Wave w = obh_pcm_to_wave(&pcm[k]); free(w.data); }
        free(p);
    }
    static const char *const names[] = { "a4x2.t24", "Sky1.t24", "M3x2.mmap", "noDims.mmap", "x65535x65535.t24", "x0x5.t24", "9999999999x2.t24", "" };
    for (int i = 0; i < 8; i++) for (size_t n = 0; n < 30; n++) {
        unsigned char *p = fz_dup(s, n); ObhImage im; ObhMap m;
        if (!obh_t24_parse(names[i], p, n, &im)) obh_image_free(&im);
        if (!obh_map_parse(names[i], p, n, &m)) obh_map_free(&m);
        free(p);
    }
    puts("fuzz sonidos/t24/map ok");
}

int main(void) {
    text_fuzz("geom", GEOM, check_geom); text_fuzz("shape", SHAPE, check_shape);
    text_fuzz("level", LEVEL, check_level); text_fuzz("ints", "1\r\n800\r\n1\r\n0\r\n1\r\n16\r\n", check_ints);
    bin_fuzz();
    return fails;
}
