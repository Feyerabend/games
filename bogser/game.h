/*
 * game.h - Bogser: a tug in orbit that tows cargo pods to a station on a
 * line, drawn by the vector generator.
 */
#ifndef GAME_H
#define GAME_H

#include "vg.h"

#define CX 512.0
#define CY 512.0
#define R_PLANET 92.0
#define GM 2.4e6                /* units^3 / s^2 */
#define R_STATION 330.0
#define THRUST 130.0
#define LINK 26.0               /* length of the line between two things on it */
#define NPOD 16
#define NMET 6
#define NSPARK 24
#define NITEM 96

enum { M_TITLE, M_PLAY, M_DEAD, M_OVER };
enum { IN_LEFT = 1, IN_RIGHT = 2, IN_THRUST = 4, IN_FIRE = 8 };
enum { SND_HOOK = 1, SND_DELIVER = 2, SND_CRASH = 4, SND_LOST = 8, SND_WAVE = 16, SND_OVER = 32, SND_START = 64 };
enum { F_UNSORTED = 1, F_INLINE = 2, F_SLOW = 4, F_CROWD = 8 };
enum { P_FREE = 1, P_TOWED = 2 };

/* What the display list draws, for the panel's colours and the beam's time. */
enum { K_STARS, K_PLANET, K_STATION, K_SHIP, K_POD, K_LINE, K_METEOR, K_SPARK, K_TEXT, K_CROWD, K_N };

typedef struct { double x, y, vx, vy, ox, oy; int state; } Body;
typedef struct { double x, y, vx, vy, a, va, len; int life; } Spark;

typedef struct {
    int mode, tick, score, lives, wave, keys, held, sfx;
    double fuel;
    int ang;                    /* the ship's heading, 256 steps a turn */
    int thrusting;
    Body ship;
    Body pod[NPOD];
    int chain[NPOD], nchain;
    Body met[NMET];
    int met_shape[NMET];
    Spark spark[NSPARK];
    double st_a, st_rot, st_x, st_y, st_vx, st_vy;
    int timer, met_timer, delivered;
    int flags;
    uint32_t rng;
} Game;

extern Game G;

/* The list built for each buffer: where each item starts and what it is. */
typedef struct { int n, used, overflow, kind[NITEM], start[NITEM]; } Items;
extern Items items[2];

extern int rom_used;
extern int64_t next_tick;

void game_init(uint32_t seed);     /* build the ROM, power on */
void game_start(void);
void game_tick(void);              /* one sixtieth of a second of rules */
void game_build(void);             /* write the display list into the free buffer */
void machine_reset(void);
void machine_run_until(int64_t t); /* generator and processor together */
int isin(int a);                   /* sine, 256 steps a turn, scaled by 16384 */

#endif
