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

/* ---------- textures ---------- */
static struct { Texture2D t; int mode, tried; } TX[NTEX];

/* Render mode per texture slot = 3rd argument of the Geometry.3D SetTexture lines (SPEC-ENGINE-009), filled by gfx_init.
   0/1 opaque, 2 dst*(1-src), 3 dst*src (multiply), 4 colour key, 5 src+dst*(1-src) (screen), 6 alpha. */
static unsigned char SLOTMODE[NTEX];
static int tex_mode(int slot, int kind) {
    switch (SLOTMODE[slot]) {
    case 2: return TM_INV; case 3: return TM_MULT; case 4: return TM_KEYED; case 5: return TM_ADD;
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
    if (t.id) SetTextureFilter(t, mode == TM_KEYED ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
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

/* Start textured triangles; id 0 = plain white. raylib 5.5 (web, Windows) drops the texture when rlBegin changes the mode, and a new texture starts
   a draw with the old mode, so it is set before and after (SPEC-ENGINE-108). */
static void begin_tris(unsigned id) {
    if (!id) id = rlGetTextureIdDefault();
    rlSetTexture(id); rlBegin(RL_TRIANGLES); rlSetTexture(id);
}

/* ---------- animation strips (Animated / Film) ---------- */
typedef struct { Texture2D c[16]; int nc, cf, fw, fh, vis, frames, tried, mode; } Strip;   /* vis = visible rows of a frame */
static Strip ST[FX_COUNT];
static const struct { int kind, id, mode; } STRIPDEF[FX_COUNT] = {     /* by FX_* kind; id = decl id */
    /* modes from the SetTexture lines of ExplodeV/F/A, Fire, DirtHit, Blood (3,5,5,5,5,5) */
    [FX_EXPLODE_V] = { OBH_TEX_ANIMATED, 0, TM_MULT }, [FX_EXPLODE_F] = { OBH_TEX_ANIMATED, 1, TM_ADD },
    [FX_EXPLODE_A] = { OBH_TEX_ANIMATED, 2, TM_ADD }, [FX_FIRE] = { OBH_TEX_ANIMATED, 3, TM_ADD },
    [FX_DIRT] = { OBH_TEX_ANIMATED, 4, TM_ADD }, [FX_BLOOD] = { OBH_TEX_ANIMATED, 5, TM_ADD },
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
            SetTextureFilter(s->c[s->nc], s->mode == TM_KEYED ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR);
            UnloadImage(part);
        }
        UnloadImage(r);
        break;
    }
    return s->nc ? s : NULL;
}

/* ---------- model cache ---------- */
typedef struct { Mesh mesh; int tex, mode, lit; } Part;   /* mode = SetTexture mode of the group's first polygon; lit = has normals */
typedef struct { Part *p; int n, built; } Mdl;
#define SLOT_CANOPY 294   /* SPEC-ENGINE-090: the one object drawn with back-face culling */
static Mdl M[NSLOT];
static GfxStats ST_PERF;                 /* per-frame counters for --perf; reset in gfx_frame, builds accumulate */
const GfxStats *gfx_stats(void) { return &ST_PERF; }

static int is_textured(int t) { return t == OBH_PT_TEXTURED || t == OBH_PT_TXTRALPHA || t == OBH_PT_SORTTXTR || t == OBH_PT_TEXTUREDL || t == OBH_PT_CONVERTTEXTUREDL; }
static int has_normal(int t) { return t == OBH_PT_SMOOTHL || t == OBH_PT_TEXTUREDL || t == OBH_PT_CONVERTTEXTUREDL; }
/* Reflected polygons (the in-view guns): unlit, textured by the camera-space normal (sphere map GunMetal.r24: u = 0.5 + 0.5 n.x, v = 0.5 - 0.5 n.y, image top = up; exe pre-scales the normal by 0.5/len) */
static int is_env(int t) { return t == OBH_PT_REFLECTED || t == OBH_PT_REFLECTEDL; }
static int drawable(int t) { return t != OBH_PT_BOUNDINGVOL && t != OBH_PT_VERTICES; }
static int group_of(const ObhPoly *p) { return is_textured(p->type) && p->tex >= 0 && p->tex < NTEX ? p->tex : -1; }
#define NGRP (2 * NTEX + 1)
static int gk(const ObhPoly *p) { return is_env(p->type) && p->tex >= 0 && p->tex < NTEX ? NTEX + 1 + p->tex : group_of(p) + 1; }   /* 0 flat, 1..NTEX textured, NTEX+1.. env-mapped */

/* Vertices without normals carry a baked intensity (colour = Color * intensity, clamped: 0x42E20A); vertices with normals are
   lit per pixel by lit_fs (distant light by day, spot + flare lights by night). */
static float shade(const ObhPoly *p, const ObhVert *v) {
    if (has_normal(p->type)) return 1.0f;
    return p->type == OBH_PT_SMOOTH || is_textured(p->type) ? fminf(1.0f, v->intensity) : 1.0f;
}

static void build(int slot) {
    Mdl *m = &M[slot];
    m->built = 1; ST_PERF.builds++;
    int cap = obh_geom_collect(&G, slot, NULL, 0);
    if (cap <= 0) return;
    int *idx = malloc((size_t)cap * sizeof *idx);
    if (!idx) return;
    obh_geom_collect(&G, slot, idx, cap);
    static int tris[NGRP + 1];
    memset(tris, 0, sizeof tris);
    for (int i = 0; i < cap; i++) { const ObhPoly *p = &G.polys[idx[i]]; if (drawable(p->type) && p->n >= 3) tris[gk(p)] += p->n - 2; }
    for (int g = 0; g <= NGRP; g++) {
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
            if (!drawable(p->type) || p->n < 3 || gk(p) != g) continue;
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
                    me.colors[o * 4 + 3] = !has_normal(p->type) ? 250 : p->type == OBH_PT_SMOOTHL ? 253 : 255;   /* alpha 250 = baked, 253 = SmoothL, 255 = TexturedL */
                }
            }
        }
        int lit = 0, mode = 1;
        for (int i = 0, first = 1; i < cap; i++) {
            const ObhPoly *p = &G.polys[idx[i]];
            if (!drawable(p->type) || p->n < 3 || gk(p) != g) continue;
            lit |= is_env(p->type) ? 2 : has_normal(p->type); if (first) mode = p->mode, first = 0;
        }
        UploadMesh(&me, false);
        m->p[m->n++] = (Part){ me, g <= NTEX ? g - 1 : g - NTEX - 1, mode, lit };
    }
    free(idx);
}

static Material MAT[3][NTEX + 1];                        /* [0 baked, 1 lit, 2 env-mapped][texture slot + 1]; maps == NULL = not made yet */
static int MATMODE[NTEX + 1];

/* D3D7 blend modes (SPEC-ENGINE-009/092/094): .t24 tex_alpha=1.0 -> mode 5 (ADD/screen) SRC=ONE, DST=1-src; mode 2 (INV) SRC=ZERO, DST=1-src; mode 3 (MULT) SRC=ZERO, DST=src. */
void gfx_blend_factors(int d3d_mode, int *src, int *dst) {
    if (d3d_mode == 5) { *src = RL_ONE; *dst = RL_ONE_MINUS_SRC_COLOR; }
    else if (d3d_mode == 2) { *src = RL_ZERO; *dst = RL_ONE_MINUS_SRC_COLOR; }
    else if (d3d_mode == 3) { *src = RL_ZERO; *dst = RL_SRC_COLOR; }
    else { *src = RL_ONE; *dst = RL_ZERO; }
}
static float blend_fac(int f, float s, float d) { return f == RL_ONE ? 1.0f : f == RL_ZERO ? 0.0f : f == RL_SRC_COLOR ? s : f == RL_ONE_MINUS_SRC_COLOR ? 1.0f - s : d; }
Color gfx_blend_eval(int d3d_mode, Color src, Color dst) {
    int sf, df; gfx_blend_factors(d3d_mode, &sf, &df);
    unsigned char sc[3] = { src.r, src.g, src.b }, dc[3] = { dst.r, dst.g, dst.b }, oc[3];
    for (int i = 0; i < 3; i++) {
        float s = sc[i] / 255.0f, d = dc[i] / 255.0f;
        float v = s * blend_fac(sf, s, d) + d * blend_fac(df, s, d);
        oc[i] = (unsigned char)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255.0f + 0.5f);
    }
    return (Color){ oc[0], oc[1], oc[2], 255 };
}
static void begin_screen(void) { int sf, df; gfx_blend_factors(5, &sf, &df); rlSetBlendFactors(sf, df, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM); }
static void begin_mode(int tm) {                                  /* opaque-alpha forms of modes 2, 3, 5 */
    int sf, df; gfx_blend_factors(tm == TM_ADD ? 5 : tm == TM_MULT ? 3 : 2, &sf, &df);
    rlSetBlendFactors(sf, df, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM);
}

