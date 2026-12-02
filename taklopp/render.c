/*
 * render.c - a frame.
 *
 * The street is far wider than the screen, but only the tiles that come
 * into view need painting. The tiles live in a ring buffer 22 x 14 tiles
 * big, "video memory": world tile (c, r) always goes to slot
 * (c mod 22, r mod 14). Each slot remembers which world tile it holds;
 * when the camera moves on, the new column at the leading edge finds its
 * slots holding stale tiles and paints them. Usually that is nothing, or
 * one column of 12 tiles, against 240 for redrawing the screen. Then the
 * screen is a copy out of the ring starting at (camera mod ring size):
 * the "fine scroll". On the old consoles the hardware did that copy while
 * sending the picture to the television.
 *
 * Pixels are palette indices. Index 0 is see-through: the city behind
 * shows there, drawn in two layers that scroll at a quarter and half the
 * speed of the street, under a dithered dusk sky.
 */
#include "render.h"
#include "game.h"
#include "art.h"
#include "solve.h"
#include "rng.h"

View V;
uint32_t fb[FB_H][FB_W];
uint8_t vram[VR_H][VR_W];
uint8_t vram_new[VR_ROWS][VR_COLS];
static int32_t tag[VR_ROWS][VR_COLS];
static uint8_t far_h[512], near_h[1024], near_w[1024];
static uint32_t built_seed = 0xFFFFFFFFu;

void render_reset(void)
{
    for (int r = 0; r < VR_ROWS; r++)
        for (int c = 0; c < VR_COLS; c++) tag[r][c] = -1;
    V.tiles_total = 0;
}

static void skyline(void)
{
    Rng r = rng_seed(L.seed ^ 0x5151u);
    for (int x = 0; x < 512;) {
        int w = rng_int(&r, 10, 34), h = rng_int(&r, 8, 46);
        if (rng_chance(&r, 15)) h += 20;
        for (int i = 0; i < w && x < 512; i++, x++) far_h[x] = (uint8_t)(h + (rng_chance(&r, 3) ? 4 : 0) * (i == w / 2));
    }
    for (int x = 0; x < 1024;) {
        int w = rng_int(&r, 18, 48), h = rng_int(&r, 16, 70), id = rng_int(&r, 1, 250);
        for (int i = 0; i < w && x < 1024; i++, x++) { near_h[x] = (uint8_t)h; near_w[x] = (uint8_t)(i == 0 ? 0 : id); }
    }
    built_seed = L.seed;
}

/* ---- the ring buffer ---- */

static void paint_tile(int sc, int sr, int t)
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) vram[sr * 16 + y][sc * 16 + x] = tile_px[t][y][x];
}

static void update_ring(int cx, int cy)
{
    V.tiles_drawn = 0;
    for (int r = 0; r < VR_ROWS; r++)
        for (int c = 0; c < VR_COLS; c++) vram_new[r][c] = 0;
    int c0 = cx >> 4, c1 = (cx + FB_W - 1) >> 4, r0 = cy >> 4, r1 = (cy + FB_H - 1) >> 4;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            int sc = c % VR_COLS, sr = r % VR_ROWS;
            int32_t want = r * 1024 + c;
            if (tag[sr][sc] == want) continue;
            paint_tile(sc, sr, tile_at(c, r));
            tag[sr][sc] = want;
            vram_new[sr][sc] = 1;
            V.tiles_drawn++;
        }
    V.tiles_total += V.tiles_drawn;
}

/* ---- the city behind ---- */

static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

static inline int background(int x, int y, int cx, int cy, int far_top, int near_top, int nwx)
{
    if (y >= near_top) {
        int id = near_w[nwx & 1023];
        int ly = y - near_top, lx = (x + cx / 2) & 1023;
        if (id && ly > 3 && (lx % 5) < 2 && (ly % 6) < 3 && ((id * 31 + lx / 5 * 7 + ly / 6 * 13) % 11) == 0)
            return ((id + lx / 5) & 3) == 0 ? P_NEARLIT2 : P_NEARLIT1;
        return P_NEAR;
    }
    if (y >= far_top) return P_FAR;
    /* sky: eight bands, ordered dither between them */
    int sy = y + 40 - cy / 8;
    int v = sy * 8 * 16 / (FB_H + 40);
    int band = (v >> 4) + ((v & 15) > bayer[y & 3][x & 3]);
    if (band > 7) band = 7;
    if (band < 0) band = 0;
    if (sy < 120) {
        uint32_t sx = (uint32_t)((x + cx / 8) & 1023);
        uint32_t h = hash3(sx, (uint32_t)sy, 77);
        if ((h & 511) == 0) return (h >> 9) & 1 ? P_TWINKLE : P_STAR;
    }
    return P_SKY + band;
}

