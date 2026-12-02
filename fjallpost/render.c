/*
 * render.c - drawing the world.
 *
 * The landscape is a height field, so it can be drawn without polygons.
 * March outward from the camera in steps of depth z. At each depth, the
 * 480 sample points across the view lie on a line; read the height and
 * colour under each, project the height to a screen row, and fill that
 * column from the row down to where the column was filled before. A
 * per-column `ybuf` remembers how high each column is already covered,
 * so nearer ground hides farther ground, and a column that reaches the
 * top of the screen is finished. Then the sky fills what is left.
 *
 * Steps grow with distance and far samples are read from smaller,
 * averaged copies of the map (mipmaps), so each sample covers about a
 * pixel's worth of ground and distant hills do not shimmer.
 *
 * Pitch moves the horizon up and down and roll tilts it, column by
 * column, as in the games that drew this way. Vertical lines stay
 * vertical: a shear, not a true rotation, and cheap.
 */
#include "render.h"
#include "terrain.h"
#include "game.h"
#include "mathx.h"
#include "rng.h"

View V = { .mode = 0, .limit = -1 };
uint32_t fb[FB_H][FB_W];
float zb[FB_H][FB_W];
static int ybuf[FB_W];

static float cx, cy, cz, fx, fy, rx, ry, hor0, hs;

static inline uint32_t rgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xFF000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r;
}
static inline uint32_t hexc(uint32_t h) { return rgb(h >> 16 & 255, h >> 8 & 255, h & 255); }
#define R_(c) ((int)((c) & 255))
#define G_(c) ((int)((c) >> 8 & 255))
#define B_(c) ((int)((c) >> 16 & 255))
static inline uint32_t mix(uint32_t a, uint32_t b, int t)
{
    return rgb(R_(a) + ((R_(b) - R_(a)) * t >> 8), G_(a) + ((G_(b) - G_(a)) * t >> 8), B_(a) + ((B_(b) - B_(a)) * t >> 8));
}
static inline uint32_t shade(uint32_t c, float k) { return rgb((int)(R_(c) * k), (int)(G_(c) * k), (int)(B_(c) * k)); }

#define HAZE   0xe3cdb0
#define ZENITH 0x3b69ab
static uint32_t sky[512];

static void sky_table(void)
{
    uint32_t h = hexc(HAZE), z = hexc(ZENITH);
    for (int i = 0; i < 512; i++) {
        float t = (i - 64) / 300.0f;
        t = clampf(t, 0, 1);
        t = 1 - (1 - t) * (1 - t);
        sky[i] = mix(h, z, (int)(t * 256));
    }
}

static inline int fogk(float z) { return (int)(smoothstep(FOG0, FAR, z) * 235); }

/* ---- the landscape ---------------------------------------------------- */

static inline float h_bil(float x, float y)
{
    float gx = x * (1 / CELL), gy = y * (1 / CELL);
    int ix = ifloor(gx), iy = ifloor(gy);
    float tx = gx - ix, ty = gy - iy;
    int x0 = ix & TMASK, x1 = (ix + 1) & TMASK, y0 = (iy & TMASK) * TN, y1 = ((iy + 1) & TMASK) * TN;
    float a = mh[y0 + x0], b = mh[y0 + x1], c = mh[y1 + x0], d = mh[y1 + x1];
    return a + (b - a) * tx + (c - a + (a - b - c + d) * tx) * ty;
}

static inline uint32_t c_bil(float x, float y)
{
    float gx = x * (1 / CELL), gy = y * (1 / CELL);
    int ix = ifloor(gx), iy = ifloor(gy);
    int tx = (int)((gx - ix) * 256), ty = (int)((gy - iy) * 256);
    int x0 = ix & TMASK, x1 = (ix + 1) & TMASK, y0 = (iy & TMASK) * TN, y1 = ((iy + 1) & TMASK) * TN;
    return mix(mix(mc[y0 + x0], mc[y0 + x1], tx), mix(mc[y1 + x0], mc[y1 + x1], tx), ty);
}

static const uint32_t level_tint[MIPS] = { 0xff4040, 0xffb040, 0xf0f040, 0x50e060, 0x40b0ff, 0xc060ff };

