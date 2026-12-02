/*
 * wasm.c - the boundary to the browser: keys and frame time in; a
 * framebuffer, the ring buffer, the palette and some numbers out.
 */
#include "game.h"
#include "render.h"
#include "art.h"
#include "solve.h"

#define EXPORT(name) __attribute__((export_name(name)))

static int built;

EXPORT("init") void w_init(int number)
{
    if (!built) { art_build(); built = 1; }
    game_level(number < 1 ? 1 : number);
}
EXPORT("restart") void w_restart(void) { G.demo = 0; game_restart(); }
EXPORT("demo") void w_demo(int on) { game_demo(on); }
EXPORT("input") void w_input(int bits) { G.input = bits & 15; }
EXPORT("step") void w_step(float dt) { game_step(dt); }
EXPORT("frame_advance") void w_frame_advance(void) { G.step_once = 1; }
EXPORT("render") void w_render(void) { render_frame(); }
EXPORT("pause") void w_pause(int on) { G.paused = on; }
EXPORT("view") void w_view(int m) { V.mode = m >= 0 && m < VIEW_N ? m : 0; }
EXPORT("set_best") void w_set_best(int t) { G.best = t > 0 ? (uint32_t)t : 0; }
EXPORT("sfx") int w_sfx(void) { int s = G.sfx; G.sfx = 0; return s; }

EXPORT("fb") const uint32_t *w_fb(void) { return &fb[0][0]; }
EXPORT("fbw") int w_fbw(void) { return FB_W; }
EXPORT("fbh") int w_fbh(void) { return FB_H; }
EXPORT("vram") const uint8_t *w_vram(void) { return &vram[0][0]; }
EXPORT("vram_new") const uint8_t *w_vram_new(void) { return &vram_new[0][0]; }
EXPORT("vrw") int w_vrw(void) { return VR_W; }
EXPORT("vrh") int w_vrh(void) { return VR_H; }
EXPORT("pal") const uint32_t *w_pal(void) { return pal; }
EXPORT("tiles") const uint8_t *w_tiles(void) { return &L.t[0][0]; }
EXPORT("msg") const char *w_msg(void) { return G.msg_t > 0 ? G.msg : ""; }

EXPORT("stat") int w_stat(int i)
{
    switch (i) {
    case 0: return G.state;
    case 1: return L.number;
    case 2: return (int)G.level_frames;
    case 3: return (int)G.best;
    case 4: return G.new_best;
    case 5: return G.buttons;
    case 6: return L.buttons;
    case 7: return G.deaths;
    case 8: return G.stomps;
    case 9: return G.demo;
    case 10: return G.timer;
    case 11: return HZ;
    case 12: return V.tiles_drawn;
    case 13: return V.tiles_total;
    case 14: return V.scroll_x;
    case 15: return V.scroll_y;
    case 16: return V.bg_px;
    case 17: return V.sprites;
    case 18: return G.ticks_frame;
    case 19: return G.p.x;
    case 20: return G.p.y;
    case 21: return G.p.vx;
    case 22: return G.p.vy;
    case 23: return G.p.ground;
    case 24: return G.p.coyote;
    case 25: return G.p.buffer;
    case 26: return G.p.rising;
    case 27: return SOL.nodes;
    case 28: return SOL.frames;
    case 29: return L.attempts;
    case 30: return L.w;
    case 31: return LH;
    case 32: return V.cam_x;
    case 33: return V.cam_y;
    case 34: return L.buildings;
    case 35: return L.gaps;
    case 36: return (int)L.seed;
    case 37: return L.goal_x;
    case 38: return G.paused;
    case 39: return COYOTE;
    case 40: return BUFFER;
    case 41: return G.ne;
    case 42: return SOL.found;
    }
    return 0;
}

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
