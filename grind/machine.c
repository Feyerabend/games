/*
 * machine.c - the board, one pixel clock at a time.
 *
 * Read machine_clock() as the wiring: a handful of signals, each an AND of
 * a few counter outputs, ORed together into the video; ANDs of the ball's
 * signal with the others set the collision flip-flops. Everything that
 * changes direction or keeps score happens in vertical blanking, in
 * frame_end(), the way a board would clock its flip-flops on the vertical
 * sync pulse.
 */
#include "machine.h"

Machine M;
uint8_t sig[FB_H][FB_W];
uint8_t win[FB_H][FB_W];

/* A hit on the paddle sends the ball off at a slope set by which eighth of
   the paddle it met: in hardware, the paddle's line counter bits 4..2 fed
   straight into the vertical motion selector. */
const int SEG_DY[8] = { -3, -2, -2, -1, 1, 2, 2, 3 };

static int iabs(int a) { return a < 0 ? -a : a; }
static int clamp(int a, int lo, int hi) { return a < lo ? lo : a > hi ? hi : a; }

/* ---- the score: four digits made of seven segments ---- */

/* The segment patterns of a 7448-style BCD decoder, bit 0 = a ... bit 6 = g:
       a
     f   b
       g
     e   c
       d
   (with tails on 6 and 9, which reads better at this size). */
static const uint8_t SEGS[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F,
};

int seg_decode(int bcd, int blank)
{
    if (blank || bcd < 0 || bcd > 9) return 0;
    return SEGS[bcd];
}

#define DIG_Y0 32
#define DIG_Y1 64
static const int DIG_X[4] = { 176, 200, 296, 320 };

/* Which segment, if any, covers a point of a 16 x 32 digit cell. In hardware
   these are gates on the low bits of the beam counters. */
static int seg_at(int x, int y)
{
    int m = 0;
    if (y < 4) m |= 1;                          /* a */
    if (x >= 12 && y < 16) m |= 2;              /* b */
    if (x >= 12 && y >= 16) m |= 4;             /* c */
    if (y >= 28) m |= 8;                        /* d */
    if (x < 4 && y >= 16) m |= 16;              /* e */
    if (x < 4 && y < 16) m |= 32;               /* f */
    if (y >= 14 && y < 18) m |= 64;             /* g */
    return m;
}

static int digit_value(int i, int *blank)
{
    int a = M.score1, b = M.played == MODE_ONE ? M.balls : M.score2;
    *blank = 0;
    switch (i) {
    case 0: *blank = a < 10; return a / 10;     /* leading zero blanked */
    case 1: return a % 10;
    case 2: *blank = b < 10; return b / 10;
    default: return b % 10;
    }
}

static int digit_on(int h, int v)
{
    if (v < DIG_Y0 || v >= DIG_Y1) return 0;
    for (int i = 0; i < 4; i++) {
        int x = h - DIG_X[i];
        if (x < 0 || x >= 16) continue;
        int blank, d = digit_value(i, &blank);
        return (seg_decode(d, blank) & seg_at(x, v - DIG_Y0)) != 0;
    }
    return 0;
}

/* ---- the one-shots ---- */

static void oneshot_line(OneShot *o, int v)
{
    if (v == FIELD0) { o->wait = o->pos; o->count = 0; o->run = 1; }
    o->on = 0;
    if (!o->run) return;
    if (o->wait > 0) { o->wait--; return; }
    o->on = 1;
    o->idx = o->count;
    if (++o->count >= o->len) o->run = 0;
}

/* ---- signals ---- */

int machine_signals(void)
{
    int h = M.h, v = M.v, s = 0;
    if (h < H_VIS0 || h >= H_VIS1 || v < V_VIS0 || v >= V_VIS1) return 0;  /* blanking */
    if ((v >= TOP0 && v < TOP1) || (v >= BOT0 && v < BOT1)) s |= SIG_WALL;
    if (h >= GATE0 && h < GATE1 && v >= FIELD0 && v < FIELD1 && !M.gap.on) s |= SIG_GATE;
    if (M.mode == MODE_ATTRACT) {
        if (h >= LEFT0 && h < LEFT1 && v >= FIELD0 && v < FIELD1) s |= SIG_LEFT;
    } else if (M.pad.on && h >= PAD0 && h < PAD1) s |= SIG_PAD;
    if (M.ball_on && M.bh < BALL && M.bv < BALL) s |= SIG_BALL;
    if (digit_on(h, v)) s |= SIG_DIGIT;
    return s;
}