static void compose(int cx, int cy)
{
    int far_top[FB_W], near_top[FB_W], nwx[FB_W];
    for (int x = 0; x < FB_W; x++) {
        far_top[x] = 128 - cy / 6 - far_h[(x + cx / 4) & 511];
        nwx[x] = (x + cx / 2) & 1023;
        near_top[x] = 168 - cy / 3 - near_h[nwx[x]];
    }
    V.scroll_x = cx % VR_W;
    V.scroll_y = cy % VR_H;
    V.bg_px = 0;
    /* the moon, far away: it hardly moves */
    int mx = 250 - cx / 40 % 400, my = 34 - cy / 16;
    for (int y = 0; y < FB_H; y++) {
        const uint8_t *row = vram[(cy + y) % VR_H];
        uint32_t *out = fb[y];
        int vx = V.scroll_x;
        for (int x = 0; x < FB_W; x++, vx = vx + 1 == VR_W ? 0 : vx + 1) {
            int i = row[vx];
            if (!i) {
                int dx = x - mx, dy = y - my;
                if (dx * dx + dy * dy < 90 && (dx + 4) * (dx + 4) + (dy - 2) * (dy - 2) >= 70 && y < near_top[x] && y < far_top[x]) i = P_MOON;
                else i = background(x, y, cx, cy, far_top[x], near_top[x], nwx[x]);
                V.bg_px++;
            }
            out[x] = pal[i];
        }
    }
}

/* ---- sprites ---- */

static void sprite(int id, int f, int x, int y, int flip)
{
    V.sprites++;
    for (int j = 0; j < SPH; j++) {
        int yy = y + j;
        if ((unsigned)yy >= FB_H) continue;
        for (int i = 0; i < SPW; i++) {
            int c = spr[id][f][j][flip ? SPW - 1 - i : i];
            int xx = x + i;
            if (c && (unsigned)xx < FB_W) fb[yy][xx] = pal[c];
        }
    }
}

static void box(int x, int y, int w, int h, uint32_t c)
{
    for (int i = 0; i < w; i++) {
        if ((unsigned)(x + i) < FB_W) {
            if ((unsigned)y < FB_H) fb[y][x + i] = c;
            if ((unsigned)(y + h - 1) < FB_H) fb[y + h - 1][x + i] = c;
        }
    }
    for (int j = 0; j < h; j++)
        if ((unsigned)(y + j) < FB_H) {
            if ((unsigned)x < FB_W) fb[y + j][x] = c;
            if ((unsigned)(x + w - 1) < FB_W) fb[y + j][x + w - 1] = c;
        }
}

static void dot(int x, int y, uint32_t c)
{
    if ((unsigned)x < FB_W && (unsigned)y < FB_H) fb[y][x] = c;
}

static uint32_t rgba(uint32_t h) { return 0xFF000000u | (h & 255) << 16 | (h & 0xFF00) | (h >> 16 & 255); }

static void debug_boxes(int cx, int cy, int ppx, int ppy)
{
    uint32_t grid = rgba(0x404860), cyan = rgba(0x40e0ff), red = rgba(0xff4040), green = rgba(0x60ff80), yel = rgba(0xffd84a);
    for (int y = (16 - cy % 16) % 16; y < FB_H; y += 16)
        for (int x = 0; x < FB_W; x += 2) dot(x, y, grid);
    for (int x = (16 - cx % 16) % 16; x < FB_W; x += 16)
        for (int y = 0; y < FB_H; y += 2) dot(x, y, grid);
    for (int r = cy >> 4; r <= (cy + FB_H) >> 4; r++)
        for (int c = cx >> 4; c <= (cx + FB_W) >> 4; c++) {
            int f = flags_at(c, r), sx = c * 16 - cx, sy = r * 16 - cy;
            if (f & F_ONEWAY) for (int i = 0; i < 16; i++) dot(sx + i, sy, cyan), dot(sx + i, sy + 1, cyan);
            if (f & F_HAZARD) box(sx + 1, sy + 1, 14, 14, red);
        }
    box(ppx, ppy, PW, PH, green);
    for (int i = 0; i < G.ne; i++) {
        const Enemy *e = &G.e[i];
        if (!e->alive) continue;
        int ex = (e->x >> 8) - cx, ey = (e->y >> 8) - cy;
        if (e->kind == EN_CAT) box(ex - 7, ey - 10, 14, 10, red);
        else box(ex - 6, ey - 4, 12, 8, red);
    }
    /* the camera's dead zone and the point it frames */
    for (int y = 0; y < FB_H; y += 3) dot(140, y, yel), dot(180, y, yel);
    int fx = (G.p.x >> 8) + PW / 2 + (G.lead >> 8) - cx;
    for (int k = -3; k <= 3; k++) dot(fx + k, ppy - 6, yel), dot(fx, ppy - 6 + k, yel);
}

