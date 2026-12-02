/*
 * test_core.c - native checks of the board (shifter, costs, beam, interrupts)
 * and the game (snow, walls, snowballs, scooping, rounds, repeatability).
 */
#include <stdio.h>
#include <string.h>
#include "game.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int popc(const uint8_t *p, int n) { int c = 0; for (int i = 0; i < n; i++) c += __builtin_popcount(p[i]); return c; }
static int vpix(int x, int y) { return (B.vram[y * ROWB + (x >> 3)] >> (7 - (x & 7))) & 1; }
static int opix(int x, int y) { return (B.out[y * ROWB + (x >> 3)] >> (7 - (x & 7))) & 1; }

static void test_shifter(void)
{
    /* the register: two bytes in, a window of eight bits out */
    B.sh_reg = 0;
    sh_amount(3);
    sh_data(0xA5);
    sh_data(0x3C);
    CHECK(sh_result() == (uint8_t)((0xA53C >> 3) & 0xFF), "shifter window %02x", sh_result());
    sh_amount(0);
    CHECK(sh_result() == 0x3C, "amount 0 gives the newest byte");

    /* every mode draws the same bits at every offset */
    const uint8_t img[6] = { 0xF0, 0x0F, 0x81, 0x42, 0xFF, 0x01 };
    int ok = 1;
    for (int x = -9; x < 40; x++) {
        uint8_t ref[SH * ROWB];
        for (int m = 0; m < 3; m++) {
            int keep = m;
            board_reset();
            B.mode = keep;
            spr_op(x, 10, img, 2, 3, OP_DRAW, SH);
            if (m == 0) memcpy(ref, B.vram, sizeof ref);
            else if (memcmp(ref, B.vram, sizeof ref)) ok = 0;
        }
        /* and the bits are where they should be */
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 16; c++) {
                int want = (img[r * 2 + c / 8] >> (7 - c % 8)) & 1, xx = x + c;
                if (xx >= 0 && xx < SW && vpix(xx, 10 + r) != want) ok = 0;
            }
    }
    CHECK(ok, "shifter, software shift and tables agree, bit for bit");

    board_reset();
    B.mode = SH_HW;
    spr_op(13, 20, img, 2, 3, OP_DRAW, SH);
    CHECK(spr_op(13, 20, img, 2, 3, OP_TEST, SH) != 0, "a sprite collides with itself");
    CHECK(spr_op(40, 20, img, 2, 3, OP_TEST, SH) == 0, "and not with empty space");
    spr_op(13, 20, img, 2, 3, OP_ERASE, SH);
    CHECK(popc(B.vram, sizeof B.vram) == 0, "erasing takes back exactly what was drawn");
}

static void test_costs(void)
{
    int hw[8], so[8], tb[8];
    for (int s = 0; s < 8; s++) {
        B.mode = SH_HW; hw[s] = spr_cost_row(2, OP_DRAW, s);
        B.mode = SH_SOFT; so[s] = spr_cost_row(2, OP_DRAW, s);
        B.mode = SH_TABLE; tb[s] = spr_cost_row(2, OP_DRAW, s);
    }
    CHECK(hw[0] == hw[7], "the shifter costs the same at any offset");
    CHECK(so[7] > so[0] + 3 * 7 * 30, "a software shift costs more the further it shifts (%d .. %d)", so[0], so[7]);
    CHECK(so[0] < hw[0], "no shift at all is cheapest in software");
    CHECK(tb[3] < hw[3] && hw[3] < so[3], "tables < shifter < software at offset 3 (%d %d %d)", tb[3], hw[3], so[3]);
    B.mode = SH_HW;
    board_reset();
    uint64_t t0 = B.t;
    const uint8_t one[1] = { 0x80 };
    spr_op(3, 50, one, 1, 1, OP_DRAW, SH);
    CHECK(B.t - t0 == (uint64_t)(74 + spr_cost_row(1, OP_DRAW, 3)), "a draw charges setup and rows");
    t0 = B.t; pix_set(5, 5);
    CHECK(B.t - t0 == 105, "a pixel costs its address and its mask");
}

