/*
 * road.c - the pseudo-3D road.
 *
 * No polygons and no matrices. The road ahead is a list of segment
 * boundaries; for each one we know how far ahead it is (z), how far the
 * road has bent sideways by then (x), and how high it is (y). Bending is
 * done by two running sums: the heading grows by each segment's curve,
 * and the sideways offset grows by the heading. Each boundary is then
 * projected with one division:
 *
 *     screen x = W/2 + x * F / z        screen y = horizon - y * F / z
 *
 * and the road between two boundaries is filled as horizontal rows: grass,
 * kerb, tarmac, kerb, grass, each row one call per colour.
 *
 * Hills hide what is behind them with a one-number depth buffer. The road
 * is drawn from the nearest segment outwards, and `maxy` remembers the
 * highest screen row covered so far. A farther segment can only show above
 * it; if its top edge is below maxy, it is behind the brow and skipped.
 * Then the roadside sprites and cars are drawn from the far end back
 * toward the camera, each clipped at the maxy that held where it stands.
 */
#include "road.h"
#include "raster.h"
#include "track.h"
#include "race.h"
#include "sprites.h"
#include "mathx.h"
#include "rng.h"

View V = { 0, -1, 0, 0, 0, 0, 0 };

#define HZ       100       /* the horizon row */
#define FOCAL    250.0f    /* pixels per unit of x/z: about 88 degrees across */
#define CAM_H    2.3f
#define CAM_BACK 5.8f
#define DRAW     300       /* segments ahead: about 1.2 km */
#define NEAR     0.8f
#define FOG0     120.0f
#define FOG1     1150.0f
#define BGP      1571      /* background pixels in a full turn: 2 pi F */

typedef struct {
    uint32_t sky0, sky1, sun, mtn, hill, grass[2], rumble[2], road[2], lane, fog;
} Palette;

static const Palette PAL[3] = {
    { 0x2f6fc8, 0xa8d4f4, 0xfff4d0, 0x6c80a8, 0x4d8a48, { 0x44a040, 0x3b9539 }, { 0xf0f0f0, 0xc8302a },
      { 0x6e6e72, 0x68686c }, 0xf4f4f4, 0xb4d8f0 },
    { 0x24184a, 0xf0884a, 0xffd27a, 0x4a3460, 0x34463a, { 0x547c34, 0x4b722e }, { 0xe8dccc, 0xb02a22 },
      { 0x5c5660, 0x565058 }, 0xf0e4d0, 0xe0946a },
    { 0x6a9ccc, 0xece0c4, 0xffffff, 0x8a8c9c, 0x8a6a3a, { 0xb4903c, 0xa88534 }, { 0xf0f0f0, 0x2c5cb4 },
      { 0x727272, 0x6c6c6c }, 0xffffff, 0xece0c4 },
};

static struct {
    uint32_t sky0, sky1, sun, mtn, hill, grass[2], rumble[2], road[2], lane, fog, far;
} P;

static uint8_t mtn[BGP], hill[BGP];
static float sun_head, cloud_a[7], cloud_y[7], cloud_w[7];

void road_init(uint32_t seed)
{
    const Palette *p = &PAL[seed % 3];
    P.sky0 = hex(p->sky0); P.sky1 = hex(p->sky1); P.sun = hex(p->sun);
    P.mtn = hex(p->mtn); P.hill = hex(p->hill); P.lane = hex(p->lane); P.fog = hex(p->fog);
    for (int i = 0; i < 2; i++) {
        P.grass[i] = hex(p->grass[i]);
        P.rumble[i] = hex(p->rumble[i]);
        P.road[i] = hex(p->road[i]);
    }
    P.far = mix(P.grass[0], P.fog, 150);
    P.mtn = mix(P.mtn, P.fog, 70);
    Rng r = rng_seed(seed ^ 0xBEEF);
    /* ridges: |sin| with whole numbers of periods round the horizon */
    static const int K[5] = { 2, 5, 9, 17, 31 };
    float ph[5], ph2[5];
    for (int k = 0; k < 5; k++) { ph[k] = TAU * rng_unit(&r); ph2[k] = TAU * rng_unit(&r); }
    for (int x = 0; x < BGP; x++) {
        float u = (float)x / BGP, m = 0, h = 0;
        for (int k = 0; k < 5; k++) {
            m += absf(sinx(PI * K[k] * u + ph[k])) / (1 + k);
            h += absf(sinx(PI * K[k] * 2 * u + ph2[k])) / (1 + k * 1.5f);
        }
        mtn[x] = (uint8_t)clampf(8 + m * 22, 0, 60);
        hill[x] = (uint8_t)clampf(2 + h * 9, 0, 30);
    }
    sun_head = TAU * rng_unit(&r);
    for (int i = 0; i < 7; i++) {
        cloud_a[i] = TAU * rng_unit(&r);
        cloud_y[i] = 18 + 50 * rng_unit(&r);
        cloud_w[i] = 18 + 30 * rng_unit(&r);
    }
}