void render_terrain(const Cam *c)
{
    static int built;
    if (!built) { sky_table(); built = 1; }
    cx = c->x; cy = c->y; cz = c->z;
    fx = cosx(c->yaw); fy = sinx(c->yaw);
    rx = fy; ry = -fx;                      /* right of the heading */
    hor0 = FB_H * 0.5f + FOCAL * tanx(clampf(c->pitch, -1.2f, 1.2f));
    hs = -tanx(clampf(c->roll, -1.2f, 1.2f));
    V.hor0 = hor0;
    V.hslope = hs;
    V.steps = V.samples = V.full_cols = V.terrain_px = V.sky_px = 0;
    for (int i = 0; i < MIPS; i++) V.level_px[i] = 0;
    for (int i = 0; i < FB_W; i++) ybuf[i] = FB_H;

    uint32_t haze = hexc(HAZE);
    const float invF = 1 / FOCAL;
    float z = NEAR;
    while (z < FAR && V.full_cols < FB_W) {
        if (V.limit >= 0 && V.steps >= V.limit) break;
        float dz = 0.12f + z * 0.0105f;
        /* the ground one sample covers: the step, or a pixel's width */
        float foot = maxf(dz, z * invF) * 0.6f;
        int L = 0;
        while (L < MIPS - 1 && CELL * (float)(1 << L) < foot) L++;
        int fk = fogk(z);
        float sc = FOCAL / z;
        /* the row of sample points at this depth, left to right */
        float px = cx + z * (fx - rx * (FB_W * 0.5f) * invF), py = cy + z * (fy - ry * (FB_W * 0.5f) * invF);
        float ddx = z * rx * invF, ddy = z * ry * invF;
        float yrow = hor0 - (FB_W * 0.5f) * hs + cz * sc;  /* screen row of height 0, column 0 */
        int size = TN >> L, mask = size - 1;
        const float *hl = mh + mip_off[L];
        const uint32_t *cl = mc + mip_off[L];
        float inv = 1 / (CELL * (float)(1 << L));
        int near_c = z < 70;
        for (int i = 0; i < FB_W; i++, px += ddx, py += ddy, yrow += hs) {
            int top = ybuf[i];
            if (top <= 0) continue;
            float h;
            int ix = 0, iy = 0;
            if (L == 0) h = h_bil(px, py);
            else {
                ix = ifloor(px * inv) & mask;
                iy = ifloor(py * inv) & mask;
                h = hl[iy * size + ix];
            }
            V.samples++;
            float yf = yrow - h * sc;
            if (yf >= (float)top) continue;
            int y = yf <= 0 ? 0 : (int)yf;
            uint32_t col;
            if (L == 0) col = near_c ? c_bil(px, py) : mc[(ifloor(py * (1 / CELL)) & TMASK) * TN + (ifloor(px * (1 / CELL)) & TMASK)];
            else col = cl[iy * size + ix];
            switch (V.mode) {
            case VIEW_MIPS: col = mix(col, hexc(level_tint[L]), 150); break;
            case VIEW_DEPTH: { int g = 255 - (int)(z * (255 / FAR)); col = rgb(g, g, g); fk = 0; } break;
            case VIEW_LIFT: {
                float w = terrain_lift(px, py, 0);
                int k = (int)(clampf(absf(w) / 4, 0, 1) * 200);
                col = mix(shade(col, 0.6f), w > 0 ? hexc(0x50ff70) : hexc(0xff4a3a), k);
            } break;
            }
            if (fk) col = mix(col, haze, fk);
            for (int r = y; r < top; r++) { fb[r][i] = col; zb[r][i] = z; }
            V.terrain_px += top - y;
            V.level_px[L] += top - y;
            ybuf[i] = y;
            if (y == 0) V.full_cols++;
        }
        z += dz;
        V.steps++;
    }

    /* the sky above whatever is left of each column */
    for (int i = 0; i < FB_W; i++) {
        float hor = hor0 + (i - FB_W * 0.5f) * hs;
        for (int r = 0; r < ybuf[i]; r++) {
            int k = (int)(hor - r) + 64;
            fb[r][i] = sky[k < 0 ? 0 : k > 511 ? 511 : k];
            zb[r][i] = ZSKY;
        }
        V.sky_px += ybuf[i];
    }
}

