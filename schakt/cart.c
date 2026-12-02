/*
 * cart.c - the cartridge.
 *
 * The program has no picture to draw into. It keeps 89 bytes of state, and
 * on every visible line it writes the chip's registers in time with the
 * beam. The processor is not interpreted instruction by instruction; the
 * kernel is C, and every operation charges the cycles its 6502-style
 * instruction would take, while the chip runs three colour clocks for each.
 * So a write lands on the colour clock where it would land on the machine.
 *
 * Charged: the visible lines (score and cave), the sprite positioning
 * lines, the strobes. Not charged: the game rules, which run in vertical
 * blanking and overscan, where a real program has some 6,000 cycles to
 * spare. Those are plain C.
 */
#include "cart.h"

Ram R;
uint8_t line_kind[LINES];
uint8_t rom_pf[ROWS][6];
uint8_t rom_wall[ROWS][2];
uint8_t rom_obj_x[NOBJ], rom_obj_t[NOBJ];
int last_frame_lines, cave_cycles_max, fetch_misses;

typedef char ram_fits_in_128[sizeof(Ram) <= 128 ? 1 : -1];

/* ---------------- the processor, as a cycle counter ---------------- */

static int kc;          /* cycles since this line began */
static int kl;          /* the line it began on */
static int fl;          /* lines since the frame began */

static void tick(void)
{
    chip_clock();
    if (C.clk == 0) fl++;
}

static void cy(int n)
{
    kc += n;
    for (int i = 0; i < 3 * n; i++) tick();
}

static void line_start(int kind)
{
    kc = 0;
    kl = fl < LINES ? fl : LINES - 1;
    line_kind[kl] = (uint8_t)kind;
}

static void wr(int reg, int v)     /* sta: 3 cycles, the write lands at the end */
{
    cy(3);
    chip_write(reg, v);
}

static void wsync(void)            /* sta WSYNC: halt until the line ends */
{
    cy(3);
    chip_write(R_WSYNC, 0);
    line_cycles[kl] = (uint8_t)(kc > 255 ? 255 : kc);
    line_over[kl] = kc > CYC_LINE;
    while (C.clk != 0) tick();
}

/* ---------------- tables in ROM ---------------- */

static const uint8_t FONT[10][5] = {
    {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,3,1,7}, {5,5,7,1,1},
    {7,4,7,1,7}, {7,4,7,5,7}, {7,1,2,2,2}, {7,5,7,5,7}, {7,5,7,1,7}
};

enum { PAT_NONE, PAT_MINER, PAT_BOOM_A, PAT_BOOM_B, PAT_GEM, PAT_BAT_A, PAT_BAT_B, PAT_N };
static const uint8_t PAT[PAT_N][8] = {
    {0,0,0,0,0,0,0,0},
    {0x3C,0x7E,0x18,0x3C,0x7E,0x3C,0x24,0x66},
    {0x92,0x54,0x38,0xEE,0x38,0x54,0x92,0x00},
    {0x44,0x10,0xAA,0x54,0xAA,0x10,0x44,0x00},
    {0x18,0x3C,0x7E,0xFF,0x7E,0x3C,0x18,0x00},
    {0x81,0xC3,0xFF,0x7E,0x3C,0x18,0x00,0x00},
    {0x00,0x18,0x3C,0x7E,0xFF,0xC3,0x81,0x00},
};

/* colours: hue << 3 | brightness */
#define COL_BK 0
#define COL_PLAYER 119
#define COL_GEM 78
#define COL_BAT 20
#define COL_SCORE_L 78
#define COL_SCORE_R 6
static const uint8_t STRATA[4] = { 123, 115, 11, 99 };

static int isin(int a)             /* a sine of sorts: 256 steps a turn, -64..64 */
{
    a &= 255;
    int t = a & 127, v = t * (128 - t) / 64;
    return a < 128 ? v : -v;
}

static uint32_t rng;
static uint32_t rnd(void)
{
    rng = rng * 1664525u + 1013904223u;
    return rng >> 16;
}

