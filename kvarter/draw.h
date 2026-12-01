/*
 * draw.h - the isometric view: projection, rotation, painter's order.
 */
#ifndef DRAW_H
#define DRAW_H

#include "city.h"
#include "raster.h"

#define HU 6   /* pixels per level of terrain */

enum { OV_NONE, OV_POWER, OV_POLLUTION, OV_VALUE, OV_TRAFFIC, OV_COMMUTE, OV_ORDER, OV_PICK, OV_N };

typedef struct {
    int rot;            /* 0..3, quarter turns */
    int ox, oy;         /* screen position of the view's origin */
    int overlay;
    int limit;          /* draw only the first `limit` tiles; -1 = all */
    int hover;          /* tile under the mouse, or -1 */
    int dayonly;
    float time, tod, light;
    int drawn, culled;
} View;

extern View V;

void view_init(void);
void view_rotate(int dir);
void view_pan(int dx, int dy);
void view_tick(float dt);
void draw_frame(void);
int pick(int px, int py);

/* Continuous coordinates: a tile's centre is (x + 0.5, y + 0.5). */
void map_to_view(float fx, float fy, float *u, float *v);
void view_to_map(float u, float v, float *fx, float *fy);
/* Screen position of a map point at a height in pixels above sea level. */
void project(float fx, float fy, float z, int *sx, int *sy);
uint32_t lit(uint32_t c);

#endif
