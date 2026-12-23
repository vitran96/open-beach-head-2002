/* Internal helpers shared by game.c and ai.c. */
#ifndef OBH_GAME_INT_H
#define OBH_GAME_INT_H
#include "obh/game.h"
#include <math.h>
#include <string.h>

#define D2R(a) ((double)(a) * (double)0.017453293f)   /* 0x4045AF: product stays wide before fsincos, then stored to float */
#define R2D(a) ((a) * 57.295780f)

/* C-runtime style LCG, 15 bits (deterministic; seeded in game_init). */
static inline int rnd(Game *g) { g->rng = g->rng * 214013u + 2531011u; return (g->rng >> 16) & 0x7fff; }

static inline float wrap180(float a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float bearing(float dx, float dz) { return R2D(atan2f(-dx, -dz)); } /* heading facing (dx,dz) */
static inline void fwd(float yaw, float *x, float *z) { double r = D2R(yaw); *x = (float)-sin(r); *z = (float)-cos(r); }
static inline float hdist(const GameEnt *e) { return sqrtf(e->pos[0] * e->pos[0] + e->pos[2] * e->pos[2]); }
static inline void fire_track_xz(GameFire *f, const GameEnt *s) {
    f->pos[0] = s->pos[0] + (s->pos[0] >= 0 ? -5.0f : 5.0f);
    f->pos[2] = s->pos[2] + (s->pos[2] >= 0 ? -5.0f : 5.0f);
}

void move_fwd(GameEnt *e);   /* pos += heading * speed in double (SPEC-GAME-123) */
void ev(Game *g, int type, const float *pos, int arg);
void ev_unit(Game *g, int type, const GameEnt *e);   /* unit destroyed: carries slot + yaw for the shatter */
GameEnt *ent_alloc(Game *g, int kind);
void player_hurt(Game *g, int amount);
void enemy_sub(Game *g, int w);
void shatter_rolls(Game *g, int kind);           /* 6 rolls per debris piece of a shattered unit (SPEC-GAME-112) */
void apply_hit(Game *g, GameEnt *e, int part);       /* player weapon hit on e (part index from shape) */
void hit_fx(Game *g, const GameEnt *t, int bullet, const float at[3]);   /* flash, spark or blood of a hit */
int projectile_hit(Game *g, GameEnt *t, int part, int pk, const float from[3], const float p[3]);   /* 1 = projectile consumed */
void enemy_fire(Game *g);                            /* cmd shots of jets and cobras, after the projectile pass */
void enemy_ai(Game *g);                              /* one tick of all enemy units */
/* enemy projectile: dmg, radius, speed, gravity flag; aimed at P+jitter(+-jx,+-jy,+-jx) */
GameEnt *fire_at_player(Game *g, int kind, const float from[3], float speed, float jitter, int dmg, float radius);
GameEnt *spawn_soldier(Game *g, float x, float z, float y, int state, int parent);
int side_of(Game *g, int group);                     /* group side code 1..4 (rolls if 0) */
void spawn_ring(Game *g, GameEnt *e, int side, float dist, float lateral); /* sets pos x/z + yaw */
int kind_group(int kind);                            /* TANK0 APC1 JET2 BOMBER3 COBRA4 CH53 5 C130 6, -1 */
int shape_of(int kind);
/* Ray of the original hit test (SPEC-GAME-107/108): origin, direction (not necessarily unit), length. */
typedef struct { double o[3], d[3], len; } GameRay;
void ent_matrix(float yaw, float pitch, float roll, float E[9]);   /* Ry * Rx * Rz, row-major */
/* Part of the nearest polygon of shape si crossed by the ray, -1 for none; E = entity matrix, rp = render position. */
int ray_shape_hit(const ObhShapeData *sd, int si, const float E[9], const float rp[3], const GameRay *ray);
GameEnt *soldier_grenade(Game *g, const float from[3], const float target[3], float speed);   /* SPEC-GAME-085 launch; ring of 8 */
void soldier_blast(Game *g, GameEnt *t, const float p[3]);
int slot_kind(int slot);                             /* GameKind of a level slot number, GK_NONE if unused */
void ai_unit(Game *g, GameEnt *e);                   /* one tick of one unit (what enemy_ai does per slot) */
#endif
