/*
 * fov.h - field of view by recursive shadowcasting.
 */
#ifndef FOV_H
#define FOV_H

#include "map.h"

typedef struct {
    uint8_t vis[MH][MW];      /* lit and in line of sight */
    uint8_t touched[MH][MW];  /* looked at by the algorithm */
    int examined, visible;
} Fov;

void fov_compute(Fov *f, const Map *m, int x, int y, int radius);

#endif
