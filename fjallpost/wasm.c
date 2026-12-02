/*
 * wasm.c - the boundary to the browser. The page sends keys and the frame
 * time; it reads back a framebuffer, numbers, and arrays straight out of
 * the module's memory.
 */
#include "game.h"
#include "render.h"
#include "terrain.h"
#include "mathx.h"

static float wrap_bearing(float dx, float dy, float psi) { return wrap_angle(atan2x(dy, dx) - psi); }

#define EXPORT(name) __attribute__((export_name(name)))

EXPORT("init") void w_init(uint32_t seed) { game_init(seed); }
EXPORT("restart") void w_restart(void) { game_restart(); }
EXPORT("input") void w_input(int bits) { G.input = bits & 127; }
EXPORT("step") void w_step(float dt) { game_step(dt); }
EXPORT("render") void w_render(void) { render_frame(); }
EXPORT("pause") void w_pause(int on) { G.paused = on; }
EXPORT("view") void w_view(int m) { V.mode = m >= 0 && m < VIEW_N ? m : 0; }
EXPORT("limit") void w_limit(int n) { V.limit = n; }
EXPORT("cockpit") void w_cockpit(int on) { G.cockpit = on; }
EXPORT("set_best") void w_set_best(int t) { G.best_ticks = t > 0 ? (uint32_t)t : 0; }
EXPORT("stage") const uint32_t *w_stage(int k) { terrain_stage(k); return preview; }

EXPORT("fb") const uint32_t *w_fb(void) { return &fb[0][0]; }
EXPORT("fbw") int w_fbw(void) { return FB_W; }
EXPORT("fbh") int w_fbh(void) { return FB_H; }
EXPORT("map") const uint32_t *w_map(void) { return mc + mip_off[2]; }   /* 128 x 128 */
EXPORT("cmap") const uint32_t *w_cmap(void) { return mc; }              /* 512 x 512 */
EXPORT("msg") const char *w_msg(void) { return G.msg_t > 0 ? G.msg : ""; }

/* huts as x, y, delivered: three floats each */
static float huts[NHUT * 3];
EXPORT("p_huts") const float *w_huts(void)
{
    for (int i = 0; i < NHUT; i++) {
        huts[3 * i] = TR.hut[i].x;
        huts[3 * i + 1] = TR.hut[i].y;
        huts[3 * i + 2] = (float)G.done[i];
    }
    return huts;
}

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return G.state;
    case 1: return G.ndone;
    case 2: return TR.nhut;
    case 3: return G.parcels;
    case 4: return G.timing && G.state != ST_DONE ? (int)(G.tick - G.t0) : G.state == ST_DONE ? (int)G.finish_ticks : 0;
    case 5: return (int)G.best_ticks;
    case 6: return G.new_best;
    case 7: return G.crashes;
    case 8: return G.p.ground;
    case 9: return G.p.stall;
    case 10: return G.drops;
    case 11: return G.hits;
    case 12: return G.aim_ok;
    case 13: return G.aim_hut;
    case 14: return V.steps;
    case 15: return V.samples;
    case 16: return V.full_cols;
    case 17: return V.terrain_px;
    case 18: return V.sky_px;
    case 19: return V.tris;
    case 20: return V.puffs;
    case 21: return G.ticks_frame;
    case 22: return (int)TR.seed;
    case 23: return HZ_SIM;
    case 24: return G.npart;
    case 25: return TR.erosion_passes;
    case 26: return TR.shadowed;
    case 27: return G.aim_steps;
    case 28: return G.cockpit;
    case 29: return on_runway(G.p.x, G.p.y);
    case 30: return G.crash_why;
    case 31: return NSTAGE;
    case 32: case 33: case 34: case 35: case 36: case 37: return V.level_px[i - 32];
    case 38: return G.p.fuel <= 0;
    case 39: return NPARCEL;
    }
    return 0;
}

EXPORT("fstat") float w_fstat(int i)
{
    const Plane *p = &G.p;
    switch (i) {
    case 0: return p->v;
    case 1: return p->z;
    case 2: return p->agl;
    case 3: return p->gam;
    case 4: return p->psi;
    case 5: return p->phi;
    case 6: return p->n;
    case 7: return p->nmax;
    case 8: return p->thr;
    case 9: return p->fuel;
    case 10: return p->lift;
    case 11: return p->vz;
    case 12: return p->x;
    case 13: return p->y;
    case 14: return G.aim_x;
    case 15: return G.aim_y;
    case 16: return G.aim_d;
    case 17: return G.aim_t;
    case 18: return TR.wind_x;
    case 19: return TR.wind_y;
    case 20: return TR.sea;
    case 21: return TR.peak;
    case 22: return TR.snow;
    case 23: return TR.eroded;
    case 24: return TR.rough;
    case 25: return TR.sun_e;
    case 26: return TR.rx;
    case 27: return TR.ry;
    case 28: return p->impact;
    case 29: { float vx = p->vx, vy = p->vy; return __builtin_sqrtf(vx * vx + vy * vy); }
    case 30: { float d; nearest_hut(p->x, p->y, &d); return d; }
    case 31: { /* bearing to the nearest hut, relative to the heading; + is left */
        float d;
        int h = nearest_hut(p->x, p->y, &d);
        if (h < 0) {
            float dx = wrapd(TR.rx - p->x), dy = wrapd(TR.ry - p->y);
            return wrap_bearing(dx, dy, p->psi);
        }
        return wrap_bearing(wrapd(TR.hut[h].x - p->x), wrapd(TR.hut[h].y - p->y), p->psi);
    }
    case 32: { float dx = wrapd(TR.rx + 112 - p->x), dy = wrapd(TR.ry - p->y); return __builtin_sqrtf(dx * dx + dy * dy); }
    case 33: return p->elev;
    }
    return 0;
}

/* No libc: the compiler still emits calls to these for struct copies. */
void *memset(void *d, int c, unsigned long n)
{
    unsigned char *p = d;
    while (n--) *p++ = (unsigned char)c;
    return d;
}
void *memcpy(void *d, const void *s, unsigned long n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--) *p++ = *q++;
    return d;
}
