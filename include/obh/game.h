/* Headless deterministic game simulation (see spec/game and spec/re/behaviour-*).
   Plain C, no raylib. One game_step() = one tick (TICK_HZ ~34/s). The renderer/engine only READS
   Game (and drains events); it never writes anything except through GameInput.

   World: X east, Y up, Z south-ish. Yaw in degrees; forward = (-sin yaw, 0, -cos yaw) (spec
   SPEC-ENGINE-001); heading 0 faces -Z. Player eye = (0, GAME_EYE_Y, 0), initial yaw 180.
   Pitch: positive = up, range -25..+80. */
#ifndef OBH_GAME_H
#define OBH_GAME_H
#include "obh/assets.h"

#define GAME_TICK_HZ 32
#define GAME_EYE_Y 820.0f
#define GAME_PLAYER_Y 800.0f        /* point enemy fire and hit tests aim at: (0,800,0) */
#define GAME_MAX_ENTS 768
#define GAME_LEVEL_ENTS OBH_LEVEL_SLOTS  /* ents[0..0xd9] = original slot numbers (level-declared units) */
#define GAME_MAX_EVENTS 256
#define MISSILE_SPEED 280.0f        /* player missile, per tick (0x4154B7) */
#define MISSILE_TURN 5.0f           /* guidance, degrees per tick on pitch and yaw */

typedef enum {
    GK_NONE = 0,
    /* hostile units (level slots) */
    GK_TANK, GK_APC1, GK_APC2, GK_APC3, GK_JET, GK_COBRA, GK_CH53, GK_C130,
    GK_BOMBER,                      /* friendly (key B) */
    /* dynamic entities */
    GK_SOLDIER,                     /* state = GameSoldierState, anim = per-entity tick counter */
    GK_CRATE,                       /* falling prize; sub = GamePrize */
    GK_EBULLET,                     /* enemy machine-gun / rifle bullet (-1) */
    GK_ESHELL,                      /* tank / APC2 / soldier aimed shot (-5) */
    GK_EROCKET,                     /* cobra / APC3 rocket (-5) */
    GK_GRENADE,                     /* soldier grenade (-5 if lands within 200) */
    GK_PBULLET,                     /* player bullet (MG / pistol) */
    GK_PSHELL,                      /* player cannon shell */
    GK_MISSILE,                     /* player missile */
    GK_FLARE,                       /* player flare */
    GK_BOMB,                        /* friendly bomber bomb */
    GK_COUNT
} GameKind;

/* SO_DEAD = corpse (orig 0, freed when pitch > 20.0f); SO_WALK = walk (0x13), SO_IDLE = settled (0x24); SO_CHOOSE / SO_FAR / SO_NEAR = 0x11 / 0x12 / 0x14 (SPEC-GAME-083). anim is the sprite counter. */
typedef enum { SO_DEAD = 0, SO_FALL = 1, SO_WALK, SO_IDLE, SO_RIFLE, SO_CROUCH, SO_GRENADE, SO_DYING, SO_BLAST,
                    SO_EXIT /* leaving an APC or CH53 at the rear door (SPEC-GAME-080/081) */,
                    SO_LAND /* parachutist touching down, 10 ticks (SPEC-GAME-082) */,
                    SO_CHOOSE, SO_FAR, SO_NEAR,
                    SO_AIM, SO_STRAFE, SO_RUN, SO_RECOVER /* aim raise, tangent loops, fire-and-recover (SPEC-GAME-084); i[3] = 0 sense A, 1 sense B */,
                    SO_BURN } GameSoldierState;
/* Aircraft/ground units: state 1 = initial (spawn block runs next AI tick); GS_DEAD_FALL = shot down. */
enum { GU_SPAWN = 1, GU_WRECK = 98 /* tank hull after the kill: inert, brakes to a stop */, GU_DEAD_FALL = 99 };
typedef enum { PRIZE_SHIELD, PRIZE_BULLETS, PRIZE_SHELLS, PRIZE_MISSILES } GamePrize;

typedef struct {
    unsigned char kind;             /* GameKind; GK_NONE = free slot */
    unsigned char active;           /* 1 = in play (draw + simulate); level units with a delay start 0 */
    short slot;                     /* original level slot (also the index) or -1 for dynamic entities */
    int state, timer, hp, anim, sub, age;
    int delay;                      /* level units: ticks until activation (SPEC-GAME-004) */
    float pos[3], yaw, pitch, roll;
    float vel[3], speed;
    float tturn, prate, tprate;     /* aircraft: held target turn rate, pitch rate and its target (derived-2026-11-27.md D8.1); vel[] stays the aim vector / crash fall speed */
    float rrate;                    /* jet crash roll spin (orig +0x70), added to roll every tick after the crash entry */
    int cmd;                        /* aircraft shot request set by the AI body (1 gun, 2 rocket), consumed by enemy_fire after the flight pass */
    float vy, vyt, accel;           /* cobra / CH53: vertical speed, its target, speed change per tick */
    float turret_yaw, gun_pitch;    /* tank/APC turret+gun yaw/pitch */
    float ramp;                     /* APC / CH53 rear ramp angle in degrees (0 closed), SPEC-ENGINE-075 */
    int i[4]; float f[4];           /* kind-private scratch (AI) */
    int parent;
    int hold;                       /* dev only (SPEC-DEBUG-101): 0 = AI runs, 1 = AI frozen, 2 = body frozen but turret/gun/timers run */
} GameEnt;

