/*
 * track.c - making a course from a seed.
 *
 * 1. Ten or so control points around a centre, at random distances.
 * 2. A closed centripetal Catmull-Rom spline through them: smooth, and
 *    free of the loops and cusps the plain kind makes at sharp corners.
 * 3. Resampled into segments of equal length, about four metres.
 * 4. Each segment's curve is the change of heading to the next one. The
 *    curves of a closed loop add up to exactly one full turn.
 * 5. Heights: a few sine waves with whole numbers of periods per lap, so
 *    the road comes back to where it started; plus a few sharp bumps on
 *    straights, to jump from.
 * A layout is thrown away if it crosses itself or has a corner too tight.
 */
#include "track.h"
#include "sprites.h"
#include "mathx.h"
#include "rng.h"
#include "car.h"

Track T;
float tk_map[2 * MAXSEG], tk_vprof[MAXSEG], tk_vlimit[MAXSEG], tk_height[MAXSEG];

#define DENSE 6400
static float dx_[DENSE], dz_[DENSE], cum[DENSE + 1];
static float px[MAXSEG + 1], pz[MAXSEG + 1], tmp[MAXSEG];

static inline int wrapi(int i) { int n = T.n; i %= n; return i < 0 ? i + n : i; }

/* ---- the spline ------------------------------------------------------ */

static int spline(Rng *r)
{
    int nc = rng_int(r, 9, 13);
    float cx[16], cz[16];
    float R = 480 + rng_unit(r) * 200;
    for (int i = 0; i < nc; i++) {
        float th = TAU * (i + (rng_unit(r) - 0.5f) * 0.5f) / nc;
        float rad = R * (0.45f + 0.55f * rng_unit(r));
        cx[i] = rad * cosx(th);
        cz[i] = rad * sinx(th);
    }
    if (rng_next(r) & 1)        /* run it the other way round */
        for (int i = 0; i < nc / 2; i++) {
            float t = cx[i]; cx[i] = cx[nc - 1 - i]; cx[nc - 1 - i] = t;
            t = cz[i]; cz[i] = cz[nc - 1 - i]; cz[nc - 1 - i] = t;
        }
    int per = DENSE / nc - 1, m = 0;
    for (int i = 0; i < nc; i++) {
        float x[4], z[4], t[4];
        for (int k = 0; k < 4; k++) {
            int c = (i - 1 + k + nc) % nc;
            x[k] = cx[c];
            z[k] = cz[c];
        }
        t[0] = 0;
        for (int k = 1; k < 4; k++) {
            float ddx = x[k] - x[k - 1], ddz = z[k] - z[k - 1];
            t[k] = t[k - 1] + sqrtx(sqrtx(ddx * ddx + ddz * ddz)) + 1e-3f;  /* centripetal: |d|^0.5 */
        }
        for (int k = 0; k < per; k++) {
            float u = t[1] + (t[2] - t[1]) * k / per;
            float a1x = ((t[1] - u) * x[0] + (u - t[0]) * x[1]) / (t[1] - t[0]);
            float a1z = ((t[1] - u) * z[0] + (u - t[0]) * z[1]) / (t[1] - t[0]);
            float a2x = ((t[2] - u) * x[1] + (u - t[1]) * x[2]) / (t[2] - t[1]);
            float a2z = ((t[2] - u) * z[1] + (u - t[1]) * z[2]) / (t[2] - t[1]);
            float a3x = ((t[3] - u) * x[2] + (u - t[2]) * x[3]) / (t[3] - t[2]);
            float a3z = ((t[3] - u) * z[2] + (u - t[2]) * z[3]) / (t[3] - t[2]);
            float b1x = ((t[2] - u) * a1x + (u - t[0]) * a2x) / (t[2] - t[0]);
            float b1z = ((t[2] - u) * a1z + (u - t[0]) * a2z) / (t[2] - t[0]);
            float b2x = ((t[3] - u) * a2x + (u - t[1]) * a3x) / (t[3] - t[1]);
            float b2z = ((t[3] - u) * a2z + (u - t[1]) * a3z) / (t[3] - t[1]);
            dx_[m] = ((t[2] - u) * b1x + (u - t[1]) * b2x) / (t[2] - t[1]);
            dz_[m] = ((t[2] - u) * b1z + (u - t[1]) * b2z) / (t[2] - t[1]);
            m++;
        }
    }
    return m;
}

