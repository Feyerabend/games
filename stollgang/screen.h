/*
 * screen.h - the game's whole output: 80 x 24 character cells, as on a
 * VT100. The browser only paints them.
 */
#ifndef SCREEN_H
#define SCREEN_H

#include "game.h"

#define SROWS 24
#define SCOLS 80

typedef struct { uint16_t ch; uint8_t fg, bg; } Cell;

extern Cell scr[SROWS][SCOLS];

void screen_draw(void);

#endif
