/*
 * test_core.c - checks on the board, run natively: make test.
 */
#include <stdio.h>
#include <string.h>
#include "machine.h"
#include "render.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Put the ball at (x, y) moving (dx, dy), at the top of a frame. */
static void put_ball(int x, int y, int dx, int dy)
{
    CHECK(M.h == 0 && M.v == 0, "put_ball off the frame start");
    M.bh = H_TOTAL - x; M.bh_len = H_TOTAL;
    M.bv = V_TOTAL - y; M.bv_len = V_TOTAL;
    M.dx = dx; M.dy = dy; M.ball_on = 1; M.serve_wait = 0;
}

static void start(int mode)
{
    machine_reset(mode);
    machine_frame();         /* to a frame start, whatever the beam was doing */
    M.serve_wait = 1000;     /* no serve unless a test asks */
    M.ball_on = 0;
}

static void test_timing(void)
{
    start(MODE_ATTRACT);
    long n = 0;
    do { machine_clock(); n++; } while (M.h != 0 || M.v != 0);
    CHECK(n == (long)CLOCKS_PER_FRAME, "a frame is %ld clocks, want %d", n, CLOCKS_PER_FRAME);
    CHECK(H_TOTAL * V_TOTAL * HZ == 7136880, "pixel clock");
    CHECK(FB_W == 384 && FB_H == 240, "picture size");
}

static void test_motion(void)
{
    start(MODE_ONE);
    M.pot1 = 0;                        /* paddle out of the way, at the top */
    put_ball(240, 120, -3, 2);
    machine_frame();
    int x0 = M.bx, y0 = M.by;
    CHECK(x0 == 240 - 3 || x0 == 240, "ball drawn near its place: %d", x0);
    for (int i = 0; i < 10; i++) {
        machine_frame();
        CHECK(M.bx - x0 == -3, "frame %d: moved %d clocks, want -3", i, M.bx - x0);
        CHECK(M.by - y0 == 2, "frame %d: moved %d lines, want 2", i, M.by - y0);
        CHECK(M.ff_last == 0, "frame %d: no collision expected, got %d", i, M.ff_last);
        x0 = M.bx; y0 = M.by;
    }
    for (int dx = -4; dx <= 4; dx++) {
        start(MODE_ONE);
        M.pot1 = 0;
        put_ball(250, 140, dx, 0);
        machine_frame();
        int a = M.bx;
        machine_frame();
        CHECK(M.bx - a == dx, "dx %d moves %d", dx, M.bx - a);
    }
}

static void test_ball_size(void)
{
    start(MODE_ONE);
    M.pot1 = 0;
    put_ball(250, 140, 0, 0);
    machine_frame();
    int n = 0;
    for (int y = 0; y < FB_H; y++) for (int x = 0; x < FB_W; x++) if (sig[y][x] & SIG_BALL) n++;
    CHECK(n == BALL * BALL, "ball is %d pixels, want %d", n, BALL * BALL);
    CHECK(sig[140 - V_VIS0][250 - H_VIS0] & SIG_BALL, "ball's corner where it was put");
}

static void test_walls(void)
{
    start(MODE_ONE);
    M.pot1 = 0;
    put_ball(250, 40, 0, -3);
    for (int i = 0; i < 20 && M.dy < 0; i++) machine_frame();
    CHECK(M.dy == 3, "bounced off the top: dy %d", M.dy);
    CHECK(M.by >= TOP1 - 3, "stayed near the field: %d", M.by);
    start(MODE_ONE);
    M.pot1 = 0;
    put_ball(250, 220, 0, 2);
    for (int i = 0; i < 30 && M.dy > 0; i++) machine_frame();
    CHECK(M.dy == -2, "bounced off the bottom: dy %d", M.dy);
}

static void test_paddle(void)
{
    start(MODE_ONE);
    M.pot1 = 100;
    machine_frame();         /* the knob is read in blanking: drawn the frame after */
    machine_frame();
    int top = -1, n = 0;
    for (int y = 0; y < FB_H; y++) if (sig[y][PAD0 - H_VIS0] & SIG_PAD) { if (top < 0) top = y + V_VIS0; n++; }
    CHECK(top == FIELD0 + 100, "paddle top at line %d, want %d", top, FIELD0 + 100);
    CHECK(n == PAD_LEN, "paddle is %d lines", n);

    /* the ball meets each eighth of the paddle and leaves at its slope */
    for (int seg = 0; seg < 8; seg++) {
        start(MODE_ONE);
        M.pot1 = 100;
        machine_frame();
        int y = FIELD0 + 100 + seg * 4 - (BALL - 1) + 1;  /* lowest ball line in the eighth */
        if (y < FIELD0 + 100) y = FIELD0 + 100 + seg * 4;
        put_ball(PAD1 + 6, FIELD0 + 100 + seg * 4, -2, 0);
        for (int i = 0; i < 10 && M.dx < 0; i++) machine_frame();
        CHECK(M.dx == 2, "eighth %d: bounced, dx %d", seg, M.dx);
        CHECK(M.rally == 1, "eighth %d: rally %d", seg, M.rally);
        CHECK(M.dy == SEG_DY[M.hit_seg], "eighth %d: dy %d for latched %d", seg, M.dy, M.hit_seg);
        CHECK(M.hit_seg == seg, "eighth %d: latched %d", seg, M.hit_seg);
        (void)y;
    }
}

static void test_speed(void)
{
    M.rally = 0; CHECK(machine_speed() == 2, "speed at rally 0");
    M.rally = 4; CHECK(machine_speed() == 3, "speed at rally 4");
    M.rally = 10; CHECK(machine_speed() == 4, "speed at rally 10");
}

