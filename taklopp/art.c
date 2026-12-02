/*
 * art.c - painting the tiles and sprites with a few primitives.
 */
#include "art.h"
#include "rng.h"

uint32_t pal[NPAL];
uint8_t tile_px[T_N][TS][TS];
uint8_t spr[SP_N][MAXFRAME][SPH][SPW];

static uint32_t rgbx(uint32_t h) { return 0xFF000000u | (h & 255) << 16 | (h & 0xFF00) | (h >> 16 & 255); }

static const uint32_t base_pal[NPAL] = {
    0x000000,
    0x0b1030, 0x151b45, 0x23285a, 0x3a3068, 0x5c3a70, 0x8a4a70, 0xbe5f6a, 0xec8a5c,   /* dusk */
    0xf6f0d2, 0xd8dcff, 0xffffff,
    0x262a52, 0x161936, 0xffc65a, 0xffe09a,
    0x8e3d2e, 0x6a2a22, 0xae5640,          /* brick red */
    0xb08a4a, 0x86672f, 0xcfa863,          /* ochre */
    0x5d6b84, 0x434e66, 0x7a8aa6,          /* blue grey */
    0x3b3f4c, 0x6a7080, 0x23262e,          /* roof */
    0x22222a, 0x1a2036, 0x34406a,          /* windows */
    0xffcf6a, 0xffe2a0, 0xf0a850, 0x9cc4ff,/* lit: cycled */
    0x9a4a36, 0x6c3024, 0xc4b49c,          /* chimney */
    0x7c8692, 0x545c68, 0xa8b2be,          /* tank */
    0xe8e4dc, 0xe04848, 0x4aa8e0, 0xf0d850,
    0x9ad8ff, 0xeefaff,
    0xc8b08a, 0x8a7350, 0xffd84a,
    0x16161c, 0x34343f, 0xf0c090, 0xffffff, 0x0b0b10, 0x7a5430, 0x2a2626,
    0x26262c, 0xe8f048, 0x8a92a8, 0xc4ccdc, 0x3e8a78,
    0xfff2b0, 0xe03a3a,
};

/* ---- primitives on an index canvas ---- */
static uint8_t *cv;
static int cw, ch;
static void canvas(uint8_t *p, int w, int h) { cv = p; cw = w; ch = h; for (int i = 0; i < w * h; i++) p[i] = 0; }
static void px(int x, int y, int c) { if (x >= 0 && y >= 0 && x < cw && y < ch) cv[y * cw + x] = (uint8_t)c; }
static void rect(int x, int y, int w, int h, int c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(x + i, y + j, c); }
static void disc(int cx, int cy, int r, int c)
{
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r + r) px(cx + x, cy + y, c);
}

/* ---- tiles ---- */

static void facade(int style)
{
    int b = P_WALL + style * 3, dk = b + 1, lt = b + 2;
    rect(0, 0, 16, 16, b);
    /* courses of brick or stone: a dark joint every 4 rows, staggered */
    for (int y = 3; y < 16; y += 4) rect(0, y, 16, 1, dk);
    for (int y = 0; y < 16; y += 4)
        for (int x = ((y / 4) & 1) * 4; x < 16; x += 8) px(x, y + 1, dk), px(x, y + 2, dk);
    for (int k = 0; k < 6; k++) px((k * 7 + style * 3) % 16, (k * 5 + 2) % 16, lt);
}

static void window(int style, int lit)
{
    facade(style);
    rect(3, 2, 10, 12, P_FRAME);
    if (lit) {
        rect(4, 3, 8, 10, style == 1 ? P_LIT + 3 : P_LIT + style);   /* the ochre houses watch television */
        rect(4, 3, 8, 1, P_FRAME);
    } else {
        rect(4, 3, 8, 10, P_GLASS_DK);
        for (int i = 0; i < 4; i++) px(9 + i, 3 + i, P_GLASS_REF), px(8 + i, 3 + i, P_GLASS_REF);
    }
    rect(7, 3, 2, 10, P_FRAME);
    rect(4, 7, 8, 1, P_FRAME);
    rect(2, 14, 12, 1, P_WALL + style * 3 + 2);   /* sill */
}