/* ---- background ---------------------------------------------------------- */

static void background(float head)
{
    for (int y = 0; y < HZ; y++) r_row(y, 0, FB_W, mix(P.sky0, P.sky1, y * 256 / HZ));
    /* Things infinitely far away move only when the heading changes:
       one pixel for every 1/F radian. */
    float sd = wrap_angle(sun_head - head);
    if (absf(sd) < 1.2f) {
        float sx = FB_W / 2 + sd * FOCAL;
        r_glow(sx, 36, 60, P.sun, 120);
        r_disc(sx, 36, 11, P.sun, 256);
    }
    for (int i = 0; i < 7; i++) {
        float d = wrap_angle(cloud_a[i] - head);
        if (absf(d) > 1.4f) continue;
        float cx = FB_W / 2 + d * FOCAL;
        r_ellipse(cx, cloud_y[i], cloud_w[i], cloud_w[i] * 0.22f, 0xffffffff, 150, HZ);
        r_ellipse(cx - cloud_w[i] * 0.3f, cloud_y[i] - 3, cloud_w[i] * 0.5f, cloud_w[i] * 0.2f, 0xffffffff, 120, HZ);
    }
    int off = (int)(wrap_angle(head) / TAU * BGP) + BGP;
    for (int x = 0; x < FB_W; x++) {
        int i = (off + x - FB_W / 2 + 4 * BGP) % BGP;
        r_vspan(x, HZ - mtn[i], HZ, P.mtn);
        r_vspan(x, HZ - hill[i], HZ, P.hill);
    }
    for (int y = HZ; y < FB_H; y++) r_row(y, 0, FB_W, P.far);
}

/* ---- the road ------------------------------------------------------------ */

static float bx[DRAW + 2], bz[DRAW + 2], by[DRAW + 2];   /* boundaries, before the camera's yaw */
static int clipk[DRAW + 1], vis[DRAW + 1];
static float fsx[DRAW + 1], fsy[DRAW + 1], fsw[DRAW + 1]; /* far edge of each segment, on screen */
static float cam_x, cam_y, cam_c, cam_sn, cam_s, cam_f;
static int cam_base, ops;

/* camera space: subtract the camera, turn by its yaw */
static inline void cam_space(float x, float z, float *xr, float *zr)
{
    float X = x - cam_x;
    *xr = X * cam_c - z * cam_sn;
    *zr = X * cam_sn + z * cam_c;
}

static inline int fogof(float z) { return (int)(smoothstep(FOG0, FOG1, z) * 256); }

static uint32_t speed_color(float v)
{
    float t = clampf((v - 14) / 56, 0, 1);
    return t < 0.5f ? mix(hex(0xd8342c), hex(0xf0d030), (int)(t * 512)) : mix(hex(0xf0d030), hex(0x36c050), (int)((t - 0.5f) * 512));
}

static const uint32_t HUES[8] = { 0xe8505a, 0xf0a040, 0xe8e050, 0x60d070, 0x40c0d0, 0x5080f0, 0xa060e8, 0xe060c0 };

