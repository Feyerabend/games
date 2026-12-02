/*
 * sprites.c - painting the sprites. No image files: every tree, sign and
 * car is a few rectangles, discs and triangles, shaded with the light from
 * the upper left and roughened with a position hash.
 */
#include "sprites.h"
#include "raster.h"
#include "rng.h"

uint32_t atlas[ATLAS];

Sprite SP[SP_N] = {
    [SP_PINE]   = { 0, 40, 84, 4.6f, 0.5f },
    [SP_OAK]    = { 0, 56, 64, 6.4f, 0.6f },
    [SP_BUSH]   = { 0, 36, 20, 2.8f, 0 },
    [SP_ROCK]   = { 0, 40, 24, 3.2f, 1.3f },
    [SP_LAMP]   = { 0, 16, 96, 1.2f, 0.2f },
    [SP_CHEV]   = { 0, 32, 44, 2.2f, 0.15f },
    [SP_BOARD]  = { 0, 96, 64, 9.0f, 4.2f },
    [SP_GANTRY] = { 0, 192, 72, 17.0f, 0 },
};

uint32_t car_colors[NCOLORS] = { 0xd8262b, 0x2b62d8, 0xf0c020, 0x2a9a4a, 0xf07a20, 0x8a3ac0, 0xe8e8ea, 0x7fe8ff };

static uint32_t *cur;
static int cw, ch, curid;

static void begin(int id)
{
    curid = id;
    cw = SP[id].w;
    ch = SP[id].h;
    cur = atlas + SP[id].off;
}

static void put(int x, int y, uint32_t c)
{
    if ((unsigned)x < (unsigned)cw && (unsigned)y < (unsigned)ch) cur[y * cw + x] = c;
}

/* a little noise, fixed per pixel */
static uint32_t rough(uint32_t c, int x, int y, int amount)
{
    int n = (int)(hash3((uint32_t)x, (uint32_t)y, (uint32_t)curid) % (uint32_t)(2 * amount + 1)) - amount;
    return shade(c, 256 + n);
}

static void rect(int x0, int y0, int x1, int y1, uint32_t c)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) put(x, y, c);
}

/* Disc lit from the upper left: brighter toward (-1, -1). */
static void ball(float cx, float cy, float r, uint32_t c, int clipy)
{
    for (int y = (int)(cy - r); y <= (int)(cy + r); y++)
        for (int x = (int)(cx - r); x <= (int)(cx + r); x++) {
            float dx = (x + 0.5f - cx) / r, dy = (y + 0.5f - cy) / r;
            if (dx * dx + dy * dy > 1 || y >= clipy) continue;
            int f = 256 - (int)((dx + dy) * 60);
            put(x, y, rough(shade(c, f), x, y, 28));
        }
}

/* Filled triangle by edge functions; left of `mid` lit, right in shade. */
static void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c, float mid)
{
    int minx = (int)(x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2));
    int maxx = (int)(x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2)) + 1;
    int miny = (int)(y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2));
    int maxy = (int)(y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2)) + 1;
    float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) return;
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = (x1 - px) * (y2 - py) - (y1 - py) * (x2 - px);
            float w1 = (x2 - px) * (y0 - py) - (y2 - py) * (x0 - px);
            float w2 = (x0 - px) * (y1 - py) - (y0 - py) * (x1 - px);
            if (area < 0) { w0 = -w0; w1 = -w1; w2 = -w2; }
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            int f = px < mid ? 290 : 200;
            put(x, y, rough(shade(c, f), x, y, 30));
        }
}

static void pine(void)
{
    begin(SP_PINE);
    rect(18, 70, 22, 84, hex(0x5a3a22));
    uint32_t g = hex(0x2f6b34);
    for (int t = 0; t < 4; t++) {
        float top = 2 + t * 16, bot = 30 + t * 15, hw = 9 + t * 3.5f;
        tri(20, top, 20 - hw, bot, 20 + hw, bot, shade(g, 256 - t * 12), 20);
    }
}

static void oak(void)
{
    begin(SP_OAK);
    rect(25, 38, 31, 64, hex(0x5b4126));
    rect(25, 38, 27, 64, hex(0x6e5032));
    uint32_t g = hex(0x4a8a3a);
    ball(28, 36, 14, shade(g, 220), 99);
    ball(16, 28, 13, g, 99);
    ball(40, 28, 13, shade(g, 235), 99);
    ball(28, 18, 16, shade(g, 270), 99);
}

static void bush(void)
{
    begin(SP_BUSH);
    uint32_t g = hex(0x3f7f35);
    ball(10, 14, 8, g, 20);
    ball(26, 14, 8, shade(g, 230), 20);
    ball(18, 10, 10, shade(g, 260), 20);
}

static void rock(void)
{
    begin(SP_ROCK);
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 40; x++) {
            float dx = (x - 20) / 19.5f, dy = (y - 24) / 23.0f;
            if (dx * dx + dy * dy > 1) continue;
            int f = 300 - (int)(x * 3) - (24 - y) * 0 + (y < 8 ? 20 : 0);
            put(x, y, rough(shade(hex(0x8a8580), f), x / 3, y / 3, 30));
        }
}

static void lamp(void)
{
    begin(SP_LAMP);
    uint32_t m = hex(0x8c9298);
    rect(2, 9, 5, 96, m);
    rect(2, 9, 3, 96, hex(0xb8bec4));
    rect(2, 7, 14, 10, m);
    rect(9, 10, 15, 13, hex(0xfff2c0));
}

