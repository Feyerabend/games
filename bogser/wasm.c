/*
 * wasm.c - the boundary to the browser: keys and experiments in; the
 * glowing tube, the display list and the beam's timings out.
 */
#include "game.h"

#define EXPORT(name) __attribute__((export_name(name)))

EXPORT("init") void w_init(int seed) { game_init((uint32_t)seed); }
EXPORT("start") void w_start(void) { game_start(); }
EXPORT("input") void w_input(int bits) { G.keys = bits & 15; }
EXPORT("set_flags") void w_set_flags(int f) { G.flags = f & 15; }

/* One display frame: a sixtieth of a second of the machine, or less when
   slowed down. tau_us: how long the phosphor glows. */
EXPORT("frame") int w_frame(int slowdown, int smooth, int tau_us)
{
    if (slowdown < 1) slowdown = 1;
    int64_t t0 = V.now, t1 = t0 + FRAME_NS / slowdown;
    ph_begin(t0, t1, tau_us * 1000.0);
    machine_run_until(t1);
    ph_end(smooth);
    int s = G.sfx;
    G.sfx = 0;
    return s;
}

EXPORT("fb") const uint32_t *w_fb(void) { return ph_rgba; }
EXPORT("mem") const uint32_t *w_mem(void) { return vmem; }
EXPORT("top_ns") const uint32_t *w_top_ns(void) { return V.last_top_ns; }
EXPORT("items") const Items *w_items(int which) { return &items[which & 1]; }

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return G.mode;
    case 1: return G.score;
    case 2: return G.lives;
    case 3: return G.wave;
    case 4: return (int)G.fuel;
    case 5: return G.nchain;
    case 6: return (int)(V.draw_ns / 1000);
    case 7: return (int)(V.period_ns / 1000);
    case 8: return V.last_ins;
    case 9: return V.last_vec;
    case 10: return (int)V.last_lit_u;
    case 11: return (int)V.last_blank_u;
    case 12: return V.drawn;
    case 13: return rom_used;
    case 14: return (int)V.x;
    case 15: return (int)V.y;
    case 16: return V.phase == 2 && V.rate > 0;
    case 17: return G.delivered;
    case 18: return V.refreshes;
    case 19: return LIST_LEN;
    case 20: return ROM_BASE;
    case 21: return ROM_LEN;
    case 22: return NITEM;
    case 23: return (int)((V.now - V.start) / 1000);   /* into this refresh, us */
    case 24: return V.phase;
    case 25: return V.pc;
    default: return 0;
    }
}
