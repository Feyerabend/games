/*
 * wasm.c - the boundary to the browser: keys and experiments in; the
 * picture the beam showed, the picture memory, and the processor's time out.
 */
#include "game.h"

#define EXPORT(name) __attribute__((export_name(name)))

EXPORT("init") void w_init(int seed) { game_init((uint32_t)seed); }
EXPORT("start") void w_start(void) { game_start(); }
EXPORT("input") void w_input(int bits) { G.input = bits & 15; }
EXPORT("frame") int w_frame(void) { return game_frame(); }
EXPORT("set_flags") void w_set_flags(int f) { G.flags = f & 3; }
EXPORT("set_mode") void w_set_mode(int m) { B.mode = m < 0 ? 0 : m > 2 ? 2 : m; }

EXPORT("out") const uint8_t *w_out(void) { return B.out; }
EXPORT("vram") const uint8_t *w_vram(void) { return B.vram; }
EXPORT("touched") const uint8_t *w_touched(void) { return B.touched; }
EXPORT("segs") const Seg *w_segs(void) { return B.seg; }
EXPORT("irqs") const Irq *w_irqs(void) { return B.irq; }
EXPORT("player_img") const uint8_t *w_player_img(int who, int img) { return player_img(who & 1, img & 3); }
EXPORT("row_cost") int w_row_cost(int wb, int op, int s) { return spr_cost_row(wb, op, s); }

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return G.state;
    case 1: return G.round;
    case 2: return G.p[0].hits;
    case 3: return G.p[1].hits;
    case 4: return G.p[0].ammo;
    case 5: return G.p[1].ammo;
    case 6: return G.wind;
    case 7: return (int)B.frame_start;
    case 8: { int n = 0; for (int k = 0; k < 64; k++) n += G.ticklog[k]; return n; }
    case 9: return (int)B.missed;
    case 10: return (int)B.late;
    case 11: return (int)B.nseg;
    case 12: return (int)B.nirq;
    case 13: return game_rom_bytes();
    case 14: return B.mode;
    case 15: return G.flags;
    case 16: return G.score;
    case 17: return G.p[0].charge;
    case 18: return NSEG;
    case 19: return NIRQ;
    case 20: return FRAME_CYC;
    case 21: return LINE_CYC;
    case 22: { int n = 0; for (int k = 0; k < NFLAKE; k++) n += G.f[k].on; return n; }
    case 23: { int n = 0; for (int k = 0; k < NBALL; k++) n += G.b[k].on; return n; }
    case 24: return G.timer;
    case 25: return G.p[0].x;
    case 26: return G.p[0].scoop;
    default: return 0;
    }
}
