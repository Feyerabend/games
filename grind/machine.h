/*
 * machine.h - a ball game with no program.
 *
 * Everything here stands for a part on a board of 1970s logic: counters,
 * comparators made of gates, flip-flops and one-shot timers. The machine is
 * run one pixel clock at a time. Nothing "knows" where the ball is: the ball
 * appears wherever its own counters happen to be at zero while the beam
 * passes, and it moves because those counters run a little short or long
 * once a frame.
 */
#ifndef MACHINE_H
#define MACHINE_H

#include <stdint.h>

/* The beam. 454 clocks a line, 262 lines a frame, 60 frames a second:
   a pixel clock of 7,136,880 Hz and a line rate of 15,720 Hz. */
#define H_TOTAL 454
#define V_TOTAL 262
#define H_VIS0 64           /* first visible clock of a line */
#define H_VIS1 448          /* first clock of horizontal blanking */
#define V_VIS0 16           /* first visible line */
#define V_VIS1 256          /* first line of vertical blanking */
#define FB_W (H_VIS1 - H_VIS0)   /* 384 */
#define FB_H (V_VIS1 - V_VIS0)   /* 240 */
#define HZ 60
#define CLOCKS_PER_FRAME (H_TOTAL * V_TOTAL)

/* The court, in beam counts. */
#define TOP0 16             /* top wall: lines 16-23 */
#define TOP1 24
#define BOT0 248            /* bottom wall: lines 248-255 */
#define BOT1 256
#define FIELD0 TOP1         /* the space between the walls */
#define FIELD1 BOT0
#define LEFT0 64            /* the miss strip, and the left wall in attract */
#define LEFT1 72
#define PAD0 80             /* the paddle's column */
#define PAD1 88
#define PAD_LEN 32          /* lines */
#define GATE0 432           /* the gate wall's column */
#define GATE1 440
#define GOAL0 440           /* the goal strip behind it */
#define GOAL1 448
#define BALL 6              /* ball size, clocks and lines */
#define POT_MAX (FIELD1 - FIELD0 - PAD_LEN)   /* 192 */

/* What made a pixel white: for the views, which colour each source. */
enum {
    SIG_WALL = 1, SIG_GATE = 2, SIG_PAD = 4, SIG_BALL = 8, SIG_DIGIT = 16, SIG_LEFT = 32,
};

/* Collision flip-flops, set during the scan, read and cleared in blanking. */
enum {
    FF_TOP = 1, FF_BOT = 2, FF_PAD = 4, FF_GATE = 8, FF_GOAL = 16, FF_MISS = 32, FF_LEFT = 64,
};

/* Sound: each is a tone taken from a line-counter bit. */
enum { SND_PAD = 1, SND_WALL = 2, SND_GOAL = 4, SND_MISS = 8, SND_OVER = 16 };

enum { MODE_ATTRACT, MODE_ONE, MODE_TWO };

/* A one-shot timer started at the top of the field: it waits `pos` lines,
   then is on for `len` lines. In hardware a 555 timer whose delay is set by
   a potentiometer, followed by a small line counter. */
typedef struct {
    int pos, len;       /* inputs: delay and length, in lines */
    int wait, count;    /* the delay still to run; lines on so far */
    int run;            /* started this frame and not yet finished */
    int on, idx;        /* output for the current line, and which line of it */
} OneShot;

typedef struct {
    /* the beam */
    int h, v;
    uint32_t frame;

    /* the ball's own counters, and how long their next count runs */
    int bh, bv, bh_len, bv_len;
    int moved;          /* the short or long line has been run this frame */
    int dx, dy;         /* motion: how much short or long, in clocks and lines */
    int ball_on;        /* the serve flip-flop: ball shown and moving */

    /* paddle and gate */
    OneShot pad, gap;
    int pot1, pot2;     /* the two knobs, 0..POT_MAX */
    int keys;           /* keys standing in for the knobs: 1 up, 2 down (one); 4, 8 (two) */
    int taps;           /* keys pressed since the last frame, so a quick tap still counts */
    int gate_dir, gate_wait;

    /* flip-flops and latches */
    int ff, ff_last;    /* FF_* set this frame; and last frame's, for show */
    int hit_seg;        /* paddle line counter bits 4..2, latched on a hit */

    /* the rules: counters too, in hardware */
    int mode, over, played;   /* played: the mode of the last game, for the digits */
    int score1, score2; /* decade counters: player one's goals; player two's */
    int balls;          /* balls left, one player */
    int rally;          /* paddle hits since the serve */
    int serve_wait;     /* frames until the ball is served */
    int sfx;

    /* where the ball was first drawn last frame (-1: not drawn) */
    int bx, by, bx_cur, by_cur;
} Machine;

extern Machine M;

/* For drawing: the last whole frame as signal bits per pixel. */
extern uint8_t sig[FB_H][FB_W];
/* Where each pixel's two counter windows were, for the counters view. */
extern uint8_t win[FB_H][FB_W];

void machine_reset(int mode);
void machine_clock(void);           /* one pixel clock */
void machine_frame(void);           /* clocks until the beam is back at 0,0 */
void machine_set_pot(int which, int value);

/* Signals at the current beam position, without changing anything. */
int machine_signals(void);
/* The segments lit for a digit, a 7448-style decoder: bits a..g = 0..6. */
int seg_decode(int bcd, int blank);

/* Serve speed and the slope a paddle hit gives, by paddle line 0..31 / 4. */
int machine_speed(void);
extern const int SEG_DY[8];

#endif
