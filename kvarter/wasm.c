/*
 * wasm.c - the boundary to the browser. The page hands over time, mouse
 * and keys; it gets back a framebuffer of RGBA pixels to put on a canvas.
 */
#include "draw.h"
#include "anim.h"

#define EXPORT(name) __attribute__((export_name(name)))

EXPORT("init") void w_init(uint32_t seed)
{
    city_init(seed);
    view_init();
    anim_reset();
}

/* Advance real time: simulation months, cars, smoke, the sun. */
EXPORT("step") void w_step(float dt)
{
    city_step(dt);
    anim_step(dt);
    view_tick(dt);
}

EXPORT("render") void w_render(void) { draw_frame(); }
EXPORT("fb") const uint32_t *w_fb(void) { return &fb[0][0]; }
EXPORT("fbw") int w_fbw(void) { return FB_W; }
EXPORT("fbh") int w_fbh(void) { return FB_H; }

EXPORT("pick") int w_pick(int px, int py) { return pick(px, py); }
EXPORT("hover") void w_hover(int tile) { V.hover = tile; }
EXPORT("tool") int w_tool(int tool, int tile)
{
    if (tile < 0) return R_PLACE;
    return city_tool(tool, tile % N, tile / N);
}
EXPORT("pan") void w_pan(int dx, int dy) { view_pan(dx, dy); }
EXPORT("rotate") void w_rotate(int dir) { view_rotate(dir); }
EXPORT("overlay") void w_overlay(int o) { V.overlay = o >= 0 && o < OV_N ? o : 0; }
EXPORT("limit") void w_limit(int n) { V.limit = n; }
EXPORT("dayonly") void w_dayonly(int on) { V.dayonly = on; }
EXPORT("speed") void w_speed(int s) { C.speed = s < 0 ? 0 : s > 3 ? 3 : s; }
EXPORT("tax") void w_tax(int t) { C.tax = t < 0 ? 0 : t > 20 ? 20 : t; }
EXPORT("cost") int w_cost(int tool) { return tool_cost(tool); }
EXPORT("msg") const char *w_msg(void) { return C.msg_timer > 0 ? C.msg : ""; }

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return C.money;
    case 1: return C.year;
    case 2: return C.month;
    case 3: return C.pop;
    case 4: return C.jobs_c;
    case 5: return C.jobs_i;
    case 6: return (int)(C.dr * 100);
    case 7: return (int)(C.dc * 100);
    case 8: return (int)(C.di * 100);
    case 9: return C.speed;
    case 10: return C.tax;
    case 11: return C.power_cap;
    case 12: return C.power_use;
    case 13: return C.powered;
    case 14: return C.unpowered;
    case 15: return V.drawn;
    case 16: return V.culled;
    case 17: return r_pixels;
    case 18: return r_shapes;
    case 19: return anim_cars;
    case 20: return anim_smoke;
    case 21: return C.bfs_cells;
    case 22: return C.diffusion_cells;
    case 23: return (int)(V.light * 100);
    case 24: return V.rot;
    case 25: return (int)C.seed;
    case 26: return C.outside_jobs;
    case 27: return (int)(V.tod * 24 * 60);
    }
    return 0;
}

/* What the page shows about the tile under the mouse. */
EXPORT("tile") int w_tile(int tile, int field)
{
    if (tile < 0 || tile >= N * N) return -1;
    const Tile *t = &C.t[tile / N][tile % N];
    switch (field) {
    case 0: return t->kind;
    case 1: return t->level;
    case 2: return t->h;
    case 3: return t->pop;
    case 4: return t->powered;
    case 5: return (int)C.pol[tile / N][tile % N];
    case 6: return (int)C.val[tile / N][tile % N];
    case 7: return t->traffic;
    case 8: return t->commute;
    case 9: return t->access;
    }
    return -1;
}

void *memset(void *d, int c, unsigned long n)
{
    volatile unsigned char *p = d;
    while (n--) *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, unsigned long n)
{
    volatile unsigned char *p = d;
    const unsigned char *q = s;
    while (n--) *p++ = *q++;
    return d;
}
