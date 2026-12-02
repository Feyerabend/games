/*
 * level.h - a street of rooftops as a grid of 16 x 16 tiles, generated
 * from a seed, with the things that live on it.
 */
#ifndef LEVEL_H
#define LEVEL_H

#include <stdint.h>

#define TS      16        /* tile size, px */
#define LW_MAX  340       /* tiles across, at most */
#define LH      30        /* tiles down: 480 px */
#define MAXTHING 400

enum {
    T_EMPTY,
    T_WALL_A, T_WALL_B, T_WALL_C,          /* facades, three colours */
    T_WIN_A, T_WIN_B, T_WIN_C,             /* dark windows */
    T_LIT_A, T_LIT_B, T_LIT_C,             /* lit windows */
    T_ROOF,                                /* the walkable top of a building */
    T_BRICK, T_CHIMTOP,                    /* chimneys */
    T_TANK, T_TANKTOP,                     /* a water tank on legs: a platform */
    T_LINE,                                /* clothes line: stand on it from above */
    T_AWNING,                              /* striped awning: the same */
    T_GLASS,                               /* a skylight: step on it and you fall through */
    T_TOWER, T_TOWERTOP,                   /* the church tower at the end */
    T_ANTENNA,                             /* decoration */
    T_N
};

#define F_SOLID  1
#define F_ONEWAY 2
#define F_HAZARD 4
extern const uint8_t tile_flags[T_N];

enum { TH_BUTTON, TH_CAT, TH_PIGEON, TH_CHECK, TH_GOAL };
typedef struct { int kind, x, y, a, b; } Thing;   /* x, y in px; a, b per kind */

typedef struct {
    uint32_t seed;
    int number;              /* 1, 2, 3 ... harder as it grows */
    int w;                   /* tiles across */
    uint8_t t[LH][LW_MAX];
    int start_x, start_y;    /* px, top-left of the player's box */
    int goal_x;              /* px: reach this and the street is done */
    int nthing;
    Thing th[MAXTHING];
    int buttons, buildings, gaps, attempts;
} Level;

extern Level L;

/* Make level `number`. Generated, then proved finishable by solve();
   a street that cannot be finished is thrown away and made again. */
void level_make(int number);
void level_generate(uint32_t seed, int number);

static inline int tile_at(int tx, int ty)
{
    if (ty < 0 || ty >= LH) return T_EMPTY;
    if (tx < 0 || tx >= L.w) return T_WALL_A;   /* the ends of the street are walls */
    return L.t[ty][tx];
}
static inline int flags_at(int tx, int ty) { return tile_flags[tile_at(tx, ty)]; }

#endif
