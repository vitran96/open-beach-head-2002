/* Battlefield renderer: Geometry.3D meshes (terrain, sky, foliage, vehicles), sprites, shadows. */
#include "engine.h"
#include "gfx_priv.h"
#include "tune.h"
#include "obh/assets_rl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <rlgl.h>
#include <raymath.h>

#define NSLOT 4096
#define NTEX 256
#define DEG (3.14159265f / 180.0f)

static ObhGeom G;
static ObhMap HM;
static int ready;
static Shader keyed;                   /* alpha-discard for colour-keyed model textures */

/* ---------- textures ---------- */
static struct { Texture2D t; int mode, tried; } TX[NTEX];

static int tex_mode(int slot, int kind) {      /* slot overrides are guesses (SPEC-ENGINE-005) */
    switch (slot) {
    case 7: case 8: case 9: return TM_ADD;             /* crosshair, flare, tracer */
    case 11: case 13: case 14: return TM_KEYED;        /* smoke, rotor, prop */
    case 15: case 16: return TM_MULT;                  /* vehicle shadows: dark blob on white */
    }
    return kind == OBH_TEX_COLORKEYED ? TM_KEYED : TM_OPAQUE;
}

static Texture2D load_tex(const char *file, int mode) {
    ObhImage im; Texture2D t = { 0 };
    if (obh_t24_load(file, &im)) return t;
    Image r = obh_image_to_rl(&im);
    if (mode == TM_KEYED) obh_image_black_to_alpha(&r);
    t = LoadTextureFromImage(r);
    UnloadImage(r);
    if (t.id) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    return t;
}

Texture2D gfx_tex(int slot, int *mode) {
    if (slot < 0 || slot >= NTEX) return (Texture2D){ 0 };
    if (!TX[slot].tried) {
        TX[slot].tried = 1;
        for (int i = 0; i < G.n_texdecls; i++) {
            const ObhTexDecl *d = &G.texdecls[i];
            if ((d->kind == OBH_TEX_MAP || d->kind == OBH_TEX_COLORKEYED) && d->slot == slot) {
                TX[slot].mode = tex_mode(slot, d->kind);
                TX[slot].t = load_tex(d->file, TX[slot].mode);
                break;
            }
        }
    }
    if (mode) *mode = TX[slot].mode;
    return TX[slot].t;
}

/* ---------- animation strips (Animated / Film) ---------- */
typedef struct { Texture2D c[16]; int nc, cf, fw, fh, vis, frames, tried, mode; } Strip;   /* vis = visible rows of a frame */
static Strip ST[FX_COUNT];
static const struct { int kind, id, mode; } STRIPDEF[FX_COUNT] = {     /* by FX_* kind; id = decl id */
    [FX_EXPLODE_V] = { OBH_TEX_ANIMATED, 0, TM_ADD }, [FX_EXPLODE_F] = { OBH_TEX_ANIMATED, 1, TM_ADD },
    [FX_EXPLODE_A] = { OBH_TEX_ANIMATED, 2, TM_ADD }, [FX_FIRE] = { OBH_TEX_ANIMATED, 3, TM_ADD },
    [FX_DIRT] = { OBH_TEX_ANIMATED, 4, TM_KEYED }, [FX_BLOOD] = { OBH_TEX_ANIMATED, 5, TM_KEYED },
    [FX_SOLDIER] = { OBH_TEX_FILM, 0, TM_KEYED }, [FX_SOLDIER2] = { OBH_TEX_FILM, 1, TM_KEYED },
};

static Strip *strip_get(int kind) {
    Strip *s = &ST[kind];
    if (s->tried || !STRIPDEF[kind].kind) return s->nc ? s : NULL;
    s->tried = 1;
    for (int i = 0; i < G.n_texdecls; i++) {
        const ObhTexDecl *d = &G.texdecls[i];
        if (d->kind != STRIPDEF[kind].kind || d->slot != STRIPDEF[kind].id) continue;
        ObhImage im; if (obh_t24_load(d->file, &im)) return NULL;
        Image r = obh_image_to_rl(&im);
        s->mode = STRIPDEF[kind].mode; s->frames = d->frames;
        if (s->mode == TM_KEYED) obh_image_black_to_alpha(&r);
        s->fw = r.width; s->fh = r.height / d->frames;       /* Film strips: whole 144-row frame (spec/re/fmt-geometry3d.md) */
        s->vis = d->kind == OBH_TEX_FILM ? s->fh - 16 : s->fh;  /* Film: last 16 rows of each frame are padding */
        s->cf = 8192 / s->fh;                                 /* split tall strips: GPU texture height limit */
        for (int f = 0; f < d->frames && s->nc < 16; f += s->cf, s->nc++) {
            int n = d->frames - f < s->cf ? d->frames - f : s->cf;
            Image part = ImageFromImage(r, (Rectangle){ 0, (float)f * s->fh, (float)s->fw, (float)n * s->fh });
            s->c[s->nc] = LoadTextureFromImage(part);
            SetTextureFilter(s->c[s->nc], TEXTURE_FILTER_BILINEAR);
            UnloadImage(part);
        }
        UnloadImage(r);
        break;
    }
    return s->nc ? s : NULL;
}