/* Sounds first, then visual effects. Positions are world coords (0 for non-positional). */
typedef enum {
    EV_SND_MG, EV_SND_PISTOL, EV_SND_CANNON, EV_SND_MISSILE, EV_SND_RIFLE,
    EV_SND_EXCLOSE, EV_SND_EXFAR, EV_SND_EXMUFFLE, EV_SND_HITPLAYER, EV_SND_CRASH, EV_SND_PRIZE,
    EV_SND_SOLDEAD, EV_SND_FLARE,
    EV_SND_ARMOUR,                  /* arg 0..7 = rand>>12 pick: Metalbig x2, Metalshort x2, Ricocht1..3 (SPEC-ENGINE-034) */
    EV_SND_CANNONFAR,               /* tank shot */
    EV_FX_EXPLOSION, EV_FX_SMOKE, EV_FX_DUST, EV_FX_MUZZLE, EV_FX_SPARK, EV_FX_BLOOD, EV_FX_DEBRIS, EV_FX_BRASS, EV_FX_PUFF,   /* PUFF = one ground-impact black smoke puff, pos = start, vel = its launch velocity (SPEC-ENGINE-080); MUZZLE and SPARK arg = flash quad size; BRASS arg = 0 MG (0x1D..0x22) / 1 Pistol (0x23..0x24), yaw = view yaw */
    EV_LEVEL_START, EV_LEVEL_WON, EV_GAME_OVER
} GameEventType;
typedef struct { int type; float pos[3]; int arg; /* e.g. kind of the thing that blew up */
                 int slot; float yaw; float vel[3], aux[3]; /* PUFF launch velocity; BRASS launch velocity + spin rates (aux, degrees per tick, SPEC-ENGINE-081); unit destruction events (EV_FX_DEBRIS / EV_FX_EXPLOSION with arg != 0): hull slot + heading for the polygon shatter */ } GameEvent;

typedef enum { GS_PLAY, GS_WON_COUNT, GS_LOST_COUNT, GS_END_LOST, GS_END_QUIT, GS_END_WON } GameState;

/* Input for one tick. mouse_x/mouse_y = cursor offset from the neutral point in pixels (X in
   [-320,319] yaw RATE per spec); mouse_dy = pixel delta of the vertical axis since the last tick
   (pitch). Key fields are edge-triggered "pressed this tick" flags; `fire` is level (held). */
typedef struct {
    float mouse_x, mouse_dy;
    unsigned char fire;
    unsigned char next_weapon, missile, flare, bomber, pistol, loose_toggle, invert, sound_toggle,
                  cheat_ammo, cheat_shield, pause, clear_enemy, quit;
} GameInput;

typedef struct {                    /* shared, read-only after load; any member may be empty */
    ObhMap hmap, mmap; int have_maps;
    ObhShapeData shapes; int have_shapes;
} GameWorld;
int game_world_load(GameWorld *w);  /* loads whatever exists; returns number of parts loaded (0..3) */
void game_world_free(GameWorld *w);

#define GAME_MAX_FIRES 12
typedef struct { int active, frame; float pos[3], w, h; } GameFire;