/* ---- the rules, clocked in vertical blanking ---- */

int machine_speed(void)
{
    return M.rally < 4 ? 2 : M.rally < 10 ? 3 : 4;
}

/* Put the ball's counters where they will next reach zero at (x, y).
   Called at the top of a frame, with the beam at 0, 0. */
static void place_ball(int x, int y)
{
    M.bh = H_TOTAL - x; M.bh_len = H_TOTAL;
    M.bv = V_TOTAL - y; M.bv_len = V_TOTAL;
}

static void serve(void)
{
    /* the serve angle and height come from the frame counter's low bits */
    static const int DY[4] = { -2, -1, 1, 2 };
    int y = FIELD0 + 30 + (int)((M.frame * 37u) % 150u);
    M.rally = 0;
    M.dx = M.mode == MODE_ATTRACT && (M.frame & 4) ? 2 : -2;
    M.dy = DY[M.frame & 3];
    place_ball(256 - BALL / 2, y);
    M.ball_on = 1;
}

static void gate_move(void)
{
    int range;
    if (M.mode == MODE_TWO) {
        M.gap.len = 48;
        range = FIELD1 - FIELD0 - M.gap.len;
        M.gap.pos = clamp(M.pot2, 0, range);
        return;
    }
    /* one player: the gap narrows and moves faster as the score climbs */
    int level = M.mode == MODE_ONE ? M.score1 : 6;
    M.gap.len = 64 - 8 * (level / 5 < 4 ? level / 5 : 4);
    range = FIELD1 - FIELD0 - M.gap.len;
    int period = 3 - level / 8; if (period < 1) period = 1;
    int step = level >= 24 ? 2 : 1;
    if (++M.gate_wait < period) return;
    M.gate_wait = 0;
    M.gap.pos += M.gate_dir * step;
    if (M.gap.pos <= 0) { M.gap.pos = 0; M.gate_dir = 1; }
    if (M.gap.pos >= range) { M.gap.pos = range; M.gate_dir = -1; }
}

static void lose_ball(void) { M.ball_on = 0; M.dx = M.dy = 0; M.serve_wait = HZ; }

static void game_over(void)
{
    M.over = 1;
    M.mode = MODE_ATTRACT;   /* the scores stay on the screen */
    M.serve_wait = 2 * HZ;
}

static void frame_end(void)
{
    int ff = M.ff;
    M.ff_last = ff;
    M.ff = 0;
    M.frame++;
    M.moved = 0;
    M.bx = M.bx_cur; M.by = M.by_cur;
    M.bx_cur = M.by_cur = -1;

    /* keys turn the knobs a little each frame */
    int k = M.keys | M.taps;
    M.taps = 0;
    if (k & 1) M.pot1 -= 4;
    if (k & 2) M.pot1 += 4;
    if (k & 4) M.pot2 -= 4;
    if (k & 8) M.pot2 += 4;
    M.pot1 = clamp(M.pot1, 0, POT_MAX);
    M.pot2 = clamp(M.pot2, 0, FIELD1 - FIELD0 - 48);
    M.pad.pos = clamp(M.pot1, 0, POT_MAX);
    M.pad.len = PAD_LEN;
    gate_move();

    if (!M.ball_on) {
        if (M.serve_wait > 0) M.serve_wait--;
        if (M.serve_wait == 0) serve();
        return;
    }
    if (ff & FF_TOP) { M.dy = iabs(M.dy); if (!M.dy) M.dy = 1; }
    if (ff & FF_BOT) { M.dy = -iabs(M.dy); if (!M.dy) M.dy = -1; }
    if ((ff & FF_PAD) && M.dx < 0) {
        M.rally++;
        M.dx = machine_speed();
        M.dy = SEG_DY[M.hit_seg & 7];
        M.sfx |= SND_PAD;
    }
    if ((ff & FF_LEFT) && M.dx < 0) { M.dx = iabs(M.dx); M.sfx |= SND_WALL; }
    if ((ff & FF_GATE) && M.dx > 0) { M.dx = -machine_speed(); M.sfx |= SND_WALL; }
    if (ff & (FF_TOP | FF_BOT)) M.sfx |= SND_WALL;

    if (ff & FF_GOAL) {
        lose_ball();
        if (M.mode == MODE_ATTRACT) { M.serve_wait = HZ / 2; return; }
        M.sfx |= SND_GOAL;
        if (M.score1 < 99) M.score1++;
        if (M.mode == MODE_TWO && M.score1 >= 9) { M.sfx |= SND_OVER; game_over(); }
    } else if (ff & FF_MISS) {
        lose_ball();
        M.sfx |= SND_MISS;
        if (M.mode == MODE_ONE) {
            if (--M.balls <= 0) { M.balls = 0; M.sfx |= SND_OVER; game_over(); }
        } else if (M.mode == MODE_TWO) {
            if (++M.score2 >= 9) { M.sfx |= SND_OVER; game_over(); }
        }
    }
}

