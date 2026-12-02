/*
 * terrain.c - making the world.
 *
 *   1. diamond-square: a coarse random grid, refined level by level, each
 *      new point the average of its neighbours plus a smaller random nudge
 *   2. shaping: squaring the heights flattens the valleys and sharpens peaks
 *   3. thermal erosion: wherever the drop to a neighbour is steeper than
 *      scree can lie, material slides down until it is not
 *   4. an airstrip and eight huts, each put on the flattest ground found
 *   5. colours from height and slope, light from the sun, and shadows from
 *      one sweep per row
 *   6. mipmaps, so that far terrain is read from smaller copies
 */
#include "terrain.h"
#include "rng.h"
#include "mathx.h"

Terrain TR;
float th[TN * TN];
float mh[MIPTOT];
uint32_t mc[MIPTOT];
float lift_map[LIFT_N * LIFT_N];
uint32_t preview[128 * 128];
static float scratch[TN * TN];
float shadow[TN * TN];

const int mip_off[MIPS] = {
    0, TN * TN, TN * TN + TN * TN / 4, TN * TN + TN * TN / 4 + TN * TN / 16,
    TN * TN + TN * TN / 4 + TN * TN / 16 + TN * TN / 64,
    TN * TN + TN * TN / 4 + TN * TN / 16 + TN * TN / 64 + TN * TN / 256,
};

#define AT(a, x, y) (a)[((y) & TMASK) * TN + ((x) & TMASK)]

static inline uint32_t rgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r;
}
#define R_(c) ((int)((c) & 255))
#define G_(c) ((int)((c) >> 8 & 255))
#define B_(c) ((int)((c) >> 16 & 255))
static uint32_t hexc(uint32_t h) { return rgb(h >> 16 & 255, h >> 8 & 255, h & 255); }
static uint32_t mixc(uint32_t a, uint32_t b, float t)
{
    return rgb((int)(R_(a) + (R_(b) - R_(a)) * t), (int)(G_(a) + (G_(b) - G_(a)) * t),
               (int)(B_(a) + (B_(b) - B_(a)) * t));
}

/* ---- 1. diamond-square ------------------------------------------------ */

/* Run the generator into h, stopping after `stop` levels. The random
   numbers are drawn in the same order whatever `stop` is, so stage k is
   exactly what the full run had after k levels. Returns the spacing of
   the points set so far. */
int diamond_square(float *h, uint32_t seed, int stop, float rough)
{
    Rng r = rng_seed(seed * 2654435761u + 17);
    int step = DS_START;
    for (int y = 0; y < TN; y += step)
        for (int x = 0; x < TN; x += step) AT(h, x, y) = rng_unit(&r);
    float a = 0.42f;
    for (int level = 0; step > 1 && level < stop; level++, step >>= 1, a *= step <= 4 ? rough * 0.45f : step <= 16 ? rough * 0.65f : rough) {
        int half = step / 2;
        /* diamond: the centre of each square from its four corners */
        for (int y = half; y < TN; y += step)
            for (int x = half; x < TN; x += step)
                AT(h, x, y) = (AT(h, x - half, y - half) + AT(h, x + half, y - half) +
                               AT(h, x - half, y + half) + AT(h, x + half, y + half)) * 0.25f +
                              (rng_unit(&r) - 0.5f) * 2 * a;
        /* square: the middle of each edge from the four points round it */
        for (int y = 0; y < TN; y += half)
            for (int x = ((y / half) & 1) ? 0 : half; x < TN; x += step)
                AT(h, x, y) = (AT(h, x - half, y) + AT(h, x + half, y) +
                               AT(h, x, y - half) + AT(h, x, y + half)) * 0.25f +
                              (rng_unit(&r) - 0.5f) * 2 * a;
    }
    return step;
}

/* Fill the points not yet set by bilinear interpolation, for the stages. */
static void fill_between(float *h, int sp)
{
    if (sp <= 1) return;
    for (int y = 0; y < TN; y++)
        for (int x = 0; x < TN; x++) {
            int x0 = x - x % sp, y0 = y - y % sp;
            if (x == x0 && y == y0) continue;
            float tx = (float)(x - x0) / sp, ty = (float)(y - y0) / sp;
            float a = AT(h, x0, y0), b = AT(h, x0 + sp, y0), c = AT(h, x0, y0 + sp), d = AT(h, x0 + sp, y0 + sp);
            AT(h, x, y) = lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty);
        }
}