/* ---- things in the world ---------------------------------------------- */

/* World point to screen, with the same shear as the landscape. */
static int project(float x, float y, float z, float *sx, float *sy, float *zc)
{
    float dx = wrapd(x - cx), dy = wrapd(y - cy);
    float zz = dx * fx + dy * fy;
    if (zz < NEAR) return 0;
    float xx = dx * rx + dy * ry;
    *sx = FB_W * 0.5f + xx * FOCAL / zz;
    *sy = hor0 + (*sx - FB_W * 0.5f) * hs - (z - cz) * FOCAL / zz;
    *zc = zz;
    return 1;
}

static void rect_z(float x0, float y0, float x1, float y1, uint32_t c, float z)
{
    int ix0 = ifloor(x0), ix1 = ifloor(x1), iy0 = ifloor(y0), iy1 = ifloor(y1);
    if (ix1 <= ix0) ix1 = ix0 + 1;
    if (iy1 <= iy0) iy1 = iy0 + 1;
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > FB_W) ix1 = FB_W;
    if (iy1 > FB_H) iy1 = FB_H;
    for (int y = iy0; y < iy1; y++)
        for (int x = ix0; x < ix1; x++)
            if (zb[y][x] > z) { fb[y][x] = c; zb[y][x] = z; }
}

/* A soft round blob, blended, hidden by anything nearer. */
static void puff_z(float cxs, float cys, float r, uint32_t c, int alpha, float z, int add)
{
    if (r < 0.4f) r = 0.4f;
    int y0 = ifloor(cys - r), y1 = ifloor(cys + r) + 1, x0 = ifloor(cxs - r), x1 = ifloor(cxs + r) + 1;
    if (y0 < 0) y0 = 0;
    if (x0 < 0) x0 = 0;
    if (y1 > FB_H) y1 = FB_H;
    if (x1 > FB_W) x1 = FB_W;
    float ir = 1 / r;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            if (zb[y][x] <= z) continue;
            float dx = (x + 0.5f - cxs) * ir, dy = (y + 0.5f - cys) * ir;
            float q = 1 - (dx * dx + dy * dy);
            if (q <= 0) continue;
            int a = (int)(q * alpha);
            uint32_t p = fb[y][x];
            fb[y][x] = add ? rgb(R_(p) + (R_(c) * a >> 8), G_(p) + (G_(c) * a >> 8), B_(p) + (B_(c) * a >> 8)) : mix(p, c, a);
        }
    V.puffs++;
}

static void line_z(float x0, float y0, float x1, float y1, uint32_t c, float z)
{
    float dx = x1 - x0, dy = y1 - y0;
    int n = (int)(maxf(absf(dx), absf(dy))) + 1;
    if (n > 2000) return;
    for (int k = 0; k <= n; k++) {
        int x = (int)(x0 + dx * k / n), y = (int)(y0 + dy * k / n);
        if ((unsigned)x < FB_W && (unsigned)y < FB_H && zb[y][x] > z) fb[y][x] = c;
    }
}