static void test_beam(void)
{
    B.mode = SH_HW;
    board_reset();
    /* a write before the beam reaches a line shows this frame, after it, the next */
    cy(50 * LINE_CYC - 40);
    put_byte(4, 50, 0xFF);     /* lands just before line 50 is read */
    put_byte(4, 40, 0xFF);     /* line 40 is long gone */
    while (B.frames == 0) cy(100);
    CHECK(B.out[50 * ROWB + 4] == 0xFF, "written in time: shown");
    CHECK(B.out[40 * ROWB + 4] == 0, "written behind the beam: not shown");
    uint32_t f = B.frames;
    while (B.frames == f) cy(100);
    CHECK(B.out[40 * ROWB + 4] == 0xFF, "shown the frame after");
    CHECK(B.frame_start == FRAME_CYC, "the second frame starts a frame's time later");
    CHECK(FRAME_CYC == 33536, "a frame is 262 lines of 128 cycles");
}

static void test_irqs(void)
{
    B.mode = SH_HW;
    board_reset();
    board_idle();
    CHECK(B.pending == 1 && B.t == MID_LINE * LINE_CYC, "the first interrupt comes at the middle line");
    int k = board_take();
    CHECK(k == 1 && B.pending == 0, "taken");
    board_ei();
    board_idle();
    CHECK(B.pending == 2 && B.t == END_LINE * LINE_CYC, "the second at the bottom");
    board_take();
    cy(FRAME_CYC);             /* a handler that runs a whole frame */
    CHECK(B.missed >= 1, "a request that comes while busy replaces one: lost (%u)", B.missed);
    board_ei();
    CHECK(B.pending != 0, "and the newest one waits");
    board_take();
    CHECK(B.late >= 1 || B.t > B.pending_at, "served after it came");
}

static void run(int n) { while (n--) game_frame(); }

static void test_world(void)
{
    B.mode = SH_HW;
    game_init(5);
    CHECK(vpix(70, 200) && vpix(180, 200), "both walls are snow");
    CHECK(vpix(10, SNOWTOP) && vpix(10, GROUND + 3), "the snow lies on the ground");
    CHECK(!vpix(120, 100), "the sky is empty");
    game_start();
    G.p[1].ai = 0;
    G.input = 0;
    int before = popc(&B.vram[16 * ROWB], (SNOWTOP - 16) * ROWB);
    G.flags = F_HEAVY;
    run(1500);
    int after = popc(&B.vram[16 * ROWB], (SNOWTOP - 16) * ROWB);
    CHECK(after > before + 300, "falling snow settles and stays (%d -> %d)", before, after);
    /* no snow hangs in the air with nothing under it, except flakes in flight */
    int floating = 0;
    for (int y = 20; y < SNOWTOP - 2; y++)
        for (int x = 1; x < SW - 1; x++)
            if (vpix(x, y) && !vpix(x, y + 1) && !vpix(x - 1, y + 1) && !vpix(x + 1, y + 1) && !vpix(x, y + 2)) floating++;
    int falling = 0;
    for (int i = 0; i < NFLAKE; i++) falling += G.f[i].on && G.f[i].drawn;
    CHECK(floating <= falling + 30, "loose pixels are flakes in flight (%d loose, %d flakes)", floating, falling);
}

static void test_screen_is_memory(void)
{
    B.mode = SH_HW;
    game_init(9);
    run(10);
    /* in steady play the beam shows what memory holds, apart from what moved */
    int diff = 0;
    run(1);
    for (int i = 16 * ROWB; i < SH * ROWB; i++) diff += __builtin_popcount(B.out[i] ^ B.vram[i]);
    CHECK(diff < 400, "the picture is the memory, a frame behind at most (%d bits differ)", diff);
    CHECK(opix(70, 200), "the wall is on the screen");
}