/* ---------- model cache ---------- */
typedef struct { Mesh mesh; int tex; } Part;
typedef struct { Part *p; int n, built; } Mdl;
static Mdl M[NSLOT];

static int is_textured(int t) { return t == OBH_PT_TEXTURED || t == OBH_PT_TXTRALPHA || t == OBH_PT_SORTTXTR || t == OBH_PT_TEXTUREDL || t == OBH_PT_CONVERTTEXTUREDL; }
static int has_normal(int t) { return t == OBH_PT_SMOOTHL || t == OBH_PT_TEXTUREDL || t == OBH_PT_CONVERTTEXTUREDL || t == OBH_PT_REFLECTED || t == OBH_PT_REFLECTEDL; }
static int drawable(int t) { return t != OBH_PT_BOUNDINGVOL && t != OBH_PT_VERTICES; }
static int group_of(const ObhPoly *p) { return is_textured(p->type) && p->tex >= 0 && p->tex < NTEX ? p->tex : -1; }

static float shade(const ObhPoly *p, const ObhVert *v) {
    if (has_normal(p->type)) {
        float l = (v->nx * T_LIGHT_X + v->ny * T_LIGHT_Y + v->nz * T_LIGHT_Z) / sqrtf(T_LIGHT_X * T_LIGHT_X + T_LIGHT_Y * T_LIGHT_Y + T_LIGHT_Z * T_LIGHT_Z);
        return fminf(1.0f, T_AMBIENT_DAY + T_DIFFUSE_DAY * fmaxf(0, l));
    }
    return p->type == OBH_PT_SMOOTH || is_textured(p->type) ? fminf(1.0f, 0.25f + 0.85f * v->intensity) : 1.0f;
}

static void build(int slot) {
    Mdl *m = &M[slot];
    m->built = 1;
    int cap = obh_geom_collect(&G, slot, NULL, 0);
    if (cap <= 0) return;
    int *idx = malloc((size_t)cap * sizeof *idx);
    if (!idx) return;
    obh_geom_collect(&G, slot, idx, cap);
    static int tris[NTEX + 1];                        /* index group+1 */
    memset(tris, 0, sizeof tris);
    for (int i = 0; i < cap; i++) { const ObhPoly *p = &G.polys[idx[i]]; if (drawable(p->type) && p->n >= 3) tris[group_of(p) + 1] += p->n - 2; }
    for (int g = 0; g <= NTEX; g++) {
        if (!tris[g]) continue;
        Mesh me = { 0 };
        me.triangleCount = tris[g]; me.vertexCount = tris[g] * 3;
        me.vertices = calloc((size_t)me.vertexCount * 3, sizeof(float));
        me.normals = calloc((size_t)me.vertexCount * 3, sizeof(float));
        me.texcoords = calloc((size_t)me.vertexCount * 2, sizeof(float));
        me.colors = calloc((size_t)me.vertexCount * 4, 1);
        Part *np = realloc(m->p, (size_t)(m->n + 1) * sizeof *m->p);
        if (!me.vertices || !me.normals || !me.texcoords || !me.colors || !np) {   /* OOM: skip this part */
            free(me.vertices); free(me.normals); free(me.texcoords); free(me.colors); if (np) m->p = np;
            continue;
        }
        m->p = np;
        int o = 0;
        for (int i = 0; i < cap; i++) {
            const ObhPoly *p = &G.polys[idx[i]];
            if (!drawable(p->type) || p->n < 3 || group_of(p) + 1 != g) continue;
            for (int f = 1; f + 1 < p->n; f++) {
                const int k[3] = { 0, f, f + 1 };
                for (int c = 0; c < 3; c++, o++) {
                    const ObhVert *v = &G.verts[p->first + k[c]];
                    me.vertices[o * 3] = v->x; me.vertices[o * 3 + 1] = v->y; me.vertices[o * 3 + 2] = v->z;
                    me.normals[o * 3] = v->nx; me.normals[o * 3 + 1] = v->ny; me.normals[o * 3 + 2] = v->nz;
                    me.texcoords[o * 2] = v->u; me.texcoords[o * 2 + 1] = v->v;
                    float s = shade(p, v);
                    int white = g > 0;                    /* textured: colour comes from the texture */
                    me.colors[o * 4] = (unsigned char)((white ? 255 : p->r) * s);
                    me.colors[o * 4 + 1] = (unsigned char)((white ? 255 : p->g) * s);
                    me.colors[o * 4 + 2] = (unsigned char)((white ? 255 : p->b) * s);
                    me.colors[o * 4 + 3] = 255;
                }
            }
        }
        UploadMesh(&me, false);
        m->p[m->n++] = (Part){ me, g - 1 };
    }
    free(idx);
}

