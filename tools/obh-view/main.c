/* obh-view: browse textures, models and terrain from BH_ASSET_DIR.  `obh-view --check` loads every
   file headless and exits non-zero on any failure (77 = no assets). Keys: 1/2/3 mode, Left/Right
   item, wheel zoom, drag pan/orbit, B black-key (textures), M hmap/mmap/3D (terrain), Esc quit. */
#include "obh/assets_rl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *rel_of(const char *path) {                 /* path under the asset root, for resolver calls */
    size_t n = strlen(obh_asset_root());
    return strlen(path) > n + 1 ? path + n + 1 : path;
}

static Image load_image(const char *path) {                   /* t24/r24 via our loader, TGA etc via raylib */
    ObhImage im;
    if (IsFileExtension(path, ".t24") || IsFileExtension(path, ".r24"))
        return obh_t24_load(rel_of(path), &im) ? (Image){0} : obh_image_to_rl(&im);
    return LoadImage(path);
}

static int check(void) {
    char p[1024]; int bad = 0, ok = 0;
    if (obh_asset_find("BH2Game", p, sizeof p)) { printf("no assets at %s\n", obh_asset_root()); return 77; }
#define FAIL(what) do { printf("FAIL %s: %s\n", (what), obh_err()); bad++; } while (0)
    FilePathList l = LoadDirectoryFilesEx(obh_asset_root(), ".t24;.r24;.tga;.hmap;.mmap;.wav", true);
    for (unsigned i = 0; i < l.count; i++) {
        const char *f = l.paths[i];
        if (IsFileExtension(f, ".hmap") || IsFileExtension(f, ".mmap")) {
            ObhMap m; if (obh_map_load(rel_of(f), &m)) FAIL(f); else { ok++; obh_map_free(&m); }
        } else if (IsFileExtension(f, ".wav")) {
            Wave w = LoadWave(f); if (!w.frameCount) FAIL(f); else { ok++; UnloadWave(w); }
        } else {
            Image im = load_image(f); if (!im.data) FAIL(f); else { ok++; UnloadImage(im); }
        }
    }
    UnloadDirectoryFiles(l);
    ObhGeom g; ObhShapeData sd; ObhLevel lv; int ints[6];
    if (obh_geom_load("Geometry.3D", &g)) FAIL("Geometry.3D"); else { ok++; printf("geometry: %d objects, %d polys, %d verts, %d textures\n", g.n_objects, g.n_polys, g.n_verts, g.n_texdecls); obh_geom_free(&g); }
    if (obh_shape_load("ShapeData", &sd)) FAIL("ShapeData"); else { ok++; printf("shapedata: %d shapes\n", sd.n_shapes); obh_shape_free(&sd); }
    for (int n = 1; n <= 99; n++) if (obh_level_load(n, &lv)) { char nm[16]; snprintf(nm, sizeof nm, "Level_%02d", n); FAIL(nm); } else ok++;
    size_t len; unsigned char *b = obh_asset_read("sfx/sonidos.dat", &len);
    ObhPcm pcm[OBH_SONIDOS_MAX]; int n;
    if (!b || obh_sonidos_parse(b, len, pcm, &n)) FAIL("sonidos.dat"); else ok++;
    free(b);
    for (int k = 0; k < 2; k++) {
        const char *nm = k ? "BeachheadOut" : "BeachheadIn";
        b = obh_asset_read(nm, &len);
        if (!b || obh_ints_parse((char *)b, len, ints, 6) != (k ? 2 : 6)) FAIL(nm); else ok++;
        free(b);
    }
    printf("%d ok, %d failed\n", ok, bad);
    return bad != 0;
}

typedef struct { float yaw, pitch, dist; } Orbit;
static Camera3D orbit_cam(Orbit *o, Vector3 target) {
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { Vector2 d = GetMouseDelta(); o->yaw -= d.x * 0.01f; o->pitch += d.y * 0.01f; }
    if (o->pitch > 1.5f) o->pitch = 1.5f; if (o->pitch < -1.5f) o->pitch = -1.5f;
    o->dist *= powf(0.9f, GetMouseWheelMove());
    Vector3 off = { o->dist * cosf(o->pitch) * sinf(o->yaw), o->dist * sinf(o->pitch), o->dist * cosf(o->pitch) * cosf(o->yaw) };
    return (Camera3D){ (Vector3){ target.x + off.x, target.y + off.y, target.z + off.z }, target, { 0, 1, 0 }, 45, CAMERA_PERSPECTIVE };
}

static Color class_color(unsigned char v) { return ColorFromHSV((float)(v >> 4) * 22.5f, v ? 0.7f : 0.0f, 0.9f); }