/* Equal steps along the dense polyline. */
static int resample(int m)
{
    cum[0] = 0;
    for (int j = 0; j < m; j++) {
        int k = (j + 1) % m;
        float ddx = dx_[k] - dx_[j], ddz = dz_[k] - dz_[j];
        cum[j + 1] = cum[j] + sqrtx(ddx * ddx + ddz * ddz);
    }
    float L = cum[m];
    int n = (int)(L / 4.0f + 0.5f);
    if (n < 400 || n > MAXSEG) return 0;
    T.n = n;
    T.len = L;
    T.sl = L / n;
    int j = 0;
    for (int i = 0; i < n; i++) {
        float target = i * T.sl;
        while (j < m - 1 && cum[j + 1] < target) j++;
        int k = (j + 1) % m;
        float t = (target - cum[j]) / (cum[j + 1] - cum[j]);
        px[i] = lerpf(dx_[j], dx_[k], t);
        pz[i] = lerpf(dz_[j], dz_[k], t);
    }
    px[n] = px[0];
    pz[n] = pz[0];
    return 1;
}

static int crosses(float ax, float az, float bx, float bz, float cx, float cz, float dx, float dz)
{
    float d1 = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
    float d2 = (bx - ax) * (dz - az) - (bz - az) * (dx - ax);
    float d3 = (dx - cx) * (az - cz) - (dz - cz) * (ax - cx);
    float d4 = (dx - cx) * (bz - cz) - (dz - cz) * (bx - cx);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}

/* Does the road cross itself, or pass so close that the verges touch? */
static int self_crossing(void)
{
    int n = T.n, step = 3;
    for (int i = 0; i < n; i += step)
        for (int j = i + 2 * step; j < n; j += step) {
            if (i == 0 && j + step >= n) continue;
            int i2 = (i + step) % n, j2 = (j + step) % n;
            if (crosses(px[i], pz[i], px[i2], pz[i2], px[j], pz[j], px[j2], pz[j2])) return 1;
            /* not crossing, but too close: two roads side by side */
            int gap = j - i < n - (j - i) ? j - i : n - (j - i);
            if (gap > 40) {
                float ddx = px[i] - px[j], ddz = pz[i] - pz[j];
                if (ddx * ddx + ddz * ddz < 40.0f * 40.0f) return 1;
            }
        }
    return 0;
}

static void compute_curves(void)
{
    int n = T.n;
    for (int i = 0; i < n; i++) tmp[i] = atan2x(px[i + 1] - px[i], pz[i + 1] - pz[i]);
    for (int i = 0; i < n; i++) T.s[i].curve = wrap_angle(tmp[i] - tmp[wrapi(i - 1)]);
    /* three passes of a [1 2 1] filter: the resampling leaves a little noise */
    for (int pass = 0; pass < 3; pass++) {
        for (int i = 0; i < n; i++)
            tmp[i] = (T.s[wrapi(i - 1)].curve + 2 * T.s[i].curve + T.s[wrapi(i + 1)].curve) * 0.25f;
        for (int i = 0; i < n; i++) T.s[i].curve = tmp[i];
    }
    float h = atan2x(px[1] - px[0], pz[1] - pz[0]);
    for (int i = 0; i < n; i++) {
        T.s[i].head = h;
        h += T.s[wrapi(i + 1)].curve;
        T.s[i].mx = px[i];
        T.s[i].mz = pz[i];
    }
}

/* Put the start on the straightest stretch, so the grid stands on a straight. */
static void rotate_start(void)
{
    int n = T.n, best = 0;
    float bestv = 1e9f;
    for (int i = 0; i < n; i++) {
        float v = 0;
        for (int k = -40; k <= 50; k++) v += absf(T.s[wrapi(i + k)].curve);
        if (v < bestv) { bestv = v; best = i; }
    }
    for (int i = 0; i < n; i++) tmp[i] = px[(i + best) % n];
    for (int i = 0; i < n; i++) px[i] = tmp[i];
    for (int i = 0; i < n; i++) tmp[i] = pz[(i + best) % n];
    for (int i = 0; i < n; i++) pz[i] = tmp[i];
    px[n] = px[0];
    pz[n] = pz[0];
    compute_curves();
}