/* Lighting (SPEC-ENGINE-007), model-space light formulas of the display-list compiler (0x42E325 SmoothL, 0x42EA07 TexturedL):
   distant light: min(1, k * (N.D + 1) / 2) with k = 300/255, D = (-1,2,1) normalised (Geometry.3D light 0), daytime only;
   spot (light 1, night + Spotlight, follows the view): ndl * cone * (200/255) with Half-Lambert (N.L + 1) / 2 for TexturedL (0x42ec61) and max(N.L, 0) for SmoothL (0x42e57f), linear cone to 0 at cos 0.98, no distance attenuation (0x43e758 unused);
   point (lights 2..5 = deployed flares): max(N.l, 0) * (1 - d/5000) * 600/255. Sum clamped to 1. */
#ifdef __EMSCRIPTEN__   /* WebGL2 = GLSL ES 3.00 (SPEC-PLAT-021) */
#define SHV "#version 300 es\nprecision highp float;\n"
#else
#define SHV "#version 330\n"
#endif
/* SPEC-ENGINE-101: the original stores depth = view distance / 64000 in 16 bits and interpolates it straight across the screen, so it is wrong inside long slanted
   polygons. w*w is interpolated perspective-correct, times 1/w of the pixel = the distance interpolated on the screen. Converted back to the depth of T_NEAR 10, T_FAR 32700.
   shortcut: a triangle that crosses the near plane keeps its true distance (vN); cut it on the CPU as draw_gun does if a pair shows it. */
#define DEPTH_VS "out float vD; out float vN; void depth(){ vD = gl_Position.w * gl_Position.w; vN = gl_Position.w < 9.99 ? 1.0 : 0.0; }\n"
#define DEPTH_FS "in float vD; in float vN; void depth(){ float z = vN > 0.0 ? 1.0 / gl_FragCoord.w : vD * gl_FragCoord.w;\n" \
    "z = max(floor(z * (65535.0 / 64000.0) + 0.5) * (64000.0 / 65535.0), 10.0); gl_FragDepth = 32700.0 / 32690.0 * (1.0 - 10.0 / z); }\n"
/* fragTexCoord is centroid: with the window's MSAA an edge pixel would else read outside the polygon and wrap to the other side of the texture (SPEC-ENGINE-106) */
static Shader lit, envsh, baked;
static int lit_loc[8];
static const char *LIT_VS =
    SHV DEPTH_VS "in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;\n"
    "uniform mat4 mvp; uniform mat4 matModel; centroid out vec2 fragTexCoord; out vec4 fragColor; out float vI;\n"
    "uniform int uNight; uniform vec3 uSpotPos; uniform vec3 uSpotDir; uniform int uSpotOn; uniform vec3 uFlare[4]; uniform int uFlares; uniform int uLightMask;\n"
    /* the original lights per vertex and the rasteriser interpolates (Gouraud, SPEC-ENGINE-082): the light is computed here, not per pixel */
    "void main(){ fragTexCoord = vertexTexCoord; fragColor = vertexColor; vec3 wpos = vec3(matModel * vec4(vertexPosition, 1.0)); float I = 1.0;\n"
    "if (vertexColor.a > 0.985) { vec3 n = normalize(mat3(matModel) * vertexNormal); I = 0.0;\n"
    " if (uNight == 0) { if ((uLightMask & 1) != 0) I = (dot(n, normalize(vec3(-1.0, 2.0, 1.0))) + 1.0) * 0.5 * (300.0 / 255.0); }\n"
    " else { if (uSpotOn != 0 && (uLightMask & 2) != 0) { vec3 L = normalize(uSpotPos - wpos);\n"
    "   float c = clamp(1.0 - (1.0 - dot(-L, uSpotDir)) / 0.02, 0.0, 1.0);\n"
    "   float ndl = vertexColor.a > 0.997 ? (dot(n, L) + 1.0) * 0.5 : max(dot(n, L), 0.0);\n"
    "   I += ndl * c * (200.0 / 255.0); }\n"
    "  for (int i = 0; i < uFlares; i++) if ((uLightMask & (4 << i)) != 0) { vec3 d = uFlare[i] - wpos; float l = length(d);\n"
    "   I += max(dot(n, d / l), 0.0) * max(1.0 - l / 5000.0, 0.0) * (600.0 / 255.0); } }\n"
    " I = min(I, 1.0); }\n"
    "vI = I; gl_Position = mvp * vec4(vertexPosition, 1.0); depth(); }\n";
static const char *LIT_FS =
    SHV DEPTH_FS "centroid in vec2 fragTexCoord; in vec4 fragColor; in float vI; uniform sampler2D texture0; uniform vec4 colDiffuse; out vec4 o;\n"
    "void main(){ vec4 t = texture(texture0, fragTexCoord); if (t.a < 0.5) discard;\n"
    "o = vec4(t.rgb * fragColor.rgb * colDiffuse.rgb * vI, 1.0); depth(); }\n";

/* material of a part, created on first use (gfx_warm does it up front) */
static Material *part_mat(const Part *p) {
    Material *mat = &MAT[p->lit][p->tex + 1];
    if (!mat->maps) {
        *mat = LoadMaterialDefault();
        if (p->tex >= 0) {
            Texture2D tx = gfx_tex(p->tex, &MATMODE[p->tex + 1]);
            if (tx.id) mat->maps[MATERIAL_MAP_DIFFUSE].texture = tx;
        }
        if (p->lit == 1 || (p->tex >= 0 && MATMODE[p->tex + 1] == TM_KEYED)) mat->shader = lit;
        else mat->shader = p->lit == 2 ? envsh : baked;
    }
    return mat;
}

/* Level-load warm-up: build every mesh, material and effect strip now so no frame pays for a lazy load (a hitch of ~20 ms each). */
void gfx_warm(void) {
    if (!ready) return;
    for (int s = 0; s < NSLOT && s < G.n_objects; s++) {
        if (!G.objects[s].used) continue;
        if (!M[s].built) build(s);
        for (int i = 0; i < M[s].n; i++) part_mat(&M[s].p[i]);
    }
    for (int k = 0; k < FX_COUNT; k++) strip_get(k);
    for (int s = 0; s < NTEX; s++) gfx_tex(s, NULL);
}

static const char *ENV_VS =
    SHV DEPTH_VS "in vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor;\n"
    "uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matView; centroid out vec2 fragTexCoord; out vec4 fragColor;\n"
    "void main(){ vec3 n = normalize(mat3(matView) * (mat3(matModel) * vertexNormal)); fragTexCoord = vec2(0.5 + 0.5 * n.x, 0.5 - 0.5 * n.y);\n"
    "fragColor = vertexColor; gl_Position = mvp * vec4(vertexPosition, 1.0); depth(); }\n";
static const char *ENV_FS =
    SHV DEPTH_FS "centroid in vec2 fragTexCoord; in vec4 fragColor; uniform sampler2D texture0; uniform vec4 colDiffuse; out vec4 o;\n"
    "void main(){ o = vec4(texture(texture0, fragTexCoord).rgb * fragColor.rgb * colDiffuse.rgb, 1.0); depth(); }\n";

static const char *BAKED_VS =
    SHV DEPTH_VS "in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor; uniform mat4 mvp; centroid out vec2 fragTexCoord; out vec4 fragColor;\n"
    "void main(){ fragTexCoord = vertexTexCoord; fragColor = vertexColor; gl_Position = mvp * vec4(vertexPosition, 1.0); depth(); }\n";
static const char *BAKED_FS =
    SHV DEPTH_FS "centroid in vec2 fragTexCoord; in vec4 fragColor; uniform sampler2D texture0; uniform vec4 colDiffuse; out vec4 o;\n"
    "void main(){ o = texture(texture0, fragTexCoord) * colDiffuse * fragColor; depth(); }\n";