void cart_build(uint32_t seed)
{
    rng = seed * 2654435761u + 12345u;
    int ph1 = rnd() & 255, ph2 = rnd() & 255, ph3 = rnd() & 255;
    for (int row = 0; row < ROWS; row++) {
        /* the shaft's centre and width, in 64ths of a playfield pixel */
        int c = 20 * 64 + 5 * isin(row * 3 / 2 + ph1) + 2 * isin(row * 7 / 2 + ph2);
        int g = 12 * 64 + 4 * isin(row * 5 / 2 + ph3);
        if (row < 24) g += (24 - row) * 48;            /* wide at the mouth */
        c = (c + 32) / 64; g = (g + 32) / 64;
        int lw = c - g / 2, rw = 40 - lw - g;
        uint32_t h = ((uint32_t)(row >> 1) + seed) * 2654435761u;
        lw += (h >> 28) & 1;                           /* rough rock */
        rw += (h >> 24) & 1;
        if (lw < 1) lw = 1;
        if (rw < 1) rw = 1;
        rom_wall[row][0] = (uint8_t)lw;
        rom_wall[row][1] = (uint8_t)rw;
        uint8_t b[6] = { 0 };
        for (int n = 0; n < 40; n++) {
            if (!(n < lw || n >= 40 - rw)) continue;
            int half = n >= 20 ? 3 : 0, m = n % 20;
            if (m < 4) b[half] |= (uint8_t)(1 << (3 - m));
            else if (m < 12) b[half + 1] |= (uint8_t)(1 << (11 - m));
            else b[half + 2] |= (uint8_t)(1 << (19 - m));
        }
        for (int i = 0; i < 6; i++) rom_pf[row][i] = b[i];
    }
    for (int j = 0; j < NOBJ; j++) {
        int row = (((OBJ_GAP * j + OBJ_OFF) >> 2) + 2) & (ROWS - 1);
        int lo = rom_wall[row][0] * 4 + 2, hi = PIX_W - rom_wall[row][1] * 4 - 10;
        if (lo < 20) lo = 20;
        if (hi > 148) hi = 148;
        int x = hi > lo ? lo + (int)(rnd() % (uint32_t)(hi - lo + 1)) : (lo + hi) / 2;
        rom_obj_x[j] = (uint8_t)x;
        /* a bat only where the shaft is wide enough to pass it */
        rom_obj_t[j] = (j < 3 || rnd() % 10 < 6 || hi - lo < 36) ? OBJ_GEM : OBJ_BAT;
    }
}

/* ---------------- positioning ---------------- */

/* A coarse loop: c0 cycles into the line, `ldx #q+1; loop: dex; bne loop`
   takes 5q+4 cycles, then `sta RESP` 3 more. Where does the sprite land? */
int pos_landing(int c0, int q)
{
    int clk = 3 * (c0 + 5 * q + 7);
    return clk < CLK_HBLANK ? 3 : (clk - CLK_HBLANK + 5) % PIX_W;
}

/* Choose the loop count and the fine motion that put a sprite at x. */
void pos_pick(int c0, int x, int qmax, uint8_t *q, uint8_t *f)
{
    int best = 0, bd = 999;
    for (int k = 0; k <= qmax; k++) {
        int d = x - pos_landing(c0, k);
        if (d >= -8 && d <= 7) { best = k; bd = d; break; }
        int ad = d < 0 ? -d : d;
        if (ad < (bd < 0 ? -bd : bd)) { best = k; bd = d; }
    }
    if (bd < -8) bd = -8;
    if (bd > 7) bd = 7;
    *q = (uint8_t)(best + 1);
    *f = (uint8_t)(int8_t)bd;
}

static void coarse_loop(int n) { cy(5 * (n - 1) + 4); }

/* ---------------- the rules, in blanking ---------------- */

static int scroll(void) { return R.scroll_lo | (R.scroll_hi << 8); }
int cart_scroll(void) { return scroll(); }

static void set_scroll(int v)
{
    v &= WORLD - 1;
    R.scroll_lo = (uint8_t)v;
    R.scroll_hi = (uint8_t)(v >> 8);
}