static void build_tiles(void)
{
    for (int s = 0; s < 3; s++) {
        canvas(&tile_px[T_WALL_A + s][0][0], TS, TS); facade(s);
        canvas(&tile_px[T_WIN_A + s][0][0], TS, TS); window(s, 0);
        canvas(&tile_px[T_LIT_A + s][0][0], TS, TS); window(s, 1);
    }
    canvas(&tile_px[T_ROOF][0][0], TS, TS);
    rect(0, 0, 16, 16, P_ROOF);
    rect(0, 0, 16, 2, P_ROOF_LT);
    rect(0, 2, 16, 1, P_ROOF_DK);
    for (int x = 0; x < 16; x += 4) rect(x, 3, 3, 2, P_ROOF_DK);   /* dentils under the coping */
    for (int k = 0; k < 5; k++) px((k * 5) % 16, 8 + (k * 3) % 7, P_ROOF_LT);

    canvas(&tile_px[T_BRICK][0][0], TS, TS);
    rect(0, 0, 16, 16, P_BRICK);
    for (int y = 3; y < 16; y += 4) rect(0, y, 16, 1, P_MORTAR);
    for (int y = 0; y < 16; y += 4)
        for (int x = ((y / 4) & 1) * 4 + 2; x < 16; x += 8) rect(x, y, 1, 3, P_MORTAR);
    rect(0, 0, 1, 16, P_BRICK_DK);
    rect(15, 0, 1, 16, P_BRICK_DK);
    canvas(&tile_px[T_CHIMTOP][0][0], TS, TS);
    rect(1, 6, 14, 10, P_BRICK);
    for (int y = 9; y < 16; y += 4) rect(1, y, 14, 1, P_MORTAR);
    rect(0, 3, 16, 3, P_BRICK_DK);
    rect(0, 3, 16, 1, P_MORTAR);
    rect(4, 0, 3, 3, P_BRICK_DK);   /* two pots */
    rect(9, 1, 3, 2, P_BRICK_DK);

    canvas(&tile_px[T_TANK][0][0], TS, TS);
    rect(0, 0, 16, 10, P_METAL);
    rect(0, 2, 16, 1, P_METAL_DK); rect(0, 7, 16, 1, P_METAL_DK);
    rect(2, 10, 2, 6, P_METAL_DK); rect(12, 10, 2, 6, P_METAL_DK);   /* legs */
    rect(4, 12, 8, 1, P_METAL_DK);
    canvas(&tile_px[T_TANKTOP][0][0], TS, TS);
    rect(0, 4, 16, 12, P_METAL);
    rect(0, 4, 16, 2, P_METAL_LT);
    rect(0, 11, 16, 1, P_METAL_DK);
    rect(3, 2, 10, 2, P_METAL_DK);
    for (int x = 1; x < 16; x += 5) px(x, 8, P_METAL_LT);

    canvas(&tile_px[T_LINE][0][0], TS, TS);
    for (int x = 0; x < 16; x++) px(x, (x > 3 && x < 12) ? 2 : 1, P_LINE);
    rect(3, 3, 4, 6, P_CLOTH1 + 0); rect(3, 3, 1, 1, P_LINE);
    rect(10, 3, 4, 4, P_CLOTH2); rect(10, 7, 1, 4, P_CLOTH2); rect(13, 7, 1, 4, P_CLOTH2);

    canvas(&tile_px[T_AWNING][0][0], TS, TS);
    for (int x = 0; x < 16; x++) rect(x, 0, 1, 5, (x / 3) & 1 ? P_WHITE : P_RED);
    for (int x = 0; x < 16; x += 3) px(x + 1, 5, P_RED);

    canvas(&tile_px[T_GLASS][0][0], TS, TS);
    rect(0, 0, 16, 16, P_ROOF_DK);
    rect(1, 0, 14, 5, P_FRAME);
    rect(2, 1, 12, 3, P_SKY_GLASS);
    px(4, 1, P_GLINT); px(5, 1, P_GLINT); px(4, 2, P_GLINT);
    rect(7, 1, 1, 3, P_FRAME);
    /* the hole beneath the glass: you see into the dark attic */
    rect(1, 5, 14, 11, P_GLASS_DK);

    canvas(&tile_px[T_TOWER][0][0], TS, TS);
    rect(0, 0, 16, 16, P_STONE);
    for (int y = 4; y < 16; y += 5) rect(0, y, 16, 1, P_STONE_DK);
    rect(0, 0, 1, 16, P_STONE_DK);
    canvas(&tile_px[T_TOWERTOP][0][0], TS, TS);
    for (int y = 4; y < 16; y++) rect(8 - (y - 4) * 2 / 3 - 1, y, (y - 4) * 4 / 3 + 2, 1, P_ROOF_DK);
    rect(7, 0, 2, 4, P_GOLD);
    rect(6, 1, 4, 1, P_GOLD);

    canvas(&tile_px[T_ANTENNA][0][0], TS, TS);
    rect(7, 0, 1, 16, P_METAL_DK);
    rect(3, 3, 9, 1, P_METAL_DK);
    rect(4, 7, 7, 1, P_METAL_DK);
}