static float L_FL[4][3];
static int L_NF, L_DAY = 1, L_SPOT;

static int mask_radius(int s) {
    if (s >= 0x25 && s <= 0x48) return 288;                  /* tank + turret + gun */
    if (s >= 0x49 && s <= 0x74 && s != 0x71) return 268;     /* APC + children (0x71 radar never masked) */
    if (s >= 0x75 && s <= 0x84) return 670;                  /* jet */
    if (s >= 0x85 && s <= 0x8D) return 1100;                 /* bomber */
    if (s >= 0x8E && s <= 0x99) return 590;                  /* cobra */
    if (s >= 0xB2 && s <= 0xC1) return 933;                  /* CH53 + ramp */
    if (s >= 0xD2 && s <= 0xD9) return 1270;                 /* C130 */
    if (s >= 0x126 && s <= 0x165) return 130;                /* parachute / drop carrier */
    if (s >= 0x1C6 && s <= 0x1D5) return 300;                /* prize crate */
    if (s >= 0x1D6 && s <= 0x1DF) return 144;                /* player missile, APC3 rocket */
    return -1;
}

int gfx_light_mask(int slot, float x, float z, int daytime, int spot_on, const float (*flares)[3], int nflares) {
    if (daytime) return 1;
    int n = nflares < 0 ? 0 : nflares > 4 ? 4 : nflares, m = 0;
    if (slot >= 10 && slot <= 18) {
        int c = (slot - 10) % 3, r = (slot - 10) / 3;
        for (int i = 0; i < n; i++) {
            float fx = flares[i][0], fz = flares[i][2];
            int cok = c == 0 ? fx < 0.0f : c == 1 ? (fx > -10000.0f && fx < 10000.0f) : fx > 0.0f;
            int rok = r == 0 ? fz < 0.0f : r == 1 ? (fz > -10000.0f && fz < 10000.0f) : fz > 0.0f;
            if (cok && rok) m |= 4 << i;
        }
        return m | (spot_on ? 2 : 0);
    }
    if (slot == 532 || slot == 534) {
        for (int i = 0; i < n; i++) m |= 4 << i;
        return m | (spot_on && slot == 534 ? 2 : 0);
    }
    int rad = mask_radius(slot);
    if (rad < 0) return 0;
    for (int i = 0; i < n; i++) {
        double dx = (double)x - flares[i][0], dz = (double)z - flares[i][2];
        if (sqrt(dx * dx + dz * dz) < 5000.0 + rad) m |= 4 << i;
    }
    return m | (spot_on ? 2 : 0);
}

static void draw_slot(int slot, Matrix t, Color tint, float ox, float oz) {
    if (slot < 0 || slot >= NSLOT || !G.objects[slot].used) return;
    if (!M[slot].built) build(slot);
    int mask = gfx_light_mask(slot, ox, oz, L_DAY, L_SPOT, L_FL, L_NF);
    for (int i = 0; i < M[slot].n; i++) {
        Part *p = &M[slot].p[i];
        Material *mat = part_mat(p);
        mat->maps[MATERIAL_MAP_DIFFUSE].color = tint;
        if (mat->shader.id == lit.id) SetShaderValue(lit, lit_loc[6], &mask, SHADER_UNIFORM_INT);
        int tm = p->tex >= 0 ? MATMODE[p->tex + 1] : TM_OPAQUE;
        int special = tm == TM_ADD || tm == TM_MULT || tm == TM_INV;
        if (special) { rlDisableDepthMask(); begin_mode(tm); }
        DrawMesh(p->mesh, *mat, t);
        ST_PERF.draws++; ST_PERF.tris += p->mesh.triangleCount; ST_PERF.blends += 2 * special;
        if (special) { EndBlendMode(); rlEnableDepthMask(); }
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

/* Ramp children (ARamp 0x55..0x60, CH53 Ramp 0xBA..0xC1) and gun children (0x3D..0x48, 0x69..0x70) pitch about X;
   Cobra/CH53 main rotors (0x9A..0xA5, 0xC2..0xC9) yaw (+55/+25 per tick), tail rotors (0xA6..0xB1, 0xCA..0xD1) pitch (-40),
   C130 props (0xDA..0xF9) roll (-34, -36, +35, +33); yaw2 is active ticks for rotor/prop entities, degrees for turrets. SPEC-ENGINE-075 */
static int is_ramp(int s) { return (s >= 0x55 && s <= 0x60) || (s >= 0xBA && s <= 0xC1); }
static int is_gun_child(int s) { return (s >= 0x3D && s <= 0x48) || (s >= 0x69 && s <= 0x70); }
static int is_cobra_rotor(int s) { return s >= 0x9A && s <= 0xA5; }
static int is_ch53_rotor(int s) { return s >= 0xC2 && s <= 0xC9; }
static int is_tail_rotor(int s) { return (s >= 0xA6 && s <= 0xB1) || (s >= 0xCA && s <= 0xD1); }
static int is_c130_prop(int s) { return s >= 0xDA && s <= 0xF9; }
static Matrix child_pose(int s, float yaw2, float ramp, float gun_pitch) {
    static const float c130_rate[4] = { -34.0f, -36.0f, 35.0f, 33.0f };
    const ObhObject *o = &G.objects[s];
    Matrix r = is_ramp(s) ? MatrixRotateX(ramp * DEG) : is_gun_child(s) ? MatrixRotateX(gun_pitch * DEG)
             : is_cobra_rotor(s) ? MatrixRotateY(yaw2 * 55.0f * DEG) : is_ch53_rotor(s) ? MatrixRotateY(yaw2 * 25.0f * DEG)
             : is_tail_rotor(s) ? MatrixRotateX(yaw2 * -40.0f * DEG) : is_c130_prop(s) ? MatrixRotateZ(yaw2 * c130_rate[(s - 0xDA) >> 3] * DEG)
             : MatrixRotateY(yaw2 * DEG);
    return MatrixMultiply(r, MatrixTranslate(tr(o, 0), tr(o, 1), tr(o, 2)));
}
/* Hull pose: roll (Z) first, then pitch (X), then yaw (Y), then translate (VF-04). */
static Matrix hull_matrix(float roll, float pitch, float yaw, float x, float y, float z) {
    Matrix r = MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll * DEG), MatrixRotateX(pitch * DEG)), MatrixRotateY(yaw * DEG));
    return MatrixMultiply(r, MatrixTranslate(x, y, z));
}
void gfx_hull_point(float roll, float pitch, float yaw, const float pos[3], const float in[3], float out[3]) {
    Vector3 v = Vector3Transform((Vector3){ in[0], in[1], in[2] }, hull_matrix(roll, pitch, yaw, pos[0], pos[1], pos[2]));
    out[0] = v.x; out[1] = v.y; out[2] = v.z;
}
void gfx_child_point(int child, float turret_yaw, float ramp, const float in[3], float out[3]) {
    Vector3 p = Vector3Transform((Vector3){ in[0], in[1], in[2] }, child_pose(child, turret_yaw, ramp, 0));
    out[0] = p.x; out[1] = p.y; out[2] = p.z;
}
void gfx_gun_point(int child, float gun_pitch, const float in[3], float out[3]) {
    Vector3 p = Vector3Transform((Vector3){ in[0], in[1], in[2] }, child_pose(child, 0, 0, gun_pitch));
    out[0] = p.x; out[1] = p.y; out[2] = p.z;
}

