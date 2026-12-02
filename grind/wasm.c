/*
 * wasm.c - the boundary to the browser: knobs and keys in, the picture,
 * the beam and the board's counters out.
 */
#include "machine.h"
#include "render.h"

#define EXPORT(name) __attribute__((export_name(name)))

static float acc;
static int paused;

EXPORT("reset") void w_reset(int mode) { machine_reset(mode >= 0 && mode <= MODE_TWO ? mode : 0); acc = 0; }
EXPORT("input") void w_input(int bits) { M.taps |= bits & ~M.keys & 15; M.keys = bits & 15; }
EXPORT("set_pot") void w_set_pot(int which, int value) { machine_set_pot(which, value); }
EXPORT("pause") void w_pause(int on) { paused = on; }
EXPORT("view") void w_view(int m) { view_mode = m >= 0 && m < VIEW_N ? m : 0; }
EXPORT("render") void w_render(void) { render_frame(); }
EXPORT("sfx") int w_sfx(void) { int s = M.sfx; M.sfx = 0; return s; }

/* Real time: whole frames, 60 a second. Returns the frames run. */
EXPORT("step") int w_step(float dt)
{
    if (paused) return 0;
    acc += dt;
    int n = 0;
    while (acc >= 1.0f / HZ && n < 4) { machine_frame(); acc -= 1.0f / HZ; n++; }
    if (acc > 1.0f / HZ) acc = 0;
    return n;
}

/* Slow time: so many pixel clocks, for watching the beam. */
EXPORT("run") void w_run(int clocks)
{
    if (paused) return;
    while (clocks-- > 0) machine_clock();
}

/* To the end of the current frame, from wherever the beam is. */
EXPORT("finish") void w_finish(void) { while (M.h != 0 || M.v != 0) machine_clock(); }

EXPORT("fb") const uint32_t *w_fb(void) { return &fb[0][0]; }
EXPORT("sig") const uint8_t *w_sig(void) { return &sig[0][0]; }
EXPORT("win") const uint8_t *w_win(void) { return &win[0][0]; }
EXPORT("fbw") int w_fbw(void) { return FB_W; }
EXPORT("fbh") int w_fbh(void) { return FB_H; }

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return M.h;
    case 1: return M.v;
    case 2: return M.bh;
    case 3: return M.bv;
    case 4: return M.dx;
    case 5: return M.dy;
    case 6: return M.bx;
    case 7: return M.by;
    case 8: return M.score1;
    case 9: return M.score2;
    case 10: return M.balls;
    case 11: return M.mode;
    case 12: return M.over;
    case 13: return M.pot1;
    case 14: return M.gap.pos;
    case 15: return M.gap.len;
    case 16: return M.rally;
    case 17: return (int)M.frame;
    case 18: return M.ff_last;
    case 19: return M.hit_seg;
    case 20: return M.ball_on;
    case 21: return M.serve_wait;
    case 22: return M.played;
    case 23: return H_TOTAL;
    case 24: return V_TOTAL;
    case 25: return HZ;
    case 26: return H_VIS0;
    case 27: return V_VIS0;
    case 28: return M.bh_len;
    case 29: return M.bv_len;
    case 30: return M.pad.on;
    case 31: return M.gap.on;
    case 32: return machine_speed();
    case 33: return POT_MAX;
    case 34: return M.pot2;
    default: return 0;
    }
}