static void road_row(int y, float cx, float w, int j, int fog)
{
    int band = (j / 3) & 1;
    uint32_t grass = P.grass[band], kerb = P.rumble[band], road = P.road[band], lane = P.lane;
    if (V.mode == VIEW_SEGMENTS) {
        road = hex(HUES[j & 7]);
        grass = shade(road, 110);
        kerb = shade(road, 180);
    } else if (V.mode == VIEW_PLAN) {
        road = mix(road, speed_color(T.s[j].vprof), 170);
    }
    if (fog) {
        grass = mix(grass, P.fog, fog);
        kerb = mix(kerb, P.fog, fog);
        road = mix(road, P.fog, fog);
        lane = mix(lane, P.fog, fog);
    }
    cx = clampf(cx, -8000, 8000);
    w = clampf(w, 0, 8000);
    float rw = w * (RUMBLE / HALF_W);
    int a = (int)(cx - w - rw), b = (int)(cx - w), c = (int)(cx + w), d = (int)(cx + w + rw);
    r_row(y, 0, a, grass);
    r_row(y, a, b, kerb);
    if (j == 0 && V.mode != VIEW_SEGMENTS) {     /* the start line, chequered */
        int cell = (c - b) / 10 + 1;
        for (int x = b; x < c; x += cell) {
            int e = x + cell < c ? x + cell : c;
            r_row(y, x, e, ((x - b) / cell + y / 2) & 1 ? hex(0x161616) : hex(0xf0f0f0));
        }
    } else r_row(y, b, c, road);
    r_row(y, c, d, kerb);
    r_row(y, d, FB_W, grass);
    r_rows++;
    if (band == 0 && V.mode != VIEW_SEGMENTS)
        for (int l = -1; l <= 1; l += 2) {
            float lx = cx + l * w / 3, lw = maxf(w * 0.018f, 0.5f);
            r_row(y, (int)(lx - lw), (int)(lx + lw + 0.5f), lane);
        }
    if (V.mode == VIEW_PLAN && (j & 1) == 0) {
        float lx = cx + T.s[j].line / HALF_W * w, lw = maxf(w * 0.03f, 0.7f);
        r_row(y, (int)(lx - lw), (int)(lx + lw + 0.5f), 0xffffffff);
    }
}

static void road(void)
{
    int n = T.n;
    float sl = T.sl;
    float kb = T.s[cam_base].curve / sl;
    /* boundary 0 is just behind the camera, boundary 1 just ahead */
    float d0 = cam_f * sl, d1 = (1 - cam_f) * sl;
    bz[0] = -d0; bx[0] = kb * d0 * d0 * 0.5f; by[0] = track_ynode(cam_base) - cam_y;
    bz[1] = d1;  bx[1] = kb * d1 * d1 * 0.5f; by[1] = track_ynode(cam_base + 1) - cam_y;
    float h = kb * d1;
    for (int k = 1; k <= DRAW; k++) {
        float c = T.s[(cam_base + k) % n].curve;
        bx[k + 1] = bx[k] + sl * h + c * sl * 0.5f;    /* heading h at the start, turning by c along the way */
        h += c;
        bz[k + 1] = bz[k] + sl;
        by[k + 1] = track_ynode(cam_base + k + 1) - cam_y;
    }

    int maxy = FB_H;
    V.drawn = V.hidden = V.back = 0;
    for (int k = 0; k < DRAW; k++) {
        int j = (cam_base + k) % n;
        clipk[k] = maxy;
        vis[k] = 3;
        float xa, za, xb, zb;
        cam_space(bx[k], bz[k], &xa, &za);
        cam_space(bx[k + 1], bz[k + 1], &xb, &zb);
        if (zb <= NEAR) continue;
        float ya = by[k], yb = by[k + 1];
        if (za < NEAR) {      /* clip the near end to the near plane */
            float t = (NEAR - za) / (zb - za);
            xa = lerpf(xa, xb, t); ya = lerpf(ya, yb, t); za = NEAR;
        }
        float s1 = FOCAL / za, s2 = FOCAL / zb;
        float sx1 = FB_W / 2 + xa * s1, sy1 = HZ - ya * s1, sw1 = HALF_W * s1;
        float sx2 = FB_W / 2 + xb * s2, sy2 = HZ - yb * s2, sw2 = HALF_W * s2;
        fsx[k] = sx2; fsy[k] = sy2; fsw[k] = sw2;
        if (sy2 >= sy1) { vis[k] = 2; V.back++; continue; }      /* the far side of a crest, seen edge-on */
        if (sy2 >= maxy) { vis[k] = 0; V.hidden++; continue; }   /* behind a hill already drawn */
        if (V.limit >= 0 && ops >= V.limit) { vis[k] = 4; continue; }
        ops++;
        vis[k] = 1;
        V.drawn++;
        int top = (int)sy2 + 1;
        if (top < 0) top = 0;
        int bot = sy1 < maxy - 1 ? (int)sy1 : maxy - 1;
        if (bot > FB_H - 1) bot = FB_H - 1;
        float iz1 = 1 / za, iz2 = 1 / zb;
        for (int y = bot; y >= top; y--) {
            float t = (sy1 - y) / (sy1 - sy2);
            /* 1/z, unlike z, changes evenly down the screen */
            road_row(y, lerpf(sx1, sx2, t), lerpf(sw1, sw2, t), j, fogof(1 / lerpf(iz1, iz2, t)));
        }
        if (top < maxy) maxy = top;
    }
}

