/*
 * chip.h - an invented video chip with the limits of the late 1970s.
 *
 * There is no picture memory. The chip has a handful of registers, and it
 * turns whatever they hold into colour at the instant the beam passes. To
 * draw a picture, the program must write the registers in time with the
 * beam: before the line starts for the left of the screen, in the middle of
 * the line for the right.
 *
 * Timing: 228 colour clocks a line, the first 68 of them horizontal
 * blanking, then 160 visible. The processor runs at a third of that, so a
 * line is 76 processor cycles. 262 lines a frame, 60 frames a second.
 */
#ifndef CHIP_H
#define CHIP_H

#include <stdint.h>

#define CLK_LINE 228
#define CLK_HBLANK 68
#define PIX_W 160
#define LINES 262
#define CYC_LINE 76

/* Registers. The names say what they hold; the chip is our own. */
enum {
    R_VSYNC, R_VBLANK, R_WSYNC,
    R_COLBK, R_COLPF, R_COLP0, R_COLP1,
    R_CTRLPF,           /* bit 0: right half mirrors the left; bit 1: score colours */
    R_PF0, R_PF1, R_PF2,/* playfield: 4 + 8 + 8 bits, each bit 4 pixels wide, MSB left */
    R_GRP0, R_GRP1,     /* the two 8-pixel sprites' patterns, MSB left */
    R_RESP0, R_RESP1,   /* strobes: the sprite starts where the beam is now */
    R_HMP0, R_HMP1,     /* fine motion, -8..+7 pixels, applied by HMOVE */
    R_HMOVE,            /* strobe: apply fine motion; blanks the line's first 8 pixels */
    R_CXCLR,            /* strobe: clear the collision latches */
    R_N
};

/* Collision latches, read by the program. */
enum { CX_P0PF = 1, CX_P1PF = 2, CX_P0P1 = 4 };

/* What made a pixel: for the views. */
enum { WHO_BK = 0, WHO_PF = 1, WHO_P0 = 2, WHO_P1 = 3, WHO_BLANK = 4, WHO_COMB = 5 };

#define MAX_WRITES 24

typedef struct {
    int line, clk;              /* the beam */
    uint8_t reg[R_N];
    int p0, p1;                 /* sprite positions, 0..159 */
    int cx;                     /* collision latches */
    int comb;                   /* this line had HMOVE: first 8 pixels blank */
} Chip;

extern Chip C;

/* The picture as the tube saw it, the whole signal including blanking:
   a colour index per colour clock, and what made it. */
extern uint8_t scr[LINES][CLK_LINE];
extern uint8_t who[LINES][CLK_LINE];

/* For the views: what the program did on each line. */
typedef struct { uint8_t clk, reg; } Write;
extern uint8_t line_cycles[LINES];      /* processor cycles used before WSYNC */
extern uint8_t line_over[LINES];        /* 1: the program ran past the end of the line */
extern uint8_t line_nw[LINES];
extern Write line_w[LINES][MAX_WRITES];

void chip_reset(void);
void chip_clock(void);
void chip_write(int reg, int val);
uint32_t chip_rgb(int colour);          /* 0xAABBGGRR for a 7-bit colour */

#endif