/* A flat-coloured triangle, depth-tested at one depth for the whole. */
static void tri_z(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c, float z)
{
    float t;
    if (y1 < y0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y2 < y0) { t = x0; x0 = x2; x2 = t; t = y0; y0 = y2; y2 = t; }
    if (y2 < y1) { t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    if (y2 - y0 < 1e-4f) return;
    int ys = ifloor(y0 + 0.5f), ye = ifloor(y2 + 0.5f);
    if (ys < 0) ys = 0;
    if (ye > FB_H) ye = FB_H;
    for (int y = ys; y < ye; y++) {
        float fyy = y + 0.5f;
        float xa = x0 + (x2 - x0) * (fyy - y0) / (y2 - y0), xb;
        if (fyy < y1) xb = y1 - y0 > 1e-4f ? x0 + (x1 - x0) * (fyy - y0) / (y1 - y0) : x1;
        else xb = y2 - y1 > 1e-4f ? x1 + (x2 - x1) * (fyy - y1) / (y2 - y1) : x1;
        if (xa > xb) { t = xa; xa = xb; xb = t; }
        int xs = ifloor(xa + 0.5f), xe = ifloor(xb + 0.5f);
        if (xs < 0) xs = 0;
        if (xe > FB_W) xe = FB_W;
        for (int x = xs; x < xe; x++)
            if (zb[y][x] > z) { fb[y][x] = c; zb[y][x] = z; }
    }
}

/* ---- the aeroplane: four boxes, lit by the sun ------------------------ */

typedef struct { float f, r, u, hf, hr, hu; uint32_t col; } Box;
static const Box plane_boxes[] = {
    { 0.0f, 0, 0.0f, 3.3f, 0.55f, 0.62f, 0xc8372d },     /* fuselage */
    { 3.55f, 0, 0.0f, 0.35f, 0.5f, 0.52f, 0x2b2b30 },    /* engine */
    { 0.7f, 0, 0.55f, 0.85f, 5.6f, 0.09f, 0xf2c230 },    /* wing */
    { -3.0f, 0, 0.25f, 0.45f, 1.9f, 0.06f, 0xf2c230 },   /* tailplane */
    { -3.1f, 0, 0.95f, 0.5f, 0.07f, 0.8f, 0xc8372d },    /* fin */
    { 1.1f, 1.1f, -0.95f, 0.28f, 0.12f, 0.3f, 0x202024 },/* wheels */
    { 1.1f, -1.1f, -0.95f, 0.28f, 0.12f, 0.3f, 0x202024 },
};
#define NBOX ((int)(sizeof plane_boxes / sizeof plane_boxes[0]))
typedef struct { float x[3], y[3], z; uint32_t c; } Tri;

static int cmp_far(const Tri *a, const Tri *b) { return a->z < b->z; }

static void draw_plane(const Plane *p)
{
    float pit = p->gam + (p->ground ? 0.05f : 0.0f);
    float cp = cosx(pit), sp = sinx(pit), cs = cosx(p->psi), sn = sinx(p->psi);
    float F[3] = { cp * cs, cp * sn, sp };
    float R0[3] = { sn, -cs, 0 };
    float U0[3] = { R0[1] * F[2] - R0[2] * F[1], R0[2] * F[0] - R0[0] * F[2], R0[0] * F[1] - R0[1] * F[0] };
    float cr = cosx(p->phi), sr = sinx(p->phi);
    float R[3], U[3];
    for (int k = 0; k < 3; k++) {
        R[k] = R0[k] * cr - U0[k] * sr;
        U[k] = U0[k] * cr + R0[k] * sr;
    }
    float ce = cosx(TR.sun_e), se = sinx(TR.sun_e);
    float L[3] = { -ce, 0, se };
    static Tri tris[NBOX * 12];
    int nt = 0;
    for (int b = 0; b < NBOX; b++) {
        const Box *bx = &plane_boxes[b];
        float sx[8], sy[8], szz[8];
        int ok = 1;
        for (int v = 0; v < 8; v++) {
            float a = bx->f + (v & 1 ? bx->hf : -bx->hf);
            float bb = bx->r + (v & 2 ? bx->hr : -bx->hr);
            float c = bx->u + (v & 4 ? bx->hu : -bx->hu);
            float wx = p->x + F[0] * a + R[0] * bb + U[0] * c;
            float wy = p->y + F[1] * a + R[1] * bb + U[1] * c;
            float wz = p->z + F[2] * a + R[2] * bb + U[2] * c;
            if (!project(wx, wy, wz, &sx[v], &sy[v], &szz[v])) ok = 0;
        }
        if (!ok) continue;
        /* six faces: the axis, the side, and the four corners in order */
        static const int face[6][4] = {
            { 1, 3, 7, 5 }, { 0, 4, 6, 2 },   /* front, back (f) */
            { 2, 6, 7, 3 }, { 0, 1, 5, 4 },   /* right, left (r) */
            { 4, 5, 7, 6 }, { 0, 2, 3, 1 },   /* top, bottom (u) */
        };
        for (int f = 0; f < 6; f++) {
            const float *ax = f < 2 ? F : f < 4 ? R : U;
            float sg = (f & 1) ? -1.0f : 1.0f;
            float lam = sg * (ax[0] * L[0] + ax[1] * L[1] + ax[2] * L[2]);
            float k = 0.5f + 0.6f * maxf(0, lam);
            uint32_t col = shade(hexc(bx->col), k);
            const int *q = face[f];
            float z = (szz[q[0]] + szz[q[1]] + szz[q[2]] + szz[q[3]]) * 0.25f;
            Tri *t1 = &tris[nt++], *t2 = &tris[nt++];
            t1->x[0] = sx[q[0]]; t1->y[0] = sy[q[0]];
            t1->x[1] = sx[q[1]]; t1->y[1] = sy[q[1]];
            t1->x[2] = sx[q[2]]; t1->y[2] = sy[q[2]];
            t2->x[0] = sx[q[0]]; t2->y[0] = sy[q[0]];
            t2->x[1] = sx[q[2]]; t2->y[1] = sy[q[2]];
            t2->x[2] = sx[q[3]]; t2->y[2] = sy[q[3]];
            t1->z = t2->z = z;
            t1->c = t2->c = col;
        }
    }
    /* far faces first; the near ones paint over them */
    for (int i = 1; i < nt; i++) {
        Tri t = tris[i];
        int j = i - 1;
        while (j >= 0 && cmp_far(&tris[j], &t)) { tris[j + 1] = tris[j]; j--; }
        tris[j + 1] = t;
    }
    for (int i = 0; i < nt; i++) {
        /* the depth test against the landscape, not against the plane itself */
        tri_z(tris[i].x[0], tris[i].y[0], tris[i].x[1], tris[i].y[1], tris[i].x[2], tris[i].y[2], tris[i].c, tris[i].z - 8);
        V.tris++;
    }
    /* the propeller, a blur */
    float px, py, pz;
    if (p->thr > 0.02f && p->fuel > 0 && !p->crashed &&
        project(p->x + F[0] * 3.95f, p->y + F[1] * 3.95f, p->z + F[2] * 3.95f, &px, &py, &pz))
        puff_z(px, py, 1.25f * FOCAL / pz, hexc(0x303034), 90, pz - 8, 0);
}

static void draw_shadow(const Plane *p)
{
    float ce = cosx(TR.sun_e), te = tanx(TR.sun_e);
    float x = p->x, y = p->y;
    for (int k = 0; k < 3; k++) {
        float d = (p->z - terrain_h(x, y)) / te;   /* along the light, away from the sun */
        x = wrapw(p->x + d);
        y = p->y;
    }
    (void)ce;
    float gz = terrain_h(x, y);
    if (p->z - gz > 220) return;
    float sx, sy, z;
    if (!project(x, y, gz + 0.2f, &sx, &sy, &z)) return;
    float s = FOCAL / z;
    float rxs = 5.2f * s, rys = maxf(1, 1.8f * s * clampf((cz - gz) / maxf(z, 1), 0.15f, 1));
    int y0 = ifloor(sy - rys), y1 = ifloor(sy + rys) + 1, x0 = ifloor(sx - rxs), x1 = ifloor(sx + rxs) + 1;
    for (int yy = y0 < 0 ? 0 : y0; yy < y1 && yy < FB_H; yy++)
        for (int xx = x0 < 0 ? 0 : x0; xx < x1 && xx < FB_W; xx++) {
            float dx = (xx + 0.5f - sx) / rxs, dy = (yy + 0.5f - sy) / rys;
            /* a wing and a fuselage: a cross, roughly */
            int in = (absf(dy) < 0.35f && absf(dx) < 1) || (absf(dx) < 0.13f && absf(dy) < 1.4f);
            if (!in || zb[yy][xx] < z - 6) continue;
            fb[yy][xx] = mix(fb[yy][xx], 0xFF000000u, 105);
        }
}

/* ---- huts, home, smoke ------------------------------------------------ */

static float now_s(void) { return (G.tick + G.alpha) * (1.0f / HZ_SIM); }

static void draw_hut(int i)
{
    const Hut *h = &TR.hut[i];
    float sx, sy, z;
    if (!project(h->x, h->y, h->h, &sx, &sy, &z)) return;
    float s = FOCAL / z;
    int fk = fogk(z);
    uint32_t haze = hexc(HAZE);
    uint32_t wall = mix(hexc(0x8e3b2a), haze, fk), roof = mix(hexc(0x3b2e2a), haze, fk);
    uint32_t pole = mix(hexc(0xdddddd), haze, fk), flag = mix(hexc(G.done[i] ? 0x4fe070 : 0xff7a1a), haze, fk / 2);
    rect_z(sx - 3 * s, sy - 3 * s, sx + 3 * s, sy, wall, z);
    rect_z(sx - 0.6f * s, sy - 2.1f * s, sx + 0.6f * s, sy, mix(hexc(0x2a1c16), haze, fk), z - 0.01f);
    rect_z(sx + 1.4f * s, sy - 2.2f * s, sx + 2.3f * s, sy - 1.3f * s, mix(hexc(0xffe7a0), haze, fk), z - 0.01f);
    for (float t = 0; t < 1; t += 1 / maxf(2.5f * s, 1)) {
        float w = (3.7f - 3.7f * t) * s, yy = sy - 3 * s - t * 2.6f * s;
        rect_z(sx - w, yy - 1, sx + w, yy + 0.5f, roof, z);
    }
    rect_z(sx + 4.5f * s - 0.12f * s, sy - 11 * s, sx + 4.5f * s + 0.12f * s, sy, pole, z);
    float wave = sinx(now_s() * 5 + i) * 0.3f * s;
    rect_z(sx + 4.5f * s, sy - 11 * s + wave, sx + 7.6f * s, sy - 9 * s + wave, flag, z);
    /* far away a hut is a pixel; keep a speck of its flag visible */
    if (s < 0.6f) rect_z(sx - 1, sy - 2, sx + 1, sy, flag, z);
}

static void hut_smoke(int i, float t)
{
    if (G.done[i]) return;
    const Hut *h = &TR.hut[i];
    for (int k = 0; k < 18; k++) {
        float ph = t * 0.05f + k / 18.0f;
        ph -= (float)(int)ph;
        float up = 3 + ph * 150;
        float x = h->x + 2 + TR.wind_x * ph * 12, y = h->y + TR.wind_y * ph * 12;
        float sx, sy, z;
        if (!project(x, y, h->h + up, &sx, &sy, &z)) continue;
        float r = (1.5f + ph * 10) * FOCAL / z;
        int a = (int)((1 - ph) * 150 * smoothstep(0, 0.06f, ph));
        uint32_t c = mix(hexc(0xff8a3a), hexc(0xd8d4cc), (int)(clampf(ph * 3, 0, 1) * 256));
        c = mix(c, hexc(HAZE), fogk(z) / 2);
        puff_z(sx, sy, maxf(r, 1.2f), c, a, z, 0);
    }
}

static void draw_home(void)
{
    float sx, sy, z;
    /* a hangar beside the strip */
    if (project(TR.rx + 30, TR.ry + 24, TR.rh, &sx, &sy, &z)) {
        float s = FOCAL / z;
        int fk = fogk(z);
        uint32_t haze = hexc(HAZE);
        uint32_t wall = mix(hexc(0x8a96a2), haze, fk), door = mix(hexc(0x2c3138), haze, fk);
        for (float t = 0; t < 1; t += 1 / maxf(3 * s, 1)) {
            float w = 9 * s * sqrtx(1 - t * t), yy = sy - 5 * s - t * 3 * s;
            rect_z(sx - w, yy - 1, sx + w, yy + 0.5f, wall, z);
        }
        rect_z(sx - 9 * s, sy - 5 * s, sx + 9 * s, sy, wall, z);
        rect_z(sx - 5.5f * s, sy - 5.2f * s, sx + 5.5f * s, sy, door, z - 0.01f);
    }
    /* a windsock at the west end, pointing downwind */
    float bx = TR.rx - 4, by = TR.ry + 14, bz = TR.rh;
    float s0x, s0y, s1x, s1y, z1;
    if (project(bx, by, bz, &sx, &sy, &z) && project(bx, by, bz + 6, &s0x, &s0y, &z1)) {
        float s = FOCAL / z;
        rect_z(sx - 0.1f * s, s0y, sx + 0.1f * s, sy, mix(hexc(0xdddddd), hexc(HAZE), fogk(z)), z);
        float k = TR.wind / 9;
        if (project(bx + TR.wind_x / TR.wind * 4 * k, by + TR.wind_y / TR.wind * 4 * k, bz + 6 - (1 - k) * 2.5f, &s1x, &s1y, &z1))
            for (int j = 0; j < 4; j++) {
                float a = j / 4.0f, b = (j + 1) / 4.0f;
                uint32_t c = j & 1 ? hexc(0xf4f4f4) : hexc(0xff6a1a);
                for (float w = -0.6f * s; w <= 0.6f * s; w += 0.5f)
                    line_z(s0x + (s1x - s0x) * a, s0y + (s1y - s0y) * a + w * (1 - a * 0.5f),
                           s0x + (s1x - s0x) * b, s0y + (s1y - s0y) * b + w * (1 - b * 0.5f), c, z - 0.02f);
            }
    }
}

static void draw_aim(void)
{
    if (!G.aim_ok || G.p.ground || G.parcels <= 0 || G.state != ST_FLY) return;
    int hit = G.aim_hut >= 0 && G.aim_d < HIT_R;
    uint32_t c = hit ? hexc(0x6dff8a) : hexc(0xffffff);
    float px = 0, py = 0, pz = 0;
    int pv = 0;
    for (int k = 0; k <= 32; k++) {
        float a = k * (TAU / 32);
        float x = G.aim_x + cosx(a) * HIT_R, y = G.aim_y + sinx(a) * HIT_R;
        float sx, sy, z;
        int v = project(x, y, terrain_h(x, y) + 0.4f, &sx, &sy, &z);
        if (v && pv) line_z(px, py, sx, sy, c, minf(z, pz) - 4);
        px = sx; py = sy; pz = z; pv = v;
    }
    float sx, sy, z;
    if (project(G.aim_x, G.aim_y, G.aim_z + 0.4f, &sx, &sy, &z)) {
        line_z(sx - 4, sy, sx + 4, sy, c, z - 4);
        line_z(sx, sy - 4, sx, sy + 4, c, z - 4);
    }
}

typedef struct { float sx, sy, r, z; uint32_t c; int a, add; } Blob;
#define NBLOB (NPART + NFLY)
static Blob blobs[NBLOB];

static void draw_particles(void)
{
    int nb = 0;
    for (int i = 0; i < G.npart; i++) {
        const Part *q = &G.part[i];
        float sx, sy, z;
        if (!project(q->x, q->y, q->z, &sx, &sy, &z)) continue;
        float age = 1 - q->life / q->max;
        Blob *b = &blobs[nb++];
        b->sx = sx; b->sy = sy; b->z = z;
        b->r = q->size * (1 + age * (q->kind == PK_SMOKE ? 3.0f : 1.5f)) * FOCAL / z;
        b->add = q->kind == PK_FIRE;
        float fade = 1 - age;
        switch (q->kind) {
        case PK_DUST: b->c = hexc(0xb59a70); b->a = (int)(fade * 150); break;
        case PK_SMOKE: b->c = hexc(0x46454a); b->a = (int)(fade * 170); break;
        case PK_FIRE: b->c = mix(hexc(0xffd070), hexc(0xff3a10), (int)(age * 256)); b->a = (int)(fade * 255); break;
        case PK_SPLASH: b->c = hexc(0xeaf6ff); b->a = (int)(fade * 200); break;
        default: b->c = hexc(0xf6f8fb); b->a = (int)(fade * 210); break;
        }
    }
    /* far to near, so nearer smoke lies over farther */
    for (int i = 1; i < nb; i++) {
        Blob t = blobs[i];
        int j = i - 1;
        while (j >= 0 && blobs[j].z < t.z) { blobs[j + 1] = blobs[j]; j--; }
        blobs[j + 1] = t;
    }
    for (int i = 0; i < nb; i++) puff_z(blobs[i].sx, blobs[i].sy, blobs[i].r, blobs[i].c, blobs[i].a, blobs[i].z, blobs[i].add);
}

static void draw_parcels(void)
{
    for (int i = 0; i < NFLY; i++) {
        const Parcel *q = &G.fly[i];
        if (!q->live) continue;
        float sx, sy, z;
        if (!project(q->x, q->y, q->z, &sx, &sy, &z)) continue;
        float s = maxf(0.45f * FOCAL / z, 1.2f);
        rect_z(sx - s, sy - s, sx + s, sy + s, hexc(0xc8762a), z);
        rect_z(sx - s, sy - 0.2f * s, sx + s, sy + 0.2f * s, hexc(0xf0e6c8), z - 0.01f);
    }
}

static void draw_sun(void)
{
    float ce = cosx(TR.sun_e), se = sinx(TR.sun_e);
    float dz = -ce * fx, dx = -ce * rx;   /* toward the sun, in the camera's terms */
    if (dz < 0.05f) return;
    float sx = FB_W * 0.5f + dx / dz * FOCAL;
    float sy = hor0 + (sx - FB_W * 0.5f) * hs - se / dz * FOCAL;
    float R = 70;
    int x0 = ifloor(sx - R), x1 = ifloor(sx + R), y0 = ifloor(sy - R), y1 = ifloor(sy + R);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < FB_H; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < FB_W; x++) {
            if (zb[y][x] < ZSKY) continue;
            float d = sqrtx((x - sx) * (x - sx) + (y - sy) * (y - sy));
            if (d > R) continue;
            uint32_t p = fb[y][x];
            if (d < 8.5f) { fb[y][x] = hexc(0xfff6dc); continue; }
            float k = (1 - d / R);
            k = k * k * 0.75f;
            fb[y][x] = rgb(R_(p) + (int)(255 * k), G_(p) + (int)(225 * k), B_(p) + (int)(170 * k));
        }
}