static void debug_new_tiles(int cx, int cy)
{
    uint32_t yel = rgba(0xffd84a), mag = rgba(0xff40ff);
    for (int r = cy >> 4; r <= (cy + FB_H - 1) >> 4; r++)
        for (int c = cx >> 4; c <= (cx + FB_W - 1) >> 4; c++)
            if (vram_new[r % VR_ROWS][c % VR_COLS]) box(c * 16 - cx, r * 16 - cy, 16, 16, yel);
    /* where the ring wraps: the seam crosses the screen as you scroll */
    int sx = (VR_W - V.scroll_x) % VR_W, sy = (VR_H - V.scroll_y) % VR_H;
    for (int y = 0; y < FB_H; y += 2) dot(sx, y, mag);
    for (int x = 0; x < FB_W; x += 2) dot(x, sy, mag);
}

static void debug_solver(int cx, int cy)
{
    uint32_t path = rgba(0x60ff80), hold = rgba(0xffffff), tap = rgba(0x40e0ff);
    for (int k = 0; k + 1 < SOL.npath; k++) {
        int x0 = SOL.px[k] - cx, y0 = SOL.py[k] - cy, x1 = SOL.px[k + 1] - cx, y1 = SOL.py[k + 1] - cy;
        int n = (x1 - x0 < 0 ? x0 - x1 : x1 - x0) + (y1 - y0 < 0 ? y0 - y1 : y1 - y0) + 1;
        for (int i = 0; i <= n; i++) dot(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, path);
    }
    /* where a jump from here would go: button held, and tapped */
    if (G.state != ST_PLAY) return;
    int dir = G.input & (IN_LEFT | IN_RIGHT);
    for (int kind = 0; kind < 2; kind++) {
        Body b = G.p;
        b.held = 0;
        for (int f = 0; f < 80; f++) {
            int in = dir | (kind == 0 || f < 3 ? IN_JUMP : 0);
            int ev = body_step(&b, in);
            if (f % 2 == 0) dot((b.x >> 8) + PW / 2 - cx, (b.y >> 8) + PH - cy, kind ? tap : hold);
            if ((ev & (EV_LAND | EV_FELL | EV_HAZARD)) && f > 2) break;
        }
    }
}

void render_frame(void)
{
    if (built_seed != L.seed) { skyline(); render_reset(); }
    pal_cycle(G.frame);
    float a = G.alpha;
    int cx = (int)((G.pcam_x + (G.cam_x - G.pcam_x) * a) / SUB);
    int cy = (int)((G.pcam_y + (G.cam_y - G.pcam_y) * a) / SUB);
    V.cam_x = cx;
    V.cam_y = cy;
    V.sprites = 0;
    update_ring(cx, cy);
    compose(cx, cy);

    /* things on the roofs */
    for (int i = 0; i < L.nthing; i++) {
        const Thing *t = &L.th[i];
        int x = t->x - cx, y = t->y - cy;
        if (x < -24 || x > FB_W + 24 || y < -24 || y > FB_H + 24) continue;
        switch (t->kind) {
        case TH_BUTTON:
            if (!G.got[i]) sprite(SP_BUTTON, ((G.frame + i * 7) / 12) % 3 == 2, x - 8, y - 8, 0);
            break;
        case TH_CHECK: sprite(SP_FLAG, G.got[i] ? 1 : 0, x - 3, y - 24, 0); break;
        case TH_GOAL: sprite(SP_GOAL, G.state == ST_CLEAR ? (G.frame / 8) & 1 : 0, x - 8, y - 24, 0); break;
        }
    }
    for (int i = 0; i < G.ne; i++) {
        const Enemy *e = &G.e[i];
        if (!e->alive && !e->squash) continue;
        int x = (e->x >> 8) - cx, y = (e->y >> 8) - cy;
        if (e->kind == EN_CAT) sprite(SP_CAT, e->alive ? (G.frame / 10) & 1 : 2, x - 8, y - 24, e->vx < 0);
        else sprite(SP_PIGEON, e->alive ? (G.frame / 6) & 1 : 1, x - 8, y - 12, e->vx < 0);
    }

    /* the sweep, drawn between his last two positions */
    int ppx = (int)((G.pp.x + (G.p.x - G.pp.x) * a) / SUB) - cx;
    int ppy = (int)((G.pp.y + (G.p.y - G.pp.y) * a) / SUB) - cy;
    int blink = G.state == ST_INTRO && (G.timer / 6) & 1;
    if (G.state != ST_DEAD && !blink) sprite(SP_SWEEP, G.anim, ppx - 3, ppy + PH - SPH, G.p.face < 0);
    for (int i = 0; i < G.np; i++) {
        const Part *q = &G.part[i];
        int x = (q->x >> 8) - cx, y = (q->y >> 8) - cy;
        dot(x, y, pal[q->col]);
        if (q->life * 2 > q->max) dot(x + 1, y, pal[q->col]);
    }

    switch (V.mode) {
    case VIEW_BOXES: debug_boxes(cx, cy, ppx, ppy); break;
    case VIEW_NEWTILES: debug_new_tiles(cx, cy); break;
    case VIEW_SOLVER: debug_solver(cx, cy); break;
    }
}