/* ---- 2. shaping ------------------------------------------------------- */

static void normalise_and_shape(float *h, int shape)
{
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < TN * TN; i++) { lo = minf(lo, h[i]); hi = maxf(hi, h[i]); }
    float k = 1.0f / maxf(hi - lo, 1e-6f);
    for (int i = 0; i < TN * TN; i++) {
        float t = (h[i] - lo) * k;
        if (shape) t = t * (0.22f + 0.78f * t);   /* flat valleys, steep tops */
        h[i] = t * HMAX;
    }
}

/* ---- 3. thermal erosion ----------------------------------------------- */

/* Scree lies at about 40 degrees: a drop of 3.4 m over one 4 m cell. Each
   pass moves part of any steeper drop to the lowest neighbour. The total
   is unchanged; it only moves downhill. */
float erode(float *h, int passes)
{
    float moved = 0;
    static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    for (int p = 0; p < passes; p++) {
        int rev = p & 1;   /* alternate the sweep so the slopes do not lean one way */
        for (int yy = 0; yy < TN; yy++) {
            int y = rev ? TN - 1 - yy : yy;
            for (int xx = 0; xx < TN; xx++) {
                int x = rev ? TN - 1 - xx : xx;
                float c = AT(h, x, y), best = 0;
                int bk = -1;
                for (int k = 0; k < 4; k++) {
                    float d = c - AT(h, x + dx[k], y + dy[k]);
                    if (d > best) { best = d; bk = k; }
                }
                if (bk >= 0 && best > TALUS) {
                    float m = (best - TALUS) * 0.45f;
                    AT(h, x, y) -= m;
                    AT(h, x + dx[bk], y + dy[bk]) += m;
                    moved += m;
                }
            }
        }
    }
    return moved * CELL * CELL;
}

/* ---- 4. the airstrip and the huts ------------------------------------- */

static float percentile(const float *h, float p)
{
    static int bins[1024];
    for (int i = 0; i < 1024; i++) bins[i] = 0;
    for (int i = 0; i < TN * TN; i++) {
        int b = (int)(h[i] / HMAX * 1023);
        bins[b < 0 ? 0 : b > 1023 ? 1023 : b]++;
    }
    int want = (int)(p * TN * TN), n = 0;
    for (int i = 0; i < 1024; i++) {
        n += bins[i];
        if (n >= want) return (i + 0.5f) * HMAX / 1023;
    }
    return HMAX;
}

/* Pull the ground toward `target` inside a rectangle of cells, fading
   out over `margin` cells round it. */
static void flatten(int x0, int y0, int x1, int y1, float target, float margin)
{
    int m = (int)margin + 1;
    for (int y = y0 - m; y <= y1 + m; y++)
        for (int x = x0 - m; x <= x1 + m; x++) {
            float ox = x < x0 ? (float)(x0 - x) : x > x1 ? (float)(x - x1) : 0;
            float oy = y < y0 ? (float)(y0 - y) : y > y1 ? (float)(y - y1) : 0;
            float d = sqrtx(ox * ox + oy * oy);
            float w = 1 - smoothstep(0, margin, d);
            if (w > 0) AT(th, x, y) += (target - AT(th, x, y)) * w;
        }
}

static void place_runway(Rng *r)
{
    float best = 1e9f;
    int bx = 0, by = 0;
    float bmean = 0;
    for (int t = 0; t < 900; t++) {
        int x0 = rng_int(r, 0, TMASK), y0 = rng_int(r, 0, TMASK);
        float lo = 1e9f, hi = -1e9f, sum = 0;
        for (int y = y0 - 2; y <= y0 + 2; y++)
            for (int x = x0; x < x0 + RWY_CELLS; x++) {
                float v = AT(th, x, y);
                lo = minf(lo, v); hi = maxf(hi, v); sum += v;
            }
        float mean = sum / (5 * RWY_CELLS);
        if (lo < TR.sea + 4) continue;
        /* hills right after either end would make take-off and landing hard */
        float obst = 0;
        for (int x = 1; x < 120; x++)
            for (int j = -8; j <= 8; j += 4) {
                /* a light plane climbs about 1 in 10 */
                obst = maxf(obst, AT(th, x0 + RWY_CELLS + x, y0 + j) - mean - x * CELL * 0.08f);
                obst = maxf(obst, AT(th, x0 - x, y0 + j) - mean - x * CELL * 0.08f);
            }
        float score = (hi - lo) + 2.0f * obst + 0.01f * mean;
        if (score < best) { best = score; bx = x0; by = y0; bmean = mean; }
    }
    flatten(bx, by - 2, bx + RWY_CELLS - 1, by + 2, bmean, 12);
    TR.rx = bx * CELL;
    TR.ry = by * CELL;
    TR.rh = bmean;
}