/* ---- sprites ---- */

/* The chimney sweep, facing right: top hat, black suit with brass
   buttons, a brush over the shoulder. Legs and arms change by frame. */
static void sweep(int f)
{
    canvas(&spr[SP_SWEEP][f][0][0], SPW, SPH);
    int bob = (f == F_RUN1 || f == F_RUN3) ? 1 : 0;
    int y0 = bob;
    /* brush over the shoulder: handle back and up, bristles behind */
    for (int i = 0; i < 9; i++) px(2 + i, 4 + y0 + i / 2 + (f == F_JUMP ? -1 : 0), P_HANDLE);
    disc(2, 4 + y0 + (f == F_JUMP ? -1 : 0), 2, P_BRISTLE);
    /* hat */
    rect(5, 0 + y0, 6, 5, P_HAT);
    rect(4, 5 + y0, 8, 1, P_HAT);
    rect(5, 4 + y0, 6, 1, P_SUIT_LT);
    /* face */
    rect(5, 6 + y0, 6, 5, P_SKIN);
    px(9, 8 + y0, P_HAT);
    px(10, 10 + y0, P_SUIT_LT);           /* soot on the cheek */
    px(5, 6 + y0, P_HAT);
    /* body */
    rect(4, 11 + y0, 8, 7, P_SUIT);
    rect(5, 11 + y0, 1, 7, P_SUIT_LT);
    px(8, 12 + y0, P_GOLD); px(8, 14 + y0, P_GOLD); px(8, 16 + y0, P_GOLD);
    /* arm: forward when running, up when jumping */
    if (f == F_JUMP) rect(11, 8 + y0, 2, 4, P_SUIT), px(12, 7 + y0, P_SKIN);
    else if (f == F_RUN1 || f == F_RUN3) rect(11, 12 + y0, 3, 2, P_SUIT), px(14, 12 + y0, P_SKIN);
    else rect(11, 12 + y0, 2, 4, P_SUIT), px(11, 16 + y0, P_SKIN);
    /* legs */
    int lx0 = 5, lx1 = 9, l0 = 6, l1 = 6;
    switch (f) {
    case F_RUN1: lx0 = 3; lx1 = 10; l0 = 5; l1 = 5; break;
    case F_RUN2: lx0 = 5; lx1 = 8; l0 = 6; l1 = 4; break;
    case F_RUN3: lx0 = 10; lx1 = 3; l0 = 5; l1 = 5; break;
    case F_RUN4: lx0 = 8; lx1 = 5; l0 = 4; l1 = 6; break;
    case F_JUMP: lx0 = 4; lx1 = 9; l0 = 4; l1 = 6; break;
    case F_FALL: lx0 = 3; lx1 = 10; l0 = 6; l1 = 5; break;
    case F_SKID: lx0 = 2; lx1 = 7; l0 = 6; l1 = 6; break;
    }
    rect(lx0, 18 + y0, 2, l0, P_SUIT);
    rect(lx1, 18 + y0, 2, l1, P_SUIT);
    rect(lx0, 17 + y0 + l0, 3, 1, P_HAT);
    rect(lx1, 17 + y0 + l1, 3, 1, P_HAT);
    if (f == F_SKID) { px(0, 22, P_WHITE); px(1, 21, P_WHITE); }
}

static void cat(int f)
{
    canvas(&spr[SP_CAT][f][0][0], SPW, SPH);
    int y = 12;                       /* standing on the bottom row */
    if (f == 2) {                     /* flattened */
        rect(2, y + 8, 12, 4, P_CAT);
        px(11, y + 9, P_CAT_EYE); px(13, y + 9, P_CAT_EYE);
        return;
    }
    rect(3, y + 3, 9, 5, P_CAT);                     /* body */
    rect(10, y + 1, 5, 4, P_CAT);                    /* head */
    px(10, y, P_CAT); px(14, y, P_CAT);              /* ears */
    px(12, y + 2, P_CAT_EYE); px(14, y + 2, P_CAT_EYE);
    int k = f & 1;
    rect(4 + k, y + 8, 1, 4, P_CAT); rect(7 - k, y + 8, 1, 4, P_CAT);
    rect(9 + k, y + 8, 1, 4, P_CAT); rect(11 - k, y + 8, 1, 4, P_CAT);
    for (int i = 0; i < 5; i++) px(2 - (i > 2), y + 3 - i + (k && i > 2), P_CAT);   /* tail up */
}