static void draw_tree(int slot, Matrix parent, Color tint, float ox, float oz, float yaw2, float ramp, float gun_pitch, int depth) {
    draw_slot(slot, parent, tint, ox, oz);
    if (depth > 4) return;
    for (int s = slot >= 0 && slot < NSLOT ? kid_first[slot] : -1; s >= 0; s = kid_next[s])
        draw_tree(s, MatrixMultiply(child_pose(s, yaw2, ramp, gun_pitch), parent), tint, ox, oz, 0, 0, depth == 0 ? gun_pitch : 0, depth + 1);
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

static float altgun2_roll;
void gfx_set_altgun2_roll(float roll) { altgun2_roll = roll; }

Matrix gfx_weapon_matrix(const EngView *v, const ObhGeom *geom, int slot) {
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateX(v->pitch * DEG), MatrixRotateY((v->yaw + v->shake) * DEG)), MatrixTranslate(0, 800, 0));
    Matrix l = MatrixIdentity();   /* part -> mount: the part's own offset first, then its parent's tilt and offset */
    if (geom && geom->objects) {
        for (int k = slot, g = 0; k >= 0 && k < geom->n_objects && k != 19 && g < 4; k = geom->objects[k].link, g++) {
            float z = k == 21 ? v->kick[0] : k == 22 ? v->kick[1] : k == 27 ? v->kick[3] : 0;   /* SPEC-ENGINE-100 */
            if (k == 26) l = MatrixMultiply(l, MatrixRotateX(v->kick[2] * DEG));
            l = MatrixMultiply(l, MatrixTranslate(tr(&geom->objects[k], 0), tr(&geom->objects[k], 1), tr(&geom->objects[k], 2) + z));
        }
    }
    m = MatrixMultiply(l, m);
    if (slot == 24 && v->cannon_recoil > 0) m = MatrixMultiply(MatrixTranslate(0, 0, v->cannon_recoil), m);
    if (slot == 25 && altgun2_roll != 0) m = MatrixMultiply(MatrixRotateZ(altgun2_roll * DEG), m);
    return m;
}

/* An in-view gun polygon by polygon in file order (a later one wins a depth tie), cut at the near plane as the original does before it projects (SPEC-ENGINE-101). */
static void draw_gun(int slot, Matrix m) {
    static int idx[1024]; int n = obh_geom_collect(&G, slot, idx, 1024); if (n > 1024) n = 1024;
    Matrix mv = MatrixMultiply(m, rlGetMatrixModelview());
    typedef struct { Vector3 p; float d, u, v; } GV;
    for (int i = 0; i < n; i++) {
        const ObhPoly *p = &G.polys[idx[i]]; if (!is_env(p->type) || p->n < 3 || p->n > 24) continue;
        Texture2D t = gfx_tex(p->tex, NULL); if (!t.id) continue;
        GV in[24], out[48]; int k = 0;
        for (int c = 0; c < p->n; c++) {
            const ObhVert *q = &G.verts[p->first + c]; Vector3 a = { q->x, q->y, q->z };
            Vector3 e = Vector3Normalize(Vector3Subtract(Vector3Transform((Vector3){ q->nx, q->ny, q->nz }, mv), (Vector3){ mv.m12, mv.m13, mv.m14 }));
            in[c] = (GV){ Vector3Transform(a, m), -Vector3Transform(a, mv).z, 0.5f + 0.5f * e.x, 0.5f - 0.5f * e.y };
        }
        for (int c = 0; c < p->n; c++) {
            const GV *a = &in[c], *b = &in[(c + 1) % p->n];
            if (a->d >= T_NEAR) out[k++] = *a;
            if ((a->d >= T_NEAR) != (b->d >= T_NEAR)) { float f = (T_NEAR - a->d) / (b->d - a->d); out[k++] = (GV){ Vector3Lerp(a->p, b->p, f), T_NEAR, Lerp(a->u, b->u, f), Lerp(a->v, b->v, f) }; }
        }
        if (k < 3) continue;
        Matrix vw = rlGetMatrixModelview(); Vector3 a = Vector3Transform(out[0].p, vw), b = Vector3Transform(out[1].p, vw), c3 = Vector3Transform(out[2].p, vw);
        if (Vector3DotProduct(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c3, a)), a) >= 0) continue;   /* first three corners face away: the whole polygon goes (0x42E79F, SPEC-ENGINE-102) */
        begin_tris(t.id); rlColor4ub(255, 255, 255, 255);
        for (int f = 1; f + 1 < k; f++) { const GV *w[3] = { &out[0], &out[f], &out[f + 1] }; for (int c = 0; c < 3; c++) { rlTexCoord2f(w[c]->u, w[c]->v); rlVertex3f(w[c]->p.x, w[c]->p.y, w[c]->p.z); } }
        rlEnd();
    }
    rlSetTexture(0);
}
static void draw_weapons(const EngView *v) {
    int s[3], n = gfx_weapon_slots(v->weapon, v->altgun, s);
    BeginShaderMode(baked);
    for (int i = 0; i < n; i++) draw_gun(s[i], gfx_weapon_matrix(v, &G, s[i]));
    EndShaderMode();
}

static int night;                                                   /* 1 = night frame (soldier sprites darkened) */
/* SPEC-ENGINE-098: the spot is (0,820,0) / (0,0,-1) of object 1, which turns with the pitch and the unshaken yaw: looking down moves the light forward */
void gfx_spot(const EngView *v, float pos[3], float dir[3]) {
    eng_view_dir(&(EngView){ .yaw = v->yaw + v->shake, .pitch = v->pitch }, dir);
    eng_view_dir(&(EngView){ .yaw = v->yaw + v->shake, .pitch = v->pitch + 90 }, pos);
    for (int i = 0; i < 3; i++) pos[i] *= 820;
}
static void set_lights(const EngView *v, int daytime, const EngSprite *sp, int ns) {
    int nf = 0, on = v->spot && !daytime, ni = !daytime;
    memset(L_FL, 0, sizeof L_FL);
    for (int i = 0; i < ns && nf < 4; i++)                           /* deployed flares are the point lights */
        if (sp[i].kind == FX_FLARE && sp[i].size > 100) { L_FL[nf][0] = sp[i].x; L_FL[nf][1] = sp[i].y; L_FL[nf][2] = sp[i].z; nf++; }
    L_NF = nf; L_DAY = daytime; L_SPOT = on;
    float sp3[3], d[3]; gfx_spot(v, sp3, d);
    SetShaderValue(lit, lit_loc[0], &ni, SHADER_UNIFORM_INT);
    SetShaderValue(lit, lit_loc[1], sp3, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, lit_loc[2], d, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, lit_loc[3], &on, SHADER_UNIFORM_INT);
    if (nf) SetShaderValueV(lit, lit_loc[4], &L_FL[0][0], SHADER_UNIFORM_VEC3, nf);
    SetShaderValue(lit, lit_loc[5], &nf, SHADER_UNIFORM_INT);
}


/* ---------- unit shatter (SPEC-ENGINE-091, 0x4232FA/0x4237F2) ----------
   A destroyed unit's hull display list is cut into chunks of `chunk` consecutive records (40, or 20 for APCs); every chunk is one debris
   entity (slots 0x218..0x289) that keeps the hull's pose, spins about the hull origin and flies off. A new shatter clears all old pieces.
   The pieces' light mask is 0, so every vertex with a normal gets no light at all and draws black; Smooth and Reflected polygons take no light anyway and keep their look. */
#define NPIECE 114
#define PIECE_POLYS 48
typedef struct { int live, np, poly[PIECE_POLYS]; float pos[3], drawn[3], vel[3], rot[3], av[3]; } Piece;   /* drawn = position before the last step: the original places a piece before it moves it (SPEC-ENGINE-091) */
static Piece PC[NPIECE];

static int shatter_build(const ObhGeom *geom, int slot, int chunk, Piece *out, int max_pieces) {
    if (!geom || slot < 0 || slot >= geom->n_objects || !geom->objects[slot].used || chunk <= 0 || chunk > PIECE_POLYS) return 0;
    int cap = obh_geom_collect(geom, slot, NULL, 0);
    if (cap <= 0) return 0;
    int *idx = malloc((size_t)cap * sizeof *idx); if (!idx) return 0;
    obh_geom_collect(geom, slot, idx, cap);
    /* compiled display-list chunking (0x4232FA / 0x4237F2, SPEC-ENGINE-091): each Color/SetTexture/DisableTexture + Polygon is 1 command */
    int rec = 0, np = 0;
    for (int i = 0; i < cap && np < max_pieces; i++) {
        const ObhPoly *p = &geom->polys[idx[i]];
        rec += p->pre_cmds;
        int k = rec / chunk;
        if (k >= max_pieces) break;
        Piece *c = &out[k]; if (k + 1 > np) np = k + 1;
        if (c->np < PIECE_POLYS && drawable(p->type) && p->n >= 3) c->poly[c->np++] = idx[i];
        rec++;
    }
    free(idx);
    return np;
}

int gfx_shatter_plan(const ObhGeom *geom, int slot, int chunk, int *out_counts, int max_pieces) {
    if (!out_counts || max_pieces <= 0 || max_pieces > NPIECE) return 0;
    Piece tmp[NPIECE]; memset(tmp, 0, sizeof tmp);
    int np = shatter_build(geom, slot, chunk, tmp, max_pieces);
    for (int k = 0; k < np; k++) out_counts[k] = tmp[k].np;
    return np;
}

