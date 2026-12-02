/*
 * track.h - the course: a closed curve on a map, cut into short segments.
 *
 * The renderer and the physics never look at the map. All they need is,
 * for each segment, how much the road turns (curve) and how high it is
 * (y). The map coordinates are kept for the minimap and the panel.
 */
#ifndef TRACK_H
#define TRACK_H

#include <stdint.h>

#define MAXSEG 1800
#define HALF_W 6.0f     /* half the road's width, metres: three lanes */
#define RUMBLE 0.7f     /* the striped kerb beyond it */

typedef struct {
    float curve;        /* heading change across the segment, radians, + = right */
    float head;         /* heading at its start, radians clockwise from map north */
    float y;            /* height at its start, metres */
    float mx, mz;       /* map position of its start */
    float line;         /* the AI's racing line, metres right of centre */
    float vlimit;       /* fastest speed the AI could corner or crest here */
    float vprof;        /* the AI's planned speed: vlimit, braked and accelerated into */
    uint8_t spr[2];     /* roadside sprite, left and right; 0 = none */
    uint8_t flip;       /* bit 0, 1: draw that sprite mirrored */
    float sx[2];        /* its offset from the centre, metres (negative = left) */
} Seg;

typedef struct {
    uint32_t seed;
    int n;              /* segments */
    float sl, len;      /* segment length and lap length, metres */
    float min_radius;   /* tightest corner */
    int jumps;          /* crests sharp enough to leave the ground at speed */
    int attempts;       /* layouts tried before one passed */
    Seg s[MAXSEG];
} Track;

extern Track T;

void track_build(uint32_t seed);
/* A track from given curves and heights, for the tests. */
void track_custom(int n, float sl, const float *curve, const float *y);

float track_wrap(float s);              /* into [0, len) */
float track_delta(float from, float to);/* to - from, the short way round */
int track_seg(float s);
float track_y(float s);                 /* smooth height (cubic B-spline) */
float track_ynode(int i);               /* the same at the start of segment i */
float track_slope(float s);             /* dy/ds of the same curve */
float track_bend(float s);              /* d2y/ds2: negative over a crest */
float track_kappa(float s);             /* curvature, 1/m, + = right */

/* For the page: arrays it can read straight out of memory. */
extern float tk_map[2 * MAXSEG], tk_vprof[MAXSEG], tk_vlimit[MAXSEG], tk_height[MAXSEG];

#endif
