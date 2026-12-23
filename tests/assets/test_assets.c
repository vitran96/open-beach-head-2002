/* Unit tests on synthetic fixtures (no game data). */
#include "obh/assets_rl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../compat.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define PARSE(f, s, ...) f(s, strlen(s), __VA_ARGS__)

static void test_dims(void) {
    int w = 0, h = 0;
    CHECK(obh_name_dims("x/Soldiers128x29808.t24", &w, &h) == 0 && w == 128 && h == 29808);
    CHECK(obh_name_dims("Boxes128.x128.t24", &w, &h) == 0 && w == 128 && h == 128);
    CHECK(obh_name_dims("HMap1501x1501.hmap", &w, &h) == 0 && w == 1501 && h == 1501);
    CHECK(obh_name_dims("TerrainClose01.t24", &w, &h) != 0);
    CHECK(obh_name_dims("dir2x3/Sky1.t24", &w, &h) != 0);   /* directories are ignored */
}

static void test_images(void) {
    unsigned char px[4 * 2 * 3]; for (int i = 0; i < 24; i++) px[i] = i < 3 ? 0 : (unsigned char)i;
    ObhImage im;
    CHECK(obh_t24_parse("a4x2.t24", px, sizeof px, &im) == 0 && im.w == 4 && im.h == 2 && im.rgb[5] == 5);
    Image r = obh_image_to_rl(&im);
    CHECK(r.width == 4 && r.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8 && im.rgb == NULL);
    obh_image_black_to_alpha(&r);
    CHECK(r.format == PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 && ((unsigned char *)r.data)[3] == 0 && ((unsigned char *)r.data)[7] == 255);
    UnloadImage(r);
    CHECK(obh_t24_parse("a4x2.t24", px, 23, &im) != 0);       /* size mismatch */
    unsigned char *big = calloc(256 * 256 * 3, 1);
    CHECK(obh_t24_parse("Sky1.t24", big, 256 * 256 * 3, &im) == 0 && im.w == 256);   /* default dims */
    obh_image_free(&im); free(big);
    unsigned char m[6] = { 1, 2, 3, 4, 5, 6 }; ObhMap mp;
    CHECK(obh_map_parse("M3x2.mmap", m, 6, &mp) == 0 && mp.w == 3 && mp.v[5] == 6);
    obh_map_free(&mp);
    CHECK(obh_map_parse("noDims.mmap", m, 6, &mp) != 0);
}