/* ---- things on and beside the road --------------------------------------- */

enum { OB_SPRITE, OB_CAR, OB_PART };

typedef struct {
    float z, sx, sy, sc, gy;
    int clip, id, flip, alpha, kind, brake;
    uint32_t color;
    float size;
} Obj;

#define MAXOBJ 1500
static Obj ob[MAXOBJ];
static int nob;

/* Where a point at (s, x, height) lands; 0 if out of view. */
static int place(float s, float x, float yabs, Obj *o)
{
    float u = track_delta(cam_s, s) / T.sl + cam_f;
    int k = (int)(u + 64) - 64;
    if (k < 0 || k >= DRAW) return 0;
    float t = u - k;
    float xr, zr;
    cam_space(lerpf(bx[k], bx[k + 1], t) + x, lerpf(bz[k], bz[k + 1], t), &xr, &zr);
    if (zr < NEAR) return 0;
    float sc = FOCAL / zr;
    o->z = zr;
    o->sx = FB_W / 2 + xr * sc;
    o->sy = HZ - (yabs - cam_y) * sc;
    o->gy = HZ - (track_y(s) - cam_y) * sc;
    o->sc = sc;
    o->clip = clipk[k];
    return 1;
}

static void add_car(float s, float x, float y, int color, int frame, int alpha, int brake)
{
    if (nob >= MAXOBJ) return;
    Obj *o = &ob[nob];
    if (!place(s, x, y, o)) return;
    o->kind = OB_CAR;
    o->id = CAR_SPRITE(color, frame);
    o->alpha = alpha;
    o->flip = 0;
    o->brake = brake;
    nob++;
}

static void collect(float ps, float px, float py, float steer, int braking)
{
    nob = 0;
    int n = T.n;
    for (int k = DRAW - 1; k >= 1 && nob < MAXOBJ - 40; k--) {
        int j = (cam_base + k) % n;
        const Seg *g = &T.s[j];
        for (int side = 0; side < 2; side++) {
            if (!g->spr[side]) continue;
            float xr, zr;
            cam_space(bx[k] + g->sx[side], bz[k], &xr, &zr);
            if (zr < NEAR) continue;
            Obj *o = &ob[nob++];
            o->sc = FOCAL / zr;
            o->z = zr;
            o->sx = FB_W / 2 + xr * o->sc;
            o->sy = HZ - by[k] * o->sc;
            o->clip = clipk[k];
            o->kind = OB_SPRITE;
            o->id = g->spr[side];
            o->flip = g->flip >> side & 1;
            o->alpha = 256;
        }
    }
    float a = G.alpha;
    if (G.mode == MODE_RACE)
        for (int i = 0; i < NRIVAL; i++) {
            const Rival *r = &G.r[i];
            float s = track_wrap(r->ps + track_delta(r->ps, r->s) * a), x = lerpf(r->px, r->x, a);
            int fr = r->dxv < -0.5f ? 0 : r->dxv > 0.5f ? 2 : 1;
            add_car(s, x, track_y(s), r->color, fr, 256, r->v > T.s[track_seg(s)].vprof * r->skill + 0.5f);
        }
    if (G.gh_on && G.gh_show) {
        const Car *c = &G.gc, *w = &G.gcp;
        float s = track_wrap(w->s + track_delta(w->s, c->s) * a);
        add_car(s, lerpf(w->x, c->x, a), lerpf(w->y, c->y, a), 7, c->steer < -0.3f ? 0 : c->steer > 0.3f ? 2 : 1, 120, 0);
    }
    add_car(ps, px, py, 0, steer < -0.3f ? 0 : steer > 0.3f ? 2 : 1, 256, braking);
    for (int i = 0; i < NPART && nob < MAXOBJ; i++) {
        const Part *p = &G.part[i];
        if (p->life <= 0) continue;
        Obj *o = &ob[nob];
        if (!place(p->s, p->x, p->y, o)) continue;
        o->kind = OB_PART;
        o->size = p->size;
        o->color = p->color;
        o->alpha = (int)(170 * p->life / p->max);
        nob++;
    }
    /* far to near; the list is nearly in order already */
    for (int i = 1; i < nob; i++) {
        Obj t = ob[i];
        int j = i - 1;
        while (j >= 0 && ob[j].z < t.z) { ob[j + 1] = ob[j]; j--; }
        ob[j + 1] = t;
    }
}

