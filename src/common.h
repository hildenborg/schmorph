/* Schmorph: the types, the fixed point helpers and what the modules share.
 *
 * Units. A planet is 64 x 64 cells, a cell is 1024 units, so a position is
 * a 16-bit word that wraps round the planet by itself, and the difference
 * of two positions is the short way round. Heights use the same unit.
 * Angles: 65536 is a full turn, 0 looks along +z, a quarter turn along +x.
 */
#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include "m68kmath.h"

typedef int8_t s8;
typedef uint8_t u8;
typedef int16_t s16;
typedef uint16_t u16;
typedef int32_t s32;
typedef uint32_t u32;

/* ---- maths (math.c) */
extern const s16 sintab[1024];
static inline s16 sn(u16 a) { return sintab[a >> 6]; }
static inline s16 cs(u16 a) { return sintab[(u16)(a + 0x4000) >> 6]; }
/* a * b, b in 2.14 */
static inline s16 mul14(s16 a, s16 b) { return (s16)((s32)((u32)smul16(a, b) << 2) >> 16); }
/* the high word of a product */
static inline s16 mulhi16(s16 a, s16 b) { return (s16)(smul16(a, b) >> 16); }
static inline s16 iabs(s16 v) { return v < 0 ? (s16)-v : v; }
s16 sdiv(s32 a, s16 b);                 /* the quotient must fit; b != 0 */
u16 angle_to(s16 dx, s16 dz);           /* the direction of a vector */
s16 dist2(s16 dx, s16 dz);              /* its length, within some 7% */
u16 rnd(void);
s16 rndn(s16 n);                        /* 0..n-1 */
extern u16 rnd_seed;
void utoa5(char *s, u16 v, s16 digits); /* with leading zeros */

/* ---- the machine (hw_st.c; test/host.c in the host build) */
#define IN_UP    0x0001
#define IN_DOWN  0x0002
#define IN_LEFT  0x0004
#define IN_RIGHT 0x0008
#define IN_FIRE  0x0010
#define IN_FAST  0x0020
#define IN_SLOW  0x0040
#define IN_BOMB  0x0080
#define IN_PAUSE 0x0100
#define IN_QUIT  0x0200
#define IN_INV   0x0400
extern u16 *screen;                     /* the buffer being drawn */
extern volatile u16 vbls;
int hw_init(void);                      /* 0: failed */
void hw_exit(void);
void hw_flip(void);                     /* show the buffer, get another */
void hw_palette(const u16 *pal);        /* from the next VBL on */
u16 hw_input(void);
void hw_fill_rows(s16 y0, s16 y1, s16 colour);  /* y0 <= y < y1 */

/* ---- sound (sound.c) */
enum { SFX_SHOT, SFX_ESHOT, SFX_BOOM, SFX_BIGBOOM, SFX_POD, SFX_HIT, SFX_CRASH,
       SFX_PORTAL, SFX_POWER, SFX_SELECT, SFX_ALARM, SFX_SPAWN, NSFX };
void snd_init(s16 has_dma);
void snd_tick(void);                    /* called every VBL */
void snd_play(s16 fx);
void snd_engine(s16 speed);             /* < 0: off */
void snd_music(s16 on);
void snd_quiet(void);
void snd_off(void);

/* ---- the planet (world.c) */
#define CELL    1024
#define CSHIFT  10
#define ZSEEN   (14 * CELL)     /* how far off enemies and towers are drawn */
#define MAPN    64
#define MAPMASK 63
#define MIDX(gx, gz) ((s16)((((gz) & MAPMASK) << 6) | ((gx) & MAPMASK)))
enum { CK_FLAT, CK_QUAD, CK_DIAG0, CK_DIAG1 };  /* DIAG0: split from corner
                                         * 0,0 to 1,1; DIAG1: 0,1 to 1,0 */
#define CF_TAKEN 1                      /* something stands there */
#define CF_BUILT 2                      /* a part of a structure is there */
#define CF_HIGH  4                      /* the pilot flies round it */
#define CEILING  2000                   /* the ship gets no higher */
typedef struct { u8 kind, ca, cb, flags; } cell_t;
extern s16 hmap[MAPN * MAPN];           /* the height of each cell's corner */
extern cell_t cells[MAPN * MAPN];

typedef struct {
    const char *name;
    u16 seed;
    u8 pods, need;
    u8 turrets, crawlers, fighters, snatchers, vaults;
    u8 hills, mesas, ridges, lakes;
    s16 maxh;                           /* of the hills: below CEILING */
    u8 rings, ranges;                   /* mountains: round the planet, short ones */
    u8 broad, valleys, width;           /* rows of crest, valleys a ring, their cells */
    u8 bridges, viaducts, towers;
    s16 peak;                           /* the lowest part of a crest */
    u16 sky[2], ground[2], rock[4];     /* 0xRGB */
} planet_t;
#define NPLANETS 8
extern const planet_t planets[NPLANETS];
/* the crests of the mountains, a point every other cell */
typedef struct { u16 x, z; s16 y; u8 gx, gz, joined, pad; } crest_t;     /* joined: to
                                         * the one before */
#define NCREST 240
extern crest_t crest[NCREST];
extern s16 ncrest;
/* Structures are made of parts no larger than a cell, so that each is drawn
 * with the cell it stands in. A deck goes along x (axis 0) or z (axis 1);
 * its ends are given at the top and the bottom, from the cell's middle. */