static int wall_row(int s) { return ((scroll() + s) >> 2) & (ROWS - 1); }

static int gap_x(int s)            /* an 8-pixel sprite centred in the gap at cave line s */
{
    int row = wall_row(s);
    return (rom_wall[row][0] * 4 + PIX_W - rom_wall[row][1] * 4) / 2 - 4;
}

static uint8_t bcd_inc(uint8_t v)
{
    int lo = (v & 15) + 1, hi = v >> 4;
    if (lo == 10) { lo = 0; hi++; }
    if (hi == 10) hi = 0;
    return (uint8_t)(hi << 4 | lo);
}

static int taken(int j) { return (R.taken[j >> 3] >> (j & 7)) & 1; }
static void set_taken(int j, int on)
{
    if (on) R.taken[j >> 3] |= (uint8_t)(1 << (j & 7));
    else R.taken[j >> 3] &= (uint8_t)~(1 << (j & 7));
}

static int obj_x(int j)
{
    int x = rom_obj_x[j];
    if (rom_obj_t[j] == OBJ_BAT) {
        int t = (R.frame + j * 23) & 63;
        x += (t < 32 ? t : 63 - t) - 16;
        int row = (((OBJ_GAP * j + OBJ_OFF) >> 2) + 2) & (ROWS - 1);
        int lo = rom_wall[row][0] * 4 + 2, hi = PIX_W - rom_wall[row][1] * 4 - 10;
        if (x < lo) x = lo;
        if (x > hi) x = hi;
    }
    if (x < 20) x = 20;
    if (x > 148) x = 148;
    return x;
}

static void advance(int n)
{
    R.sub = (uint8_t)(R.sub + n);
    int lines = R.sub >> 4;
    R.sub &= 15;
    set_scroll(scroll() + lines);
    if (R.state != ST_PLAY) return;
    R.depth_count = (uint8_t)(R.depth_count + lines);
    while (R.depth_count >= 40) {
        R.depth_count -= 40;
        R.depth = bcd_inc(R.depth);
        if (R.deep < 255) R.deep++;
    }
}

/* Everything the kernel needs, made ready before the picture starts. */
static void prepare(void)
{
    int sc = scroll();
    int r0 = (sc >> 2) & (ROWS - 1), r1 = (r0 + 1) & (ROWS - 1), r2 = (r0 + 2) & (ROWS - 1);
    R.cur = 0;
    for (int i = 0; i < 6; i++) { R.buf[0][i] = rom_pf[r0][i]; R.buf[1][i] = rom_pf[r1][i]; }
    R.pending = 0;
    R.fetch_lo = (uint8_t)r2; R.fetch_hi = (uint8_t)(r2 >> 8);

    for (int k = 0; k < NZONES; k++) {
        R.zone_t[k] = OBJ_NONE;
        R.zone_pf[k] = STRATA[((sc + ZONE * k + 22) >> 7) & 3];
    }
    for (int j = 0; j < NOBJ; j++) {
        int s = OBJ_GAP * j + OBJ_OFF - sc;
        if (s < -WORLD / 2) s += WORLD;
        if (s >= WORLD / 2) s -= WORLD;
        if (s < -8) { set_taken(j, 0); continue; }    /* gone above: fresh next time round */
        if (taken(j)) continue;
        for (int k = 0; k < NZONES; k++) {
            int t = s - ZONE * k;
            if (t < 1 - SPR_H || t > ZONE - 1) continue;
            int x = obj_x(j);
            R.zone_t[k] = rom_obj_t[j];
            R.zone_y[k] = (uint8_t)(int8_t)t;
            R.zone_j[k] = (uint8_t)j;
            R.zone_x[k] = (uint8_t)x;
            pos_pick(C0_OBJECT, x, 8, &R.zone_c[k], &R.zone_f[k]);
        }
    }
    pos_pick(C0_PLAYER, R.px, 11, &R.p0c, &R.p0f);

    if (R.state == ST_PLAY) R.pat0 = (R.timer && (R.frame & 4)) ? PAT_NONE : PAT_MINER;
    else if (R.state == ST_CRASH) R.pat0 = (R.frame & 4) ? PAT_BOOM_A : PAT_BOOM_B;
    else R.pat0 = PAT_NONE;
    R.ptr0[0] = R.pat0; R.ptr0[1] = PLAYER_S;

    for (int r = 0; r < 5; r++) {
        R.score_l[r] = (uint8_t)(FONT[R.gems >> 4][r] << 5 | FONT[R.gems & 15][r] << 1);
        R.score_r[r] = (uint8_t)(FONT[R.depth >> 4][r] << 5 | FONT[R.depth & 15][r] << 1);
    }
    static const uint8_t BAR[4] = { 0, 8, 12, 14 };
    R.lifebar = BAR[R.lives > 3 ? 3 : R.lives];
}

