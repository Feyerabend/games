/*
 * view.h - the camera and the line pipeline.
 *
 * The output of the whole program is a list of 2D line segments, as on a
 * vector display. The browser only strokes them.
 */
#ifndef VIEW_H
#define VIEW_H

#include "vec.h"
#include "model.h"

/* The sector is a 3-torus: a cube whose opposite faces are glued, so
   whatever leaves one side comes back on the other, in all three axes. */
#define WORLD 2400.0f
#define HALF  1200.0f
#define FAR   1000.0f  /* less than HALF, so the seam is never in view */
#define NEAR  1.0f

/* Shortest difference across the seam (inputs within one WORLD). */
static inline float wrap1(float d) { return d >= HALF ? d - WORLD : d < -HALF ? d + WORLD : d; }
static inline V3 wrapd(V3 d) { return v3(wrap1(d.x), wrap1(d.y), wrap1(d.z)); }
/* Bring a position back into [0, WORLD). */
static inline float place1(float p) { return p >= WORLD ? p - WORLD : p < 0.0f ? p + WORLD : p; }
static inline V3 wrapp(V3 p) { return v3(place1(p.x), place1(p.y), place1(p.z)); }

enum {
    COL_ROCK, COL_DRONE0, COL_DRONE1, COL_DRONE2, COL_LASER, COL_BOLT,
    COL_DUST, COL_HIDDEN, COL_NORMAL, COL_SPHERE, COL_N
};
enum { DBG_HIDDEN = 1, DBG_NORMALS = 2, DBG_SPHERES = 4, DBG_NOCULL = 8, DBG_NOTIDY = 16 };
enum { S_OBJECTS, S_REJECTED, S_VERTS, S_FACES, S_CULLED, S_EDGES, S_HIDDEN, S_CLIPPED, S_LINES, S_N };

typedef struct { float x0, y0, x1, y1, col, alpha; } Line;
#define MAXLINES 12000

typedef struct {
    V3 pos;
    Axes ax;
    float w, h, focal;
} Camera;

extern Line g_lines[MAXLINES];
extern int g_nlines;
extern int g_stat[S_N];

void view_begin(void);
V3 view_dir(const Camera *c, V3 world_dir);
V3 view_point(const Camera *c, V3 world_pos);
void view_line2d(float x0, float y0, float x1, float y1, int col, float alpha);
/* A segment in camera space: clipped at the near plane, then projected. */
void view_segment(const Camera *c, V3 a, V3 b, int col, float alpha);
void view_object(const Camera *c, const Model *m, V3 pos, const Axes *ax, int col, int debug);

#endif
