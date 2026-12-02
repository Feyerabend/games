/*
 * game.h - the round: deliver a parcel to every hut, then land at home.
 */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "flight.h"
#include "terrain.h"

#define HZ_SIM   120
#define DT       (1.0f / HZ_SIM)
#define NPARCEL  10       /* parcels carried */
#define NFLY     6        /* in the air at once */
#define NPART    480
#define HIT_R    25.0f    /* a parcel this close to the door counts */
#define AIM_MAX  (HZ_SIM * 20)

enum { ST_FLY, ST_CRASH, ST_DONE };
enum { PK_DUST, PK_SMOKE, PK_FIRE, PK_SPLASH, PK_SNOW };

typedef struct { float x, y, z, vx, vy, vz, life, max, size; int kind; } Part;

typedef struct {
    int state;
    uint32_t tick;
    float acc, alpha;
    int paused, ticks_frame;
    Plane p, pp;              /* now and one tick ago, to draw between */
    float camyaw, camyawp;    /* the chase camera lags behind the heading */
    int input, prev;
    int cockpit;

    int parcels;
    Parcel fly[NFLY];
    int done[NHUT], ndone;
    int crashes, crash_t, crash_why;
    int drops, hits;

    int timing;
    uint32_t t0, finish_ticks, best_ticks;
    int new_best;

    /* where a parcel dropped now would land */
    float aim_x, aim_y, aim_z, aim_t, aim_d;
    int aim_ok, aim_hut, aim_steps;

    int npart;
    Part part[NPART];
    uint32_t rng;
    char msg[56];
    int msg_t;
} Game;

extern Game G;

void game_init(uint32_t seed);
void game_restart(void);
void game_step(float dt);
void game_tick(void);
void game_plane(Plane *out);        /* drawn between the last two ticks */
int nearest_hut(float x, float y, float *dist);   /* undelivered only; -1 if none */

#endif