/* ---- heights --------------------------------------------------------- */

static void heights(Rng *r)
{
    int n = T.n;
    static const int K[4] = { 2, 3, 5, 8 };
    static const float A[4] = { 11, 6, 3.5f, 2 };
    float amp[4], ph[4];
    for (int k = 0; k < 4; k++) {
        amp[k] = A[k] * (0.5f + 0.5f * rng_unit(r));
        ph[k] = TAU * rng_unit(r);
    }
    for (int i = 0; i < n; i++) {
        float y = 0;
        for (int k = 0; k < 4; k++) y += amp[k] * sinx(TAU * K[k] * i / n + ph[k]);
        T.s[i].y = y;
    }
    /* flatten the start, so the grid is level */
    float y0 = T.s[0].y;
    for (int i = 0; i < n; i++) {
        int d = i < n - i ? i : n - i;
        float w = smoothstep(15, 70, (float)d);
        T.s[i].y = y0 + (T.s[i].y - y0) * w;
    }
    /* bumps on straights: a cosine hump, sharp enough to fly off */
    T.jumps = 0;
    int want = rng_int(r, 2, 4), placed[8], np = 0;
    for (int tries = 0; tries < 400 && np < want; tries++) {
        int c = rng_int(r, 90, n - 90);
        float turn = 0;
        for (int k = -14; k <= 14; k++) turn += absf(T.s[wrapi(c + k)].curve);
        if (turn > 0.10f + tries * 0.0005f) continue;   /* fussy at first, less so later */
        int ok = 1;
        for (int q = 0; q < np; q++) {
            int d = c - placed[q];
            if (d < 0) d = -d;
            if (d < 80) ok = 0;
        }
        if (!ok) continue;
        placed[np++] = c;
        int wb = rng_int(r, 6, 9);
        float hb = 2.6f + 1.8f * rng_unit(r);
        for (int k = -wb; k <= wb; k++)
            T.s[wrapi(c + k)].y += hb * 0.5f * (1 + cosx(PI * k / wb));
        T.jumps++;
    }
}

/* ---- scenery --------------------------------------------------------- */

static void scenery(void)
{
    int n = T.n;
    uint32_t sd = T.seed;
    float a1 = TAU * (mix32(sd ^ 0x51) & 1023) / 1024, a2 = TAU * (mix32(sd ^ 0x77) & 1023) / 1024;
    float ymid = 0;
    for (int i = 0; i < n; i++) ymid += T.s[i].y;
    ymid /= n;
    for (int i = 0; i < n; i++) {
        Seg *g = &T.s[i];
        g->spr[0] = g->spr[1] = 0;
        g->flip = 0;
    }
    T.s[0].spr[0] = SP_GANTRY;
    T.s[0].sx[0] = 0;
    for (int i = 10; i < n - 6; i++) {
        Seg *g = &T.s[i];
        float c = 0;
        for (int k = -3; k <= 3; k++) c += T.s[wrapi(i + k)].curve;
        c /= 7 * T.sl;
        /* chevrons on the outside of tight corners, pointing the way */
        if (absf(c) > 1.0f / 110 && i % 4 == 0) {
            int side = c > 0 ? 0 : 1;
            g->spr[side] = SP_CHEV;
            g->sx[side] = side ? HALF_W + 2.2f : -(HALF_W + 2.2f);
            if (c < 0) g->flip |= 1 << side;
        }
        float dens = clampf(0.45f + 0.35f * sinx(TAU * 3 * i / n + a1) + 0.25f * sinx(TAU * 7 * i / n + a2), 0, 1);
        for (int side = 0; side < 2; side++) {
            if (g->spr[side]) continue;
            uint32_t h = hash3(sd, (uint32_t)i, (uint32_t)side);
            float sg = side ? 1.0f : -1.0f;
            float r = (h & 1023) / 1024.0f, off;
            int id = 0;
            if (side == 1 && i % 16 == 8) { id = SP_LAMP; off = HALF_W + 1.6f; }
            else if (r < dens * 0.34f) {
                id = (g->y > ymid + 2 || (h >> 20 & 3) == 0) ? SP_PINE : SP_OAK;
                off = HALF_W + 3 + (float)((h >> 10) % 1700) / 100;
            } else if (r < dens * 0.34f + 0.05f) { id = SP_BUSH; off = HALF_W + 1.4f + (float)((h >> 10) % 300) / 100; }
            else if (r < dens * 0.34f + 0.062f) { id = SP_ROCK; off = HALF_W + 2 + (float)((h >> 10) % 900) / 100; }
            else if (side == 0 && i % 101 == 50 && absf(c) < 1.0f / 400) { id = SP_BOARD; off = HALF_W + 6.5f; }
            if (!id) continue;
            g->spr[side] = (uint8_t)id;
            g->sx[side] = sg * off;
            if (id == SP_LAMP) { if (side == 1) g->flip |= 2; }
            else if (h >> 31) g->flip |= 1 << side;
        }
    }
}