static Material MAT[NTEX + 1];                           /* by texture slot + 1; maps == NULL = not made yet */
static int MATMODE[NTEX + 1];

/* The original has no pure additive mode: its glow states are src*alpha + dst*(1-src colour) = "screen" (SPEC-ENGINE-009). */
static void begin_screen(void) { rlSetBlendFactors(RL_ONE, RL_ONE_MINUS_SRC_COLOR, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM); }

static void draw_slot(int slot, Matrix t, Color tint) {
    if (slot < 0 || slot >= NSLOT || !G.objects[slot].used) return;
    if (!M[slot].built) build(slot);
    for (int i = 0; i < M[slot].n; i++) {
        Part *p = &M[slot].p[i];
        Material *mat = &MAT[p->tex + 1];
        if (!mat->maps) {
            *mat = LoadMaterialDefault();
            if (p->tex >= 0) {
                Texture2D tx = gfx_tex(p->tex, &MATMODE[p->tex + 1]);
                if (tx.id) mat->maps[MATERIAL_MAP_DIFFUSE].texture = tx;
                if (MATMODE[p->tex + 1] == TM_KEYED) mat->shader = keyed;
            }
        }
        mat->maps[MATERIAL_MAP_DIFFUSE].color = tint;
        int add = MATMODE[p->tex + 1] == TM_ADD;
        if (add) { rlDisableDepthMask(); begin_screen(); }
        DrawMesh(p->mesh, *mat, t);
        if (add) { EndBlendMode(); rlEnableDepthMask(); }
    }
}

static float tr(const ObhObject *o, int a) {              /* translate, inherited through Instance when zero */
    int guard = 0;
    while (guard++ < 32) {
        if (o->translate[a] != 0 || o->instance < 0) return o->translate[a];
        o = &G.objects[o->instance];
    }
    return 0;
}

static int kid_first[NSLOT], kid_next[NSLOT];            /* child lists by Link, built once (was an O(objects) scan per model per frame) */
static void build_kids(void) {
    for (int i = 0; i < NSLOT; i++) kid_first[i] = kid_next[i] = -1;
    for (int s = G.n_objects < NSLOT ? G.n_objects - 1 : NSLOT - 1; s >= 0; s--) {
        const ObhObject *o = &G.objects[s];
        if (o->used && o->visible && o->link >= 0 && o->link < NSLOT) { kid_next[s] = kid_first[o->link]; kid_first[o->link] = s; }
    }
}

static void draw_tree(int slot, Matrix parent, Color tint, float yaw2, int depth) {
    draw_slot(slot, parent, tint);
    if (depth > 4) return;
    for (int s = slot >= 0 && slot < NSLOT ? kid_first[slot] : -1; s >= 0; s = kid_next[s]) {
        const ObhObject *o = &G.objects[s];
        Matrix c = MatrixMultiply(MatrixMultiply(MatrixRotateY(yaw2 * DEG), MatrixTranslate(tr(o, 0), tr(o, 1), tr(o, 2))), parent);
        draw_tree(s, c, tint, 0, depth + 1);
    }
}

/* In-view weapons (SPEC-GAME-047): objects 20..28 hang off the Mount (slot 19) at the eye pivot (0,800,0), which follows
   view pitch/yaw. Which are visible is a fixed table from the original's weapon-group/AltGun state. */
int gfx_weapon_slots(int weapon, int altgun, int out[3]) {
    static const int mg[3][3] = { { 20, 21, 22 }, { 23, 0, 0 }, { 25, 0, 0 } };
    int n = 0;
    if (weapon == 0) { const int *r = mg[altgun < 0 || altgun > 2 ? 0 : altgun]; for (; n < 3 && r[n]; n++) out[n] = r[n]; }
    else if (weapon == 1) out[n++] = 24;
    else { out[n++] = 26; out[n++] = 27; }                /* pistol + bolt */
    return n;
}

