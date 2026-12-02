/*
 * board.h - an invented arcade board of 1975 to 1978: an 8-bit processor
 * at 2 MHz, a picture of 256 x 224 single bits in its own RAM, a hardware
 * shift register beside it, and two interrupts a frame, one when the beam
 * reaches the middle of the screen and one when it reaches the bottom.
 *
 * The game is written in C, but every operation charges the cycles its
 * instructions would take, so the program's writes land in screen memory
 * at the time they would, and the beam reads each line at its own time.
 */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>

#define SW 256                 /* pixels across */
#define SH 224                 /* visible lines */
#define ROWB 32                /* bytes a line */
#define LINE_CYC 128           /* processor cycles a line */
#define LINES 262              /* lines a frame, with blanking */
#define FRAME_CYC (LINE_CYC * LINES)
#define MID_LINE 112           /* the beam's line at the first interrupt */
#define END_LINE 224           /* ... and at the second */

/* What the processor is doing, for the timeline. */
enum { T_IDLE, T_LOGIC, T_PLAYERS, T_BALLS, T_FLAKES, T_TEXT, NTASK };
/* How a sprite is moved to a pixel that is not on a byte boundary. */
enum { SH_HW, SH_SOFT, SH_TABLE };

typedef struct { uint32_t t0, t1; uint8_t task, pad[3]; } Seg;
typedef struct { uint32_t at, start, end; uint8_t kind, pad[3]; } Irq;
#define NSEG 2048
#define NIRQ 64

typedef struct {
    uint8_t vram[SH * ROWB];   /* the picture memory */
    uint8_t out[SH * ROWB];    /* what the beam showed, the last whole frame */
    uint8_t cur[SH * ROWB];    /* the frame the beam is drawing now */
    uint8_t touched[SH * ROWB];/* task + 1 that last wrote each byte */
    uint64_t t;                /* cycles since power on */
    uint64_t scanned;          /* the next line the beam reads, counted from power on */
    uint64_t next_irq;         /* the line of the next interrupt, counted likewise */
    uint64_t pending_at;
    int pending;               /* 0, or 1 (middle) or 2 (bottom), waiting to be served */
    int task, mode;
    uint64_t seg_t0;
    uint16_t sh_reg;
    uint8_t sh_amt;
    uint32_t frames;           /* frames the beam has finished */
    uint32_t frame_start;      /* when the last finished frame began (low 32 bits) */
    uint32_t missed, late;     /* interrupts lost while busy, and served late */
    uint32_t nseg, nirq;
    Seg seg[NSEG];
    Irq irq[NIRQ];
} Board;

extern Board B;

void board_reset(void);
void cy(uint32_t n);               /* spend n cycles: time moves, the beam reads */
void set_task(int t);
void board_idle(void);             /* wait for the next interrupt */
void board_ei(void);               /* a handler ends */
int  board_take(void);             /* the pending interrupt, served now */

/* The shift register: write the amount, write data bytes, read the result. */
void    sh_amount(uint8_t a);
void    sh_data(uint8_t d);
uint8_t sh_result(void);

enum { OP_TEST, OP_DRAW, OP_ERASE };
/* A sprite wb bytes wide and rows high, at any pixel. Returns the bits that
 * were already set where it lands (a free collision test). Lines at or
 * below ymax are left alone. */
int  spr_op(int x, int y, const uint8_t *img, int wb, int rows, int op, int ymax);
int  spr_cost_row(int wb, int op, int shift);
int  pix_get(int x, int y);
void pix_set(int x, int y);
void pix_clr(int x, int y);
void put_byte(int col, int y, uint8_t v);   /* a byte-aligned store */

#endif
