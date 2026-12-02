/*
 * rng.h - xorshift32, and hashes for values fixed by position.
 */
#ifndef RNG_H
#define RNG_H

#include <stdint.h>

typedef struct { uint32_t s; } Rng;

static inline uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/* The same three numbers always give the same result: used for anything
   that must look random but stay put, like a tile's grass speckles. */
static inline uint32_t hash3(uint32_t a, uint32_t b, uint32_t c)
{
    return mix32(a * 0x9E3779B1u ^ mix32(b * 0x85EBCA77u ^ mix32(c + 0x27d4eb2fu)));
}

static inline Rng rng_seed(uint32_t seed)
{
    Rng r;
    r.s = mix32(seed ^ 0x9E3779B9u);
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

static inline int rng_int(Rng *r, int lo, int hi)
{
    if (hi <= lo) return lo;
    return lo + (int)(rng_next(r) % (uint32_t)(hi - lo + 1));
}

static inline int rng_chance(Rng *r, int percent) { return (int)(rng_next(r) % 100u) < percent; }
static inline float rng_unit(Rng *r) { return (float)(rng_next(r) >> 8) * (1.0f / 16777216.0f); }

#endif
