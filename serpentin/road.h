/*
 * road.h - drawing the view from behind the car.
 */
#ifndef ROAD_H
#define ROAD_H

#include <stdint.h>

enum { VIEW_NORMAL, VIEW_SEGMENTS, VIEW_HIDDEN, VIEW_PLAN, VIEW_N };

typedef struct {
    int mode;
    int limit;             /* draw only this many segments and objects; -1 = all */
    int drawn, hidden, back, objects;
    float cam_s;           /* where the camera stood, for the panel */
} View;

extern View V;

void road_init(uint32_t seed);
void road_render(void);

#endif