void gfx_shatter(int slot, const float at[3], float pitch, float yaw, float roll, int chunk, const float (*pv)[6], int npv) {
    memset(PC, 0, sizeof PC);
    if (!ready || slot >= NSLOT) return;
    int np = shatter_build(&G, slot, chunk, PC, NPIECE);
    for (int k = 0; k < np; k++) {
        Piece *c = &PC[k]; c->live = 1;
        memcpy(c->pos, at, sizeof c->pos);
        c->rot[0] = pitch; c->rot[1] = yaw; c->rot[2] = roll;
        if (k < npv) { for (int a = 0; a < 3; a++) { c->av[a] = pv[k][a]; c->vel[a] = pv[k][3 + a]; } }
    }
    gfx_shatter_step();                                                  /* the spawn tick already runs the update loop once (0x422D7E) */
}
void gfx_shatter_step(void) {                                           /* once per game tick */
    for (int i = 0; i < NPIECE; i++) {
        Piece *q = &PC[i]; if (!q->live) continue;
        if (q->pos[1] < 0) { q->live = 0; continue; }
        memcpy(q->drawn, q->pos, sizeof q->drawn);
        q->vel[0] *= 0.98f; q->vel[2] *= 0.98f; q->vel[1] -= 3;
        for (int a = 0; a < 3; a++) { q->pos[a] += q->vel[a]; q->rot[a] += q->av[a]; }
    }
}
int gfx_shatter_live(void) { int n = 0; for (int i = 0; i < NPIECE; i++) n += PC[i].live; return n; }
static void draw_pieces(void) {
    for (int i = 0; i < NPIECE; i++) {
        const Piece *q = &PC[i]; if (!q->live) continue;
        Matrix m = hull_matrix(q->rot[2], q->rot[0], q->rot[1], q->drawn[0], q->drawn[1], q->drawn[2]), mv = MatrixMultiply(m, rlGetMatrixModelview());
        for (int j = 0; j < q->np; j++) {
            const ObhPoly *p = &G.polys[q->poly[j]];
            Texture2D tx = { 0 }; int mode = TM_OPAQUE, tex = is_env(p->type) ? p->tex : group_of(p);
            if (tex >= 0) tx = gfx_tex(tex, &mode);
            if (mode != TM_OPAQUE) tx.id = 0;                          /* keyed/blended textures: flat colour (shortcut) */
            begin_tris(tx.id);
            for (int k = 1; k + 1 < p->n; k++) {
                const int ix[3] = { 0, k, k + 1 };
                for (int c = 0; c < 3; c++) {
                    const ObhVert *v = &G.verts[p->first + ix[c]];
                    Vector3 w = Vector3Transform((Vector3){ v->x, v->y, v->z }, m);
                    float sh = has_normal(p->type) ? 0.0f : shade(p, v), tu = v->u, tv = v->v;   /* light mask 0: vertices with a normal draw black, baked and mirror ones keep their colour */
                    if (is_env(p->type)) { Vector3 n = Vector3Normalize(Vector3Subtract(Vector3Transform((Vector3){ v->nx, v->ny, v->nz }, mv), (Vector3){ mv.m12, mv.m13, mv.m14 })); tu = 0.5f + 0.5f * n.x; tv = 0.5f - 0.5f * n.y; }   /* as ENV_VS */
                    int white = tex >= 0 && tx.id;
                    rlColor4ub((unsigned char)((white ? 255 : p->r) * sh), (unsigned char)((white ? 255 : p->g) * sh), (unsigned char)((white ? 255 : p->b) * sh), 255);
                    rlTexCoord2f(tu, tv); rlVertex3f(w.x, w.y, w.z);
                }
            }
            rlEnd();
        }
        rlSetTexture(0);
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

/* nearest cell, no interpolation (0x415071..0x4150EC reads hmap[trunc((x+15000)*0.05) + trunc((z+15000)*0.05)*1501] * 8); clamped to the array outside the box */
float gfx_ground_cell(float x, float z) {
    if (!HM.v) return 0;
    int i = (int)(((double)x + 15000.0) * 0.05), j = (int)(((double)z + 15000.0) * 0.05);
    i = i < 0 ? 0 : i >= (int)HM.w ? (int)HM.w - 1 : i; j = j < 0 ? 0 : j >= (int)HM.h ? (int)HM.h - 1 : j;
    return 8.0f * HM.v[(size_t)j * HM.w + i];
}

/* Draped shadow (SPEC-ENGINE-073): the unit's shadow object, yaw only, every vertex Y = nearest terrain cell at that vertex * 8 + 12 (S3, 0x415071..0x4150EC).
   Fills out[] with triangle corners (x, y, z, u, v) and returns how many corners; *tex = texture slot. With an eye, a polygon whose first three corners face away
   is dropped whole, as the original does before drawing (0x42E79F, SPEC-ENGINE-102): the GPU alone would keep half of a bent quad. */
int gfx_drape(int obj, float x, float z, float yaw, const float *eye, float (*out)[5], int cap, int *tex) {
    int idx[64], n = 0;
    if (obj < 0 || obj >= NSLOT || !G.objects[obj].used) return 0;
    int total = obh_geom_collect(&G, obj, NULL, 0);
    if (total <= 0 || total > 64) return 0;
    obh_geom_collect(&G, obj, idx, total);
    float cy = cosf(yaw * DEG), sy = sinf(yaw * DEG);
    for (int i = 0; i < total; i++) {
        const ObhPoly *p = &G.polys[idx[i]];
        if (!drawable(p->type) || p->n < 3) continue;
        *tex = p->tex; int n0 = n;
        for (int f = 1; f + 1 < p->n && n + 3 <= cap; f++)
            for (int c = 0; c < 3; c++, n++) {
                const ObhVert *v = &G.verts[p->first + (c ? f + c - 1 : 0)];
                float wx = x + v->x * cy + v->z * sy, wz = z - v->x * sy + v->z * cy;
                out[n][0] = wx; out[n][1] = gfx_ground_cell(wx, wz) + T_SHADOW_LIFT; out[n][2] = wz; out[n][3] = v->u; out[n][4] = v->v;
            }
        if (eye && n - n0 >= 3) {
            Vector3 a = { out[n0][0], out[n0][1], out[n0][2] }, b = { out[n0 + 1][0], out[n0 + 1][1], out[n0 + 1][2] }, c = { out[n0 + 2][0], out[n0 + 2][1], out[n0 + 2][2] };
            if (Vector3DotProduct(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)), Vector3Subtract((Vector3){ eye[0], eye[1], eye[2] }, a)) <= 0) n = n0;
        }
    }
    return n;
}

/* SPEC-ENGINE-097: each row of an effect ring is its own polygon of the pool's object, with its own corner -> UV order (turned or mirrored). */
#define FXROWS 156
static float FXUV[FX_COUNT][FXROWS][4][2]; static int fxuv_ready;
static void fxuv_build(void) {
    static const short OBJ[FX_COUNT] = { [FX_TRACER] = 520, [FX_FLARE] = 522, [FX_SMOKE] = 523, [FX_SMOKEB] = 524, [FX_EXPLODE_V] = 525, [FX_EXPLODE_F] = 526, [FX_EXPLODE_A] = 527, [FX_FIRE] = 528, [FX_DIRT] = 529, [FX_BLOOD] = 530 };
    static int idx[FXROWS + 1];
    for (int f = 0; f < FX_COUNT; f++) {
        int total = OBJ[f] ? obh_geom_collect(&G, OBJ[f], idx, FXROWS + 1) : 0;
        for (int i = 0, k = 0; i < total && i <= FXROWS && k < FXROWS; i++) {
            const ObhPoly *p = &G.polys[idx[i]];
            if (!is_textured(p->type) || p->n != 4) continue;
            for (int c = 0; c < 4; c++) { FXUV[f][k][c][0] = G.verts[p->first + c].u; FXUV[f][k][c][1] = G.verts[p->first + c].v; }
            k++;
        }
    }
    fxuv_ready = 1;
}
const float (*gfx_effect_uv(int kind, int row))[2] { if (!fxuv_ready) fxuv_build(); return (const float (*)[2])FXUV[kind][row % FXROWS]; }

