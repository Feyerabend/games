/*
 * wasm.c - the boundary to the browser.
 *
 * JavaScript calls these exports and reads the line list straight out of
 * the module's memory. No libc, no Emscripten: clang and wasm-ld only.
 */
#include "game.h"

#define EXPORT(name) __attribute__((export_name(name)))

EXPORT("init")   void w_init(uint32_t seed) { game_init(seed); }
EXPORT("start")  void w_start(void) { game_start(); }
EXPORT("input")  void w_input(int bits) { g.input = bits; }
EXPORT("debug")  void w_debug(int flags) { g.debug = flags; }
EXPORT("step")   void w_step(float dt) { game_step(dt); }
EXPORT("render") void w_render(float w, float h) { game_render(w, h); }
EXPORT("lines")  const Line *w_lines(void) { return g_lines; }
EXPORT("nlines") int w_nlines(void) { return g_nlines; }
EXPORT("radar")  const float *w_radar(void) { return g_radar; }
EXPORT("nradar") int w_nradar(void) { return g_nradar; }
EXPORT("stat")   int w_stat(int i) { return i >= 0 && i < S_N ? g_stat[i] : 0; }
EXPORT("seed")   uint32_t w_seed(void) { return g.seed; }

EXPORT("hud") float w_hud(int i)
{
    switch (i) {
    case 0: return (float)g.state;
    case 1: return (float)g.score;
    case 2: return g.shield;
    case 3: return g.speed;
    case 4: return (float)g.wave;
    case 5: return (float)game_count(OB_DRONE);
    case 6: return (float)game_count(OB_ROCK);
    case 7: return g.flash;
    case 8: return g.cool;
    case 9: return g.axis_err;
    case 10: return g.msg_timer;
    case 11: return g.form.active ? 0.0f : g.wave_timer;
    }
    return 0.0f;
}

/* The compiler may turn loops and struct copies into calls to these. */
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
