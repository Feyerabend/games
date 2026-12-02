/*
 * render.h - colours for the four views.
 */
#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>
#include "machine.h"

enum { VIEW_NORMAL, VIEW_PARTS, VIEW_COUNTERS, VIEW_BEAM, VIEW_N };

extern uint32_t fb[FB_H][FB_W];
extern int view_mode;

void render_frame(void);

#endif
