/*
 * terrain.h - a world from one number: diamond-square heights, thermal
 * erosion, an airstrip and huts on flat ground, colours, and sunlight
 * with shadows. The world is a square that wraps at the edges.
 */
#ifndef TERRAIN_H
#define TERRAIN_H

#include <stdint.h>

#define TN     512            /* cells per side */
#define TMASK  (TN - 1)
#define CELL   4.0f           /* metres per cell */
#define WORLD  (TN * CELL)    /* 2048 m, then it wraps */
#define MIPS   6              /* 512, 256, 128, 64, 32, 16 */
#define MIPTOT (TN * TN + TN * TN / 4 + TN * TN / 16 + TN * TN / 64 + TN * TN / 256 + TN * TN / 1024)
#define DS_START 128          /* spacing of the first random grid */
#define DS_LEVELS 7           /* 128 -> 1 */
#define NSTAGE (DS_LEVELS + 4)
#define HMAX   560.0f
#define NHUT   8
#define RWY_CELLS 56          /* the airstrip: 224 m long */
#define RWY_HALF  8.0f        /* and 16 m wide */
#define LIFT_N 128
#define TALUS  2.8f          /* steepest drop scree keeps over one cell (35 degrees), m */

typedef struct { float x, y, h; } Hut;

typedef struct {
    uint32_t seed;
    float rough;              /* amplitude ratio from one level to the next */
    float sea, snow, peak;    /* heights, m */
    float wind_x, wind_y, wind;
    float sun_e;              /* sun elevation, radians; it stands in the west */
    float rx, ry;             /* west end of the airstrip, on its centre line */
    float rh;
    int nhut;
    Hut hut[NHUT];
    float eroded;             /* cubic metres moved downhill */
    int erosion_passes;
    int shadowed;             /* cells in shadow */
} Terrain;

extern Terrain TR;
extern float th[TN * TN];            /* ground height, m (below sea level under water) */
extern float mh[MIPTOT];             /* height drawn: max(ground, sea), and its mipmaps */
extern uint32_t mc[MIPTOT];          /* colour with light baked in, and its mipmaps */
extern const int mip_off[MIPS];
extern float lift_map[LIFT_N * LIFT_N];   /* wind up the slopes, m/s */
extern uint32_t preview[128 * 128];

void terrain_build(uint32_t seed);
/* The generator stopped at stage k, as a 128 x 128 picture in `preview`:
   0..7 diamond-square levels, 8 shaped, 9 eroded and flattened, 10 lit. */
void terrain_stage(int k);

/* the pieces, for the tests */
extern float shadow[TN * TN];              /* 0 sunlit .. 1 deep shadow */
int diamond_square(float *h, uint32_t seed, int stop, float rough);
float erode(float *h, int passes);
void build_lift(void);

float terrain_h(float x, float y);         /* bilinear, what you hit (water is flat) */
float terrain_ground(float x, float y);    /* bilinear, below the water too */
int terrain_water(float x, float y);
float terrain_slope(float x, float y);     /* rise per metre */
void terrain_grad(float x, float y, float *gx, float *gy);
float terrain_lift(float x, float y, float agl);
int on_runway(float x, float y);

static inline float wrapd(float d)          /* shortest way round the world */
{
    while (d > WORLD * 0.5f) d -= WORLD;
    while (d < -WORLD * 0.5f) d += WORLD;
    return d;
}
static inline float wrapw(float x)          /* into [0, WORLD) */
{
    while (x >= WORLD) x -= WORLD;
    while (x < 0) x += WORLD;
    return x;
}

#endif