static float flatness(int x, int y)
{
    float c = AT(th, x, y), m = 0;
    for (int j = -2; j <= 2; j++)
        for (int i = -2; i <= 2; i++) m = maxf(m, absf(AT(th, x + i, y + j) - c));
    return m;
}

static float torus_dist(float ax, float ay, float bx, float by)
{
    float dx = wrapd(ax - bx), dy = wrapd(ay - by);
    return sqrtx(dx * dx + dy * dy);
}

static void place_huts(Rng *r)
{
    float rcx = TR.rx + RWY_CELLS * CELL * 0.5f, rcy = TR.ry;
    float spacing = 330, from_base = 360;
    TR.nhut = 0;
    for (int round = 0; round < 8 && TR.nhut < NHUT; round++) {
        for (int k = TR.nhut; k < NHUT; k++) {
            float best = 1e9f;
            int bx = -1, by = -1;
            for (int t = 0; t < 1600; t++) {
                int x = rng_int(r, 0, TMASK), y = rng_int(r, 0, TMASK);
                float h = AT(th, x, y);
                if (h < TR.sea + 3) continue;
                float wx = x * CELL, wy = y * CELL;
                if (torus_dist(wx, wy, rcx, rcy) < from_base) continue;
                int ok = 1;
                for (int j = 0; j < TR.nhut && ok; j++)
                    if (torus_dist(wx, wy, TR.hut[j].x, TR.hut[j].y) < spacing) ok = 0;
                if (!ok) continue;
                /* flat first, and a little reward for height: huts up in the fells */
                float s = flatness(x, y) - h * 0.004f + rng_unit(r) * 0.3f;
                if (s < best) { best = s; bx = x; by = y; }
            }
            if (bx < 0 || best > 3.0f + round * 1.5f) break;
            float c = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) c += AT(th, bx + i, by + j);
            c /= 9;
            flatten(bx - 3, by - 3, bx + 3, by + 3, c, 5);
            Hut *hu = &TR.hut[TR.nhut++];
            hu->x = bx * CELL;
            hu->y = by * CELL;
            hu->h = c;
        }
        spacing *= 0.85f;
        from_base *= 0.85f;
    }
}

/* ---- 5. colour and light ---------------------------------------------- */

/* Value noise that wraps with the world: random values on a grid of
   `period` cells, smoothly interpolated. */
static float vnoise(int x, int y, int period, uint32_t salt)
{
    int gx = x / period, gy = y / period, n = TN / period;
    float tx = (float)(x % period) / period, ty = (float)(y % period) / period;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
#define V(i, j) ((float)(hash3((uint32_t)((i) % n), (uint32_t)((j) % n), salt) >> 8) * (1.0f / 16777216.0f))
    float a = V(gx, gy), b = V(gx + 1, gy), c = V(gx, gy + 1), d = V(gx + 1, gy + 1);
#undef V
    return lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty);
}

/* The slope from a 3 x 3 neighbourhood (Sobel): smoother than the
   difference of two cells, so light and rock follow the shape of the
   hill rather than every bump in it. */
static void slope_at(const float *h, int x, int y, float *gx, float *gy)
{
    *gx = ((AT(h, x + 1, y - 1) + 2 * AT(h, x + 1, y) + AT(h, x + 1, y + 1)) -
           (AT(h, x - 1, y - 1) + 2 * AT(h, x - 1, y) + AT(h, x - 1, y + 1))) * (1.0f / (8 * CELL));
    *gy = ((AT(h, x - 1, y + 1) + 2 * AT(h, x, y + 1) + AT(h, x + 1, y + 1)) -
           (AT(h, x - 1, y - 1) + 2 * AT(h, x, y - 1) + AT(h, x + 1, y - 1))) * (1.0f / (8 * CELL));
}