typedef struct {
    const GameWorld *world;         /* NULL parts => flat land at y=100 and sphere hit tests */
    ObhLevel lv;
    int level;                      /* level number 1..99 */
    int state, countdown, end_state; /* end_state: 0 died, 1 quit, 2 won past last loadable level */
    unsigned rng; unsigned tick;
    unsigned seed;                  /* the seed game_init was given (rng mutates) */
    int paused;
    /* HUD values */
    int shield, enemy, enemy_total;
    int bullets, shells, missiles, flares, clip;
    int weapon;                     /* 0 machine gun, 1 cannon, 2 pistol */
    int soldier_pct, ground_min, flash_pct;   /* [COMFORT] options, defaults 100 / 0 / 100 (SPEC-GAME-070..072) */
    int msg_prize;                  /* last prize message; its 150-tick timer is the shared countdown */
    int win_emitted;                /* internal: EV_LEVEL_WON emitted for this level */
    int rail_loaded[2];             /* missile on the left / right launcher rail (0x47755A, 0x477558, SPEC-GAME-145) */
    int bomber_ready;               /* level has Bombers and not used yet */
    int cheat_ammo, cheat_shield, sound_on, loose, invert;
    /* view */
    float yaw, pitch, shake, view_shake; /* camera yaw = yaw + view_shake (CamMatrix runs before AI/projectiles, SPEC-GAME-044) */
    int kick[3];           /* ticks left of the recoil: left barrel, right barrel, pistol (SPEC-ENGINE-100) */
    int gun_phase, cannon_cd, pistol_held, fire_suppressed; /* weapon cadence internals */
    int altgun2_spin; float altgun2_roll; /* AltGun2 barrel spin counter & roll angle in deg (VIS-19, 0x415695) */
    unsigned flare_serial;          /* internal: launch order of in-flight flares */
    unsigned grenade_serial;        /* internal: launch order of soldier grenades (a ring of 8 rows, SPEC-GAME-085) */
    /* data */
    GameEnt ents[GAME_MAX_ENTS];
    struct { int active, parent; float pos[3], vel[3], prate, rrate; } turret[12];   /* tank turrets (SPEC-GAME-127 / 132): index = tank slot - 0x25, entity slot 0x31 + index; parent = tank slot while attached (from load), -1 once blown off */
    GameEvent events[GAME_MAX_EVENTS]; int n_events;   /* valid after game_step; cleared at next step */
    float wob[4];                   /* internal: hover wobble phases in degrees, +4.1/6.0/9.5/12.2 per tick (0x401F8F), wrap above 360, kept across load_level, cleared by game_init */
    int crate_ring[4];              /* internal: drops so far per prize kind (ring of 4 slots, 0x40A059) */
    struct { int active, child; float pos[3], yaw, pitch, prate; } carrier[64];   /* internal: child = ents index of the last thing dropped under it; parachute carriers (SPEC-GAME-136, orig 0x126..0x165), shared by trooper and crate drops; a child's parent is its index */
    int carrier_ring;               /* internal: drop cursor, +1 per drop; the drop overwrites carrier[ring & 63] in place */
    int soldier_ring;               /* internal: linear non-wrapping cursor (0x447D20): 0..95 -> 0x166..0x1C5, past that the spawn overwrites slot 0x1C6+n and is dropped */
    float frame_tmp;                 /* internal: the AI pass frame local [ebp-0x48] CH53 slots share (0x40F313) */
    int bomb_ring;                  /* internal: global 24-slot bomb ring 0..23 (0x44786C, rows 0x1F0..0x207) */
    int bullet_ring;                /* internal: 80-row bullet ring cursor 0..79 (0x447850, SPEC-GAME-124), kept across load_level */
    int shell_ring;                 /* internal: shared 6-row gun shell ring 0..5 (0x447854, SPEC-GAME-121) */
    int cobra_rocket_ring;          /* internal: shared 12-slot cobra rocket ring 0..11 (0x447868) */
    int c130_left[8][6];            /* internal: remaining stock per C130 (4 crate kinds, troops wave 1, troops wave 2) */
    int ch53_goal[8][2];
    GameFire fires[GAME_MAX_FIRES]; int fire_cursor; int burn_slot;
    int shatter_n; float shatter[16][6];   /* last unit shatter (SPEC-ENGINE-091): per piece spin rates (pitch, yaw, roll, deg/tick) then launch velocity (x, y, z) from its 6 rolls */
} Game;

int game_init(Game *g, const GameWorld *w, int level, unsigned seed);   /* loads Level_NN; 0 = ok */
int game_init_level(Game *g, const GameWorld *w, const ObhLevel *lv, int level_no, unsigned seed);
void game_step(Game *g, const GameInput *in);
static inline const GameEvent *game_events(const Game *g, int *n) { *n = g->n_events; return g->events; }
float game_ground(const Game *g, float x, float z);   /* terrain height (bilinear), 0 outside map */
void game_ent_pos(const GameEnt *e, float out[3]);   /* world position as drawn / traced: a hanging paratrooper swings under its carrier (SPEC-GAME-122); everything else is e->pos */
int game_spot_on(const Game *g);   /* render-time searchlight rule: level has a Spotlight and shield >= 26 (0x4021C4); main.c view.spot and ctl.c state spot_on both use it */
float game_cannon_recoil(const Game *g);   /* barrel offset along the cannon model's local +Z for this tick (SPEC-ENGINE-077; wired in src/main.c view.cannon_recoil; tested in test_game.c): 36,72,60,48,36,24,12,0 after the firing tick */
void game_gun_kick(const Game *g, float out[4]);   /* recoil of the other in-view guns this tick: left / right barrel z, pistol pitch, bolt z (SPEC-ENGINE-100) */
float game_ground_cell(const Game *g, float x, float z);   /* 8 * nearest hmap cell (no interpolation); caller keeps |x|,|z| < 15000 */
int game_land(const Game *g, float x, float z);       /* 1 if material byte < 0x20 (ground units may spawn) */
void game_view_dir(const Game *g, float out[3]);      /* camera forward unit vector incl. shake */
int game_is_hostile(int kind);                        /* tank..c130, soldier */
/* Level -1: the debug room, an empty level for the control channel and the dev menu (SPEC-DEBUG-080). */
#define GAME_DEBUG_LEVEL (-1)
#endif