static void objects(void)
{
    V.objects = 0;
    for (int i = 0; i < nob; i++) {
        if (V.limit >= 0 && ops >= V.limit) return;
        ops++;
        const Obj *o = &ob[i];
        int fog = fogof(o->z);
        V.objects++;
        if (o->kind == OB_SPRITE) {
            r_sprite(o->id, o->sx, o->sy, o->sc, o->clip, o->flip, 256, P.fog, fog);
        } else if (o->kind == OB_CAR) {
            float w = 2.0f * o->sc;
            r_ellipse(o->sx, o->gy - 0.05f * o->sc, w * 0.58f, w * 0.12f, 0xff000000, o->alpha < 256 ? 50 : 110, o->clip);
            r_sprite(o->id, o->sx, o->sy, o->sc, o->clip, 0, o->alpha, P.fog, fog);
            if (o->brake) {
                float dh = w * 36 / 64, y = o->sy - dh + 19.5f / 36 * dh;
                r_glow(o->sx - w * 0.35f, y, w * 0.16f, 0xff2030ff, 230);
                r_glow(o->sx + w * 0.35f, y, w * 0.16f, 0xff2030ff, 230);
            }
        } else {
            float r = o->size * o->sc;
            /* right at the lens, a puff would fill the screen */
            if (o->z > 3) r_puff(o->sx, o->sy - r * 0.5f, r, mix(o->color, P.fog, fog), o->alpha, o->clip);
        }
    }
}

/* VIEW_HIDDEN: the far edge of every segment, coloured by what the
   one-row depth buffer decided about it. */
static void hidden_overlay(void)
{
    for (int k = DRAW - 1; k >= 1; k--) {
        uint32_t c;
        if (vis[k] == 0) c = 0xff3030ff;            /* hidden behind a crest */
        else if (vis[k] == 2) c = 0xff20a0ff;       /* facing away */
        else if (vis[k] == 1) { if (k % 3) continue; c = 0xff60e060; }
        else continue;
        int y = (int)fsy[k];
        if (y < 0 || y >= FB_H) continue;
        r_line((int)(fsx[k] - fsw[k]), y, (int)(fsx[k] + fsw[k]), y, c);
    }
}

void road_render(void)
{
    r_reset();
    ops = 0;
    float a = G.alpha;
    const Car *c = &G.p, *w = &G.pp;
    float ps = track_wrap(w->s + track_delta(w->s, c->s) * a);
    float px = lerpf(w->x, c->x, a), py = lerpf(w->y, c->y, a), phi = lerpf(w->phi, c->phi, a);

    cam_s = track_wrap(ps - CAM_BACK * cosx(phi));
    cam_x = px - CAM_BACK * sinx(phi);
    float lift = py - track_y(ps);
    cam_y = track_y(cam_s) + CAM_H + maxf(lift, 0) * 0.5f;
    if (c->surface == 2 && c->v > 3)       /* bumpy grass */
        cam_y += 0.04f * ((int)(hash3((uint32_t)G.tick, 3, 7) % 200) - 100) / 100.0f * minf(c->v / 20, 1);
    cam_c = cosx(phi);
    cam_sn = sinx(phi);
    cam_base = track_seg(cam_s);
    cam_f = (cam_s - cam_base * T.sl) / T.sl;
    V.cam_s = cam_s;

    const Seg *g = &T.s[cam_base];
    background(g->head + T.s[(cam_base + 1) % T.n].curve * cam_f + phi);
    road();
    collect(ps, px, py, lerpf(w->steer, c->steer, a), (G.input & IN_BRAKE) && G.state != ST_COUNT);
    objects();
    if (V.mode == VIEW_HIDDEN) hidden_overlay();
}
