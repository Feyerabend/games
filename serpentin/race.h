/*
 * race.h - the game around the car: a fixed timestep, laps, the ghost,
 * the rivals, dust and smoke.
 */
#ifndef RACE_H
#define RACE_H

#include "car.h"
#include "track.h"
#include "rng.h"

#define HZ_SIM  120
#define TICK    (1.0f / HZ_SIM)
#define NRIVAL  7
#define LAPS    3
#define MAXREC  (HZ_SIM * 60 * 4)     /* a lap of up to four minutes */
#define NPART   224
#define GHOST_MAGIC 0x53525031u        /* "SRP1": change it whenever the physics changes */

enum { MODE_TRIAL, MODE_RACE };
enum { ST_COUNT, ST_RUN, ST_DONE };

typedef struct {
    float s, x, v, tx, dxv, skill, dist, start;
    float ps, px;            /* last tick, for drawing between ticks */
    int color, finished, place;
} Rival;

typedef struct {
    float s, x, y, vs, vx, vy, life, max, size, grow, fall;
    uint32_t color;
} Part;

/* A lap, as the page stores it: where it began, and one byte per tick. */
typedef struct {
    uint32_t magic, seed;
    int32_t n, ticks;
    Car start;
    uint8_t in[MAXREC];
} Ghost;

typedef struct {
    int mode, state, input, paused;
    int tick, count, go_tick;
    float acc, alpha;
    Car p, pp;               /* the player now, and one tick ago */
    int lap, lap_tick0, halfway, timing;
    int last_ticks, best_ticks;
    float dist, start;       /* metres driven, and from the grid to the line */
    int place, nfinished, finish_ticks;
    Car rec_start;
    int rec_n, rec_ok;
    uint8_t rec[MAXREC];
    Ghost gh;
    Car gc, gcp;
    int gh_tick, gh_on, gh_show, new_best;
    Rival r[NRIVAL];
    Part part[NPART];
    int npart, part_next;
    float trace[MAXSEG], trace_best[MAXSEG];
    Rng fx;                  /* for dust and smoke only: never touches a car */
    char msg[48];
    float msg_t;
    int ticks_frame, crashes, bumps;
} Game;

extern Game G;

void game_init(uint32_t seed, int mode);
void game_restart(void);
void game_step(float dt);
void game_tick(void);
int game_position(void);
int ghost_bytes(void);
int ghost_load(int nbytes);
void ghost_clear(void);
/* map positions for the minimap: player, ghost, rivals (x, z pairs) */
extern float car_map[2 * (2 + NRIVAL)];
void game_map(void);

#endif