static void pigeon(int f)
{
    canvas(&spr[SP_PIGEON][f][0][0], SPW, SPH);
    int y = 8;
    rect(4, y + 4, 8, 4, P_PIGEON);
    rect(11, y + 2, 3, 3, P_PIGEON_LT);
    px(13, y + 3, P_HAT);
    px(14, y + 4, P_GOLD);
    rect(10, y + 5, 2, 2, P_PIGEON_NECK);
    rect(2, y + 5, 2, 2, P_PIGEON);                  /* tail */
    if (f == 0) { rect(5, y, 5, 4, P_PIGEON_LT); rect(6, y - 2, 3, 2, P_PIGEON_LT); }
    else rect(5, y + 7, 5, 3, P_PIGEON_LT);
}

static void misc(void)
{
    canvas(&spr[SP_BUTTON][0][0][0], SPW, SPH);
    disc(8, 8, 4, P_GOLD);
    disc(8, 8, 2, P_BRASS_LT);
    px(7, 7, P_HANDLE); px(9, 7, P_HANDLE); px(7, 9, P_HANDLE); px(9, 9, P_HANDLE);
    canvas(&spr[SP_BUTTON][1][0][0], SPW, SPH);       /* turned: an edge */
    rect(7, 4, 3, 9, P_GOLD);
    rect(8, 5, 1, 7, P_BRASS_LT);
    for (int f = 0; f < 2; f++) {
        canvas(&spr[SP_FLAG][f][0][0], SPW, SPH);
        rect(3, 2, 1, 22, P_METAL_LT);
        int c = f ? P_GOLD : P_RED;
        for (int y = 0; y < 7; y++) rect(4, 2 + y, 10 - (y > 3 ? (y - 3) * 2 : (3 - y) * 2) / 2, 1, c);
    }
    for (int f = 0; f < 2; f++) {
        canvas(&spr[SP_GOAL][f][0][0], SPW, SPH);
        /* a golden bell over the door */
        rect(5, 4 + f, 6, 6, P_GOLD);
        rect(4, 9 + f, 8, 2, P_GOLD);
        rect(6, 5 + f, 1, 4, P_BRASS_LT);
        rect(7, 2 + f, 2, 2, P_HANDLE);
        px(8, 11 + f + (f ? -1 : 1), P_HANDLE);
        rect(4, 13, 8, 11, P_HANDLE);                 /* door */
        rect(5, 14, 6, 10, P_STONE_DK);
    }
}

void art_build(void)
{
    for (int i = 0; i < NPAL; i++) pal[i] = rgbx(base_pal[i]);
    pal[0] = 0;
    build_tiles();
    for (int f = 0; f < 8; f++) sweep(f);
    for (int f = 0; f < 3; f++) cat(f);
    for (int f = 0; f < 2; f++) pigeon(f);
    misc();
}

/* Lit windows flicker like television; stars twinkle; the lights in the
   far city breathe. Only the palette changes: no pixel is redrawn. */
void pal_cycle(uint32_t frame)
{
    static const uint32_t tv[8] = { 0x9cc4ff, 0x86b0f0, 0xb0d4ff, 0x7aa0e0, 0xa8ccff, 0x9cc4ff, 0xc4e0ff, 0x80a8f0 };
    static const uint32_t lamp[4] = { 0xffcf6a, 0xffd47a, 0xffcb60, 0xffd070 };
    pal[P_LIT + 3] = rgbx(tv[(frame / 7) & 7]);
    pal[P_LIT + 0] = rgbx(lamp[(frame / 23) & 3]);
    pal[P_LIT + 2] = rgbx((frame / 90) & 1 ? 0xf0a850 : 0xe89c48);
    pal[P_TWINKLE] = rgbx(((frame / 11) % 5) == 0 ? 0x8890c0 : 0xffffff);
    uint32_t b = 0x30 * (((frame / 40) % 4) == 1);
    pal[P_NEARLIT1] = rgbx(0xffc65a - (b << 8));
    pal[P_NEARLIT2] = rgbx((frame / 60) & 1 ? 0xffe09a : 0x9cc4ff);
}
