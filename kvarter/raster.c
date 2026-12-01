/*
 * raster.c - filling shapes, one span of pixels at a time.
 *
 * Isometric shapes are easy to fill exactly: a diamond is a stack of
 * horizontal spans whose width grows by two pixels a row and then shrinks,
 * and a wall is a row of vertical spans whose top steps down one pixel
 * every two columns. Only roofs and trees need a general triangle.
 */
#include "raster.h"

uint32_t fb[FB_H][FB_W];
uint16_t idb[FB_H][FB_W];
int r_pixels, r_shapes;
uint16_t r_id;

void r_clear_sky(uint32_t top, uint32_t bottom)
{
    for (int y = 0; y < FB_H; y++) {
        uint32_t c = mix(top, bottom, y * 256 / FB_H);
        for (int x = 0; x < FB_W; x++) {
            fb[y][x] = c;
            idb[y][x] = 0;
        }
    }
    r_pixels = r_shapes = 0;
}

void r_pixel(int x, int y, uint32_t c)
{
    if ((unsigned)x >= FB_W || (unsigned)y >= FB_H) return;
    fb[y][x] = c;
    idb[y][x] = r_id;
    r_pixels++;
}

void r_blend(int x, int y, uint32_t c, int alpha)
{
    if ((unsigned)x >= FB_W || (unsigned)y >= FB_H) return;
    fb[y][x] = mix(fb[y][x], c, alpha);
}

void r_add(int x, int y, uint32_t c, int amount)
{
    if ((unsigned)x >= FB_W || (unsigned)y >= FB_H) return;
    uint32_t p = fb[y][x];
    fb[y][x] = rgb(red(p) + (red(c) * amount >> 8), green(p) + (green(c) * amount >> 8),
                   blue(p) + (blue(c) * amount >> 8));
}

static void hspan(int y, int x0, int x1, uint32_t c)
{
    if ((unsigned)y >= FB_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 > FB_W) x1 = FB_W;
    for (int x = x0; x < x1; x++) {
        fb[y][x] = c;
        idb[y][x] = r_id;
    }
    if (x1 > x0) r_pixels += x1 - x0;
}

void r_vspan(int x, int y0, int y1, uint32_t c)
{
    if ((unsigned)x >= FB_W) return;
    if (y0 < 0) y0 = 0;
    if (y1 > FB_H) y1 = FB_H;
    for (int y = y0; y < y1; y++) {
        fb[y][x] = c;
        idb[y][x] = r_id;
    }
    if (y1 > y0) r_pixels += y1 - y0;
}

void r_rect(int x, int y, int w, int h, uint32_t c)
{
    for (int j = y; j < y + h; j++) hspan(j, x, x + w, c);
}

void r_diamond(int cx, int cy, int a, uint32_t c)
{
    int hh = a / 2;
    r_shapes++;
    for (int dy = -hh; dy <= hh; dy++) {
        int w = a - 2 * (dy < 0 ? -dy : dy);
        if (w > 0) hspan(cy + dy, cx - w, cx + w, c);
    }
}

void r_diamond_outline(int cx, int cy, int a, uint32_t c)
{
    int hh = a / 2;
    for (int dy = -hh; dy <= hh; dy++) {
        int w = a - 2 * (dy < 0 ? -dy : dy);
        r_pixel(cx - w, cy + dy, c);
        r_pixel(cx + w - 1, cy + dy, c);
        if (w >= 1) {
            r_pixel(cx - w + 1, cy + dy, c);
            r_pixel(cx + w - 2, cy + dy, c);
        }
    }
}

void r_walls(int cx, int cy, int a, int d, uint32_t left, uint32_t right)
{
    if (d <= 0) return;
    r_shapes += 2;
    for (int x = cx - a; x < cx; x++) {
        int top = cy + (x - (cx - a)) / 2;
        r_vspan(x, top, top + d + 1, left);
    }
    for (int x = cx; x < cx + a; x++) {
        int top = cy + a / 2 - (x - cx) / 2;
        r_vspan(x, top, top + d + 1, right);
    }
}

void r_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c)
{
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (area == 0) return;
    r_shapes++;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= FB_W) maxx = FB_W - 1;
    if (maxy >= FB_H) maxy = FB_H - 1;
    /* Edge functions: a pixel is inside when it is on the same side of
       all three edges as the triangle's own winding. */
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++) {
            int w0 = (x1 - x0) * (y - y0) - (x - x0) * (y1 - y0);
            int w1 = (x2 - x1) * (y - y1) - (x - x1) * (y2 - y1);
            int w2 = (x0 - x2) * (y - y2) - (x - x2) * (y0 - y2);
            if (area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0)) {
                fb[y][x] = c;
                idb[y][x] = r_id;
                r_pixels++;
            }
        }
}

void r_line(int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 2000; guard++) {
        r_pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
