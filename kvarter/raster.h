/*
 * raster.h - a software framebuffer, and the few shapes the isometric
 * view is made of. Next to every pixel sits the number of the map tile
 * that drew it: the ID buffer, which makes picking with the mouse exact.
 */
#ifndef RASTER_H
#define RASTER_H

#include <stdint.h>

#define FB_W 640
#define FB_H 400

extern uint32_t fb[FB_H][FB_W];   /* RGBA, byte order as ImageData wants it */
extern uint16_t idb[FB_H][FB_W];  /* tile number + 1, 0 = sky */
extern int r_pixels, r_shapes;    /* counters for the panel */
extern uint16_t r_id;             /* the id written by the shapes below */

static inline uint32_t rgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r;
}
static inline int red(uint32_t c) { return (int)(c & 255); }
static inline int green(uint32_t c) { return (int)(c >> 8 & 255); }
static inline int blue(uint32_t c) { return (int)(c >> 16 & 255); }

/* Multiply by f/256. */
static inline uint32_t shade(uint32_t c, int f) { return rgb(red(c) * f >> 8, green(c) * f >> 8, blue(c) * f >> 8); }
/* Mix a toward b by t/256. */
static inline uint32_t mix(uint32_t a, uint32_t b, int t)
{
    return rgb(red(a) + ((red(b) - red(a)) * t >> 8), green(a) + ((green(b) - green(a)) * t >> 8),
               blue(a) + ((blue(b) - blue(a)) * t >> 8));
}

void r_clear_sky(uint32_t top, uint32_t bottom);
void r_pixel(int x, int y, uint32_t c);
void r_blend(int x, int y, uint32_t c, int alpha);   /* alpha 0..256, no id */
void r_add(int x, int y, uint32_t c, int amount);    /* additive light, no id */
void r_rect(int x, int y, int w, int h, uint32_t c);
void r_vspan(int x, int y0, int y1, uint32_t c);
/* An isometric diamond around (cx, cy), half-width a, half-height a/2. */
void r_diamond(int cx, int cy, int a, uint32_t c);
void r_diamond_outline(int cx, int cy, int a, uint32_t c);
/* The two visible walls hanging below a diamond's lower edges, d tall. */
void r_walls(int cx, int cy, int a, int d, uint32_t left, uint32_t right);
void r_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c);
void r_line(int x0, int y0, int x1, int y1, uint32_t c);

#endif