/* ---- the AI's plan ---------------------------------------------------- */

#define GRIP_AI  10.0f
#define BRAKE_AI 8.0f

static void plan(void)
{
    int n = T.n;
    float sl = T.sl;
    for (int i = 0; i < n; i++) {
        /* cornering: v^2 * curvature may not exceed the grip */
        float k = absf(T.s[i].curve) / sl;
        float v = k > 1e-5f ? sqrtx(GRIP_AI / k) : 80;
        /* a crest: v^2 * (downward curvature) may not exceed g, or the car flies */
        float ypp = (T.s[wrapi(i + 1)].y - 2 * T.s[i].y + T.s[wrapi(i - 1)].y) / (sl * sl);
        if (ypp < 0) v = minf(v, 0.95f * sqrtx(G_ACC / -ypp));
        T.s[i].vlimit = minf(v, 76);
        T.s[i].vprof = T.s[i].vlimit;
    }
    /* Braking runs backwards: you must be slow enough here to brake down to
       the next limit. Accelerating runs forwards. Twice round, because the
       lap is a loop and the start depends on the end. */
    for (int round = 0; round < 2; round++) {
        for (int i = n - 1; i >= 0; i--) {
            float nx = T.s[wrapi(i + 1)].vprof;
            T.s[i].vprof = minf(T.s[i].vprof, sqrtx(nx * nx + 2 * BRAKE_AI * sl));
        }
        for (int i = 0; i < n; i++) {
            float v = T.s[i].vprof;
            float a = minf(6.5f, 150 / maxf(v, 1)) - DRAG * v * v;
            Seg *nx = &T.s[wrapi(i + 1)];
            nx->vprof = minf(nx->vprof, sqrtx(v * v + 2 * maxf(a, 0.2f) * sl));
        }
    }
    /* The line: towards the inside of whatever turning lies just ahead. */
    for (int i = 0; i < n; i++) {
        float sum = 0;
        for (int k = 4; k <= 30; k++) sum += T.s[wrapi(i + k)].curve;
        T.s[i].line = clampf(sum * 8, -3.8f, 3.8f);
    }
    for (int pass = 0; pass < 4; pass++) {
        for (int i = 0; i < n; i++)
            tmp[i] = (T.s[wrapi(i - 1)].line + 2 * T.s[i].line + T.s[wrapi(i + 1)].line) * 0.25f;
        for (int i = 0; i < n; i++) T.s[i].line = tmp[i];
    }
    float mr = 1e9f;
    for (int i = 0; i < n; i++) {
        float c = absf(T.s[i].curve);
        if (c > 1e-6f) mr = minf(mr, sl / c);
        tk_map[2 * i] = T.s[i].mx;
        tk_map[2 * i + 1] = T.s[i].mz;
        tk_vprof[i] = T.s[i].vprof;
        tk_vlimit[i] = T.s[i].vlimit;
        tk_height[i] = T.s[i].y;
    }
    T.min_radius = mr;
}

/* ---- building --------------------------------------------------------- */

