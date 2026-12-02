/*
 * raster.h - a software framebuffer: rows, lines, blended discs, and
 * sprites scaled by stepping through the source in fixed point.
 */
#ifndef RASTER_H
#define RASTER_H

#include <stdint.h>

#define FB_W 480
#define FB_H 270

extern uint32_t fb[FB_H][FB_W];   /* RGBA, byte order as ImageData wants it */
extern int r_pixels, r_rows, r_sprites;

static inline uint32_t rgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r;
}
static inline uint32_t hex(uint32_t h) { return rgb(h >> 16 & 255, h >> 8 & 255, h & 255); }
static inline int red(uint32_t c) { return (int)(c & 255); }
static inline int green(uint32_t c) { return (int)(c >> 8 & 255); }
static inline int blue(uint32_t c) { return (int)(c >> 16 & 255); }
static inline uint32_t shade(uint32_t c, int f) { return rgb(red(c) * f >> 8, green(c) * f >> 8, blue(c) * f >> 8); }
/* a toward b by t/256 */
static inline uint32_t mix(uint32_t a, uint32_t b, int t)
{
    return rgb(red(a) + ((red(b) - red(a)) * t >> 8), green(a) + ((green(b) - green(a)) * t >> 8),
               blue(a) + ((blue(b) - blue(a)) * t >> 8));
}

void r_reset(void);
void r_row(int y, int x0, int x1, uint32_t c);           /* [x0, x1), clipped */
void r_row_blend(int y, int x0, int x1, uint32_t c, int alpha);
void r_vspan(int x, int y0, int y1, uint32_t c);
void r_line(int x0, int y0, int x1, int y1, uint32_t c);
void r_disc(float cx, float cy, float r, uint32_t c, int alpha);   /* blended */
void r_puff(float cx, float cy, float r, uint32_t c, int alpha, int clip); /* soft-edged */
void r_glow(float cx, float cy, float r, uint32_t c, int amount);  /* additive, soft */
void r_ellipse(float cx, float cy, float rx, float ry, uint32_t c, int alpha, int clip);

/* Draw sprite `id` with its bottom centre at (cx, by), `scale` pixels per
   metre; nothing at or below row `clip`. alpha 256 = opaque. fog 0..256
   mixes toward fogc. */
void r_sprite(int id, float cx, float by, float scale, int clip, int flip, int alpha, uint32_t fogc, int fog);

#endif
