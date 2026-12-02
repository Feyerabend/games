/*
 * car.h - the player's car, as physics.
 *
 * The car lives in the road's own frame: s is the distance along the
 * centre line, x the distance to the right of it, phi the angle between
 * the car's direction of travel and the road. Nothing in the model pushes
 * the car outward in a corner: the road turns, the car goes straight on,
 * and phi grows by itself unless the tyres turn the car as well.
 *
 * car_step is a pure function of the car, one input byte and the track.
 * That is what makes a lap repeatable from its inputs alone.
 */
#ifndef CAR_H
#define CAR_H

#include <stdint.h>

#define IN_GAS   1
#define IN_BRAKE 2
#define IN_LEFT  4
#define IN_RIGHT 8

#define G_ACC       9.81f
#define GRIP_ROAD   11.0f    /* m/s^2 of sideways force the tyres can give */
#define GRIP_RUMBLE 9.0f
#define GRIP_GRASS  5.5f
#define POWER       160.0f   /* W per kg: acceleration = power / speed */
#define A_MAX       7.5f     /* ... until the tyres spin */
#define DRAG        3.8e-4f  /* air: a = DRAG * v^2 */
#define ROLL        0.15f
#define BRAKE       11.0f
#define STEER_MAX   0.14f    /* tightest path at full lock, 1/m */
#define STEER_LAT   15.0f    /* full lock asks for at most this much sideways acceleration */
#define ASSIST      1.2f     /* hands off: the car settles back along the road, 1/s */

typedef struct {
    float s, x, v, phi;      /* along, across, speed, angle to the road */
    float y, vy;             /* height and vertical speed */
    float steer;             /* the wheel, -1 .. 1 */
    float slip;              /* this tick: how far past the grip, 0 .. 1 */
    float lat;               /* this tick: sideways acceleration */
    int32_t air;             /* off the ground */
    int32_t surface;         /* 0 road, 1 kerb, 2 grass */
    int32_t crashed, landed; /* events this tick */
    int32_t wrapped;         /* +1 crossed the line forwards, -1 backwards */
    float impact;            /* how hard the landing or crash was */
} Car;

void car_place(Car *c, float s, float x);
void car_step(Car *c, int input, float dt);

#endif