/* Camera-facing effect quad. ExplodeV, DirtHit and fire stand on their position: the first two turn about that base point with the whole camera, fire by yaw only. */
static void draw_effect(Camera3D cam, Texture2D t, Rectangle src, const EngSprite *s, float w, float h, Color c) {
    const float (*uv)[2] = gfx_effect_uv(s->kind == FX_SMOKE && !s->frame ? FX_SMOKEB : s->kind, s->row);   /* the aircraft smoke rows are rows 0..119 of the black pool */
    Matrix v = GetCameraMatrix(cam);
    Vector3 r = { v.m0, v.m4, v.m8 }, u = { v.m1, v.m5, v.m9 };
    if (s->kind == FX_FIRE) u = (Vector3){ 0, 1, 0 };                /* r is already horizontal */
    int base = s->kind == FX_FIRE || s->kind == FX_EXPLODE_V || s->kind == FX_DIRT;
    float cx[4] = { -0.5f * w, -0.5f * w, 0.5f * w, 0.5f * w }, top = base ? h : 0.5f * h, bot = base ? 0 : -0.5f * h, cy[4] = { top, bot, bot, top };   /* corners in file order: TL, BL, BR, TR */
    rlSetTexture(t.id); rlBegin(RL_QUADS); rlColor4ub(c.r, c.g, c.b, c.a);
    for (int k = 0; k < 4; k++) {
        rlTexCoord2f((src.x + uv[k][0] * src.width) / t.width, (src.y + uv[k][1] * src.height) / t.height);
        rlVertex3f(s->x + cx[k] * r.x + cy[k] * u.x, s->y + cx[k] * r.y + cy[k] * u.y, s->z + cx[k] * r.z + cy[k] * u.z);
    }
    rlEnd(); rlSetTexture(0);
}

/* SPEC-ENGINE-096: colour-keyed quads (soldiers, grenades) are plain models: drawn before the effects, writing depth. Everything else is one list sorted by
   view depth in buckets of 4, far first; inside a bucket the entity order (ground shadows, then the effect pools), then age.
   shortcut: rotor discs belong to that list too but are drawn with their hull; upgrade if smoke behind a rotor ever looks wrong. */
static int is_keyed(int kind) { return kind == FX_SOLDIER || kind == FX_SOLDIER2 || kind == FX_GRENADE; }
static int pool_rank(const EngSprite *s) {
    static const unsigned char R[FX_COUNT] = { [FX_SHADOW] = 0, [FX_TRACER] = 1, [FX_FLARE] = 2, [FX_SMOKE] = 4, [FX_SMOKEB] = 5, [FX_EXPLODE_V] = 6, [FX_EXPLODE_F] = 7, [FX_EXPLODE_A] = 8, [FX_FIRE] = 9, [FX_DIRT] = 10, [FX_BLOOD] = 11 };
    return s->kind == FX_SMOKE && s->frame ? 3 : R[s->kind];       /* white missile smoke before the black pool */
}
typedef struct { int i, bucket, rank; } Sorted;
static int by_far(const void *a, const void *b) {
    const Sorted *x = a, *y = b;
    return x->bucket != y->bucket ? (y->bucket > x->bucket) - (y->bucket < x->bucket) : x->rank != y->rank ? x->rank - y->rank : x->i - y->i;
}
/* indices of the effect sprites in draw order; dir = unit view direction */
int gfx_effect_order(const float eye[3], const float dir[3], const EngSprite *sp, int n, const Sorted **out) {
    static Sorted *o; static int ocap;                              /* grown, never freed: no per-frame malloc */
    if (n > ocap) { Sorted *g = realloc(o, (size_t)n * sizeof *o); if (!g) return 0; o = g; ocap = n; }
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (is_keyed(sp[i].kind)) continue;
        float d = (sp[i].x - eye[0]) * dir[0] + (sp[i].y - eye[1]) * dir[1] + (sp[i].z - eye[2]) * dir[2];
        if (sp[i].kind == FX_FIRE && dir[1] > 0) d += sp[i].size_y * dir[1];   /* the far corner of an upright quad seen from below */
        if (d < (sp[i].kind == FX_SHADOW ? -300 : T_NEAR)) continue;   /* a quad nearer than the near plane is dropped whole (0x42EDD2) */
        o[k++] = (Sorted){ i, (int)lrintf(d) >> 2, pool_rank(&sp[i]) };
    }
    if (k) qsort(o, (size_t)k, sizeof *o, by_far);
    *out = o; return k;
}

