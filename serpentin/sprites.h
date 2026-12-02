/*
 * sprites.h - the roadside and the cars, painted by code into an atlas at
 * start-up. Each has a size in pixels and a width in metres; the renderer
 * scales it by distance.
 */
#ifndef SPRITES_H
#define SPRITES_H

#include <stdint.h>

enum { SP_NONE, SP_PINE, SP_OAK, SP_BUSH, SP_ROCK, SP_LAMP, SP_CHEV, SP_BOARD, SP_GANTRY, SP_CAR };

#define NCOLORS 8           /* 0 player, 1..6 rivals, 7 the ghost */
#define SP_N (SP_CAR + NCOLORS * 3)
#define CAR_SPRITE(color, frame) (SP_CAR + (color) * 3 + (frame))   /* frame 0 left, 1 straight, 2 right */
#define GANTRY_POST 7.6f    /* metres from the centre to each post of the start gantry */
#define ATLAS (1 << 17)

typedef struct {
    int off, w, h;          /* place in the atlas, size in pixels */
    float ww;               /* width in metres */
    float hit;              /* half-width of the solid part, metres; 0 = drive through */
} Sprite;

extern Sprite SP[SP_N];
extern uint32_t atlas[ATLAS];
extern uint32_t car_colors[NCOLORS];

void sprites_build(void);

#endif