static void crash(void)
{
    R.state = ST_CRASH;
    R.timer = 90;
    R.sfx |= SND_CRASH;
}

static void rules(void)
{
    int in = R.input, down = in & ~R.held;
    R.sfx = 0;
    R.held = (uint8_t)in;
    R.frame++;
    switch (R.state) {
    case ST_TITLE:
    case ST_OVER:
        advance(8);
        if (down & IN_FIRE) { cart_start(); return; }
        break;
    case ST_PLAY: {
        if (R.timer) R.timer--;
        if ((R.cx & CX_P0P1) && R.zone_t[0] == OBJ_GEM) {
            set_taken(R.zone_j[0], 1);
            R.gems = bcd_inc(R.gems);
            R.sfx |= SND_GEM;
        }
        if (!R.timer && ((R.cx & CX_P0PF) || ((R.cx & CX_P0P1) && R.zone_t[0] == OBJ_BAT))) {
            crash();
            break;
        }
        if (in & IN_LEFT) R.px = (uint8_t)(R.px > 10 ? R.px - 2 : 8);
        if (in & IN_RIGHT) R.px = (uint8_t)(R.px < 150 ? R.px + 2 : 152);
        R.speed = (uint8_t)(10 + (R.deep > 72 ? 18 : R.deep / 4));
        advance(R.speed + ((in & IN_DOWN) ? 16 : 0));
        break;
    }
    case ST_CRASH:
        if (--R.timer == 0) {
            if (--R.lives == 0) { R.state = ST_OVER; R.sfx |= SND_OVER; break; }
            R.state = ST_PLAY;
            R.timer = 120;              /* a while to find the way, untouchable */
            R.px = (uint8_t)gap_x(PLAYER_S + 8);
        }
        break;
    }
}

void cart_reset(void)
{
    uint8_t flags = R.flags, late = R.late;
    Ram z = { 0 };
    R = z;
    R.flags = flags; R.late = late;
    R.state = ST_TITLE;
    R.px = 76;
    chip_reset();
    prepare();
}

void cart_start(void)
{
    uint8_t flags = R.flags, late = R.late, frame = R.frame, held = R.held;
    Ram z = { 0 };
    R = z;
    R.flags = flags; R.late = late; R.frame = frame; R.held = held;
    R.state = ST_PLAY;
    R.lives = 3;
    R.timer = 60;
    R.px = (uint8_t)gap_x(PLAYER_S + 8);
    R.sfx = SND_START;
    prepare();
}

/* ---------------- the kernel ---------------- */

static void fetch(void)            /* lda rom,x ; sta buf: 7 cycles */
{
    cy(4);
    if (R.pending) {
        int i = 6 - R.pending, row = R.fetch_lo | (R.fetch_hi << 8);
        R.buf[R.cur ^ 1][i] = rom_pf[row][i];
        R.pending--;
    }
    cy(3);
}

static int grp(int pat, int idx) { return idx >= 0 && idx < SPR_H ? PAT[pat][idx >> 1] : 0; }

static int zone_pat(int k)
{
    if (R.zone_t[k] == OBJ_GEM) return PAT_GEM;
    if (R.zone_t[k] == OBJ_BAT) return (R.frame & 8) ? PAT_BAT_A : PAT_BAT_B;
    return PAT_NONE;
}

