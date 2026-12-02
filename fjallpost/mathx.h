/*
 * mathx.h - the little floating-point maths the game needs, without libc.
 * sin by a Taylor polynomial after range reduction, atan by a minimax
 * polynomial, sqrt by the CPU (wasm has an instruction for it).
 */
#ifndef MATHX_H
#define MATHX_H

#define PI  3.14159265f
#define TAU 6.28318531f

static inline float absf(float x) { return x < 0 ? -x : x; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sqrtx(float x) { return __builtin_sqrtf(x > 0 ? x : 0); }
static inline int ifloor(float x) { int i = (int)x; return x < (float)i ? i - 1 : i; }

/* Any angle into [-pi, pi). */
static inline float wrap_angle(float a)
{
    a -= TAU * (float)(int)(a * (1.0f / TAU));
    if (a >= PI) a -= TAU;
    else if (a < -PI) a += TAU;
    return a;
}

static inline float sinx(float x)
{
    x = wrap_angle(x);
    if (x > PI / 2) x = PI - x;
    else if (x < -PI / 2) x = -PI - x;
    float x2 = x * x;
    return x * (1 - x2 * (1.0f / 6 - x2 * (1.0f / 120 - x2 * (1.0f / 5040 - x2 * (1.0f / 362880)))));
}
static inline float cosx(float x) { return sinx(x + PI / 2); }
static inline float tanx(float x) { float c = cosx(x); return sinx(x) / (absf(c) < 1e-4f ? 1e-4f : c); }

/* atan on [-1, 1]; error below 1e-5. */
static inline float atan1(float z)
{
    float z2 = z * z;
    return z * (0.99997726f + z2 * (-0.33262347f + z2 * (0.19354346f +
           z2 * (-0.11643287f + z2 * (0.05265332f + z2 * -0.01172120f)))));
}
static inline float atan2x(float y, float x)
{
    if (x == 0 && y == 0) return 0;
    if (absf(x) >= absf(y)) {
        float a = atan1(y / x);
        if (x < 0) a += y >= 0 ? PI : -PI;
        return a;
    }
    float a = atan1(x / y);
    return (y > 0 ? PI / 2 : -PI / 2) - a;
}

static inline float smoothstep(float e0, float e1, float x)
{
    float t = clampf((x - e0) / (e1 - e0), 0, 1);
    return t * t * (3 - 2 * t);
}

#endif
