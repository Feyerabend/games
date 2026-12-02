/*
 * flight.h - a light aeroplane as a point that knows its speed, the
 * angle of its path, its heading and its bank; and parcels falling
 * through moving air.
 */
#ifndef FLIGHT_H
#define FLIGHT_H

#define IN_UP     1     /* nose up */
#define IN_DOWN   2
#define IN_LEFT   4     /* roll */
#define IN_RIGHT  8
#define IN_THRUP  16
#define IN_THRDN  32    /* and the brakes, on the ground with the throttle shut */
#define IN_DROP   64

#define G_ACC    9.81f
#define V_STALL  21.0f   /* m/s: below this the wings cannot hold the plane up */
#define V_ROT    25.0f   /* lift-off speed */
#define GEAR     1.3f    /* wheels to the middle of the plane */
#define VZ_LAND  3.8f    /* the hardest touchdown the gear survives, m/s */

enum { CR_NONE, CR_HARD, CR_WING, CR_SLOPE, CR_WATER, CR_GROUND };

typedef struct {
    float x, y, z;       /* metres; z is height above sea level 0 */
    float v;             /* airspeed */
    float gam;           /* angle of the flight path above level */
    float psi;           /* heading: 0 is east, positive turns left */
    float phi;           /* bank: positive is right wing down */
    float n, nmax;       /* load factor (lift / weight) and the most the wings give now */
    float elev;          /* elevator, -1..1, follows the keys at a finite rate */
    float thr, fuel;     /* 0..1 */
    float vx, vy, vz;    /* velocity over the ground, wind included */
    float lift;          /* vertical air speed here */
    float agl;           /* height above the ground */
    float impact;        /* sink rate at the last touchdown */
    int ground, stall, crashed;
} Plane;

typedef struct {
    float x, y, z, vx, vy, vz, t;
    int live;
} Parcel;

void plane_place(Plane *p, float x, float y, float psi);
void plane_step(Plane *p, int in, float dt);
void plane_air(Plane *p, float x, float y, float z, float v, float psi);
void wind_at(float agl, float *wx, float *wy);
/* One step of a falling parcel; 1 when it has hit the ground. */
int parcel_step(Parcel *q, float dt);

#endif