static void test_geom(void) {
    const char *s =
        "POLY\n/*** Test ***/ //Object 99\nObject 2\nVisible 0\nTranslate 1 2 3\nColor 10 20 30\n"
        "SetTexture 7 0 1\nTextureScale 100 127\nPolyType TexturedL\nPolygon 4\n"
        "0 0 0 0 1 0 0 0\n1 0 0 0 1 0 100 0\n1 1 0 0 1 0 100 100\n0 1 0 0 1 0 0 100\nObjectEnd\n"
        "ObjectInc\nLink -1\nDisableTexture PolyType Smooth Polygon 3\n0 0 0 255\n1 0 0 0\n0 1 0 51\nObjectEnd\n"
        "Object 5 Instance -3 ObjectEnd\nObject 6 Copy -1 ObjectEnd\n"
        "TextureMap Sky1.t24 3 24 256 256\nFilm 9 Soldiers128x29808.t24 207 24 128 128\nEnd\nObject 50\n";
    ObhGeom g;
    CHECK(PARSE(obh_geom_parse, s, &g) == 0);
    CHECK(g.n_objects == 7 && g.objects[2].used && !g.objects[2].visible && g.objects[2].translate[2] == 3);
    CHECK(!g.objects[0].used && g.objects[2].n_poly == 1 && g.n_polys == 2);
    CHECK(g.polys[0].tex == 7 && g.polys[0].n == 4 && g.polys[0].g == 20 && g.verts[2].u == 1.0f && g.verts[2].v == 1.0f);
    CHECK(g.objects[3].used && g.objects[3].link == 2);            /* ObjectInc = last+1, Link -1 relative */
    CHECK(g.polys[1].tex == -1 && g.polys[1].type == OBH_PT_SMOOTH && g.verts[g.polys[1].first + 2].intensity == 0.2f);
    CHECK(g.objects[5].instance == 2);
    int idx[8];
    CHECK(obh_geom_collect(&g, 5, idx, 8) == 1 && idx[0] == 0);   /* Instance reuses geometry */
    CHECK(obh_geom_collect(&g, 6, idx, 8) == 1 && idx[0] == 0);   /* Copy splices the target in */
    CHECK(g.n_texdecls == 2 && g.texdecls[0].slot == 3 && g.texdecls[1].kind == OBH_TEX_FILM && g.texdecls[1].frames == 207 && g.texdecls[1].slot == 9);
    Mesh m = obh_geom_mesh(&g, 2, 7);                              /* quad -> 2 triangles */
    CHECK(m.triangleCount == 2 && m.vertexCount == 6 && m.colors[0] == 10);
    UnloadMesh(m);
    Mesh e = obh_geom_mesh(&g, 2, -1);
    CHECK(e.vertexCount == 0);
    obh_geom_free(&g);
    CHECK(PARSE(obh_geom_parse, "Object 0 PolyType BoundingVol Polygon 3 0 0 0 1 0 0 0 1 0 PolyType Smooth Polygon 3 0 0 0 255 1 0 0 0 0 1 0 51 ObjectEnd", &g) == 0);
    Mesh box = obh_geom_mesh(&g, 0, -2);                           /* the collision box is not drawn */
    CHECK(g.n_polys == 2 && box.triangleCount == 1);
    UnloadMesh(box); obh_geom_free(&g);
    CHECK(PARSE(obh_geom_parse, "Object 0 PolyType Bogus ObjectEnd", &g) != 0);
    CHECK(PARSE(obh_geom_parse, "Polygon 3 ", &g) != 0);          /* polygon outside object */

    const char *ta =
        "Object 0 TextureScale 100 100\n"
        "PolyType ConvertTexturedL Polygon 1 0 0 0 0 1 0 50 40\n"
        "TxtrAdjust 10 200 400\n"
        "Polygon 1 0 0 0 0 1 0 50 40\n"
        "PolyType TexturedL Polygon 1 0 0 0 0 1 0 50 40\n"
        "TxtrAdjust 1 0 0\n"
        "PolyType ConvertTexturedL Polygon 1 0 0 0 0 1 0 50 40\n"
        "ObjectEnd End\n";
    CHECK(PARSE(obh_geom_parse, ta, &g) == 0 && g.n_verts == 4);
    CHECK(g.verts[0].u == 0.5f && g.verts[0].v == 0.4f);           /* absent TxtrAdjust: falls back to tscale */
    CHECK(g.verts[1].u == 0.3f && g.verts[1].v == 0.1f);           /* (50 + 10) / 200, 40 / 400 */
    CHECK(g.verts[2].u == 0.5f && g.verts[2].v == 0.4f);           /* TexturedL ignores TxtrAdjust */
    CHECK(g.verts[3].u == 0.0f && g.verts[3].v == 0.0f);           /* zero-divisor guard */
    obh_geom_free(&g);
}

static void test_shape(void) {
    const char *s = "/*** Tank ***/ Object Part body P 3 0 0 0 1 0 0 0 1 0 P 3 0 0 1 1 0 1 0 1 1 Part engines,tank P 3 5 5 5 6 5 5 5 6 5 ObjectEnd\n"
                    "Object Part x Translate 1 1 1 Scale 2 P 3 1 1 1 1 1 1 1 1 1 ObjectEnd End Object";
    ObhShapeData d;
    CHECK(PARSE(obh_shape_parse, s, &d) == 0);
    CHECK(d.n_shapes == 2 && d.shapes[0].n_poly == 3 && d.shapes[0].n_parts == 2 && d.polys[2].part == 1 && d.n_polys == 4);
    CHECK(d.verts[3 * (d.polys[3].first)] == 3.0f);                 /* 1*2+1 */
    obh_shape_free(&d);
    CHECK(PARSE(obh_shape_parse, "Object P 3 1 2", &d) != 0);
}