/* spec/re/day-night.md section 3: soldiers 0x282828 at night (215 by day), grenade 0x404040 at night, DirtHit 0.5 day / 0.25 night (0x4159AA..0x4159CF), rest untinted */
Color sprite_tint(int kind, int night) {
    if (kind == FX_SOLDIER || kind == FX_SOLDIER2) return night ? (Color){ 40, 40, 40, 255 } : (Color){ 215, 215, 215, 255 };
    if (night && kind == FX_GRENADE) return (Color){ 64, 64, 64, 255 };
    if (kind == FX_DIRT) { unsigned char v = night ? 64 : 128; return (Color){ v, v, v, 255 }; }
    return WHITE;
}
/* SPEC-ENGINE-087: a soldier quad is turned by the camera yaw only; its right axis is horizontal whatever the pitch (+X when looking straight up/down). */
Vector3 sprite_yaw_right(Vector3 fwd) {
    float l = sqrtf(fwd.x * fwd.x + fwd.z * fwd.z);
    return l < 1e-6f ? (Vector3){ 1, 0, 0 } : (Vector3){ -fwd.z / l, 0, fwd.x / l };
}
/* axes of a soldier quad: turned to the camera by yaw; a thrown one rolls in its own plane (SPEC-ENGINE-105), a hanging one swings with its carrier (SPEC-ENGINE-107) */
void sprite_axes(const EngSprite *s, Vector3 fwd, Vector3 *r, Vector3 *u) {
    *r = sprite_yaw_right(fwd); *u = (Vector3){ 0, 1, 0 };
    Vector3 ax[2] = { Vector3CrossProduct(*r, *u), { cosf(s->hang_yaw * DEG2RAD), 0, -sinf(s->hang_yaw * DEG2RAD) } };
    float a[2] = { s->roll * DEG2RAD, s->hang * DEG2RAD };
    for (int i = 0; i < 2; i++) if (a[i] != 0) { *r = Vector3RotateByAxisAngle(*r, ax[i], a[i]); *u = Vector3RotateByAxisAngle(*u, ax[i], a[i]); }
}
/* p = middle of the bottom edge */
static void draw_quad(Texture2D t, Rectangle src, Vector3 p, Vector3 r, Vector3 u, Vector2 size, Color tint) {
    static const float X[4] = { -0.5f, 0.5f, 0.5f, -0.5f }, Y[4] = { 0, 0, 1, 1 };   /* BL, BR, TR, TL */
    rlSetTexture(t.id); rlBegin(RL_QUADS); rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    for (int c = 0; c < 4; c++) {
        float x = X[c] * size.x, y = Y[c] * size.y;
        rlTexCoord2f((src.x + (X[c] + 0.5f) * src.width) / t.width, (src.y + (1 - Y[c]) * src.height) / t.height);
        rlVertex3f(p.x + x * r.x + y * u.x, p.y + x * r.y + y * u.y, p.z + x * r.z + y * u.z);
    }
    rlEnd(); rlSetTexture(0);
}
static void draw_keyed(Camera3D cam, const EngSprite *sp, int n) {
    BeginShaderMode(lit);                                           /* discards the key colour, so the quad can write depth */
    for (int i = 0; i < n; i++) {
        const EngSprite *s = &sp[i]; if (!is_keyed(s->kind)) continue;
        Vector3 p = { s->x, s->y, s->z }; Color tint = sprite_tint(s->kind, night); tint.a = 250;   /* 250 = no light */
        ST_PERF.sprites++;
        if (s->kind == FX_GRENADE) {                                /* 16 x 30, centred, turned with the whole camera (0x42280C); u 0..31, v 0..57 of 63 */
            Texture2D t = gfx_tex(17, NULL); Matrix v = GetCameraMatrix(cam); Vector3 r = { v.m0, v.m4, v.m8 }, u = { v.m1, v.m5, v.m9 };
            float h = s->size * 30 / 16;
            if (t.id) draw_quad(t, (Rectangle){ 0, 0, t.width * 31.0f / 63, t.height * 57.0f / 63 }, Vector3Subtract(p, Vector3Scale(u, h / 2)), r, u, (Vector2){ s->size, h }, tint);
            continue;
        }
        Strip *st = strip_get(s->kind); if (!st) continue;
        int f = ((s->frame % st->frames) + st->frames) % st->frames;
        Vector3 r, u; sprite_axes(s, Vector3Subtract(cam.target, cam.position), &r, &u); p.y -= s->size_y / 2;
        draw_quad(st->c[f / st->cf], (Rectangle){ 0, (float)(f % st->cf) * st->fh, (float)st->fw, (float)st->vis }, p, r, u, (Vector2){ s->size, s->size_y }, tint);
    }
    EndShaderMode();
}
static void draw_effects(Camera3D cam, const EngSprite *sp, int n) {
    Vector3 f = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    const Sorted *o; n = gfx_effect_order((float[3]){ cam.position.x, cam.position.y, cam.position.z }, (float[3]){ f.x, f.y, f.z }, sp, n, &o);
    rlDisableDepthMask();
    unsigned last_tex = 0; int cur = 0;                                                     /* 0 none, 1 screen, 2 alpha, 3 multiply: switch only on change (each switch flushes the batch) */
    #define BLEND(w) do { int _w = (w); if (_w != cur) { ST_PERF.blends++; if (cur) EndBlendMode(); cur = _w; if (_w == 1) begin_screen(); else if (_w == 4) begin_mode(TM_INV); else BeginBlendMode(_w == 2 ? BLEND_ALPHA : BLEND_MULTIPLIED); } } while (0)
    for (int i = 0; i < n; i++) {
        const EngSprite *s = &sp[o[i].i];
        if (s->kind == FX_SHADOW) {
            BLEND(3);
            static float dv[384][5]; int tx = -1, nv = gfx_drape(s->frame, s->x, s->z, s->size, (float[3]){ cam.position.x, cam.position.y, cam.position.z }, dv, 384, &tx);   /* size = yaw, frame = shadow object */
            BeginShaderMode(baked);
            begin_tris(gfx_tex(tx, NULL).id); rlColor4ub(255, 255, 255, 255);
            for (int k = 0; k < nv; k++) { rlTexCoord2f(dv[k][3], dv[k][4]); rlVertex3f(dv[k][0], dv[k][1], dv[k][2]); }
            rlEnd(); rlSetTexture(0); EndShaderMode();
            continue;
        }
        if (s->kind == FX_SMOKEB || s->kind == FX_SMOKE) {
            Texture2D ts = gfx_tex(11, NULL);
            if (!ts.id) continue;
            unsigned char v = (unsigned char)lroundf(Clamp(s->alpha, 0, 1) * 255.0f);
            ST_PERF.sprites++; if (ts.id != last_tex) { ST_PERF.sprite_tex++; last_tex = ts.id; }
            BLEND(s->kind == FX_SMOKE && s->frame ? 1 : 4);   /* 0x449700 missile screen blend vs 0x447D40 subtractive (SPEC-ENGINE-094) */
            draw_effect(cam, ts, (Rectangle){ 0, 0, (float)ts.width, (float)ts.height }, s, s->size, s->size, (Color){ v, v, v, 255 });
            continue;
        }
        Texture2D t; Rectangle src; int mode;
        Strip *st = strip_get(s->kind);
        if (st) {
            int f = ((s->frame % st->frames) + st->frames) % st->frames;
            t = st->c[f / st->cf]; mode = st->mode;
            src = (Rectangle){ 0, (float)(f % st->cf) * st->fh, (float)st->fw, (float)st->vis };
        } else {
            int slot = s->kind == FX_FLARE ? 8 : s->kind == FX_TRACER ? 9 : -1;
            if (slot < 0) continue;
            t = gfx_tex(slot, &mode); src = (Rectangle){ 0, 0, (float)t.width, (float)t.height };
        }
        if (!t.id) continue;
        ST_PERF.sprites++; if (t.id != last_tex) { ST_PERF.sprite_tex++; last_tex = t.id; }
        BLEND(mode == TM_ADD ? 1 : mode == TM_MULT ? 3 : 2);
        Color tint = sprite_tint(s->kind, night);
        float bh = s->size_y > 0 ? s->size_y : s->size * src.height / src.width;
        draw_effect(cam, t, src, s, s->size, bh, tint);
    }
    if (cur) EndBlendMode();
    rlDrawRenderBatchActive();                                      /* SPEC-ENGINE-089: submit the batched sprites while the mask is still off */
    rlEnableDepthMask();
}

/* ---------- frame ---------- */
int gfx_load_data(void) {                       /* no GL needed: tests use it */
    if (obh_geom_load("Geometry.3D", &G)) return -1;
    if (obh_map_load("HMap1501x1501.hmap", &HM)) memset(&HM, 0, sizeof HM);   /* shadows fall back to y=0 */
    return 0;
}

int gfx_init(void) {
    if (gfx_load_data()) return -1;
    lit = LoadShaderFromMemory(LIT_VS, LIT_FS);
    envsh = LoadShaderFromMemory(ENV_VS, ENV_FS); baked = LoadShaderFromMemory(BAKED_VS, BAKED_FS);
    static const char *un[] = { "uNight", "uSpotPos", "uSpotDir", "uSpotOn", "uFlare", "uFlares", "uLightMask" };
    for (int i = 0; i < 7; i++) lit_loc[i] = GetShaderLocation(lit, un[i]);
    for (int i = 0; i < G.n_polys; i++) { int t = G.polys[i].tex; if (t >= 0 && t < NTEX && !SLOTMODE[t]) SLOTMODE[t] = G.polys[i].mode; }
    build_kids();
    ready = 1;
    return 0;
}

void gfx_shutdown(void) {
    if (!ready) return;
    for (int s = 0; s < NSLOT; s++) { for (int i = 0; i < M[s].n; i++) UnloadMesh(M[s].p[i].mesh); free(M[s].p); }
    for (int i = 0; i < NTEX; i++) if (TX[i].t.id) UnloadTexture(TX[i].t);
    for (int k = 0; k < FX_COUNT; k++) for (int i = 0; i < ST[k].nc; i++) UnloadTexture(ST[k].c[i]);
    for (int l = 0; l < 3; l++) for (int i = 0; i <= NTEX; i++) if (MAT[l][i].maps) { MAT[l][i].maps[MATERIAL_MAP_DIFFUSE].texture = (Texture2D){ 0 }; MAT[l][i].shader = (Shader){ 0 }; free(MAT[l][i].maps); }
    UnloadShader(lit); UnloadShader(envsh); UnloadShader(baked); obh_geom_free(&G); obh_map_free(&HM);
    memset(M, 0, sizeof M); memset(MAT, 0, sizeof MAT); memset(SLOTMODE, 0, sizeof SLOTMODE); memset(TX, 0, sizeof TX); memset(ST, 0, sizeof ST);
    ready = 0;
}

