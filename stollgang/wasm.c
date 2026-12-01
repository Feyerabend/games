/*
 * wasm.c - the boundary to the browser. Every export that changes the
 * game also redraws the screen, so the page only has to paint it.
 */
#include "screen.h"

#define EXPORT(name) __attribute__((export_name(name)))

EXPORT("init") void w_init(uint32_t seed) { game_init(seed); screen_draw(); }
EXPORT("key") void w_key(int k) { g.preview = -1; game_key(k); screen_draw(); }
EXPORT("debug") void w_debug(int flags) { g.debug = flags; screen_draw(); }
/* Show the current level as the generator left it after `stage`; -1 ends
   it. Returns the number of stages. */
EXPORT("preview") int w_preview(int stage)
{
    int n = game_preview(stage);
    screen_draw();
    return n;
}
EXPORT("screen") const Cell *w_screen(void) { return &scr[0][0]; }
EXPORT("stat") int w_stat(int i) { return i >= 0 && i < S_N ? g.stat[i] : 0; }
EXPORT("seed") uint32_t w_seed(void) { return g.seed; }
EXPORT("state") int w_state(void) { return g.state; }
EXPORT("depth") int w_depth(void) { return g.depth; }
EXPORT("kind") int w_kind(void) { return game_level_kind(g.depth); }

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