int main(int argc, char **argv) {
    SetTraceLogLevel(LOG_WARNING);
    if (argc > 1 && !strcmp(argv[1], "--check")) return check();
    InitWindow(1024, 768, "obh-view");
    if (!IsWindowReady()) { puts("no window (display/GL unavailable)"); return 1; }
    SetTargetFPS(60);
    /* textures */
    FilePathList tl = LoadDirectoryFilesEx(obh_asset_root(), ".t24;.r24;.tga", true);
    int ti = 0, tload = -1, keyed = 0; Texture2D tex = {0}; Vector2 pan = {0}; float zoom = 0;
    /* models */
    ObhGeom g = {0}; int gok = !obh_geom_load("Geometry.3D", &g);
    int slot = 8, mload = -1; Model model = {0}; Orbit mo = { 0.6f, 0.4f, 1000 }; Vector3 mc = {0};
    /* terrain */
    ObhMap hm = {0}, mm = {0};
    int tok = !obh_map_load("HMap1501x1501.hmap", &hm) && !obh_map_load("MMap1501x1501.mmap", &mm);
    Texture2D mapTex[2] = {0}; Model terr = {0}; int tmode = 0; Orbit to = { 0.6f, 0.6f, 200 };
    if (tok) {
        Image a = { malloc((size_t)hm.w * hm.h), hm.w, hm.h, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE };
        memcpy(a.data, hm.v, (size_t)hm.w * hm.h);
        Image c = GenImageColor(mm.w, mm.h, BLACK);
        for (int i = 0; i < mm.w * mm.h; i++) ImageDrawPixel(&c, i % mm.w, i / mm.w, class_color(mm.v[i]));
        mapTex[0] = LoadTextureFromImage(a); mapTex[1] = LoadTextureFromImage(c);
        ImageResize(&a, 150, 150);
        terr = LoadModelFromMesh(GenMeshHeightmap(a, (Vector3){ 150, 40, 150 }));
        UnloadImage(a); UnloadImage(c);
    }
    int mode = 0;
    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_ONE)) mode = 0; if (IsKeyPressed(KEY_TWO)) mode = 1; if (IsKeyPressed(KEY_THREE)) mode = 2;
        int step = IsKeyPressed(KEY_RIGHT) - IsKeyPressed(KEY_LEFT);
        const char *info = "";
        BeginDrawing(); ClearBackground((Color){ 40, 40, 48, 255 });
        if (mode == 0 && tl.count) {
            ti = (ti + step + (int)tl.count) % (int)tl.count;
            if (IsKeyPressed(KEY_B)) { keyed ^= 1; tload = -1; }
            if (ti != tload) {
                if (tex.id) UnloadTexture(tex);
                Image im = load_image(tl.paths[ti]);
                if (im.data && keyed) obh_image_black_to_alpha(&im);
                tex = im.data ? LoadTextureFromImage(im) : (Texture2D){0};
                if (im.data) UnloadImage(im);
                if (tload != ti) { zoom = tex.id ? fminf(700.0f / tex.height, 1000.0f / tex.width) : 1; pan = (Vector2){ 10, 40 }; }
                tload = ti;
            }
            zoom *= powf(1.1f, GetMouseWheelMove());
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { Vector2 d = GetMouseDelta(); pan.x += d.x; pan.y += d.y; }
            if (tex.id) DrawTextureEx(tex, pan, 0, zoom, WHITE); else DrawText("load failed", 20, 60, 20, RED);
            info = TextFormat("[%d/%d] %s  %dx%d  zoom %.2f  B=key black", ti + 1, tl.count, tl.paths[ti], tex.width, tex.height, zoom);
        } else if (mode == 1 && gok) {
            if (step) { do slot = (slot + step + g.n_objects) % g.n_objects; while (!g.objects[slot].used || !g.objects[slot].n_poly); }
            if (slot != mload) {
                if (model.meshCount) UnloadModel(model);
                Mesh m = obh_geom_mesh(&g, slot, -2);
                if (m.vertexCount) { UploadMesh(&m, false); model = LoadModelFromMesh(m); BoundingBox b = GetModelBoundingBox(model);
                    mc = (Vector3){ (b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, (b.min.z + b.max.z) / 2 };
                    mo.dist = 2.2f * fmaxf(fmaxf(b.max.x - b.min.x, b.max.y - b.min.y), b.max.z - b.min.z) + 1; }
                else model = (Model){0};
                mload = slot;
            }
            Camera3D cam = orbit_cam(&mo, mc);
            BeginMode3D(cam);
            if (model.meshCount) { DrawModel(model, (Vector3){0}, 1, WHITE); DrawModelWires(model, (Vector3){0}, 1, BLACK); }
            EndMode3D();
            info = TextFormat("slot %d/%d  polys %d  (vertex colours, untextured)", slot, g.n_objects - 1, g.objects[slot].n_poly);
        } else if (mode == 2 && tok) {
            if (step) tmode = (tmode + 3 + step) % 3;
            if (IsKeyPressed(KEY_M)) tmode = (tmode + 1) % 3;
            if (tmode < 2) DrawTextureEx(mapTex[tmode], (Vector2){ 10, 40 }, 0, 0.48f, WHITE);
            else { Camera3D cam = orbit_cam(&to, (Vector3){ 75, 10, 75 }); BeginMode3D(cam); DrawModel(terr, (Vector3){0}, 1, GRAY); DrawModelWires(terr, (Vector3){0}, 1, DARKGRAY); EndMode3D(); }
            info = TextFormat("terrain %s (Left/Right or M)", tmode == 0 ? "hmap" : tmode == 1 ? "mmap classes" : "3D 150x150");
        } else info = "nothing to show (assets missing?)  keys 1/2/3";
        DrawRectangle(0, 0, GetScreenWidth(), 30, BLACK);
        DrawText(TextFormat("%s   [1 tex 2 models 3 terrain]", info), 8, 6, 18, RAYWHITE);
        EndDrawing();
    }
    CloseWindow();
    return 0;
}