static void draw_weapons(const EngView *v, Color tint) {
    int s[3], n = gfx_weapon_slots(v->weapon, v->altgun, s);
    Matrix mount = MatrixMultiply(MatrixMultiply(MatrixRotateX(v->pitch * DEG), MatrixRotateY(v->yaw * DEG)), MatrixTranslate(0, 800, 0));
    for (int i = 0; i < n; i++) {
        Matrix m = mount;
        for (int k = s[i], g = 0; k >= 0 && k != 19 && g < 4; k = G.objects[k].link, g++)    /* link chain up to the Mount */
            m = MatrixMultiply(MatrixTranslate(tr(&G.objects[k], 0), tr(&G.objects[k], 1), tr(&G.objects[k], 2)), m);
        draw_slot(s[i], m, tint);
    }
}

/* ---------- camera / helpers ---------- */
void eng_view_dir(const EngView *v, float out[3]) {
    float a = v->yaw * DEG, p = v->pitch * DEG;
    out[0] = -sinf(a) * cosf(p); out[1] = sinf(p); out[2] = -cosf(a) * cosf(p);
}

float gfx_ground(float x, float z) {
    if (!HM.v || fabsf(x) >= 15000 || fabsf(z) >= 15000) return 0;
    float fx = (x + 15000) / 20, fz = (z + 15000) / 20;       /* row 0 = minimum Z (verified against Terrain meshes) */
    int i = (int)fx, j = (int)fz; fx -= i; fz -= j;
    #define H(a, b) (float)HM.v[(size_t)(j + (b)) * HM.w + i + (a)]
    float h = H(0, 0) * (1 - fx) * (1 - fz) + H(1, 0) * fx * (1 - fz) + H(0, 1) * (1 - fx) * fz + H(1, 1) * fx * fz;
    return h * 8;
}

static void ground_quad(Texture2D t, float x, float y, float z, float size) {
    float h = size / 2;
    rlSetTexture(t.id); rlBegin(RL_QUADS); rlColor4ub(255, 255, 255, 255);
    rlTexCoord2f(0, 0); rlVertex3f(x - h, y, z - h);
    rlTexCoord2f(0, 1); rlVertex3f(x - h, y, z + h);
    rlTexCoord2f(1, 1); rlVertex3f(x + h, y, z + h);
    rlTexCoord2f(1, 0); rlVertex3f(x + h, y, z - h);
    rlEnd(); rlSetTexture(0);
}

typedef struct { const EngSprite *s; float d; } Sorted;
static int by_far(const void *a, const void *b) { float d = ((const Sorted *)b)->d - ((const Sorted *)a)->d; return d > 0 ? 1 : d < 0 ? -1 : 0; }

static void draw_sprites(Camera3D cam, const EngSprite *sp, int n) {
    Sorted *o = malloc((size_t)(n ? n : 1) * sizeof *o);
    if (!o) return;
    Vector3 f = Vector3Subtract(cam.target, cam.position);
    int k = 0;
    for (int i = 0; i < n; i++) {                                    /* skip sprites behind the eye */
        float dx = sp[i].x - cam.position.x, dy = sp[i].y - cam.position.y, dz = sp[i].z - cam.position.z;
        if (dx * f.x + dy * f.y + dz * f.z < -sp[i].size) continue;
        o[k].s = &sp[i]; o[k++].d = dx * dx + dy * dy + dz * dz;
    }
    n = k;
    qsort(o, (size_t)n, sizeof *o, by_far);
    rlDisableDepthMask();
    int cur = 0;                                                     /* 0 none, 1 screen, 2 alpha, 3 multiply: switch only on change (each switch flushes the batch) */
    #define BLEND(w) do { int _w = (w); if (_w != cur) { if (cur) EndBlendMode(); cur = _w; if (_w == 1) begin_screen(); else BeginBlendMode(_w == 2 ? BLEND_ALPHA : BLEND_MULTIPLIED); } } while (0)
    for (int i = 0; i < n; i++) {
        const EngSprite *s = o[i].s; Vector3 p = { s->x, s->y, s->z };
        if (s->kind == FX_SHADOW) {
            BLEND(3);
            ground_quad(gfx_tex(15, NULL), p.x, gfx_ground(s->x, s->z) + T_SHADOW_LIFT, p.z, s->size ? s->size : T_SHADOW_SIZE);
            continue;
        }
        Texture2D t; Rectangle src; int mode;
        Strip *st = strip_get(s->kind);
        if (st) {
            int f = ((s->frame % st->frames) + st->frames) % st->frames;
            t = st->c[f / st->cf]; mode = st->mode;
            src = (Rectangle){ 0, (float)(f % st->cf) * st->fh, (float)st->fw, (float)st->vis };
        } else {
            int slot = s->kind == FX_FLARE ? 8 : s->kind == FX_SMOKE ? 11 : s->kind == FX_TRACER ? 9 : -1;
            if (slot < 0) continue;
            t = gfx_tex(slot, &mode); src = (Rectangle){ 0, 0, (float)t.width, (float)t.height };
        }
        if (!t.id) continue;
        BLEND(mode == TM_ADD ? 1 : 2);
        DrawBillboardRec(cam, t, src, p, (Vector2){ s->size, s->size * src.height / src.width }, WHITE);
    }
    if (cur) EndBlendMode();
    rlEnableDepthMask();
    free(o);
}

