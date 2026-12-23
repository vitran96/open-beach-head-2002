/* Rotating 3D vehicle viewer for the data pages (SPEC-UI-061). Own mesh cache from Geometry.3D; vertex colours only.
   shortcut: no textures/lighting (textures live in engine gfx), hull + linked children at their Translate; upgrade with gfx_tex. */
#include "ui_vehicle.h"
#include "obh/assets_rl.h"
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include "engine/gfx_priv.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Geometry.3D hull slots, list-cell order APC1 APC2 APC3 MBT70 B58 F104 CH53 C130 Cobra (exe-map.md slot table) */
static const int HULL[UI_VEHICLES] = { 0x49, 0x4D, 0x51, 0x25, 0x85, 0x75, 0xB2, 0xD2, 0x8E };
#define MAXP 24
typedef struct { Mesh m; Vector3 off; int tex; } Part;
typedef struct { Part p[MAXP]; int n, tried; Vector3 centre; float radius; } Veh;
static Veh V[UI_VEHICLES];
static ObhGeom G; static int g_ok, g_tried;
static RenderTexture2D RT; static int rt_w, rt_h;

static int textured(int type) { return type == OBH_PT_TEXTURED || type == OBH_PT_TXTRALPHA || type == OBH_PT_SORTTXTR || type == OBH_PT_TEXTUREDL || type == OBH_PT_CONVERTTEXTUREDL; }

/* One mesh per texture slot used by the object (-1 = untextured). Flat ground-shadow quads are skipped (height < 2% of width). */
static void add(Veh *v, int slot, Vector3 off, int depth) {
    if (!G.objects[slot].used) return;
    int cap = obh_geom_collect(&G, slot, NULL, 0), *idx = cap > 0 ? malloc((size_t)cap * sizeof *idx) : NULL;
    if (idx) {
        obh_geom_collect(&G, slot, idx, cap);
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; int seen[16], ns = 0;
        for (int i = 0; i < cap; i++) {
            const ObhPoly *p = &G.polys[idx[i]];
            if (p->type == OBH_PT_BOUNDINGVOL) continue;
            for (int k = 0; k < p->n; k++) { const ObhVert *q = &G.verts[p->first + k]; float c[3] = { q->x, q->y, q->z };
                for (int a = 0; a < 3; a++) { if (c[a] < lo[a]) lo[a] = c[a]; if (c[a] > hi[a]) hi[a] = c[a]; } }
            int t = textured(p->type) ? p->tex : -1, j = 0;
            while (j < ns && seen[j] != t) j++;
            if (j == ns && ns < 16) seen[ns++] = t;
        }
        float w = fmaxf(hi[0] - lo[0], hi[2] - lo[2]);
        if (cap > 0 && (hi[1] - lo[1]) >= 0.02f * w)
            for (int j = 0; j < ns && v->n < MAXP; j++) {
                Mesh m = obh_geom_mesh(&G, slot, seen[j]);
                if (m.vertexCount) { UploadMesh(&m, false); v->p[v->n++] = (Part){ m, off, seen[j] }; }
            }
        free(idx);
    }
    if (depth > 2) return;
    for (int s = 0; s < G.n_objects; s++) {
        const ObhObject *o = &G.objects[s];
        if (o->used && o->visible && o->link == slot && s != slot)
            add(v, s, Vector3Add(off, (Vector3){ o->translate[0], o->translate[1], o->translate[2] }), depth + 1);
    }
}

static void build(int i) {
    Veh *v = &V[i]; v->tried = 1;
    if (!g_tried) { g_tried = 1; g_ok = !obh_geom_load("Geometry.3D", &G); }
    if (!g_ok || HULL[i] >= G.n_objects) return;
    add(v, HULL[i], (Vector3){ 0 }, 0);
    BoundingBox b = { { 1e9f, 1e9f, 1e9f }, { -1e9f, -1e9f, -1e9f } };
    for (int k = 0; k < v->n; k++) {
        BoundingBox pb = GetMeshBoundingBox(v->p[k].m);
        b.min = Vector3Min(b.min, Vector3Add(pb.min, v->p[k].off)); b.max = Vector3Max(b.max, Vector3Add(pb.max, v->p[k].off));
    }
    if (v->n) { v->centre = Vector3Scale(Vector3Add(b.min, b.max), 0.5f); v->radius = Vector3Length(Vector3Subtract(b.max, b.min)) * 0.5f; }
}

/* Renders vehicle i at time t into an offscreen texture; returns it, or NULL (no model: caller keeps the static page). */
const Texture2D *ui_vehicle_render(int i, float t, int w, int h) {
    if (i < 0 || i >= UI_VEHICLES) return NULL;
    if (!V[i].tried) build(i);
    Veh *v = &V[i];
    if (!v->n || v->radius <= 0) return NULL;
    if (!RT.id || rt_w != w || rt_h != h) { if (RT.id) UnloadRenderTexture(RT); RT = LoadRenderTexture(w, h); rt_w = w; rt_h = h; }
    Camera3D cam = { { 0, v->radius * 0.7f, v->radius * 2.1f }, { 0, 0, 0 }, { 0, 1, 0 }, 40, CAMERA_PERSPECTIVE };
    BeginTextureMode(RT);
    ClearBackground(BLANK);
    BeginMode3D(cam);
    rlDisableBackfaceCulling();                 /* winding unknown (KNOWN-GAPS) */
    static Material mat; static int mat_ok;      /* default material allocates: make it once */
    if (!mat_ok) { mat = LoadMaterialDefault(); mat_ok = 1; }
    for (int k = 0; k < v->n; k++) {
        mat.maps[MATERIAL_MAP_DIFFUSE].texture = v->p[k].tex >= 0 ? gfx_tex(v->p[k].tex, NULL) : (Texture2D){ 0 };
        if (!mat.maps[MATERIAL_MAP_DIFFUSE].texture.id) mat.maps[MATERIAL_MAP_DIFFUSE].texture = (Texture2D){ rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        Matrix m = MatrixMultiply(MatrixTranslate(v->p[k].off.x - v->centre.x, v->p[k].off.y - v->centre.y, v->p[k].off.z - v->centre.z), MatrixRotateY(t * 0.8f));
        DrawMesh(v->p[k].m, mat, m);
    }
    rlEnableBackfaceCulling();
    EndMode3D();
    EndTextureMode();
    return &RT.texture;
}

void ui_vehicle_shutdown(void) {
    for (int i = 0; i < UI_VEHICLES; i++) for (int k = 0; k < V[i].n; k++) UnloadMesh(V[i].p[k].m);
    if (RT.id) UnloadRenderTexture(RT);
    if (g_ok) obh_geom_free(&G);
}