static void seam_a(int k)          /* a crack in the rock, while the object's sprite is moved */
{
    line_start(K_SEAM_A);
    cy(2);                                          /* lda #0 */
    wr(R_PF0, 0); wr(R_PF1, 0); wr(R_PF2, 0); wr(R_GRP1, 0);
    if (R.flags & F_NOREPOS) { wr(R_HMP1, 0); wsync(); return; }
    cy(3); wr(R_HMP1, (int8_t)R.zone_f[k]);        /* lda zone_f,x ; sta HMP1 */
    cy(3);                                          /* ldx zone_c */
    coarse_loop(R.zone_c[k]);
    wr(R_RESP1, 0);
    wsync();
}

static void seam_b(int k)          /* the fine move, and the zone's colours and pointer */
{
    line_start(K_SEAM_B);
    wr(R_HMOVE, 0);
    R.ptr1[0] = (uint8_t)zone_pat(k); R.ptr1[1] = R.zone_y[k];
    cy(12);                                         /* two lda / sta pairs */
    cy(3); wr(R_COLP1, R.zone_t[k] == OBJ_BAT ? COL_BAT : COL_GEM);
    cy(3); wr(R_COLPF, R.zone_pf[k]);
    fetch(); fetch(); fetch(); fetch();
    cy(5);                                          /* dey ; bne */
    wsync();
}

static void cave_line(int s, int r)
{
    line_start(K_CAVE);
    const uint8_t *b = R.buf[R.cur];
    cy(5); wr(R_GRP0, grp(R.ptr0[0], s - R.ptr0[1]));             /* lda (ptr0),y ; sta */
    cy(5); wr(R_GRP1, grp(R.ptr1[0], r - (int8_t)R.ptr1[1]));
    cy(3); wr(R_PF0, b[0]);
    cy(3); wr(R_PF1, b[1]);
    cy(3); wr(R_PF2, b[2]);
    int early = R.late > 2 ? 2 : R.late;
    for (int i = 0; i < early; i++) fetch();
    if (!(R.flags & F_SYMMETRIC)) {                 /* the right half: after the beam has */
        cy(3); wr(R_PF0, b[3]);                     /* read the left, before it reads the right */
        cy(3); wr(R_PF1, b[4]);
        cy(3); wr(R_PF2, b[5]);
    }
    for (int i = early; i < 2; i++) fetch();
    if (R.flags & F_OVERRUN) cy(4);                 /* nop ; nop */
    cy(5);                                          /* dey ; bne */
    wsync();
}

static void score_kernel(void)
{
    line_start(K_SCORE);
    wr(R_VBLANK, 0);
    cy(2); wr(R_CTRLPF, 2);
    cy(2); wr(R_COLP0, COL_SCORE_L);
    cy(2); wr(R_COLP1, COL_SCORE_R);
    cy(2); wr(R_PF0, 0); wr(R_PF1, 0); wr(R_PF2, 0);
    wr(R_GRP0, 0); wr(R_GRP1, 0);
    wsync();
    for (int i = 0; i < 10; i++) {
        int row = i >> 1;
        line_start(K_SCORE);
        cy(4); wr(R_PF1, R.score_l[row]);           /* lda score_l,x ; sta PF1 */
        cy(3); wr(R_PF0, R.lifebar);
        cy(15);                                     /* wait: the beam must pass PF0 */
        cy(2); wr(R_PF0, 0);
        cy(4); cy(5);                               /* lda score_r,x ; and wait for PF1 */
        wr(R_PF1, R.score_r[row]);
        cy(5);
        wsync();
    }
    for (int i = 0; i < 4; i++) {
        line_start(K_SCORE);
        cy(2); wr(R_PF0, 0); wr(R_PF1, 0);
        wsync();
    }
    line_start(K_SCORE);                            /* set up the cave */
    cy(2); wr(R_CTRLPF, (R.flags & F_SYMMETRIC) ? 1 : 0);
    cy(2); wr(R_COLP0, COL_PLAYER);
    cy(2); wr(R_COLBK, COL_BK);
    cy(2); wr(R_PF0, 0); wr(R_PF1, 0); wr(R_PF2, 0);
    cy(8);                                          /* ldy, pointers */
    wsync();
}

