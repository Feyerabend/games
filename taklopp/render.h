/*
 * render.h - tiles through a ring buffer, the way 8-bit consoles
 * scrolled; a parallax city behind; sprites in front.
 */
#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>

#define FB_W 320
#define FB_H 180
#define VR_COLS 22             /* the ring buffer: one tile wider and two */
#define VR_ROWS 14             /* taller than the screen, so a scroll has room */
#define VR_W (VR_COLS * 16)
#define VR_H (VR_ROWS * 16)

enum { VIEW_NORMAL, VIEW_BOXES, VIEW_NEWTILES, VIEW_SOLVER, VIEW_N };

typedef struct {
    int mode;
    int tiles_drawn;           /* tiles painted into the ring this frame */
    int tiles_total;           /* since the street began */
    int scroll_x, scroll_y;    /* where the screen starts in the ring */
    int bg_px, sprites, cam_x, cam_y;
} View;

extern View V;
extern uint32_t fb[FB_H][FB_W];
extern uint8_t vram[VR_H][VR_W];          /* palette indices, 0 = see through */
extern uint8_t vram_new[VR_ROWS][VR_COLS];

void render_reset(void);     /* forget the ring: everything is drawn afresh */
void render_frame(void);

#endif
