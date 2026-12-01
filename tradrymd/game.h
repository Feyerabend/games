/*
 * game.h - the simulation: the player, rocks that split, drones that
 * march in formation, bolts, debris and space dust.
 */
#ifndef GAME_H
#define GAME_H

#include "vec.h"
#include "model.h"
#include "view.h"

enum { ST_TITLE, ST_PLAY, ST_OVER };
enum { OB_NONE, OB_ROCK, OB_DRONE };
enum {
    IN_UP = 1, IN_DOWN = 2, IN_LEFT = 4, IN_RIGHT = 8,
    IN_ROLL_L = 16, IN_ROLL_R = 32, IN_FAST = 64, IN_SLOW = 128, IN_FIRE = 256
};

#define MAXOBJ 64
#define MAXBITS 640
#define MAXBOLTS 64
#define MAXDUST 90
#define MAXRADAR 128
#define FORM_ROWS 3
#define FORM_COLS 5

typedef struct {
    int type, size, row, col;
    V3 pos, vel;
    Axes ax;
    float spin_p, spin_y, spin_r;
    float radius;
} Obj;

/* A loose edge from something that blew up. */
typedef struct { V3 mid, half, vel; float life, life0; int col; } Bit;

typedef struct { V3 pos, vel; float life; } Bolt;

/* The drones keep their places in a grid that sweeps sideways, and steps
   toward the player each time it reaches the end of a sweep. */
typedef struct {
    V3 origin, lat, up, fwd;
    float offset, dir;
    int total, alive, active;
} Formation;

typedef struct {
    uint32_t seed;
    Rng rng;
    int state;
    float time;

    /* The player is the camera. */
    V3 pos;
    Axes ax;
    float speed, rate_p, rate_y, rate_r;
    float shield, cool, beam, beam_len, flash, axis_err;

    int score, wave;
    float wave_timer, msg_timer, fire_timer;
    int input, debug;

    Obj obj[MAXOBJ];
    Model rock_model[MAXOBJ];   /* every rock has its own shape */
    Model drone_model;
    Bit bit[MAXBITS];
    int bit_next;
    Bolt bolt[MAXBOLTS];
    V3 dust[MAXDUST];
    Formation form;
} Game;

extern Game g;

/* Radar contacts: x, y, z (camera space, scaled to the radar range), colour. */
extern float g_radar[MAXRADAR * 4];
extern int g_nradar;

void game_init(uint32_t seed);   /* build the sector; attract mode */
void game_start(void);           /* the same sector again, playing */
void game_step(float dt);
void game_render(float w, float h);
int game_count(int type);

#endif