static void test_gate_and_goal(void)
{
    /* the gap over the ball: through, and a goal */
    start(MODE_ONE);
    M.pot1 = 0;
    M.gap.pos = 60; M.gate_dir = 0;  /* hold the gate still */
    put_ball(400, FIELD0 + 60 + 20, 3, 0);
    M.gate_wait = -100000;
    int s0 = M.score1;
    for (int i = 0; i < 30 && M.ball_on; i++) machine_frame();
    CHECK(M.score1 == s0 + 1, "goal scored: %d", M.score1);
    CHECK(!M.ball_on, "ball off after a goal");

    /* the gap away from the ball: it bounces off the gate wall */
    start(MODE_ONE);
    M.pot1 = 0;
    M.gap.pos = 0; M.gate_dir = 0; M.gate_wait = -100000;
    put_ball(400, FIELD0 + 150, 3, 0);
    for (int i = 0; i < 30 && M.dx > 0; i++) machine_frame();
    CHECK(M.dx < 0, "bounced off the gate wall: dx %d", M.dx);
    CHECK(M.score1 == 0, "no goal");
}

static void test_miss_and_over(void)
{
    start(MODE_ONE);
    for (int b = 3; b >= 1; b--) {
        M.pot1 = POT_MAX;                      /* paddle at the bottom */
        put_ball(160, FIELD0 + 20, -4, 0);
        for (int i = 0; i < 60 && M.ball_on; i++) machine_frame();
        CHECK(M.balls == b - 1, "balls left %d, want %d", M.balls, b - 1);
        while (M.h || M.v) machine_clock();
        M.serve_wait = 1000;
    }
    CHECK(M.over && M.mode == MODE_ATTRACT, "game over after three misses");
    CHECK(M.played == MODE_ONE, "digits remember the game");
}

static void test_two_players(void)
{
    start(MODE_TWO);
    machine_set_pot(1, 500);
    CHECK(M.pot2 == FIELD1 - FIELD0 - 48, "pot two clamped: %d", M.pot2);
    machine_set_pot(1, 30);
    machine_frame();
    CHECK(M.gap.pos == 30 && M.gap.len == 48, "player two holds the gate: %d %d", M.gap.pos, M.gap.len);
    M.keys = 8;
    machine_frame();
    CHECK(M.pot2 == 34, "key turns the knob: %d", M.pot2);
    M.keys = 0;
}

static void test_digits(void)
{
    CHECK(seg_decode(8, 0) == 0x7F, "eight lights all");
    CHECK(seg_decode(1, 0) == 0x06, "one is b and c");
    CHECK(seg_decode(0, 1) == 0, "blanked");
    for (int d = 0; d < 10; d++) {
        int n = 0, m = seg_decode(d, 0);
        for (int b = 0; b < 7; b++) n += (m >> b) & 1;
        CHECK(n >= 2, "digit %d lights %d segments", d, n);
    }
    start(MODE_ONE);
    M.score1 = 47;
    machine_frame();
    int lit[4] = { 0 };
    static const int X[4] = { 176, 200, 296, 320 };
    for (int i = 0; i < 4; i++)
        for (int y = 32; y < 64; y++) for (int x = 0; x < 16; x++)
            if (sig[y - V_VIS0][X[i] + x - H_VIS0] & SIG_DIGIT) lit[i]++;
    CHECK(lit[0] > 0 && lit[1] > 0, "47 shows two digits");
    CHECK(lit[2] == 0, "balls' tens blanked");
    CHECK(lit[3] > 0, "balls shown");
    CHECK(lit[0] != lit[1], "4 and 7 differ");
}

static void test_attract_holds(void)
{
    machine_reset(MODE_ATTRACT);
    int seen = 0, out = 0;
    for (int i = 0; i < 6000; i++) {
        machine_frame();
        if (M.ball_on && M.by >= 0) {
            seen++;
            if (M.by < TOP0 - BALL || M.by > BOT1) out++;
        }
    }
    CHECK(seen > 4000, "attract shows a ball most of the time: %d", seen);
    CHECK(out == 0, "ball stays in the court: %d frames out", out);
}

static void test_repeatable(void)
{
    int a[3], b[3];
    for (int r = 0; r < 2; r++) {
        machine_reset(MODE_ATTRACT);
        M.frame = 0; M.h = M.v = 0;
        machine_reset(MODE_ONE);
        for (int i = 0; i < 3000; i++) {
            M.keys = (i / 50) % 3 == 0 ? 1 : (i / 50) % 3 == 1 ? 2 : 0;
            machine_frame();
        }
        int *o = r ? b : a;
        o[0] = M.score1; o[1] = M.balls; o[2] = M.bx * 1000 + M.by;
    }
    CHECK(!memcmp(a, b, sizeof a), "the same knobs give the same game");
}

static void test_render(void)
{
    start(MODE_ONE);
    put_ball(250, 140, 0, 0);
    machine_frame();
    for (int v = 0; v < VIEW_N; v++) {
        view_mode = v;
        render_frame();
        CHECK(fb[140 - V_VIS0][250 - H_VIS0] != fb[200 - V_VIS0][300 - H_VIS0] || v == VIEW_BEAM,
              "view %d draws the ball", v);
    }
    view_mode = 0;
}

int main(void)
{
    test_timing();
    test_motion();
    test_ball_size();
    test_walls();
    test_paddle();
    test_speed();
    test_gate_and_goal();
    test_miss_and_over();
    test_two_players();
    test_digits();
    test_attract_holds();
    test_repeatable();
    test_render();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