void (*gfx_overlay3d)(void);
int gfx_widescreen = 0, gfx_render_pct = 100;
static int OUT_W, OUT_H;
static RenderTexture2D OUT_RT;
void eng_set_output(int w, int h) {
    if (OUT_RT.id) UnloadRenderTexture(OUT_RT);
    OUT_W = w; OUT_H = h; OUT_RT = (RenderTexture2D){ 0 };
    if (w) OUT_RT = LoadRenderTexture(w, h);
}
void eng_output_begin(void) { if (OUT_RT.id) BeginTextureMode(OUT_RT); }
void eng_output_end(void) { if (OUT_RT.id) EndTextureMode(); }
Image eng_output_image(void) {
    Image im = OUT_RT.id ? LoadImageFromTexture(OUT_RT.texture) : LoadImageFromScreen();
    if (OUT_RT.id) ImageFlipVertical(&im);
    ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8); return im;
}
void eng_out_size(int *w, int *h) { *w = OUT_W ? OUT_W : GetScreenWidth(); *h = OUT_H ? OUT_H : GetScreenHeight(); }
ViewFit gfx_view_rect(void) {
    int w, h; eng_out_size(&w, &h);
    if (!gfx_widescreen) return view_fit(w, h, T_HUD_W, T_HUD_H);
    return (ViewFit){ (float)h / T_HUD_H, 0, 0, w, h };
}
/* Camera of the last drawn frame, for gfx_project (SPEC-DEBUG-083). Focal = view height * 4/3 (SPEC-ENGINE-004). */
static struct { float eye[3], f[3], r[3], u[3], focal; ViewFit vr; int ok; } LC;
int gfx_project(const float p[3], float out[2]) {
    if (!LC.ok) return 0;
    float d[3] = { p[0] - LC.eye[0], p[1] - LC.eye[1], p[2] - LC.eye[2] };
    float z = d[0] * LC.f[0] + d[1] * LC.f[1] + d[2] * LC.f[2];
    if (z < 10) return 0;                                            /* behind the near plane */
    float x = LC.vr.x + LC.vr.w / 2 + (d[0] * LC.r[0] + d[1] * LC.r[1] + d[2] * LC.r[2]) * LC.focal / z;
    float y = LC.vr.y + LC.vr.h / 2 - (d[0] * LC.u[0] + d[1] * LC.u[1] + d[2] * LC.u[2]) * LC.focal / z;
    if (x < LC.vr.x || y < LC.vr.y || x >= LC.vr.x + LC.vr.w || y >= LC.vr.y + LC.vr.h) return 0;
    out[0] = x + 0.5f; out[1] = y + 0.5f; return 1;                  /* as the projection in gfx_frame (SPEC-ENGINE-095) */
}
void gfx_frame(const EngView *v, int daytime, const EngModel *m, int nm, const EngSprite *s, int ns) {
    float d[3]; eng_view_dir(v, d);
    float eye[3] = { 0, T_EYE_Y, 0 }, cd[3] = { d[0], d[1], d[2] };   /* camera: the gun's eye, or the dev free-fly camera */
    if (v->fly) { eye[0] = v->fx; eye[1] = v->fy; eye[2] = v->fz; eng_view_dir(&(EngView){ .yaw = v->fyaw, .pitch = v->fpitch }, cd); }
    { unsigned b = ST_PERF.builds; ST_PERF = (GfxStats){ 0 }; ST_PERF.builds = b; ST_PERF.models = nm; }
    Camera3D cam = { { eye[0], eye[1], eye[2] }, { eye[0] + cd[0], eye[1] + cd[1], eye[2] + cd[2] }, { 0, 1, 0 }, 2 * atanf(0.375f) * RAD2DEG, CAMERA_PERSPECTIVE };   /* fixed vertical FOV, focal = view_h * 4/3 (SPEC-ENGINE-062) */
    ViewFit vr = gfx_view_rect(); int ow, oh; eng_out_size(&ow, &oh);
    { float l = sqrtf(cd[0] * cd[0] + cd[1] * cd[1] + cd[2] * cd[2]), f[3] = { cd[0] / l, cd[1] / l, cd[2] / l };   /* r = f x up, u = r x f */
      float r[3] = { -f[2], 0, f[0] }, rl = sqrtf(r[0] * r[0] + r[2] * r[2]); r[0] /= rl; r[2] /= rl;
      memcpy(LC.eye, eye, sizeof eye); memcpy(LC.f, f, sizeof f); memcpy(LC.r, r, sizeof r);
      LC.u[0] = r[1] * f[2] - r[2] * f[1]; LC.u[1] = r[2] * f[0] - r[0] * f[2]; LC.u[2] = r[0] * f[1] - r[1] * f[0];
      LC.focal = vr.h * 4.0f / 3; LC.vr = vr; LC.ok = 1; }
    float aspect = (float)vr.w / vr.h, cull_ang = atanf(0.375f * hypotf(aspect, 1)) * RAD2DEG + (T_CULL_ANG - 32);   /* frustum corner + the old 8 degree margin */
    Color sky = daytime ? (Color){ 150, 185, 225, 255 } : (Color){ 8, 10, 30, 255 };
    static RenderTexture2D SC; static int scw, sch;                  /* RenderScale != 1: battlefield target, drawn bilinear into the view rect (SPEC-ENGINE-068) */
    int scaled = gfx_render_pct != 100 && ready; ViewFit dst = vr;
    ClearBackground(BLACK);                                          /* bars (Widescreen=0) */
    if (scaled) {
        int nw = vr.w * gfx_render_pct / 100, nh = vr.h * gfx_render_pct / 100;
        if (nw != scw || nh != sch) { if (SC.id) UnloadRenderTexture(SC); SC = LoadRenderTexture(nw, nh); SetTextureFilter(SC.texture, TEXTURE_FILTER_BILINEAR); scw = nw; sch = nh; }
        eng_output_end(); BeginTextureMode(SC);
        vr = (ViewFit){ 0, 0, 0, nw, nh }; oh = nh;
    }
    BeginScissorMode(vr.x, vr.y, vr.w, vr.h);
    ClearBackground(sky);
    EndScissorMode();
    if (!ready) return;
    Color tint = WHITE;                                              /* night darkness comes from the lights, not a tint */
    night = !daytime;
    set_lights(v, daytime, s, ns);
    rlSetClipPlanes(T_NEAR, T_FAR);
    BeginMode3D(cam);
    rlViewport(vr.x, oh - vr.y - vr.h, vr.w, vr.h);                  /* BeginMode3D takes its aspect from the whole framebuffer: use the view's */
    Matrix proj = MatrixPerspective(cam.fovy * DEG2RAD, aspect, T_NEAR, T_FAR);
    proj.m8 -= 1.0f / vr.w; proj.m9 += 1.0f / vr.h;                  /* D3D7 pixel centres are at whole pixels: the original's view sits half a pixel right and down (SPEC-ENGINE-095) */
    rlSetMatrixProjection(proj);
    rlEnableBackfaceCulling();                                       /* BH2.exe uses D3DCULL_CCW (W3-1a) */
    rlDisableDepthMask(); rlDisableDepthTest();                       /* sky first, behind everything */
    if (!(v->hide & HIDE_SKY)) draw_slot(daytime ? 8 : 9, MatrixTranslate(0, -1000, 0), tint, 0, 0);
    rlEnableDepthTest(); rlEnableDepthMask();
    for (int t = 10; t <= 18; t++) draw_slot(t, MatrixIdentity(), tint, 0, 0);
    draw_slot(532, MatrixTranslate(tr(&G.objects[532], 0), tr(&G.objects[532], 1), tr(&G.objects[532], 2)), tint, 0, 0);   /* sandbag ring around the player's eye (SPEC-ENGINE-088) */
    draw_slot(daytime ? 533 : 534, MatrixIdentity(), tint, 0, 0);           /* foliage / ground cover */
    for (int i = 0; i < nm; i++) {
        float dx = m[i].x - eye[0], dy = m[i].y - eye[1], dz = m[i].z - eye[2], dl = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dl > T_CULL_R && (dx * cd[0] + dy * cd[1] + dz * cd[2]) / dl < cosf(cull_ang * DEG + asinf(T_CULL_R / dl))) continue;   /* outside the view cone */
        Matrix t = hull_matrix(m[i].roll, m[i].pitch, m[i].yaw, m[i].x, m[i].y, m[i].z);
        draw_tree(m[i].slot, t, tint, m[i].x, m[i].z, m[i].yaw2, m[i].ramp, m[i].gun_pitch, m[i].bare ? 5 : 0);     /* hull + linked children (turret, gun, rotor) */
    }
    draw_keyed(cam, s, ns);
    if (!(v->hide & HIDE_GUN)) draw_weapons(v);
    if (!v->no_crosshair && !(v->hide & HIDE_HUD)) {                                      /* Crosshair object (535), linked to the gun mount, over the scene but under pieces and effects (SPEC-ENGINE-096) */
        rlDisableDepthTest(); draw_slot(535, gfx_weapon_matrix(v, &G, 535), (Color){ 255, 0, 32, 255 }, 0, 0); rlDrawRenderBatchActive(); rlEnableDepthTest();
    }
    draw_pieces();
    rlDrawRenderBatchActive();
    draw_effects(cam, s, ns);
    if (gfx_overlay3d) gfx_overlay3d();
    EndMode3D();
    rlViewport(0, 0, scaled ? vr.w : ow, oh);
    if (scaled) {
        EndTextureMode(); eng_output_begin();
        DrawTexturePro(SC.texture, (Rectangle){ 0, 0, (float)vr.w, -(float)vr.h }, (Rectangle){ (float)dst.x, (float)dst.y, (float)dst.w, (float)dst.h }, (Vector2){ 0 }, 0, WHITE);
    }
}