static void test_level(void) {
    const char *s =
        "//Delay 5\nAmmo 900 5 10 0\nAggression 3 4 5 6\nSpotlight\nDaytime\nSpotlight\nCrosshair\nAltGun AltGun2\n"
        "Object TANK Delay 100 ObjectInc Delay 0 ObjectInc North South\n"
        "Object JET Far Nightime ObjectInc East\n"
        "Object C130 passes 0 troops1 99 troops2 3 mdrop hdrop 2 ObjectInc pasess 4 far\n"
        "Object APC3 ObjectInc ObjectInc ObjectInc ObjectInc ObjectInc West\n"
        "End Object TANK Delay 7";
    ObhLevel l;
    CHECK(PARSE(obh_level_parse, s, &l) == 0);
    CHECK(l.ammo[0] == 500 && l.ammo[1] == 5 && l.aggression[3] == 56 && l.altgun == 2);
    CHECK(l.has_aggression && l.aggression[0] == 323 && l.aggression[1] == 504 && l.aggression[2] == 45);   /* raw + 320/500/40/50 */
    CHECK(l.daytime && l.spotlight);                                   /* first Spotlight came before Daytime */
    ObhLevel l2; CHECK(PARSE(obh_level_parse, "Daytime Spotlight End", &l2) == 0 && !l2.spotlight);
    CHECK(!l2.has_aggression && l2.aggression[0] == 1 && l2.aggression[1] == 3 && l2.aggression[2] == 3 && l2.aggression[3] == 3);   /* no line: raw defaults, windows shut */
    /* a short line keeps the previous values for the missing numbers and still adds all four offsets, as the original (0x429E97: the offsets follow the scan whatever it read); a second line adds them again */
    ObhLevel l3; CHECK(PARSE(obh_level_parse, "Aggression 2 End", &l3) == 0 && l3.aggression[0] == 322 && l3.aggression[1] == 503 && l3.aggression[2] == 43 && l3.aggression[3] == 53);
    CHECK(PARSE(obh_level_parse, "Aggression 2 Aggression 1 End", &l3) == 0 && l3.aggression[0] == 321 && l3.aggression[1] == 1003);
    CHECK(obh_unit_exists(&l, 0x25) && l.units[0x25].delay == 100 && !obh_unit_exists(&l, 0x26) && obh_unit_exists(&l, 0x27));
    CHECK(l.side[0] == 2 && l.side[2] == 3 && l.side[1] == 0);       /* last side wins; side of an orphaned overrun slot is dropped */
    CHECK(l.units[0x75].class_code == 4 && l.units[0xd2].class_code == 8 && l.units[0x25].class_code == 0);
    CHECK(l.c130[0].passes == 1 && l.c130[0].troops1 == 16 && l.c130[0].troops2 == 3 && l.c130[0].mdrop == 3 && l.c130[0].hdrop == 2);   /* bare mdrop keeps prior [ebp-0x50]=3 (BH2.exe @ 0x429D5C) */
    CHECK(l.c130[1].passes == 127 && l.c130[1].far_flag == 1);       /* misspelt "pasess" ignored */
    CHECK(l.units[0x56].active == 1 && !obh_unit_exists(&l, 0x25 + 12));  /* APC3 run overruns into next kind's slots */
    CHECK(l.threat == 20 + 20 + 19 + 44);                             /* orphan APC3 slots add nothing */
    /* F5: unsigned C130 field clamps (BH2.exe @ 0x429adc..0x429da8: jae/jbe) */
    ObhLevel lu;
    CHECK(PARSE(obh_level_parse, "Object C130 passes -1 troops1 -5 troops2 -2 hdrop -1 adrop -3 pdrop -4 mdrop -9 End", &lu) == 0);
    CHECK(lu.c130[0].passes == 127 && lu.c130[0].troops1 == 16 && lu.c130[0].troops2 == 16 &&
          lu.c130[0].hdrop == 4 && lu.c130[0].adrop == 4 && lu.c130[0].pdrop == 4 && lu.c130[0].mdrop == 4);
}