typedef struct {
    u8 gx, gz, axis, kind;              /* kind: PK_ */
    s16 a0t, a1t, a0b, a1b;
    s16 top, b0, b1;                    /* heights: the bottom at both ends */
} part_t;
#define PK_DECK   1
#define PK_PILLAR 2                     /* PK_DECK too: under the deck */
#define PK_END0   4                     /* the deck ends here */
#define PK_END1   8
#define DECK_W    180                   /* half of the widths */
#define PILLAR_W  110
#define NPARTS 40
extern part_t parts[NPARTS];
extern s16 nparts;
int built_at(u16 x, s16 y, u16 z, s16 room);    /* is a structure in the way? */
void world_make(const planet_t *p);
s16 height(u16 x, u16 z);
int flat_spot(u16 *x, u16 *z, s16 clear);   /* a free, flat cell's middle */

/* ---- the colours */
enum { C_BLACK, C_GROUND, C_GROUND2, C_ROCK0, C_ROCK1, C_ROCK2, C_ROCK3, C_SKY,
       C_SKY2, C_WHITE, C_HULL0, C_HULL1, C_HULL2, C_YELLOW, C_RED, C_GREEN };
void make_palette(const planet_t *p);
void palette_flash(s16 on);

/* ---- models (models.c) */
#define COL_A 0x80                      /* the object's own colours */
#define COL_B 0x81
#define F_BOTH 0x40                     /* in a face's count: both sides */
#define MF_SORT 1                       /* not convex: sort the faces */
#define MAXVERTS 16
#define MAXFACES 16
typedef struct {
    u8 nv, nf, flags;
    s16 radius;
    const s16 (*v)[3];
    u8 (*f)[8];                         /* count, colour, vertices */
} model_t;
enum { M_POD, M_TURRET, M_CRAWLER, M_FIGHTER, M_SNATCHER, M_VAULT, M_POWER, M_PORTAL, M_NEST,
       NMODELS };
extern const model_t models[NMODELS];
extern const model_t ship_model;
#define SHIPV 14
extern const s16 ship_shapes[3][SHIPV][3];
void models_init(void);                 /* turns every face outwards */

/* ---- the 3D view (render.c) */
#define VIEW_W 320
#define VIEW_H 160
#define FOCAL  192
#define ZNEAR  400
typedef struct { u16 x, z, yaw; s16 y, horizon; } camera_t;
extern camera_t cam;
void render_init(void);
void view_begin(void);                  /* takes cam, draws sky and ground */
void draw_terrain(void);                /* and the objects */
void draw_ship(u16 x, s16 y, u16 z, u16 yaw, u16 pitch, u16 roll, s16 morph, s16 glow);
void draw_shadow(u16 x, u16 z);
void draw_sight(u16 x, s16 y, u16 z);
void draw_pointer(u16 x, s16 y, u16 z, s16 t);  /* where that place is */
void draw_model_at(const model_t *m, s16 vx, s16 vy, s16 vz, u16 yaw, u8 ca, u8 cb);
void poly2d(const s16 *xy, s16 n, s16 colour);          /* clipped to the view */
void poly_panel(const s16 *xy, s16 n, s16 colour);      /* not clipped */
void plot2(s16 x, s16 y, s16 colour);   /* two pixels wide */

/* ---- the game (game.c) */
enum { O_NONE, O_POD, O_TURRET, O_CRAWLER, O_FIGHTER, O_SNATCHER, O_NEST, O_VAULT, O_POWER,
       O_PORTAL, O_PART, O_SHOT, O_ESHOT, O_SHARD, O_FLASH };
typedef struct {
    u8 type, state, hp, ca, cb, link;   /* link: the pod held, the holder */
    u16 x, z, yaw;
    s16 y, vx, vy, vz, timer;
} obj_t;
#define NSOLID 76                       /* what stays; then what flies */
#define NOBJ   124
extern obj_t objs[NOBJ];
extern s16 nlive, nsolid;               /* how many of the NSOLID can do something;
                                         * and with the parts of structures */

typedef struct {
    u16 x, xf, z, zf, yaw;              /* the position with its fraction */
    s16 y, speed, vy, rate;
    s16 shield, safe, reload, weapon, bombs, lives, dead;
    u16 score;                          /* in tens */
    s16 pods, need, podsleft;           /* collected, wanted, not yet lost */
    s16 open, flash;
} player_t;
extern player_t pl;
enum { R_PLAYING, R_CLEARED, R_DEAD };
#define SPEED_MAX 96
void game_new(void);                    /* a new game: lives, score */
void game_start(s16 planet);
s16 game_tick(u16 in, u16 pressed);     /* 25 times a second */
void game_draw(void);
u16 autopilot(void);                    /* the input of the demo */

/* ---- the benchmark's flight (route.c) */
#define ROUTE_PLANET 7
#define ROUTE_TICKS 750                 /* 30 seconds */
void route_start(void);
void route_tick(void);
void route_report(u16 frames, u16 vbl, u16 t200); /* after hw_exit(); waits for a key */

/* ---- the panel (hud.c) */
#define SAY_LEN 26
void hud_init(void);
void hud_reset(void);                   /* draw all of it again */
void hud_say(const char *l1, const char *l2);   /* Zyla speaks */
void hud_tick(void);
void hud_draw(s16 playing);
void text(s16 col, s16 y, const char *s, s16 fg, s16 bg);   /* col: 8 pixels */
void text_over(s16 col, s16 y, const char *s, s16 fg);      /* no background */
void text_mid(s16 y, const char *s, s16 fg);

#endif