/* ---- the clock ---- */

static void line_end(void)
{
    M.v++;
    if (M.v == V_TOTAL) M.v = 0;
    /* the ball's vertical counter counts lines */
    if (++M.bv >= M.bv_len) { M.bv = 0; M.bv_len = V_TOTAL + M.dy; }
    oneshot_line(&M.pad, M.v);
    oneshot_line(&M.gap, M.v);
    if (M.v == 0) frame_end();
}

void machine_clock(void)
{
    int s = machine_signals();
    int h = M.h, v = M.v;

    /* collisions: the ball's signal ANDed with each of the others */
    if (s & SIG_BALL) {
        if (s & SIG_WALL) M.ff |= v < 128 ? FF_TOP : FF_BOT;
        /* the first line of contact sets the latch; later lines leave it */
        if (s & SIG_PAD) { if (!(M.ff & FF_PAD)) M.hit_seg = M.pad.idx >> 2; M.ff |= FF_PAD; }
        if (s & SIG_GATE) M.ff |= FF_GATE;
        if (s & SIG_LEFT) M.ff |= FF_LEFT;
        if (h >= GOAL0 && h < GOAL1) M.ff |= FF_GOAL;
        if (h >= LEFT0 && h < LEFT1 && M.mode != MODE_ATTRACT) M.ff |= FF_MISS;
        if (M.bx_cur < 0) { M.bx_cur = h; M.by_cur = v; }
    }

    if (h >= H_VIS0 && h < H_VIS1 && v >= V_VIS0 && v < V_VIS1) {
        int y = v - V_VIS0, x = h - H_VIS0;
        sig[y][x] = (uint8_t)s;
        win[y][x] = (uint8_t)((M.bh < BALL ? 1 : 0) | (M.bv < BALL ? 2 : 0) |
                              (M.pad.on ? 4 : 0) | (!M.gap.on && v >= FIELD0 && v < FIELD1 ? 8 : 0) |
                              (h >= PAD0 && h < PAD1 ? 16 : 0) | (h >= GATE0 && h < GATE1 ? 32 : 0));
    }

    /* the ball's horizontal counter counts clocks; once a frame, in line 0,
       one count runs short or long by dx, and the ball has moved */
    if (++M.bh >= M.bh_len) {
        M.bh = 0;
        M.bh_len = H_TOTAL;
        if (M.v == 0 && !M.moved) { M.bh_len = H_TOTAL + M.dx; M.moved = 1; }
    }

    if (++M.h == H_TOTAL) { M.h = 0; line_end(); }
}

void machine_frame(void)
{
    do machine_clock(); while (M.h != 0 || M.v != 0);
}

void machine_set_pot(int which, int value)
{
    if (which == 0) M.pot1 = clamp(value, 0, POT_MAX);
    else M.pot2 = clamp(value, 0, FIELD1 - FIELD0 - 48);
}

void machine_reset(int mode)
{
    int p1 = M.pot1, p2 = M.pot2, h = M.h, v = M.v, frame = M.frame, keys = M.keys;
    int bh = M.bh, bv = M.bv, bhl = M.bh_len, bvl = M.bv_len;
    Machine z = { 0 };
    M = z;
    /* the beam and the ball's counters run on; only the game is reset */
    M.h = h; M.v = v; M.frame = frame;
    M.bh = bh; M.bv = bv; M.bh_len = bhl ? bhl : H_TOTAL; M.bv_len = bvl ? bvl : V_TOTAL;
    M.pot1 = p1 ? p1 : POT_MAX / 2;
    M.pot2 = p2 ? p2 : 88;
    M.keys = keys;
    M.mode = mode;
    M.played = mode;
    M.balls = 3;
    M.gate_dir = 1;
    M.gap.pos = 80;
    M.gap.len = 64;
    M.pad.len = PAD_LEN;
    M.pad.pos = M.pot1;
    M.bx = M.by = M.bx_cur = M.by_cur = -1;
    M.serve_wait = mode == MODE_ATTRACT ? 1 : HZ;
}
