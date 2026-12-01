/*
 * map.h - the level grid and the two generators.
 */
#ifndef MAP_H
#define MAP_H

#include "rng.h"

#define MW 80
#define MH 21
#define MAXROOMS 32

enum { T_WALL, T_FLOOR, T_CORR, T_DOOR, T_DOWN, T_UP };
enum { GEN_ROOMS, GEN_CAVES };

typedef struct { int x, y, w, h; } Rect;

typedef struct {
    uint8_t t[MH][MW];       /* tiles */
    uint8_t seen[MH][MW];    /* the player's memory of the level */
    uint8_t region[MH][MW];  /* generator layer: BSP leaf or cave region, 0 = none */
    int kind;
    int upx, upy, downx, downy;
    int nrooms;
    Rect room[MAXROOMS];
} Map;

/* Directions N, NE, E, SE, S, SW, W, NW. */
extern const int DX[8], DY[8];

static inline int in_map(int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH; }
static inline int passable(const Map *m, int x, int y) { return in_map(x, y) && m->t[y][x] != T_WALL; }
static inline int opaque(const Map *m, int x, int y) { return !in_map(x, y) || m->t[y][x] == T_WALL; }

int gen_stages(int kind);
const char *gen_stage_name(int kind, int stage);

/*
 * Build a level with the generator `kind`, stopping after `stage` (or
 * running to the end when stage < 0). The random numbers drawn up to any
 * stage do not depend on where it stops, so stopping early shows exactly
 * how the finished level was made. On the bottom level there is no way
 * further down; down is then only the spot farthest from the ladder up.
 */
void gen_level(Map *m, Rng *r, int kind, int stage, int bottom);

#endif