static void cave_kernel(void)
{
    int sc = scroll();
    for (int s = 0; s < L_CAVE; s++) {
        if (s > 0 && ((sc + s) & 3) == 0) {         /* a new row: the other kernel copy */
            if (R.pending) fetch_misses++;
            R.cur ^= 1;
            int row = (((sc + s) >> 2) + 1) & (ROWS - 1);
            R.fetch_lo = (uint8_t)row; R.fetch_hi = (uint8_t)(row >> 8);
            R.pending = 6;
        }
        int k = s / ZONE, r = s % ZONE;
        if (r == 0) seam_a(k);
        else if (r == 1) seam_b(k);
        else cave_line(s, r);
        if (line_cycles[kl] > cave_cycles_max) cave_cycles_max = line_cycles[kl];
    }
}

void cart_frame(void)
{
    C.line = 0; C.clk = 0; fl = 0;
    for (int l = 0; l < LINES; l++) {
        line_nw[l] = 0; line_cycles[l] = 0; line_over[l] = 0; line_kind[l] = K_SYNC;
    }
    cave_cycles_max = 0;

    /* vertical sync */
    line_start(K_SYNC); wr(R_VBLANK, 2); wr(R_VSYNC, 2); wsync();
    line_start(K_SYNC); wsync();
    line_start(K_SYNC); wsync();

    /* vertical blanking: clear the latches, place the player */
    line_start(K_LOGIC); cy(2); wr(R_VSYNC, 0); wr(R_CXCLR, 0); wsync();
    line_start(K_POS);
    cy(3); wr(R_HMP0, (int8_t)R.p0f);
    cy(3);
    coarse_loop(R.p0c);
    wr(R_RESP0, 0);
    wsync();
    line_start(K_POS); wr(R_HMOVE, 0); cy(2); wr(R_HMP0, 0); wr(R_HMP1, 0); wsync();
    while (fl < TOP_VISIBLE) { line_start(K_LOGIC); wsync(); }

    score_kernel();
    cave_kernel();

    /* overscan: read what touched what, then the rules */
    line_start(K_OVER);
    cy(2); wr(R_VBLANK, 2);
    cy(6); R.cx = (uint8_t)C.cx;                    /* lda CX ; sta cx */
    wsync();
    rules();
    prepare();
    for (int i = 1; i < L_OVER; i++) { line_start(K_OVER); wsync(); }
    last_frame_lines = fl;
}

/* ---------------- the RAM, by name, for the panel ---------------- */

static const struct { const char *name; int size; } FIELDS[] = {
    {"state",1},{"frame",1},{"scroll",2},{"sub",1},{"speed",1},{"px",1},{"p0c",1},{"p0f",1},
    {"pat0",1},{"lives",1},{"gems",1},{"depth",1},{"deep",1},{"depth_count",1},{"timer",1},
    {"input",1},{"held",1},{"buf",12},{"cur",1},{"pending",1},{"fetch",2},
    {"zone_x",4},{"zone_y",4},{"zone_t",4},{"zone_j",4},{"zone_c",4},{"zone_f",4},{"zone_pf",4},
    {"taken",5},{"score_l",5},{"score_r",5},{"lifebar",1},{"ptr0",2},{"ptr1",2},
    {"cx",1},{"sfx",1},{"flags",1},{"late",1},{"tmp",3},
};

int ram_bytes(void) { return (int)sizeof(Ram); }

static int field_of(int i, int *idx)
{
    int at = 0;
    for (int f = 0; f < (int)(sizeof FIELDS / sizeof FIELDS[0]); f++) {
        if (i < at + FIELDS[f].size) { *idx = i - at; return f; }
        at += FIELDS[f].size;
    }
    *idx = 0;
    return -1;
}

const char *ram_field(int i)
{
    int idx, f = field_of(i, &idx);
    return f < 0 ? "?" : FIELDS[f].name;
}

int ram_index(int i)
{
    int idx;
    field_of(i, &idx);
    return idx;
}