/* ---- the camera ------------------------------------------------------- */

void make_camera(Cam *c, const Plane *p, int cockpit)
{
    if (cockpit) {
        float cp = cosx(p->gam), sp = sinx(p->gam);
        c->x = wrapw(p->x + cosx(p->psi) * cp * 0.6f);
        c->y = wrapw(p->y + sinx(p->psi) * cp * 0.6f);
        c->z = p->z + 0.9f + sp * 0.6f;
        c->yaw = p->psi;
        float v = maxf(p->v, 10);
        c->pitch = p->gam + clampf(0.1f * p->n * (V_STALL / v) * (V_STALL / v), 0, 0.3f) - 0.06f;
        c->roll = p->phi;
        return;
    }
    float yaw = wrap_angle(G.camyawp + wrap_angle(G.camyaw - G.camyawp) * G.alpha);
    c->yaw = yaw;
    c->x = wrapw(p->x - cosx(yaw) * 15);
    c->y = wrapw(p->y - sinx(yaw) * 15);
    float want = p->z + 4.2f - sinx(p->gam) * 6;
    float floor_ = terrain_h(c->x, c->y) + 2.5f;
    c->z = maxf(want, floor_);
    /* look at a point just above the plane; a camera pushed up looks down more */
    c->pitch = atan2x(p->z + 1.6f - c->z, 15) * 0.9f;
    c->roll = 0.35f * p->phi;
}

void render_frame(void)
{
    Plane p;
    game_plane(&p);
    Cam c;
    make_camera(&c, &p, G.cockpit);
    V.tris = V.puffs = 0;
    render_terrain(&c);
    if (V.limit >= 0) return;
    draw_sun();
    draw_home();
    float t = now_s();
    for (int i = 0; i < TR.nhut; i++) draw_hut(i);
    draw_parcels();
    if (!G.cockpit) draw_shadow(&p);
    if (!G.cockpit) draw_plane(&p);
    draw_aim();
    for (int i = 0; i < TR.nhut; i++) hut_smoke(i, t);
    draw_particles();
}
