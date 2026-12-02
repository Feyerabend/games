/*
 * player.h - one frame of running and jumping, in fixed point: positions
 * and speeds are whole numbers of 1/256 pixel, so every machine computes
 * exactly the same frame.
 */
#ifndef PLAYER_H
#define PLAYER_H

#include <stdint.h>

#define SUB 256              /* subpixels per pixel */
#define PW  10               /* the box that collides, px */
#define PH  18

#define IN_LEFT  1
#define IN_RIGHT 2
#define IN_JUMP  4
#define IN_DOWN  8

/* All in subpixels per frame (speeds) or per frame squared (rates). */
#define ACC_GROUND 18
#define ACC_AIR    12
#define FRICTION   22
#define SKID       46
#define VMAX       560       /* 2.19 px a frame: 131 px a second */
#define JUMP_V     1220
#define GRAV_HOLD  44        /* rising with the button held: a long jump */
#define GRAV       112       /* otherwise: let go early and the jump is short */
#define VFALL      1100
#define COYOTE     6         /* frames after leaving an edge that a jump still counts */
#define BUFFER     8         /* frames a jump pressed too early is remembered */
#define BOUNCE_V   1150      /* off a cat, button held */

enum { EV_JUMP = 1, EV_LAND = 2, EV_BONK = 4, EV_HAZARD = 8, EV_FELL = 16, EV_SKID = 32, EV_NUDGE = 64 };

typedef struct {
    int32_t x, y;            /* top-left of the box, subpixels */
    int32_t vx, vy;
    int8_t ground;
    int8_t face;             /* -1 or 1 */
    int8_t coyote, buffer;
    int8_t held;             /* jump button down last frame */
    int8_t rising;           /* in a jump, still allowed the light gravity */
    int8_t drop;             /* frames left falling through one-way tiles */
    int8_t skid;
} Body;

void body_place(Body *b, int px, int py);
/* One frame. Returns EV_ flags for what happened. Reads only the tiles. */
int body_step(Body *b, int in);

#endif
