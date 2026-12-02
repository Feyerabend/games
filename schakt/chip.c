/*
 * chip.c - the video chip, one colour clock at a time.
 */
#include "chip.h"

Chip C;
uint8_t scr[LINES][CLK_LINE];
uint8_t who[LINES][CLK_LINE];
uint8_t line_cycles[LINES];
uint8_t line_over[LINES];
uint8_t line_nw[LINES];
Write line_w[LINES][MAX_WRITES];

void chip_reset(void)
{
    Chip z = { 0 };
    C = z;
    C.p0 = 80; C.p1 = 40;
}

/* Is playfield pixel n (0..39) on? The left half reads PF0, PF1, PF2 in
   order; the right half reads them again, in the same order or mirrored.
   The registers are read as the beam passes, so a write in the middle of
   the line changes only the right half. */
static int pf_bit(int n)
{
    if (n >= 20) n = (C.reg[R_CTRLPF] & 1) ? 39 - n : n - 20;
    if (n < 4) return (C.reg[R_PF0] >> (3 - n)) & 1;
    if (n < 12) return (C.reg[R_PF1] >> (11 - n)) & 1;
    return (C.reg[R_PF2] >> (19 - n)) & 1;
}

static int sprite_bit(int grp, int pos, int x)
{
    int off = x - pos;
    if (off < 0) off += PIX_W;
    return off < 8 ? (grp >> (7 - off)) & 1 : 0;
}

void chip_clock(void)
{
    int l = C.line, k = C.clk;
    if (l >= 0 && l < LINES) {
        uint8_t col = 0, w = WHO_BLANK;
        if (k >= CLK_HBLANK && !(C.reg[R_VBLANK] & 2) && !(C.reg[R_VSYNC] & 2)) {
            int x = k - CLK_HBLANK;
            if (C.comb && x < 8) { col = 0; w = WHO_COMB; }
            else {
                int pf = pf_bit(x >> 2);
                int s0 = sprite_bit(C.reg[R_GRP0], C.p0, x);
                int s1 = sprite_bit(C.reg[R_GRP1], C.p1, x);
                if (s0 && pf) C.cx |= CX_P0PF;
                if (s1 && pf) C.cx |= CX_P1PF;
                if (s0 && s1) C.cx |= CX_P0P1;
                if (s0) { col = C.reg[R_COLP0]; w = WHO_P0; }
                else if (s1) { col = C.reg[R_COLP1]; w = WHO_P1; }
                else if (pf) {
                    /* score mode: the left half in player 0's colour, the right in player 1's */
                    col = (C.reg[R_CTRLPF] & 2) ? C.reg[x < 80 ? R_COLP0 : R_COLP1] : C.reg[R_COLPF];
                    w = WHO_PF;
                } else { col = C.reg[R_COLBK]; w = WHO_BK; }
            }
        }
        scr[l][k] = col;
        who[l][k] = w;
    }
    if (++C.clk == CLK_LINE) {
        C.clk = 0;
        C.comb = 0;
        if (++C.line >= LINES) C.line = LINES - 1;   /* the program starts frames with VSYNC */
    }
}

void chip_write(int reg, int val)
{
    val &= 255;
    if (C.line >= 0 && C.line < LINES && line_nw[C.line] < MAX_WRITES) {
        Write *w = &line_w[C.line][line_nw[C.line]++];
        w->clk = (uint8_t)C.clk; w->reg = (uint8_t)reg;
    }
    switch (reg) {
    case R_RESP0: C.p0 = C.clk < CLK_HBLANK ? 3 : (C.clk - CLK_HBLANK + 5) % PIX_W; return;
    case R_RESP1: C.p1 = C.clk < CLK_HBLANK ? 3 : (C.clk - CLK_HBLANK + 5) % PIX_W; return;
    case R_HMOVE: {
        int m0 = (int8_t)C.reg[R_HMP0], m1 = (int8_t)C.reg[R_HMP1];
        C.p0 = ((C.p0 + m0) % PIX_W + PIX_W) % PIX_W;
        C.p1 = ((C.p1 + m1) % PIX_W + PIX_W) % PIX_W;
        if (C.clk < CLK_HBLANK) C.comb = 1;
        return;
    }
    case R_CXCLR: C.cx = 0; return;
    default: C.reg[reg] = (uint8_t)val;
    }
}

/* A palette of our own: 16 hues by 8 brightnesses, as a 7-bit number
   hhhhlll. Hue 0 is grey. Made from a hue angle and a luma, roughly the
   way a colour television decodes them. */
uint32_t chip_rgb(int colour)
{
    int hue = (colour >> 3) & 15, lum = colour & 7;
    /* integer sine table for 16 angles, scaled by 64 */
    static const int SIN16[16] = { 0, 24, 45, 59, 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24 };
    int y = 18 + lum * 33;                       /* 18..249 */
    int sat = hue ? 52 : 0;
    int i = sat * SIN16[(hue + 4) & 15] / 64;    /* cosine */
    int q = sat * SIN16[hue & 15] / 64;
    int r = y + (i * 956 + q * 621) / 1000;
    int g = y - (i * 272 + q * 647) / 1000;
    int b = y - (i * 1106 - q * 1703) / 1000;
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}