/* The sun stands in the west at elevation e, so its light travels toward
   +x. Walk each row eastward twice round (the world wraps) carrying the
   height of the shadow-casting line: it sinks by tan(e) per metre and is
   lifted by any ground that rises above it. Ground below the line is in
   shadow. One pass per row instead of a ray per cell. */
static void sweep_shadows(void)
{
    float drop = tanx(TR.sun_e) * CELL;
    TR.shadowed = 0;
    for (int y = 0; y < TN; y++) {
        float line = -1e9f;
        for (int pass = 0; pass < 2; pass++)
            for (int x = 0; x < TN; x++) {
                float g = maxf(AT(th, x, y), TR.sea);
                line -= drop;
                if (g >= line) {
                    line = g;
                    if (pass) AT(shadow, x, y) = 0;
                } else if (pass) {
                    /* a soft edge over the first few metres of shadow */
                    AT(shadow, x, y) = clampf((line - g) / 2.5f, 0, 1);
                    if (line - g > 1.25f) TR.shadowed++;
                }
            }
    }
}

static uint32_t ground_colour(int x, int y, float h, float slope)
{
    float sea = TR.sea;
    if (h < sea) {
        float d = clampf((sea - h) / 30, 0, 1);
        return mixc(hexc(0x4aa3b0), hexc(0x123c66), d);
    }
    uint32_t c;
    float t = (h - sea) / maxf(TR.peak - sea, 1);
    float n1 = vnoise(x, y, 32, TR.seed), n2 = vnoise(x, y, 8, TR.seed + 1);
    float wood = n1 * 0.75f + n2 * 0.25f;
    c = mixc(hexc(0x6a9a40), hexc(0x9aa364), clampf(t * 1.6f, 0, 1));
    if (h < sea + 2.2f && slope < 0.6f) c = hexc(0xcdbd8c);
    else {
        float treeline = 0.52f - slope * 0.1f;
        if (wood > 0.5f && t < treeline && slope < 0.95f)
            c = mixc(hexc(0x2f5e2c), hexc(0x24482a), clampf((wood - 0.5f) * 3, 0, 1));
        float rock = smoothstep(0.55f, 0.95f, slope) + smoothstep(0.6f, 0.85f, t) * 0.6f;
        c = mixc(c, mixc(hexc(0x7f776c), hexc(0x9a9188), n2), clampf(rock, 0, 1));
        float snow = smoothstep(TR.snow - 25, TR.snow + 15, h + n2 * 30) * (1 - smoothstep(0.8f, 1.2f, slope));
        c = mixc(c, hexc(0xf0f3f7), snow);
    }
    /* each cell a little lighter or darker: texture for free */
    float j = ((int)(hash3((uint32_t)x, (uint32_t)y, TR.seed + 7) >> 24) - 128) * (0.07f / 128);
    return rgb((int)(R_(c) * (1 + j)), (int)(G_(c) * (1 + j)), (int)(B_(c) * (1 + j)));
}

static void paint(void)
{
    float ce = cosx(TR.sun_e), se = sinx(TR.sun_e);
    int rx0 = (int)(TR.rx / CELL), ry0 = (int)(TR.ry / CELL);
    for (int y = 0; y < TN; y++)
        for (int x = 0; x < TN; x++) {
            float h = AT(th, x, y), gx, gy;
            slope_at(th, x, y, &gx, &gy);
            float slope = sqrtx(gx * gx + gy * gy);
            uint32_t c = ground_colour(x, y, h, slope);
            /* the airstrip: tarmac with a dashed centre line and bars at the ends */
            int ix = (x - rx0) & TMASK, iy = y - ry0;
            if (ix < RWY_CELLS && iy >= -2 && iy <= 2) {
                c = hexc(0x45474c);
                if (iy == 0 && (ix % 6) < 3 && ix > 3 && ix < RWY_CELLS - 4) c = hexc(0xe8e8e0);
                if ((ix < 2 || ix >= RWY_CELLS - 2) && iy != 0) c = hexc(0xe8e8e0);
            }
            for (int k = 0; k < TR.nhut; k++) {
                int hx = (int)(TR.hut[k].x / CELL), hy = (int)(TR.hut[k].y / CELL);
                int dx = ((x - hx + TN / 2) & TMASK) - TN / 2, dy = ((y - hy + TN / 2) & TMASK) - TN / 2;
                if (dx * dx + dy * dy <= 5) c = hexc(0x8d7756);
            }
            /* light: ambient from the sky, plus the sun where it reaches */
            float g = h < TR.sea ? 0 : 1;
            float nx = -gx * g, ny = -gy * g, inv = 1 / sqrtx(nx * nx + ny * ny + 1);
            float lam = maxf(0, (-nx * ce + se) * inv);    /* n . (-cos e, 0, sin e) */
            float sun = lam * (1 - 0.85f * AT(shadow, x, y));
            float k = 0.45f + 0.68f * sun;
            /* shade is a little blue, sunlight a little warm */
            int r = (int)(R_(c) * (k * 1.04f - 0.03f)), gg = (int)(G_(c) * k), b = (int)(B_(c) * (k * 0.93f + 0.09f));
            mc[y * TN + x] = rgb(r, gg, b);
            mh[y * TN + x] = maxf(h, TR.sea);
        }
}