void track_build(uint32_t seed)
{
    Rng r = rng_seed(seed);
    T.seed = seed;
    int ok = 0;
    for (T.attempts = 1; T.attempts <= 60 && !ok; T.attempts++) {
        int m = spline(&r);
        if (!resample(m)) continue;
        if (self_crossing()) continue;
        compute_curves();
        float maxc = 0;
        for (int i = 0; i < T.n; i++) maxc = maxf(maxc, absf(T.s[i].curve));
        float minr = T.sl / maxc;
        if (minr < 24 || minr > 90) continue;
        ok = 1;
    }
    T.attempts--;
    if (!ok) {   /* a plain ring; has never been needed, but never fail */
        int m = 0;
        for (; m < 4000; m++) {
            dx_[m] = 600 * cosx(TAU * m / 4000);
            dz_[m] = 600 * sinx(TAU * m / 4000);
        }
        resample(m);
        compute_curves();
    }
    rotate_start();
    heights(&r);
    scenery();
    plan();
}

void track_custom(int n, float sl, const float *curve, const float *y)
{
    T.seed = 0;
    T.n = n;
    T.sl = sl;
    T.len = n * sl;
    T.jumps = 0;
    T.attempts = 0;
    float h = 0, x = 0, z = 0;
    for (int i = 0; i < n; i++) {
        Seg *g = &T.s[i];
        g->curve = curve[i];
        g->y = y[i];
        g->head = h;
        g->mx = x;
        g->mz = z;
        g->spr[0] = g->spr[1] = 0;
        g->flip = 0;
        x += sl * sinx(h);
        z += sl * cosx(h);
        h += curve[(i + 1) % n];
    }
    plan();
}

/* ---- lookups ---------------------------------------------------------- */

float track_wrap(float s)
{
    if (s >= T.len) s -= T.len * (float)(int)(s / T.len);
    if (s < 0) s += T.len * (float)(1 + (int)(-s / T.len));
    if (s >= T.len) s = 0;
    return s;
}

float track_delta(float from, float to)
{
    float d = to - from;
    if (d > T.len * 0.5f) d -= T.len;
    else if (d < -T.len * 0.5f) d += T.len;
    return d;
}

int track_seg(float s)
{
    int i = (int)(s / T.sl);
    return i < 0 ? 0 : i >= T.n ? T.n - 1 : i;
}

float track_kappa(float s) { return T.s[track_seg(s)].curve / T.sl; }

/* Height along the road: a uniform cubic B-spline over the segment heights.
   Unlike a curve through the points, its curvature is continuous too, so
   a car leaves a crest once, where v^2 times the downward curvature first
   exceeds g, instead of skipping from one segment to the next. */
static void bspline(float s, float *y, float *dy, float *ddy)
{
    float u = s / T.sl;
    int i = (int)u;
    float t = u - i, t2 = t * t, t3 = t2 * t, w = 1 - t;
    float p0 = T.s[wrapi(i - 1)].y, p1 = T.s[wrapi(i)].y, p2 = T.s[wrapi(i + 1)].y, p3 = T.s[wrapi(i + 2)].y;
    if (y) *y = (w * w * w * p0 + (3 * t3 - 6 * t2 + 4) * p1 + (-3 * t3 + 3 * t2 + 3 * t + 1) * p2 + t3 * p3) / 6;
    if (dy) *dy = (-3 * w * w * p0 + (9 * t2 - 12 * t) * p1 + (-9 * t2 + 6 * t + 3) * p2 + 3 * t2 * p3) / (6 * T.sl);
    if (ddy) *ddy = (w * p0 + (3 * t - 2) * p1 + (1 - 3 * t) * p2 + t * p3) / (T.sl * T.sl);
}

/* the same curve at a segment's start, for the renderer */
float track_ynode(int i) { return (T.s[wrapi(i - 1)].y + 4 * T.s[wrapi(i)].y + T.s[wrapi(i + 1)].y) / 6; }

float track_y(float s) { float y; bspline(s, &y, 0, 0); return y; }
float track_slope(float s) { float d; bspline(s, 0, &d, 0); return d; }
float track_bend(float s) { float d; bspline(s, 0, 0, &d); return d; }
