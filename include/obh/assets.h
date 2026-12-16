/* Original-format asset loaders (ADR-0006). Plain C, no raylib: see assets_rl.h for glue.
   All loaders return 0 on success, <0 on failure; obh_err() gives the reason (not thread-safe). */
#ifndef OBH_ASSETS_H
#define OBH_ASSETS_H
#include <stddef.h>

const char *obh_err(void);

/* ---- path resolver (SPEC-ASSET-001..003) ---- */
/* Asset root: $BH_ASSET_DIR or "out/assets". */
const char *obh_asset_root(void);
/* Resolve rel (case-insensitive per path component) under the root. Tries rel, then
   BH2Game/rel, then Fichas/rel. Writes the real path to out. 0 = found. */
int obh_asset_find(const char *rel, char *out, size_t n);
/* Read a whole file (malloc'd, NUL-terminated, *len excludes the NUL). NULL on failure. */
unsigned char *obh_read_file(const char *path, size_t *len);
unsigned char *obh_asset_read(const char *rel, size_t *len);

/* ---- raw images and maps (SPEC-ASSET-010..015) ---- */
/* Last "<W>x<H>" (an optional '.' before the x is allowed) in the base name. 0 = found. */
int obh_name_dims(const char *path, int *w, int *h);
typedef struct { int w, h; unsigned char *rgb; } ObhImage;      /* top row first, R,G,B */
int obh_t24_parse(const char *name, const unsigned char *buf, size_t len, ObhImage *out); /* takes a copy */
int obh_t24_load(const char *rel, ObhImage *out);
void obh_image_free(ObhImage *img);
typedef struct { int w, h; unsigned char *v; } ObhMap;          /* row-major, one byte per vertex */
int obh_map_parse(const char *name, const unsigned char *buf, size_t len, ObhMap *out);
int obh_map_load(const char *rel, ObhMap *out);
void obh_map_free(ObhMap *m);

/* ---- Geometry.3D (SPEC-ASSET-020..027) ---- */
enum { OBH_PT_BOUNDINGVOL, OBH_PT_SMOOTH, OBH_PT_SMOOTHL, OBH_PT_VERTICES, OBH_PT_TEXTURED,
       OBH_PT_TXTRALPHA, OBH_PT_SORTTXTR, OBH_PT_TEXTUREDL, OBH_PT_CONVERTTEXTUREDL,
       OBH_PT_REFLECTED, OBH_PT_REFLECTEDL, OBH_PT_COUNT };
typedef struct { float x, y, z, nx, ny, nz, u, v, intensity; } ObhVert; /* unused fields 0; u,v divided by TextureScale; intensity 0..1 */
typedef struct {
    int type;                 /* OBH_PT_* */
    int first, n;             /* vertex range in ObhGeom.verts */
    int tex;                  /* texture slot at the time, -1 = untextured */
    unsigned char r, g, b;    /* current Color */
    unsigned char mode;       /* SetTexture 3rd argument = render mode 0..6 (SPEC-ENGINE-009) */
    unsigned char pre_cmds;   /* Color / SetTexture* / DisableTexture commands before this polygon (SPEC-ENGINE-091) */
} ObhPoly;
typedef struct {
    int used, visible;
    float translate[3], rotate[3];
    int link, instance, copy; /* resolved absolute slots, -1 = none */
    int first_poly, n_poly;
} ObhObject;
enum { OBH_TEX_MAP, OBH_TEX_COLORKEYED, OBH_TEX_ANIMATED, OBH_TEX_FILM };
typedef struct { int kind, slot /* id for Animated/Film */, frames, bpp, w, h; char file[64]; } ObhTexDecl;
typedef struct {
    ObhObject *objects; int n_objects;   /* indexed by slot; check .used */
    ObhPoly *polys; int n_polys;
    ObhVert *verts; int n_verts;
    ObhTexDecl *texdecls; int n_texdecls;
} ObhGeom;
int obh_geom_parse(const char *buf, size_t len, ObhGeom *g);
int obh_geom_load(const char *rel, ObhGeom *g);
void obh_geom_free(ObhGeom *g);
/* Polygons that make up an object after following Instance (replaces) and Copy (appends).
   Fills idx (capacity cap) with polygon indices; returns the count (may exceed cap: truncated). */
int obh_geom_collect(const ObhGeom *g, int slot, int *idx, int cap);

/* ---- ShapeData (SPEC-ASSET-030) ---- */
typedef struct { int first, n; int part; } ObhShapePoly;  /* first float-triple index into verts */
typedef struct { int first_poly, n_poly, n_parts; } ObhShape;
typedef struct {
    ObhShape *shapes; int n_shapes;
    ObhShapePoly *polys; int n_polys;
    float *verts;  int n_verts;                            /* xyz triples */
} ObhShapeData;
int obh_shape_parse(const char *buf, size_t len, ObhShapeData *s);
int obh_shape_load(const char *rel, ObhShapeData *s);
void obh_shape_free(ObhShapeData *s);

/* ---- Level_NN (SPEC-ASSET-040..049) ---- */
enum { OBH_KIND_TANK, OBH_KIND_APC1, OBH_KIND_APC2, OBH_KIND_APC3, OBH_KIND_JET, OBH_KIND_BOMBER,
       OBH_KIND_COBRA, OBH_KIND_CH53, OBH_KIND_C130, OBH_KIND_COUNT };
#define OBH_LEVEL_SLOTS 0xda
typedef struct { int active, delay, class_code; } ObhUnit;
typedef struct { int passes, troops1, troops2, hdrop, adrop, pdrop, mdrop, alternate, far_flag; } ObhC130;
typedef struct {
    int ammo[4];          /* bullets, projectiles, missiles, flares; clamped 500,20,20,20 */
    int aggression[4];    /* tank, jet, heli gun, heli rocket: the original's globals, raw + 320/500/40/50 when an Aggression line exists, else 1,3,3,3 */
    int has_aggression;
    int daytime, spotlight, crosshair, bombers, altgun;   /* altgun 0/1/2 */
    ObhUnit units[OBH_LEVEL_SLOTS];
    int side[7];          /* tank, apc, jet, bomber, cobra, ch53, c130: 0 none, 1 N 2 S 3 E 4 W */
    ObhC130 c130[8];
    int threat;
} ObhLevel;
int obh_unit_exists(const ObhLevel *l, int slot);
int obh_level_parse(const char *buf, size_t len, ObhLevel *l);
int obh_level_load(int n, ObhLevel *l);

/* ---- sonidos.dat (SPEC-ASSET-050) ---- */
typedef struct { int rate, bits; const unsigned char *data; size_t bytes; } ObhPcm; /* points into buf; bits 8 = signed 8-bit (entry 4), 16 = signed 16 */
#define OBH_SONIDOS_MAX 32
int obh_sonidos_parse(const unsigned char *buf, size_t len, ObhPcm *out, int *n);

/* ---- BeachheadIn / BeachheadOut (SPEC-ASSET-060) ---- */
/* Reads up to max whitespace-separated ints; returns how many. In = 6 ints, Out = 2. */
int obh_ints_parse(const char *buf, size_t len, int *out, int max);
#endif
