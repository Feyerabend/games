/*
 * wasm.c - the boundary to the browser: keys and experiments in; the
 * signal, the program's writes and cycle counts, and the RAM out.
 */
#include "cart.h"

#define EXPORT(name) __attribute__((export_name(name)))

static uint32_t pal[128];

EXPORT("init") void w_init(int seed)
{
    cart_build((uint32_t)seed);
    for (int i = 0; i < 128; i++) pal[i] = chip_rgb(i);
    cart_reset();
    cart_frame();
}
EXPORT("reset") void w_reset(void) { cart_reset(); }
EXPORT("start") void w_start(void) { cart_start(); }
EXPORT("input") void w_input(int bits) { R.input = (uint8_t)(bits & 15); }
EXPORT("frame") int w_frame(void) { cart_frame(); return R.sfx; }
EXPORT("set_flags") void w_set_flags(int f) { R.flags = (uint8_t)(f & 7); }
EXPORT("set_late") void w_set_late(int n) { R.late = (uint8_t)(n < 0 ? 0 : n > 2 ? 2 : n); }

EXPORT("scr") const uint8_t *w_scr(void) { return &scr[0][0]; }
EXPORT("who") const uint8_t *w_who(void) { return &who[0][0]; }
EXPORT("cycles") const uint8_t *w_cycles(void) { return line_cycles; }
EXPORT("over") const uint8_t *w_over(void) { return line_over; }
EXPORT("nw") const uint8_t *w_nw(void) { return line_nw; }
EXPORT("writes") const Write *w_writes(void) { return &line_w[0][0]; }
EXPORT("kind") const uint8_t *w_kind(void) { return line_kind; }
EXPORT("ram") const uint8_t *w_ram(void) { return (const uint8_t *)&R; }
EXPORT("pal") const uint32_t *w_pal(void) { return pal; }
EXPORT("ram_size") int w_ram_size(void) { return ram_bytes(); }
EXPORT("ram_field") const char *w_ram_field(int i) { return ram_field(i); }
EXPORT("ram_index") int w_ram_index(int i) { return ram_index(i); }

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return R.state;
    case 1: return R.lives;
    case 2: return (R.gems >> 4) * 10 + (R.gems & 15);
    case 3: return (R.depth >> 4) * 10 + (R.depth & 15);
    case 4: return cart_scroll();
    case 5: return last_frame_lines;
    case 6: return cave_cycles_max;
    case 7: return fetch_misses;
    case 8: return C.p0;
    case 9: return C.p1;
    case 10: return R.px;
    case 11: return R.speed;
    case 12: return R.flags;
    case 13: return R.late;
    case 14: return R.deep;
    case 15: return R.timer;
    case 16: return MAX_WRITES;
    default: return 0;
    }
}