static void build_mips(void)
{
    for (int L = 1; L < MIPS; L++) {
        int s = TN >> L, ps = s * 2;
        const float *ph = mh + mip_off[L - 1];
        const uint32_t *pc = mc + mip_off[L - 1];
        float *dh = mh + mip_off[L];
        uint32_t *dc = mc + mip_off[L];
        for (int y = 0; y < s; y++)
            for (int x = 0; x < s; x++) {
                int i = 2 * y * ps + 2 * x;
                uint32_t a = pc[i], b = pc[i + 1], c = pc[i + ps], d = pc[i + ps + 1];
                /* the highest of the four: a far ridge should not sink */
                float h = maxf(maxf(ph[i], ph[i + 1]), maxf(ph[i + ps], ph[i + ps + 1]));
                float avg = (ph[i] + ph[i + 1] + ph[i + ps] + ph[i + ps + 1]) * 0.25f;
                dh[y * s + x] = (h + avg) * 0.5f;
                dc[y * s + x] = rgb((R_(a) + R_(b) + R_(c) + R_(d)) >> 2, (G_(a) + G_(b) + G_(c) + G_(d)) >> 2,
                                    (B_(a) + B_(b) + B_(c) + B_(d)) >> 2);
            }
    }
}

/* Wind blowing up a slope must rise with it: the vertical air speed is
   the wind times the slope along it. On the lee side it sinks. Taken
   from a smoothed copy of the heights, 16 m cells. */
void build_lift(void)
{
    const float *h = mh + mip_off[2];
    int s = TN >> 2;
    float cs = CELL * 4;
    for (int y = 0; y < s; y++)
        for (int x = 0; x < s; x++) {
#define H2(i, j) h[(((j) + s) % s) * s + (((i) + s) % s)]
            float gx = (H2(x + 1, y) - H2(x - 1, y) + 0.5f * (H2(x + 1, y + 1) - H2(x - 1, y + 1) + H2(x + 1, y - 1) - H2(x - 1, y - 1))) / (2 * cs * 2);
            float gy = (H2(x, y + 1) - H2(x, y - 1) + 0.5f * (H2(x + 1, y + 1) - H2(x + 1, y - 1) + H2(x - 1, y + 1) - H2(x - 1, y - 1))) / (2 * cs * 2);
#undef H2
            lift_map[y * s + x] = clampf((TR.wind_x * gx + TR.wind_y * gy) * 0.8f, -4, 4);
        }
}

/* ---- the whole thing -------------------------------------------------- */

void terrain_build(uint32_t seed)
{
    Rng r = rng_seed(seed);
    TR.seed = seed;
    TR.rough = 0.48f + rng_unit(&r) * 0.08f;
    TR.sun_e = 0.30f + rng_unit(&r) * 0.16f;
    float wa = rng_unit(&r) * TAU;
    TR.wind = 4 + rng_unit(&r) * 5;
    TR.wind_x = cosx(wa) * TR.wind;
    TR.wind_y = sinx(wa) * TR.wind;

    diamond_square(th, seed, DS_LEVELS, TR.rough);
    normalise_and_shape(th, 1);
    TR.erosion_passes = 50;
    TR.eroded = erode(th, TR.erosion_passes);

    TR.sea = percentile(th, 0.13f);
    TR.snow = percentile(th, 0.90f);
    TR.peak = percentile(th, 1.0f);
    place_runway(&r);
    place_huts(&r);
    float pk = 0;
    for (int i = 0; i < TN * TN; i++) pk = maxf(pk, th[i]);
    TR.peak = pk;

    sweep_shadows();
    paint();
    build_mips();
    build_lift();
}

