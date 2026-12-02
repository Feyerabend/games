/*
 * wasm.c - the boundary to the browser. The page sends the keys and the
 * frame time; it gets back a framebuffer, some numbers, and pointers to
 * arrays it can read straight out of the module's memory.
 */
#include "race.h"
#include "road.h"
#include "raster.h"
#include "sprites.h"

#define EXPORT(name) __attribute__((export_name(name)))

static int built;

EXPORT("init") void w_init(uint32_t seed, int mode)
{
    if (!built) { sprites_build(); built = 1; }
    game_init(seed, mode == MODE_RACE ? MODE_RACE : MODE_TRIAL);
    road_init(seed);
}
EXPORT("restart") void w_restart(void) { game_restart(); }
EXPORT("input") void w_input(int bits) { G.input = bits & 15; }
EXPORT("step") void w_step(float dt) { game_step(dt); }
EXPORT("render") void w_render(void) { road_render(); }
EXPORT("pause") void w_pause(int on) { G.paused = on; }
EXPORT("view") void w_view(int m) { V.mode = m >= 0 && m < VIEW_N ? m : 0; }
EXPORT("limit") void w_limit(int n) { V.limit = n; }
EXPORT("showghost") void w_showghost(int on) { G.gh_show = on; }

EXPORT("fb") const uint32_t *w_fb(void) { return &fb[0][0]; }
EXPORT("fbw") int w_fbw(void) { return FB_W; }
EXPORT("fbh") int w_fbh(void) { return FB_H; }
EXPORT("nseg") int w_nseg(void) { return T.n; }
EXPORT("p_map") const float *w_p_map(void) { return tk_map; }
EXPORT("p_vprof") const float *w_p_vprof(void) { return tk_vprof; }
EXPORT("p_vlimit") const float *w_p_vlimit(void) { return tk_vlimit; }
EXPORT("p_height") const float *w_p_height(void) { return tk_height; }
EXPORT("p_trace") const float *w_p_trace(void) { return G.trace; }
EXPORT("p_trace_best") const float *w_p_trace_best(void) { return G.trace_best; }
EXPORT("p_cars") const float *w_p_cars(void) { game_map(); return car_map; }
EXPORT("msg") const char *w_msg(void) { return G.msg_t > 0 ? G.msg : ""; }

/* the best lap as bytes: the page keeps it in localStorage */
EXPORT("ghost_ptr") void *w_ghost_ptr(void) { return &G.gh; }
EXPORT("ghost_size") int w_ghost_size(void) { return ghost_bytes(); }
EXPORT("ghost_max") int w_ghost_max(void) { return (int)sizeof G.gh; }
EXPORT("ghost_load") int w_ghost_load(int n) { return ghost_load(n); }
EXPORT("ghost_clear") void w_ghost_clear(void) { ghost_clear(); }

static int gear(float v)
{
    static const float up[5] = { 15, 27, 39, 52, 64 };
    int g = 0;
    while (g < 5 && v > up[g]) g++;
    return g + 1;
}

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return G.state;
    case 1: return G.mode;
    case 2: return G.lap;
    case 3: return LAPS;
    case 4: return G.state == ST_COUNT || (G.mode == MODE_TRIAL && !G.timing) ? 0 : G.tick - G.lap_tick0;
    case 5: return G.last_ticks;
    case 6: return G.best_ticks;
    case 7: return game_position();
    case 8: return NRIVAL + 1;
    case 9: return G.count;
    case 10: return G.state == ST_DONE ? G.finish_ticks : G.state == ST_RUN ? G.tick - G.go_tick : 0;
    case 11: return G.new_best;
    case 12: return G.gh_on;
    case 13: return ghost_bytes();
    case 14: return V.drawn;
    case 15: return V.hidden;
    case 16: return V.back;
    case 17: return r_rows;
    case 18: return r_sprites;
    case 19: return r_pixels;
    case 20: return G.ticks_frame;
    case 21: return G.npart;
    case 22: return (int)T.seed;
    case 23: return T.n;
    case 24: return T.jumps;
    case 25: return G.p.air;
    case 26: return G.p.surface;
    case 27: return gear(G.p.v);
    case 28: return G.rec_n;
    case 29: return G.place;
    case 30: return G.bumps;
    case 31: return G.crashes;
    case 32: return V.objects;
    case 33: return T.attempts;
    case 34: return HZ_SIM;
    case 35: return G.timing;
    case 36: return track_seg(G.p.s);
    case 37: return (int)sizeof(Car);
    }
    return 0;
}

EXPORT("fstat") float w_fstat(int i)
{
    switch (i) {
    case 0: return G.p.v;
    case 1: {
        static const float lo[6] = { 0, 15, 27, 39, 52, 64 }, hi[6] = { 15, 27, 39, 52, 64, 80 };
        int g = gear(G.p.v) - 1;
        return 1200 + 6000 * (G.p.v - lo[g]) / (hi[g] - lo[g]);
    }
    case 2: return G.p.slip;
    case 3: return G.p.lat / G_ACC;
    case 4: return T.len;
    case 5: return T.min_radius;
    case 6: return G.p.phi;
    case 7: return G.p.s;
    case 8: return G.p.steer;
    case 9: return G.p.y - track_y(G.p.s);
    case 10: return T.s[track_seg(G.p.s)].vprof;
    case 11: return T.s[track_seg(G.p.s)].vlimit;
    case 12: return G.p.x;
    case 13: return track_kappa(G.p.s);
    case 14: return G.p.impact;
    case 15: /* seconds the ghost is ahead (+) or behind (-) */
        return G.gh_on ? track_delta(G.p.s, G.gc.s) / (G.p.v > 5 ? G.p.v : 5) : 0;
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
