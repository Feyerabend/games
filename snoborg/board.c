/*
 * board.c - time, the beam, the interrupts, and the costs of drawing.
 */
#include "board.h"

Board B;

static const uint8_t bitmask[8] = { 0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01 };

/* The beam reads a whole line at the moment it starts it. */
static void scan_to(uint64_t t)
{
    while (B.scanned * LINE_CYC <= t) {
        int l = (int)(B.scanned % LINES);
        if (l < SH) __builtin_memcpy(&B.cur[l * ROWB], &B.vram[l * ROWB], ROWB);
        if (l == SH - 1) {
            __builtin_memcpy(B.out, B.cur, sizeof B.out);
            B.frames++;
            B.frame_start = (uint32_t)((B.scanned - l) * LINE_CYC);
        }
        B.scanned++;
    }
}

/* An interrupt request is latched until the processor takes it. A second
 * request of either kind before then replaces it: one is lost. */
static void irq_check(void)
{
    while (B.next_irq * LINE_CYC <= B.t) {
        int l = (int)(B.next_irq % LINES);
        if (B.pending) B.missed++;
        B.pending = l == MID_LINE ? 1 : 2;
        B.pending_at = B.next_irq * LINE_CYC;
        B.next_irq += l == MID_LINE ? END_LINE - MID_LINE : LINES - END_LINE + MID_LINE;
    }
}

void board_reset(void)
{
    int mode = B.mode;
    __builtin_memset(&B, 0, sizeof B);
    B.mode = mode;
    B.next_irq = MID_LINE;
}

static void seg_close(void)
{
    if (B.task != T_IDLE && B.t > B.seg_t0) {
        Seg *s = &B.seg[B.nseg++ % NSEG];
        s->t0 = (uint32_t)B.seg_t0;
        s->t1 = (uint32_t)B.t;
        s->task = (uint8_t)B.task;
    }
}

void set_task(int t)
{
    if (t == B.task) return;
    seg_close();
    B.task = t;
    B.seg_t0 = B.t;
}

void cy(uint32_t n)
{
    B.t += n;
    scan_to(B.t);
    irq_check();
}

void board_idle(void)
{
    set_task(T_IDLE);
    if (B.pending) return;
    B.t = B.next_irq * LINE_CYC;
    scan_to(B.t);
    irq_check();
}

int board_take(void)
{
    int k = B.pending;
    B.pending = 0;
    if (B.t > B.pending_at + 2 * LINE_CYC) B.late++;
    Irq *q = &B.irq[B.nirq % NIRQ];
    q->at = (uint32_t)B.pending_at;
    q->start = (uint32_t)B.t;
    q->end = (uint32_t)B.t;
    q->kind = (uint8_t)k;
    cy(11);                    /* RST: push the return address, jump */
    return k;
}

void board_ei(void)
{
    cy(10 + 4);                /* RET, EI */
    B.irq[B.nirq % NIRQ].end = (uint32_t)B.t;
    B.nirq++;
    set_task(T_IDLE);
}

/* ---- the shift register ---- */

void sh_amount(uint8_t a) { B.sh_amt = a & 7; }
void sh_data(uint8_t d) { B.sh_reg = (uint16_t)(B.sh_reg << 8 | d); }
uint8_t sh_result(void) { return (uint8_t)(B.sh_reg >> B.sh_amt); }

/* ---- drawing, and what it costs ----
 *
 * One byte of a sprite row, with the shifter:
 *   LDAX D (7)  OUT data (10)  IN result (10)  ORA M (7)  MOV M,A (7)  INX H (5)
 * erasing adds a CMA and uses ANA M; a test reads and does not store.
 * In software the byte pair is shifted one bit at a time: MOV A,H RAR MOV H,A
 * MOV A,L RAR MOV L,A, and a count and a jump, 40 cycles a bit.
 * From a table of pre-shifted copies there is nothing to shift at all.
 */
static int cost_byte(int op, int s)
{
    static const int hw[3] = { 34, 46, 50 };
    int c = hw[op];
    if (B.mode == SH_SOFT) c = c - 20 + 6 + 40 * s;
    else if (B.mode == SH_TABLE) c -= 15;
    return c;
}

int spr_cost_row(int wb, int op, int shift) { return 20 + cost_byte(op, shift) * (wb + 1); }

int spr_op(int x, int y, const uint8_t *img, int wb, int rows, int op, int ymax)
{
    int s = x & 7, bx = (x - s) / 8, hit = 0;
    int cb = cost_byte(op, s);
    cy(64 + (B.mode == SH_HW ? 10 : B.mode == SH_TABLE ? 30 : 0));
    if (B.mode == SH_HW) sh_amount((uint8_t)s);
    for (int r = 0; r < rows; r++) {
        int yy = y + r;
        cy((uint32_t)(20 + cb * (wb + 1)));
        if (B.mode == SH_HW) sh_data(0);
        uint8_t prev = 0;
        for (int k = 0; k <= wb; k++) {
            uint8_t cur = k < wb ? img[r * wb + k] : 0, o;
            if (B.mode == SH_HW) { sh_data(cur); o = sh_result(); }
            else o = (uint8_t)(((prev << 8) | cur) >> s);
            prev = cur;
            int col = bx + k;
            if (yy < 0 || yy >= ymax || yy >= SH || col < 0 || col >= ROWB || !o) continue;
            uint8_t *p = &B.vram[yy * ROWB + col];
            hit |= *p & o;
            if (op == OP_DRAW) *p |= o;
            else if (op == OP_ERASE) *p &= (uint8_t)~o;
            if (op != OP_TEST) B.touched[yy * ROWB + col] = (uint8_t)(B.task + 1);
        }
    }
    return hit;
}

/* A single pixel: the address from y*32 + x/8 with DAD H five times, the
 * bit from a table of eight masks. */
int pix_get(int x, int y)
{
    cy(91);
    if (y >= SH) return 1;
    if (y < 0 || x < 0 || x >= SW) return 0;
    return (B.vram[y * ROWB + (x >> 3)] & bitmask[x & 7]) != 0;
}

void pix_set(int x, int y)
{
    cy(105);
    if (y < 0 || y >= SH || x < 0 || x >= SW) return;
    B.vram[y * ROWB + (x >> 3)] |= bitmask[x & 7];
    B.touched[y * ROWB + (x >> 3)] = (uint8_t)(B.task + 1);
}

void pix_clr(int x, int y)
{
    cy(109);
    if (y < 0 || y >= SH || x < 0 || x >= SW) return;
    B.vram[y * ROWB + (x >> 3)] &= (uint8_t)~bitmask[x & 7];
    B.touched[y * ROWB + (x >> 3)] = (uint8_t)(B.task + 1);
}

void put_byte(int col, int y, uint8_t v)
{
    cy(17);                    /* MOV M,A  DAD D */
    if (y < 0 || y >= SH || col < 0 || col >= ROWB) return;
    B.vram[y * ROWB + col] = v;
    B.touched[y * ROWB + col] = (uint8_t)(B.task + 1);
}