/* ---- pictures of the stages ------------------------------------------- */

static void gray_preview(const float *h, int sea_blue)
{
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < TN * TN; i += 3) { lo = minf(lo, h[i]); hi = maxf(hi, h[i]); }
    float k = 255 / maxf(hi - lo, 1e-6f);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float v = AT(h, x * 4, y * 4);
            int g = (int)((v - lo) * k);
            preview[y * 128 + x] = sea_blue && v < TR.sea ? rgb(30, 70 + g / 3, 120 + g / 3) : rgb(g, g, g);
        }
}

static void shaded_preview(const float *h)
{
    float ce = cosx(TR.sun_e), se = sinx(TR.sun_e);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float gx, gy, v = AT(h, x * 4, y * 4);
            slope_at(h, x * 4, y * 4, &gx, &gy);
            float inv = 1 / sqrtx(gx * gx + gy * gy + 1);
            float lam = maxf(0, (gx * ce + se) * inv);
            int g = (int)(60 + 190 * lam);
            preview[y * 128 + x] = v < TR.sea ? rgb(40, 80, 130) : rgb(g, g, g - 6);
        }
}

void terrain_stage(int k)
{
    if (k < 0) k = 0;
    if (k >= NSTAGE) k = NSTAGE - 1;
    if (k <= DS_LEVELS) {
        int sp = diamond_square(scratch, TR.seed, k, TR.rough);
        fill_between(scratch, sp);
        gray_preview(scratch, 0);
    } else if (k == DS_LEVELS + 1) {
        diamond_square(scratch, TR.seed, DS_LEVELS, TR.rough);
        normalise_and_shape(scratch, 1);
        shaded_preview(scratch);
    } else if (k == DS_LEVELS + 2) {
        shaded_preview(th);
    } else {
        const uint32_t *c = mc + mip_off[2];
        for (int i = 0; i < 128 * 128; i++) preview[i] = c[i];
    }
}

/* ---- reading it back -------------------------------------------------- */

static inline float bil(const float *h, float x, float y)
{
    float fx = x * (1 / CELL), fy = y * (1 / CELL);
    int ix = ifloor(fx), iy = ifloor(fy);
    float tx = fx - ix, ty = fy - iy;
    float a = AT(h, ix, iy), b = AT(h, ix + 1, iy), c = AT(h, ix, iy + 1), d = AT(h, ix + 1, iy + 1);
    return lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty);
}

float terrain_h(float x, float y) { return bil(mh, x, y); }
float terrain_ground(float x, float y) { return bil(th, x, y); }
int terrain_water(float x, float y) { return bil(th, x, y) < TR.sea - 0.2f; }

void terrain_grad(float x, float y, float *gx, float *gy)
{
    *gx = (bil(mh, x + 2, y) - bil(mh, x - 2, y)) * 0.25f;
    *gy = (bil(mh, x, y + 2) - bil(mh, x, y - 2)) * 0.25f;
}

float terrain_slope(float x, float y)
{
    float gx, gy;
    terrain_grad(x, y, &gx, &gy);
    return sqrtx(gx * gx + gy * gy);
}

float terrain_lift(float x, float y, float agl)
{
    float fx = x * (1 / (CELL * 4)), fy = y * (1 / (CELL * 4));
    int ix = ifloor(fx), iy = ifloor(fy);
    float tx = fx - ix, ty = fy - iy;
#define L_(i, j) lift_map[((j) & (LIFT_N - 1)) * LIFT_N + ((i) & (LIFT_N - 1))]
    float w = lerpf(lerpf(L_(ix, iy), L_(ix + 1, iy), tx), lerpf(L_(ix, iy + 1), L_(ix + 1, iy + 1), tx), ty);
#undef L_
    /* strongest close to the slope, fading with height above it */
    float f = 1 / (1 + agl * (1.0f / 120));
    return w * f * f;
}

int on_runway(float x, float y)
{
    float dx = wrapd(x - TR.rx), dy = wrapd(y - TR.ry);
    return dx >= -2 && dx <= (RWY_CELLS - 1) * CELL + 2 && absf(dy) <= RWY_HALF;
}
