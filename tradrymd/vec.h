/*
 * vec.h - vectors, orientation and a random number generator.
 *
 * Everything here is header-only and freestanding: no libc, so the same
 * code compiles to WebAssembly with clang and natively for the tests.
 * There is no trigonometry anywhere in the game loop; see axes_turn().
 */
#ifndef VEC_H
#define VEC_H

#include <stdint.h>

typedef struct { float x, y, z; } V3;

static inline V3 v3(float x, float y, float z) { V3 r; r.x = x; r.y = y; r.z = z; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 vscale(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
/* a + b*s, the workhorse */
static inline V3 vmadd(V3 a, V3 b, float s) { return v3(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 vcross(V3 a, V3 b)
{
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline float fsqrt(float x) { return __builtin_sqrtf(x); }
static inline float fabsv(float x) { return __builtin_fabsf(x); }
static inline float vlen(V3 a) { return fsqrt(vdot(a, a)); }
static inline V3 vnorm(V3 a)
{
    float l = vlen(a);
    return l > 1e-20f ? vscale(a, 1.0f / l) : a;
}
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/*
 * An orientation is three unit vectors, as in Elite (1984): side (x, to
 * the right), roof (y, up) and nose (z, ahead). A point p in the object's
 * own coordinates sits at side*p.x + roof*p.y + nose*p.z in the world.
 */
typedef struct { V3 side, roof, nose; } Axes;

static inline void axes_identity(Axes *a)
{
    a->side = v3(1, 0, 0);
    a->roof = v3(0, 1, 0);
    a->nose = v3(0, 0, 1);
}

/*
 * Turn by small angles (radians) without sin or cos. For a small angle t,
 * rotating the pair (a, b) by t is a' = a + b*t, b' = b - a*t, because
 * sin t ~ t and cos t ~ 1. Each step is slightly wrong: the vectors grow
 * by sqrt(1 + t*t) and lose their right angles. axes_tidy() repairs that.
 */
static inline void axes_turn(Axes *a, float pitch, float yaw, float roll)
{
    V3 s = a->side, r = a->roof, n = a->nose, t;

    t = n; n = vmadd(n, r, pitch); r = vmadd(r, t, -pitch); /* nose toward roof */
    t = n; n = vmadd(n, s, yaw);   s = vmadd(s, t, -yaw);   /* nose toward side */
    t = r; r = vmadd(r, s, roll);  s = vmadd(s, t, -roll);  /* roof toward side */
    a->side = s;
    a->roof = r;
    a->nose = n;
}

/* Gram-Schmidt: unit nose, side made square to it, roof from the two. */
static inline void axes_tidy(Axes *a)
{
    a->nose = vnorm(a->nose);
    a->side = vnorm(vmadd(a->side, a->nose, -vdot(a->side, a->nose)));
    a->roof = vcross(a->nose, a->side);
}

/* How far the axes are from orthonormal: 0 when perfect. */
static inline float axes_error(const Axes *a)
{
    return fabsv(vdot(a->side, a->roof)) + fabsv(vdot(a->roof, a->nose)) +
           fabsv(vdot(a->nose, a->side)) + fabsv(vlen(a->side) - 1.0f) +
           fabsv(vlen(a->roof) - 1.0f) + fabsv(vlen(a->nose) - 1.0f);
}

/* xorshift32: one seed decides the whole sector. */
typedef struct { uint32_t s; } Rng;

static inline Rng rng_seed(uint32_t seed)
{
    Rng r;
    r.s = seed * 2654435761u ^ 0x9E3779B9u;
    if (r.s == 0) r.s = 1;
    return r;
}
static inline uint32_t rng_next(Rng *r)
{
    uint32_t x = r->s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return r->s = x;
}
static inline float rng_unit(Rng *r) { return (float)(rng_next(r) >> 8) * (1.0f / 16777216.0f); }
static inline float rng_range(Rng *r, float lo, float hi) { return lo + (hi - lo) * rng_unit(r); }

#endif
