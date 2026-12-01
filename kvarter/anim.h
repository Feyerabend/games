/*
 * anim.h - things that move but are not simulated: cars and smoke.
 * The number of cars follows the simulated traffic.
 */
#ifndef ANIM_H
#define ANIM_H

#include "city.h"

#define MAXCARS 400
#define MAXSMOKE 320

extern int anim_cars, anim_smoke;

void anim_reset(void);
void anim_step(float dt);
void anim_index(void);                 /* sort cars by tile, before drawing */
void anim_draw_cars(int x, int y);     /* the cars on one tile */
void anim_draw_smoke(void);

#endif
