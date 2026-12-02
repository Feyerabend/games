/*
 * vg.h - an invented vector generator and the tube it draws on.
 *
 * There is no picture memory. The processor writes a display list: a short
 * program of beam moves. The generator runs it, steering the electron beam
 * across the face of the tube in straight lines, on or off, and the
 * phosphor glows where the beam has been and fades. Symbols that never
 * change (letters, digits, the planet, the stars) are subroutines in ROM.
 *
 * Coordinates are those of the deflection converters: 0..1023 both ways,
 * y up. Time is in nanoseconds. A refresh starts on a 60 Hz pulse; if the
 * list takes longer than a sixtieth of a second, the next refresh waits for
 * the pulse after, and the picture is renewed only 30 times a second.
 */
#ifndef VG_H
#define VG_H

#include <stdint.h>

#define DAC 1024
#define PH 512                  /* the phosphor, in cells of 2 x 2 units */
#define LIST_LEN 256            /* instructions in each of the two list buffers */
#define LIST_A 0
#define LIST_B LIST_LEN
#define ROM_BASE (2 * LIST_LEN)
#define ROM_LEN 2048
#define MEM_LEN (ROM_BASE + ROM_LEN)
#define FRAME_NS 16666667LL

/* An instruction is 32 bits: op 4, intensity 4, a 12, b 12. */
enum { OP_VEC, OP_ABS, OP_SCALE, OP_JSR, OP_RTS, OP_HALT, OP_DOT };
#define INS(op, i, a, b) (((uint32_t)(op) << 28) | ((uint32_t)((i) & 15) << 24) | \
                          ((uint32_t)((a) & 4095) << 12) | (uint32_t)((b) & 4095))
static inline int ins_op(uint32_t w) { return (int)(w >> 28); }
static inline int ins_i(uint32_t w) { return (int)(w >> 24) & 15; }
static inline int ins_ua(uint32_t w) { return (int)(w >> 12) & 4095; }
static inline int ins_a(uint32_t w) { int a = (int)(w >> 12) & 4095; return a >= 2048 ? a - 4096 : a; }
static inline int ins_b(uint32_t w) { int b = (int)w & 4095; return b >= 2048 ? b - 4096 : b; }

/* Timing, in nanoseconds. */
#define T_FETCH 1000            /* every instruction */
#define T_UNIT 800              /* the beam's travel, per unit of the longer side */
#define T_SETTLE 6000           /* an absolute jump: the converters settle */

typedef struct {
    int64_t now;
    int phase;                  /* 0 waiting for the pulse, 1 fetching, 2 in an instruction */
    int pc, sp, stack[4], top;
    double x, y;                /* the beam */
    int scale;                  /* sixteenths */
    int active, pending;        /* list being drawn; newer list waiting, or -1 */
    int64_t go_at, start, t0, t1;
    double x0, y0, x1, y1, rate;/* the instruction in progress; light per ns */
    int slow;                   /* beam travel time multiplier (an experiment) */
    /* this refresh, and the last complete one */
    int64_t draw_ns, period_ns;
    int n_ins, n_vec, last_ins, last_vec, drawn;
    double lit_u, blank_u, last_lit_u, last_blank_u;
    uint32_t top_ns[LIST_LEN], last_top_ns[LIST_LEN];
    int refreshes;
} VG;

extern VG V;
extern uint32_t vmem[MEM_LEN];
extern float ph_s[PH * PH], ph_d[PH * PH], ph_prev[PH * PH];
extern uint32_t ph_rgba[PH * PH];

void vg_reset(void);
void vg_submit(int base);
void vg_run_until(int64_t t);
int64_t vg_ins_ns(uint32_t w, double x, double y, int scale);   /* how long one instruction takes */

void ph_clear(void);
void ph_begin(int64_t t0, int64_t t1, double tau_ns);
void ph_end(int smooth);

double vg_exp(double x);        /* e^x for x <= 0 */
double vg_sqrt(double x);

#endif