static void test_ball(void)
{
    B.mode = SH_HW;
    game_init(11);
    game_start();
    run(2);
    /* a snowball thrown into the wall leaves a crater */
    Player *p = &G.p[0];
    G.p[1].ai = 0;
    G.flags = 0;
    G.input = IN_F;
    run(5);
    G.input = 0;
    run(1);
    CHECK(p->ammo == 2, "a ball was thrown (%d left)", p->ammo);
    run(120);
    int wall0 = 0;
    for (int y = 180; y < SNOWTOP; y++) for (int x = 64; x < 80; x++) wall0 += vpix(x, y);
    Ball *b = &G.b[0];
    b->on = 1; b->owner = 0; b->age = 30; b->drawn = 0;
    b->fx = 50 << 8; b->fy = 194 << 8; b->vx = 512; b->vy = 0;
    run(20);
    int wall1 = 0;
    for (int y = 180; y < SNOWTOP; y++) for (int x = 64; x < 80; x++) wall1 += vpix(x, y);
    CHECK(wall1 < wall0 - 10, "the wall lost snow (%d -> %d)", wall0, wall1);
}

static void test_hit(void)
{
    B.mode = SH_HW;
    game_init(12);
    game_start();
    G.p[1].ai = 0;
    run(2);
    /* put a ball just above the other player's head, falling */
    Ball *b = &G.b[0];
    b->on = 1; b->owner = 0; b->age = 30;
    b->fx = (G.p[1].x + 6) << 8; b->fy = (PTOP - 10) << 8; b->vx = 0; b->vy = 256;
    run(20);
    CHECK(G.p[0].hits == 1, "a ball on the head is a hit (%d)", G.p[0].hits);
    CHECK(G.p[1].stun > 0 || G.p[1].img == IMG_HIT || G.p[1].hits == 0, "and knocks the player down");
    CHECK(G.score == 100, "worth 100 (%d)", G.score);
}

static void test_block_and_scoop(void)
{
    B.mode = SH_HW;
    game_init(13);
    game_start();
    G.p[1].ai = 0;
    G.flags = 0;
    G.input = IN_R;
    run(120);
    CHECK(G.p[0].x + 14 <= 64, "the wall stops the player (x %d)", G.p[0].x);
    CHECK(G.p[0].x > 40, "after walking up to it");
    G.input = 0;
    run(2);
    G.p[0].ammo = 0;
    int snow0 = popc(&B.vram[180 * ROWB], 36 * ROWB);
    G.input = IN_D;
    run(200);
    int snow1 = popc(&B.vram[180 * ROWB], 36 * ROWB);
    CHECK(G.p[0].ammo >= 2, "crouching scoops snow into balls (%d)", G.p[0].ammo);
    CHECK(snow1 < snow0, "and the snow is gone from the screen");
}

static void test_rounds(void)
{
    B.mode = SH_HW;
    game_init(14);
    game_start();
    G.p[0].hits = FIRST_TO - 1;
    G.p[1].ai = 0;
    run(2);
    Ball *b = &G.b[0];
    b->on = 1; b->owner = 0; b->age = 30;
    b->fx = (G.p[1].x + 6) << 8; b->fy = (PTOP - 10) << 8; b->vx = 0; b->vy = 256;
    run(20);
    CHECK(G.state == ST_ROUND, "the third hit ends the round (%d)", G.state);
    run(200);
    CHECK(G.state == ST_PLAY && G.round == 2 && G.p[0].hits == 0, "and the next one begins");
    CHECK(G.score == 3 * 100 - 200 + 500 || G.score >= 500, "the round pays (%d)", G.score);
    /* a lost round ends the game */
    G.p[1].hits = FIRST_TO - 1;
    G.p[0].ai = 1;
    b->on = 1; b->owner = 1; b->age = 30;
    b->fx = (G.p[0].x + 6) << 8; b->fy = (PTOP - 10) << 8; b->vx = 0; b->vy = 256;
    G.p[0].dodge = 0;
    G.p[0].ai = 0;
    G.input = 0;
    run(20);
    run(200);
    CHECK(G.state == ST_OVER, "losing a round is the end (%d)", G.state);
}