/* ---------- frame ---------- */
int gfx_init(void) {
    if (obh_geom_load("Geometry.3D", &G)) return -1;
    if (obh_map_load("HMap1501x1501.hmap", &HM)) memset(&HM, 0, sizeof HM);   /* shadows fall back to y=0 */
    keyed = LoadShaderFromMemory(NULL,
        "#version 330\nin vec2 fragTexCoord; in vec4 fragColor; uniform sampler2D texture0; uniform vec4 colDiffuse; out vec4 o;\n"
        "void main(){ vec4 t = texture(texture0, fragTexCoord); if (t.a < 0.5) discard; o = t * fragColor * colDiffuse; }\n");
    build_kids();
    ready = 1;
    return 0;
}

void gfx_shutdown(void) {
    if (!ready) return;
    for (int s = 0; s < NSLOT; s++) { for (int i = 0; i < M[s].n; i++) UnloadMesh(M[s].p[i].mesh); free(M[s].p); }
    for (int i = 0; i < NTEX; i++) if (TX[i].t.id) UnloadTexture(TX[i].t);
    for (int k = 0; k < FX_COUNT; k++) for (int i = 0; i < ST[k].nc; i++) UnloadTexture(ST[k].c[i]);
    for (int i = 0; i <= NTEX; i++) if (MAT[i].maps) { MAT[i].maps[MATERIAL_MAP_DIFFUSE].texture = (Texture2D){ 0 }; MAT[i].shader = (Shader){ 0 }; free(MAT[i].maps); }
    UnloadShader(keyed); obh_geom_free(&G); obh_map_free(&HM);
    memset(M, 0, sizeof M); memset(MAT, 0, sizeof MAT); memset(TX, 0, sizeof TX); memset(ST, 0, sizeof ST);
    ready = 0;
}

void gfx_frame(const EngView *v, int daytime, const EngModel *m, int nm, const EngSprite *s, int ns) {
    float d[3]; eng_view_dir(v, d);
    Camera3D cam = { { 0, T_EYE_Y, 0 }, { d[0], T_EYE_Y + d[1], d[2] }, { 0, 1, 0 }, 2 * atanf(0.5f * GetScreenHeight() / GetScreenWidth()) * RAD2DEG, CAMERA_PERSPECTIVE };   /* focal = W px (SPEC-ENGINE-004) */
    ClearBackground(daytime ? (Color){ 150, 185, 225, 255 } : (Color){ 8, 10, 30, 255 });
    if (!ready) return;
    Color tint = daytime ? WHITE : (Color){ 110, 110, 150, 255 };
    rlSetClipPlanes(T_NEAR, T_FAR);
    BeginMode3D(cam);
    rlDisableBackfaceCulling();                                      /* polygon winding of the original is unknown */
    rlDisableDepthMask(); rlDisableDepthTest();                       /* sky first, behind everything */
    draw_slot(daytime ? 8 : 9, MatrixTranslate(0, -1000, 0), tint);
    rlEnableDepthTest(); rlEnableDepthMask();
    for (int t = 10; t <= 18; t++) draw_slot(t, MatrixIdentity(), tint);
    draw_slot(daytime ? 533 : 534, MatrixIdentity(), tint);           /* foliage / ground cover */
    for (int i = 0; i < nm; i++) {
        float dx = m[i].x, dy = m[i].y - T_EYE_Y, dz = m[i].z, dl = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dl > T_CULL_R && (dx * d[0] + dy * d[1] + dz * d[2]) / dl < cosf(T_CULL_ANG * DEG + asinf(T_CULL_R / dl))) continue;   /* outside the view cone */
        Matrix t = MatrixMultiply(MatrixRotateY(m[i].yaw * DEG), MatrixTranslate(m[i].x, m[i].y, m[i].z));
        draw_tree(m[i].slot, t, tint, m[i].yaw2, 0);      /* hull + linked children (turret, rotor) */
    }
    draw_weapons(v, tint);
    draw_sprites(cam, s, ns);
    EndMode3D();
}
