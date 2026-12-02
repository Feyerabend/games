/*
 * art.h - a 64-colour palette, the tiles and the sprites, all painted by
 * code at start-up. Pixels hold palette indices, as on 8-bit machines;
 * changing a palette entry recolours every pixel that uses it at once.
 */
#ifndef ART_H
#define ART_H

#include <stdint.h>
#include "level.h"

#define NPAL 64
enum {
    P_CLEAR = 0,
    P_SKY = 1,            /* 1..8, top to bottom */
    P_MOON = 9, P_STAR = 10, P_TWINKLE = 11,
    P_FAR = 12, P_NEAR = 13, P_NEARLIT1 = 14, P_NEARLIT2 = 15,
    P_WALL = 16,          /* 16..24: three facades, base / dark / light */
    P_ROOF = 25, P_ROOF_LT = 26, P_ROOF_DK = 27,
    P_FRAME = 28, P_GLASS_DK = 29, P_GLASS_REF = 30,
    P_LIT = 31,           /* 31..34 cycle: windows with someone home */
    P_BRICK = 35, P_BRICK_DK = 36, P_MORTAR = 37,
    P_METAL = 38, P_METAL_DK = 39, P_METAL_LT = 40,
    P_LINE = 41, P_CLOTH1 = 42, P_CLOTH2 = 43, P_CLOTH3 = 44,
    P_SKY_GLASS = 45, P_GLINT = 46,
    P_STONE = 47, P_STONE_DK = 48, P_GOLD = 49,
    P_SUIT = 50, P_SUIT_LT = 51, P_SKIN = 52, P_WHITE = 53, P_HAT = 54, P_HANDLE = 55, P_BRISTLE = 56,
    P_CAT = 57, P_CAT_EYE = 58, P_PIGEON = 59, P_PIGEON_LT = 60, P_PIGEON_NECK = 61,
    P_BRASS_LT = 62, P_RED = 63,
};

extern uint32_t pal[NPAL];               /* RGBA as ImageData wants it */
extern uint8_t tile_px[T_N][TS][TS];

enum { SP_SWEEP, SP_CAT, SP_PIGEON, SP_BUTTON, SP_FLAG, SP_GOAL, SP_N };
#define SPW 16
#define SPH 24
#define MAXFRAME 8
extern uint8_t spr[SP_N][MAXFRAME][SPH][SPW];
/* frames of the sweep */
enum { F_IDLE, F_RUN1, F_RUN2, F_RUN3, F_RUN4, F_JUMP, F_FALL, F_SKID };

void art_build(void);
/* Colour cycling: a few palette entries change with time. */
void pal_cycle(uint32_t frame);

#endif