static void chevron(void)
{
    begin(SP_CHEV);
    rect(15, 28, 18, 44, hex(0x707070));
    rect(0, 0, 32, 28, hex(0x202020));
    rect(2, 2, 30, 26, hex(0xf2c418));
    for (int c = 0; c < 2; c++) {
        int cx = 7 + c * 10;
        for (int y = 4; y < 24; y++) {
            int d = y - 14;
            if (d < 0) d = -d;
            int off = (10 - d) / 2;
            rect(cx + off, y, cx + off + 4, y + 1, hex(0x181818));
        }
    }
}

static void board(void)
{
    begin(SP_BOARD);
    rect(14, 40, 18, 64, hex(0x6a6a6a));
    rect(78, 40, 82, 64, hex(0x6a6a6a));
    rect(0, 0, 96, 42, hex(0x2a2a2a));
    static const uint32_t band[5] = { 0x2b2d6e, 0x7a2f7a, 0xd0485a, 0xf08a3a, 0xf8d050 };
    for (int y = 3; y < 39; y++) rect(3, y, 93, y + 1, hex(band[(y - 3) * 5 / 36]));
    for (int y = 3; y < 39; y++)
        for (int x = 3; x < 93; x++) {
            float dx = x - 66, dy = y - 30;
            if (dx * dx + dy * dy < 150 && ((y >> 1) & 1)) put(x, y, hex(0xfff0a0));
        }
    /* a road vanishing to the horizon */
    tri(30, 20, 10, 39, 50, 39, hex(0x303030), 0);
    for (int y = 24; y < 39; y += 4) rect(29, y, 31, y + 2, hex(0xf0f0f0));
}

static void gantry(void)
{
    begin(SP_GANTRY);
    uint32_t m = hex(0x9098a0);
    rect(6, 0, 14, 72, m);
    rect(178, 0, 186, 72, m);
    rect(6, 0, 8, 72, hex(0xc8d0d8));
    rect(178, 0, 180, 72, hex(0xc8d0d8));
    rect(6, 4, 186, 26, hex(0xc02020));
    for (int y = 7; y < 23; y++)
        for (int x = 10; x < 182; x++)
            put(x, y, (((x - 10) / 6 + (y - 7) / 6) & 1) ? hex(0x101010) : hex(0xf4f4f4));
}

/* The rear of a car. frame 0 turning left, 1 straight, 2 turning right:
   the cabin shifts and one flank shows. */
static void car(int color, int frame)
{
    begin(CAR_SPRITE(color, frame));
    uint32_t base = hex(car_colors[color]);
    int sh = (frame - 1) * 3;
    /* tyres */
    rect(3, 27, 14, 36, hex(0x181818));
    rect(50, 27, 61, 36, hex(0x181818));
    /* body */
    for (int y = 13; y < 30; y++)
        for (int x = 1; x < 63; x++) {
            if (y < 15 && (x < 3 || x > 60)) continue;
            put(x, y, shade(base, 290 - (y - 13) * 7));
        }
    /* the flank that shows when the car points away */
    if (frame == 0) rect(59, 14, 63, 29, shade(base, 150));
    if (frame == 2) rect(1, 14, 5, 29, shade(base, 150));
    rect(2, 27, 62, 31, hex(0x2a2a2a));
    /* tail lights and plate */
    rect(4, 17, 15, 22, hex(0x9a0c0c));
    rect(49, 17, 60, 22, hex(0x9a0c0c));
    rect(5, 18, 14, 20, hex(0xff3a2a));
    rect(50, 18, 59, 20, hex(0xff3a2a));
    rect(26, 21, 38, 26, hex(0xe8e8e0));
    for (int x = 28; x < 37; x += 2) put(x, 23, hex(0x303030));
    /* cabin, narrowing upward, with the rear window */
    for (int y = 2; y < 14; y++) {
        int hw = 18 + (y - 2) * 9 / 10;
        int c = 32 + sh;
        for (int x = c - hw; x < c + hw; x++) {
            int inside = y > 3 && x > c - hw + 2 && x < c + hw - 3;
            uint32_t col;
            if (!inside) col = shade(base, 230);
            else {
                col = mix(hex(0x1c2a3c), hex(0x5a7088), (13 - y) * 14);
                if (((x - c) + (y * 2)) % 19 == 0) col = hex(0x9ab0c4);   /* a glint */
            }
            put(x, y, col);
        }
    }
    /* spoiler */
    rect(1, 10, 63, 13, shade(base, 150));
    rect(10, 13, 12, 15, hex(0x202020));
    rect(52, 13, 54, 15, hex(0x202020));
}

void sprites_build(void)
{
    int off = 0;
    for (int i = 1; i < SP_N; i++) {
        if (i >= SP_CAR) { SP[i].w = 64; SP[i].h = 36; SP[i].ww = 2.0f; SP[i].hit = 0; }
        SP[i].off = off;
        off += SP[i].w * SP[i].h;
    }
    for (int i = 0; i < off && i < ATLAS; i++) atlas[i] = 0;
    pine(); oak(); bush(); rock(); lamp(); chevron(); board(); gantry();
    for (int c = 0; c < NCOLORS; c++)
        for (int f = 0; f < 3; f++) car(c, f);
}