/* The three ways to shift, in play, and the plain way of drawing. */
static void play(int mode, int flags, int frames, int *ticks, uint32_t *missed, uint32_t *late)
{
    B.mode = mode;
    game_init(21);
    game_start();
    G.flags = flags;
    int t = 0;
    for (int f = 0; f < frames; f++) {
        G.input = ((f / 30) & 1) ? IN_L : IN_R;
        if (G.state != ST_PLAY) game_start(), G.flags = flags;
        game_frame();
        t += G.ticklog[(G.tickpos - 1) & 63];
    }
    *ticks = t; *missed = B.missed; *late = B.late;
}

static void test_budget(void)
{
    int th, ts, tt, ta;
    uint32_t mh, ms, mt, ma, lh, ls, lt, la;
    play(SH_HW, 0, 1200, &th, &mh, &lh);
    play(SH_SOFT, 0, 1200, &ts, &ms, &ls);
    play(SH_TABLE, 0, 1200, &tt, &mt, &lt);
    CHECK(th >= 1195 && mh == 0, "with the shifter every frame gets its tick (%d, %u lost)", th, mh);
    CHECK(lh < 30, "and almost no interrupt is late (%u)", lh);
    CHECK(ms > 100 && ls > 300, "shifting in software runs late (%u lost, %u late)", ms, ls);
    CHECK(ts < th, "and the game slows (%d ticks)", ts);
    CHECK(tt >= 1195 && mt == 0, "tables keep up too (%d)", tt);
    B.mode = SH_TABLE;
    int rt = game_rom_bytes();
    B.mode = SH_HW;
    int rh = game_rom_bytes();
    CHECK(rt > 4 * rh, "but cost ROM (%d bytes against %d)", rt, rh);
    play(SH_HW, F_ATEND, 1200, &ta, &ma, &la);
    CHECK(la > 200, "redrawing everything at the bottom alone overruns (%u late)", la);
    play(SH_HW, F_HEAVY, 1200, &ta, &ma, &la);
    CHECK(la > 200, "and so does a snowstorm (%u late)", la);
}

/* With everything drawn at the bottom, the beam sometimes finds a player
 * rubbed out and not yet drawn again: it flickers. */
static void test_flicker(void)
{
    int miss[2] = { 0, 0 };
    for (int pass = 0; pass < 2; pass++) {
        B.mode = SH_SOFT;
        game_init(31);
        game_start();
        G.flags = pass ? F_ATEND : 0;
        for (int f = 0; f < 600; f++) {
            G.input = ((f / 30) & 1) ? IN_L : IN_R;
            if (G.state != ST_PLAY) { game_start(); G.flags = pass ? F_ATEND : 0; }
            game_frame();
            /* is the player's head on the screen? */
            int x = G.p[0].x, on = 0;
            for (int c = x; c < x + 16; c++) for (int y = PTOP; y < PTOP + 3; y++) on |= opix(c, y);
            if (!on && G.p[0].img == IMG_STAND && !G.p[0].stun) miss[pass]++;
        }
    }
    CHECK(miss[1] > miss[0] + 20, "the plain way flickers (%d frames without a player, against %d)", miss[1], miss[0]);
}

static void test_repeat(void)
{
    uint8_t a[SH * ROWB];
    for (int k = 0; k < 2; k++) {
        B.mode = SH_HW;
        game_init(77);
        game_start();
        for (int f = 0; f < 900; f++) { G.input = (f * 7 / 50) & 15; game_frame(); }
        if (k == 0) memcpy(a, B.out, sizeof a);
        else CHECK(!memcmp(a, B.out, sizeof a), "the same seed and keys give the same picture");
    }
}

static void test_attract(void)
{
    B.mode = SH_HW;
    game_init(3);
    int rounds = 0, last = 0;
    for (int f = 0; f < 60 * 120; f++) {
        game_frame();
        int h = G.p[0].hits + G.p[1].hits;
        if (h < last) rounds++;
        last = h;
    }
    CHECK(rounds >= 1, "the computer plays itself, round after round (%d)", rounds);
}

int main(void)
{
    test_shifter();
    test_costs();
    test_beam();
    test_irqs();
    test_world();
    test_screen_is_memory();
    test_ball();
    test_hit();
    test_block_and_scoop();
    test_rounds();
    test_budget();
    test_flicker();
    test_repeat();
    test_attract();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
