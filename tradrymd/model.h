/*
 * model.h - wireframe models: vertices, faces with outward normals, and
 * edges that remember the two faces they separate.
 */
#ifndef MODEL_H
#define MODEL_H

#include "vec.h"

#define MAXV 48
#define MAXF 84
#define MAXE 128
#define MAXFV 4

typedef struct {
    int nv, nf, ne;
    V3 v[MAXV];
    uint8_t fn[MAXF];            /* vertices in face f */
    uint8_t fv[MAXF][MAXFV];     /* their indices */
    V3 normal[MAXF];             /* unit, pointing out */
    V3 centre[MAXF];             /* a point on the face's plane */
    uint8_t edge[MAXE][2];       /* vertex indices */
    uint8_t eface[MAXE][2];      /* the two faces that meet at the edge */
    float radius;                /* bounding sphere around the origin */
} Model;

/* Fill in normals, centres, the edge list and the radius from v and faces. */
void model_finish(Model *m);

/* A rock: an icosahedron (detail 0, 12 vertices) or one subdivided once
   (detail 1, 42 vertices), each vertex pushed in or out at random. */
void model_rock(Model *m, Rng *r, int detail, float radius, float jitter);

/* The drone: a convex wedge, nine faces and sixteen edges. */
void model_drone(Model *m);

#endif