static void test_misc(void) {
    unsigned char b[64]; memset(b, 0, sizeof b);
    #define W32(o, v) do { unsigned x_ = (v); for (int i_ = 0; i_ < 4; i_++) b[(o) + i_] = (unsigned char)(x_ >> (8 * i_)); } while (0)
    W32(0, 8); W32(4, 8 + 24 + 4);                                  /* table: 2 entries */
    W32(8, 4); W32(8 + 12, 44100); W32(8 + 16, 16);                 /* entry 0: 4 bytes 16-bit */
    W32(36, 2); W32(36 + 12, 8000); W32(36 + 16, 0);                /* entry 1: 2 bytes, bits 0 */
    ObhPcm pcm[OBH_SONIDOS_MAX]; int n = 0;
    CHECK(obh_sonidos_parse(b, 8 + 28 + 26, pcm, &n) == 0 && n == 2);
    CHECK(pcm[0].rate == 44100 && pcm[0].bits == 16 && pcm[0].bytes == 4 && pcm[1].bits == 8 && pcm[1].rate == 8000);
    CHECK(obh_sonidos_parse(b, 20, pcm, &n) != 0);
    Wave w = obh_pcm_to_wave(&pcm[1]);
    CHECK(w.frameCount == 2 && w.sampleSize == 8 && ((unsigned char *)w.data)[0] == 0x80);
    UnloadWave(w);
    int v[6]; const char *in = "1\r\n800\r\n1\r\n0\r\n1\r\n16\r\n";
    CHECK(PARSE(obh_ints_parse, in, v, 6) == 6 && v[1] == 800 && v[5] == 16);
    CHECK(PARSE(obh_ints_parse, "1\r\n1\r\n", v, 6) == 2);
}

static void test_path(void) {
    char dir[64]; snprintf(dir, sizeof dir, "obh_assets_test_%d", (int)getpid());
    if (mkdir(dir, 0700)) { puts("mkdir"); fails++; return; }
    char p[600], out[1024];
    snprintf(p, sizeof p, "%s/bh2game", dir); mkdir(p, 0700);
    snprintf(p, sizeof p, "%s/bh2game/GEOMETRY.3d", dir);
    FILE *f = fopen(p, "wb"); fputs("End", f); fclose(f);
    setenv("BH_ASSET_DIR", dir, 1);
    CHECK(strcmp(obh_asset_root(), dir) == 0);
    CHECK(obh_asset_find("BH2Game/Geometry.3D", out, sizeof out) == 0);
#ifndef _WIN32   /* NTFS keeps the typed case; only POSIX resolves to the on-disk name */
    CHECK(strstr(out, "bh2game/GEOMETRY.3d"));
#endif
    CHECK(obh_asset_find("geometry.3d", out, sizeof out) == 0);       /* BH2Game/ search prefix */
    CHECK(obh_asset_find("Nope.3D", out, sizeof out) != 0);
    ObhGeom g; CHECK(obh_geom_load("Geometry.3D", &g) == 0); obh_geom_free(&g);
    unlink(p); snprintf(p, sizeof p, "%s/bh2game", dir); rmdir(p); rmdir(dir);
    unsetenv("BH_ASSET_DIR"); CHECK(strcmp(obh_asset_root(), "out/assets") == 0);
}

int main(void) {
    test_dims(); test_images(); test_geom(); test_shape(); test_level(); test_misc(); test_path();
    puts(fails ? "FAILED" : "OK");
    return fails != 0;
}
