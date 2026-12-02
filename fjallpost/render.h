/*
 * render.h - the landscape as a height field drawn column by column
 * (a "voxel" landscape), and everything that stands or flies in it.
 */
#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>
#include "flight.h"

#define FB_W  480
#define FB_H  270
#define FOCAL 240.0f        /* pixels: a 90 degree view across */
#define NEAR  1.0f
#define FAR   2000.0f
#define FOG0  500.0f
#define ZSKY  1e9f

typedef struct { float x, y, z, yaw, pitch, roll; } Cam;

enum { VIEW_NORMAL, VIEW_MIPS, VIEW_DEPTH, VIEW_LIFT, VIEW_N };

typedef struct {
    int mode;
    int limit;              /* stop after this many depth steps (-1: all) */
    int steps, samples, full_cols, terrain_px, sky_px, tris, puffs;
    int level_px[6];        /* pixels drawn from each mipmap level */
    float hor0, hslope;
} View;

extern View V;
extern uint32_t fb[FB_H][FB_W];
extern float zb[FB_H][FB_W];

void make_camera(Cam *c, const Plane *p, int cockpit);
void render_frame(void);
/* Just the landscape, from any camera (the tests use it). */
void render_terrain(const Cam *c);

#endif
