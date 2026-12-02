/*
 * cart.h - the cartridge: 128 bytes of RAM, a ROM of tables and patterns,
 * and the program that races the beam.
 */
#ifndef CART_H
#define CART_H

#include <stdint.h>
#include "chip.h"

/* The frame, in lines. */
#define L_VSYNC 3
#define L_VBLANK 37
#define L_SCORE 16
#define L_CAVE 176
#define L_OVER 30
#define TOP_VISIBLE (L_VSYNC + L_VBLANK)          /* 40 */
#define TOP_CAVE (TOP_VISIBLE + L_SCORE)           /* 56 */
#define TOP_OVER (TOP_CAVE + L_CAVE)               /* 232 */

#define ZONE 44                 /* four zones of 44 lines */
#define NZONES 4
#define ROWS 512                /* rows of 4 lines in ROM: 2048 lines, then the shaft repeats */
#define WORLD (ROWS * 4)
#define OBJ_GAP 60              /* an object every 60 lines: never two in one zone */
#define OBJ_OFF 20
#define NOBJ 34
#define PLAYER_S 30             /* the player's first line in the cave */
#define SPR_H 16                /* sprites are 8 rows, each drawn on two lines */

/* Every byte the game remembers. A real cartridge of this kind had 128
   bytes of RAM for everything, stack included; this must fit too. */
typedef struct {
    uint8_t state;              /* ST_* */
    uint8_t frame;
    uint8_t scroll_lo, scroll_hi;   /* world line at the top of the cave */
    uint8_t sub;                /* sixteenths of a line */
    uint8_t speed;              /* sixteenths of a line a frame */
    uint8_t px;                 /* player x */
    uint8_t p0c, p0f;           /* its coarse count and fine motion */
    uint8_t pat0;               /* which pattern the player shows */
    uint8_t lives;
    uint8_t gems;               /* BCD */
    uint8_t depth;              /* BCD, tens of metres */
    uint8_t deep;               /* the same, binary, stops at 255 */
    uint8_t depth_count;        /* lines towards the next ten metres */
    uint8_t timer;
    uint8_t input;
    uint8_t held;               /* last frame's input, to see a key go down */
    uint8_t buf[2][6];          /* a row of playfield: left PF0 PF1 PF2, right PF0 PF1 PF2 */
    uint8_t cur;                /* which buffer is being drawn */
    uint8_t pending;            /* bytes of the next row still to fetch */
    uint8_t fetch_lo, fetch_hi; /* the row being fetched */
    uint8_t zone_x[NZONES];     /* each zone's object: x */
    uint8_t zone_y[NZONES];     /* its top line in the zone, signed */
    uint8_t zone_t[NZONES];     /* its kind, OBJ_NONE for none */
    uint8_t zone_j[NZONES];     /* which object */
    uint8_t zone_c[NZONES];     /* coarse count for positioning */
    uint8_t zone_f[NZONES];     /* fine motion */
    uint8_t zone_pf[NZONES];    /* the rock's colour */
    uint8_t taken[(NOBJ + 7) / 8];  /* objects picked up */
    uint8_t score_l[5], score_r[5]; /* digits as PF1 bytes, row by row */
    uint8_t lifebar;            /* lives as PF0 bits */
    uint8_t ptr0[2], ptr1[2];   /* pattern pointers, as a real kernel keeps them */
    uint8_t cx;                 /* the collision latches read in overscan */
    uint8_t sfx;
    uint8_t flags;              /* the experiments, F_* */
    uint8_t late;               /* 0..2: fetches moved before the mid-line writes */
    uint8_t tmp[3];
} Ram;

extern Ram R;

enum { F_SYMMETRIC = 1, F_NOREPOS = 2, F_OVERRUN = 4 };
enum { SND_GEM = 1, SND_CRASH = 2, SND_OVER = 4, SND_START = 8 };
enum { ST_TITLE, ST_PLAY, ST_CRASH, ST_OVER };
enum { OBJ_GEM, OBJ_BAT, OBJ_NONE = 255 };
enum { IN_LEFT = 1, IN_RIGHT = 2, IN_DOWN = 4, IN_FIRE = 8 };

/* What each line of the frame was for: for the views. */
enum { K_SYNC, K_LOGIC, K_POS, K_SCORE, K_SEAM_A, K_SEAM_B, K_CAVE, K_OVER };
extern uint8_t line_kind[LINES];

/* The ROM. */
extern uint8_t rom_pf[ROWS][6];
extern uint8_t rom_wall[ROWS][2];          /* left and right wall widths, in playfield pixels */
extern uint8_t rom_obj_x[NOBJ], rom_obj_t[NOBJ];

void cart_build(uint32_t seed);            /* make the ROM */
void cart_reset(void);                     /* power on: the title */
void cart_start(void);                     /* a new game */
void cart_frame(void);                     /* one whole frame */
int cart_scroll(void);

/* For the panel and the tests. */
extern int last_frame_lines;
extern int cave_cycles_max;
extern int fetch_misses;
int ram_bytes(void);
const char *ram_field(int i);              /* the name of the field byte i belongs to */
int ram_index(int i);                      /* and its index in that field */
int pos_landing(int c0, int q);            /* where a sprite lands after a coarse loop */
void pos_pick(int c0, int x, int qmax, uint8_t *q, uint8_t *f);

#define C0_PLAYER 9
#define C0_OBJECT 23

#endif
