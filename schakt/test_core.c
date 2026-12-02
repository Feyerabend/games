/*
 * test_core.c - native checks of the chip and the cartridge.
 */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "cart.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int sc_drawn;            /* the scroll the last frame was drawn with */

static void frame(void) { sc_drawn = cart_scroll(); cart_frame(); }

static int at(int line, int x) { return who[line][CLK_HBLANK + x]; }

static int is_cave_line(int s) { return s % ZONE >= 2; }

/* Pixels where the playfield disagrees with the ROM's walls. */
static int wall_mismatch(int x0, int x1, int mirrored)
{
    int n = 0;
    for (int s = 0; s < L_CAVE; s++) {
        if (!is_cave_line(s)) continue;
        int row = ((sc_drawn + s) >> 2) & (ROWS - 1), lw = rom_wall[row][0], rw = rom_wall[row][1];
        for (int x = x0; x < x1; x++) {
            int w = at(TOP_CAVE + s, x);
            if (w == WHO_P0 || w == WHO_P1) continue;
            int p = x >> 2;
            if (mirrored && p >= 20) p = 39 - p;
            int want = p < lw || p >= 40 - rw;
            if (want != (w == WHO_PF)) n++;
        }
    }
    return n;
}

static int leftmost(int who_id, int l0, int l1)
{
    int best = 999;
    for (int l = l0; l < l1; l++)
        for (int x = 0; x < PIX_W; x++)
            if (at(l, x) == who_id && x < best) best = x;
    return best;
}

static uint32_t picture_hash(void)
{
    uint32_t h = 2166136261u;
    for (int l = 0; l < LINES; l++)
        for (int k = 0; k < CLK_LINE; k++) h = (h ^ scr[l][k]) * 16777619u;
    return h;
}

static int nth_write(int line, int reg, int n)   /* the clock of the nth write to reg */
{
    for (int i = 0; i < line_nw[line]; i++)
        if (line_w[line][i].reg == reg && n-- == 0) return line_w[line][i].clk;
    return -1;
}

static void test_ram(void)
{
    CHECK(ram_bytes() <= 128, "RAM is %d bytes", ram_bytes());
    CHECK(!strcmp(ram_field(offsetof(Ram, buf)), "buf") && ram_index(offsetof(Ram, buf)) == 0, "buf");
    CHECK(!strcmp(ram_field(offsetof(Ram, buf) + 11), "buf") && ram_index(offsetof(Ram, buf) + 11) == 11, "buf end");
    CHECK(!strcmp(ram_field(offsetof(Ram, zone_f) + 2), "zone_f"), "zone_f");
    CHECK(!strcmp(ram_field(offsetof(Ram, taken)), "taken"), "taken");
    CHECK(!strcmp(ram_field(offsetof(Ram, cx)), "cx"), "cx");
    CHECK(!strcmp(ram_field(ram_bytes() - 1), "tmp"), "last byte");
    CHECK(!strcmp(ram_field(ram_bytes()), "?"), "past the end");
}

static void test_positioning(void)
{
    int bad = 0;
    for (int x = 20; x <= 148; x++) {
        uint8_t q, f;
        pos_pick(C0_OBJECT, x, 8, &q, &f);
        if (pos_landing(C0_OBJECT, q - 1) + (int8_t)f != x || (int8_t)f < -8 || (int8_t)f > 7) bad++;
    }
    CHECK(bad == 0, "%d object positions out of reach", bad);
    bad = 0;
    for (int x = 8; x <= 152; x++) {
        uint8_t q, f;
        pos_pick(C0_PLAYER, x, 11, &q, &f);
        if (pos_landing(C0_PLAYER, q - 1) + (int8_t)f != x) bad++;
    }
    CHECK(bad == 0, "%d player positions out of reach", bad);
    CHECK(pos_landing(C0_PLAYER, 0) == 3, "a strobe in blanking lands at 3");
}

static void test_frame(void)
{
    cart_build(1);
    R.flags = 0; R.late = 0;
    cart_reset();
    frame(); frame();
    CHECK(last_frame_lines == LINES, "frame has %d lines", last_frame_lines);
    CHECK(cave_cycles_max <= CYC_LINE, "a cave line took %d cycles", cave_cycles_max);
    int over = 0, n[8] = { 0 };
    for (int l = 0; l < LINES; l++) { over += line_over[l]; n[line_kind[l]]++; }
    CHECK(over == 0, "%d lines overran", over);
    CHECK(n[K_CAVE] == L_CAVE - 8, "cave lines %d", n[K_CAVE]);
    CHECK(n[K_SEAM_A] == 4 && n[K_SEAM_B] == 4, "seams %d %d", n[K_SEAM_A], n[K_SEAM_B]);
    CHECK(n[K_SCORE] == L_SCORE, "score lines %d", n[K_SCORE]);
    CHECK(n[K_POS] == 2, "positioning lines %d", n[K_POS]);
    CHECK(n[K_OVER] == L_OVER, "overscan lines %d", n[K_OVER]);
    CHECK(line_kind[TOP_CAVE] == K_SEAM_A && line_kind[TOP_CAVE + 1] == K_SEAM_B, "the first zone starts with seams");

    /* no picture during blanking */
    int lit = 0;
    for (int l = 0; l < TOP_VISIBLE; l++) for (int k = 0; k < CLK_LINE; k++) lit += who[l][k] != WHO_BLANK;
    for (int l = TOP_OVER; l < LINES; l++) for (int k = 0; k < CLK_LINE; k++) lit += who[l][k] != WHO_BLANK;
    CHECK(lit == 0, "%d pixels outside the picture", lit);
    lit = 0;
    for (int l = TOP_VISIBLE; l < TOP_OVER; l++) for (int k = 0; k < CLK_HBLANK; k++) lit += who[l][k] != WHO_BLANK;
    CHECK(lit == 0, "%d pixels in horizontal blanking", lit);

    /* the writes land in their windows */
    int early = 0, late = 0, lines = 0;
    for (int s = 0; s < L_CAVE; s++) {
        if (!is_cave_line(s)) continue;
        int l = TOP_CAVE + s;
        lines++;
        if (nth_write(l, R_PF0, 0) >= CLK_HBLANK) early++;
        if (nth_write(l, R_PF1, 0) > CLK_HBLANK + 16) early++;
        if (nth_write(l, R_PF2, 0) > CLK_HBLANK + 48) early++;
        int a = nth_write(l, R_PF0, 1), b = nth_write(l, R_PF1, 1), c = nth_write(l, R_PF2, 1);
        if (a < CLK_HBLANK + 16 || a > CLK_HBLANK + 80) late++;
        if (b < CLK_HBLANK + 48 || b > CLK_HBLANK + 96) late++;
        if (c < CLK_HBLANK + 80 || c > CLK_HBLANK + 128) late++;
    }
    CHECK(lines == L_CAVE - 8 && early == 0, "%d left-half writes too late", early);
    CHECK(late == 0, "%d right-half writes outside their windows", late);

    CHECK(wall_mismatch(0, PIX_W, 0) == 0, "%d pixels differ from the shaft in ROM", wall_mismatch(0, PIX_W, 0));

    /* the seams */
    int comb = 0, crack = 0;
    for (int k = 0; k < NZONES; k++) {
        int a = TOP_CAVE + ZONE * k, b = a + 1;
        for (int x = 0; x < 8; x++) comb += at(b, x) == WHO_COMB;
        for (int x = 0; x < PIX_W; x++) crack += at(a, x) == WHO_PF || (x >= 8 && at(b, x) == WHO_PF);
    }
    CHECK(comb == 8 * NZONES, "comb pixels %d", comb);
    CHECK(crack == 0, "%d rock pixels in the cracks", crack);
}

static void test_scroll_and_buffers(void)
{
    cart_build(7);
    cart_reset();
    int misses0 = fetch_misses, bad = 0, over = 0;
    for (int i = 0; i < 4000; i++) {
        frame();
        if (i % 37 == 0) bad += wall_mismatch(0, PIX_W, 0);
        if (cave_cycles_max > CYC_LINE || last_frame_lines != LINES) over++;
    }
    CHECK(fetch_misses == misses0, "%d rows not fetched in time", fetch_misses - misses0);
    CHECK(bad == 0, "%d wrong wall pixels while scrolling", bad);
    CHECK(over == 0, "%d frames overran", over);
    CHECK(cart_scroll() != 0, "the shaft scrolls");

    /* across the end of the ROM */
    R.scroll_lo = (WORLD - 60) & 255; R.scroll_hi = (WORLD - 60) >> 8;
    frame();
    int b = 0;
    for (int i = 0; i < 200; i++) { frame(); b += wall_mismatch(0, PIX_W, 0); }
    CHECK(b == 0 && fetch_misses == misses0, "wrap: %d wrong pixels, %d misses", b, fetch_misses - misses0);
    CHECK(cart_scroll() < 200, "scroll wrapped to %d", cart_scroll());
}

static void test_objects(void)
{
    cart_build(3);
    cart_reset();
    int seen = 0, wrong = 0;
    for (int i = 0; i < 1500; i++) {
        frame();
        Ram r = R;      /* prepare() has moved on: re-derive what was drawn from the picture */
        (void)r;
        for (int k = 0; k < NZONES; k++) {
            int l0 = TOP_CAVE + ZONE * k + 2, l1 = TOP_CAVE + ZONE * (k + 1);
            int x = leftmost(WHO_P1, l0, l1);
            if (x == 999) continue;
            seen++;
            /* every sprite pixel of the zone must lie within 8 of the leftmost */
            for (int l = l0; l < l1; l++)
                for (int xx = 0; xx < PIX_W; xx++)
                    if (at(l, xx) == WHO_P1 && (xx - x > 7 || xx < x)) wrong++;
        }
    }
    CHECK(seen > 1000, "objects seen %d", seen);
    CHECK(wrong == 0, "%d object pixels out of place", wrong);

    /* placed where the RAM says: check the frame just after a prepare */
    cart_reset();
    int ok = 0, tried = 0;
    for (int i = 0; i < 600; i++) {
        uint8_t zx[NZONES], zt[NZONES]; int8_t zy[NZONES];
        for (int k = 0; k < NZONES; k++) { zx[k] = R.zone_x[k]; zt[k] = R.zone_t[k]; zy[k] = (int8_t)R.zone_y[k]; }
        frame();
        for (int k = 0; k < NZONES; k++) {
            if (zt[k] == OBJ_NONE || zy[k] < 2 || zy[k] > ZONE - SPR_H) continue;
            tried++;
            int l0 = TOP_CAVE + ZONE * k + zy[k];
            ok += leftmost(WHO_P1, l0, l0 + SPR_H) == zx[k];
        }
    }
    CHECK(tried > 300 && ok == tried, "objects at their x: %d of %d", ok, tried);

    /* without repositioning every zone shows its object at the same x */
    R.flags = F_NOREPOS;
    int diff = 0, pairs = 0;
    for (int i = 0; i < 300; i++) {
        int8_t zy[NZONES]; uint8_t zt[NZONES];
        for (int k = 0; k < NZONES; k++) { zy[k] = (int8_t)R.zone_y[k]; zt[k] = R.zone_t[k]; }
        frame();
        int first = -1;
        for (int k = 0; k < NZONES; k++) {
            if (zt[k] == OBJ_NONE || zy[k] < 2 || zy[k] > ZONE - SPR_H) continue;
            int l0 = TOP_CAVE + ZONE * k + zy[k];
            int x = leftmost(WHO_P1, l0, l0 + SPR_H);
            if (x == 999) continue;
            if (first < 0) first = x;
            else { pairs++; diff += x != first; }
        }
    }
    CHECK(pairs > 50, "zone pairs %d", pairs);
    CHECK(diff == 0, "%d zones at another x without repositioning", diff);
    R.flags = 0;
}

static void test_experiments(void)
{
    cart_build(5);
    cart_reset();
    for (int i = 0; i < 100; i++) frame();

    R.flags = F_SYMMETRIC;
    frame(); frame();
    CHECK(wall_mismatch(0, PIX_W, 1) == 0, "without mid-line writes the right half mirrors the left");
    CHECK(wall_mismatch(0, PIX_W, 0) > 0, "and differs from the shaft in ROM");
    CHECK(line_cycles[TOP_CAVE + 10] == 56, "and the line has time to spare: %d", line_cycles[TOP_CAVE + 10]);
    R.flags = 0;

    R.late = 1;
    int b = 0;
    for (int i = 0; i < 20; i++) { frame(); b += wall_mismatch(0, PIX_W, 0); }
    CHECK(b == 0, "one fetch earlier still fits: %d", b);

    R.late = 2;
    int left = 0, right = 0;
    for (int i = 0; i < 20; i++) {
        frame();
        left += wall_mismatch(0, PIX_W / 2, 0);
        right += wall_mismatch(PIX_W / 2, PIX_W, 0);
    }
    CHECK(left == 0, "late writes leave the left alone: %d", left);
    CHECK(right > 0, "late writes spoil the right: %d", right);
    CHECK(last_frame_lines == LINES && cave_cycles_max <= CYC_LINE, "but take no longer");
    R.late = 0;

    R.flags = F_OVERRUN;
    frame();
    int over = 0;
    for (int l = 0; l < LINES; l++) over += line_over[l];
    CHECK(last_frame_lines > LINES + 100, "overrun frame has %d lines", last_frame_lines);
    CHECK(over > 90, "%d lines overran", over);
    CHECK(cave_cycles_max == 78, "an overrun line wants %d cycles", cave_cycles_max);
    R.flags = 0;
    frame();
    CHECK(last_frame_lines == LINES, "back to %d lines", last_frame_lines);
}

static void test_score(void)
{
    cart_build(2);
    cart_reset();
    R.gems = 0x42; R.depth = 0x17; R.lives = 2;
    frame();                         /* prepare at the end makes the digit rows */
    R.gems = 0x42; R.depth = 0x17; R.lives = 2;
    frame();
    int l = TOP_VISIBLE + 1;         /* digit row 0, first line */
    /* "4" top row 101 at playfield pixels 4..6; "2" top row 111 at 8..10 */
    CHECK(at(l, 16) == WHO_PF && at(l, 20) != WHO_PF && at(l, 24) == WHO_PF, "tens of gems");
    CHECK(at(l, 32) == WHO_PF && at(l, 36) == WHO_PF && at(l, 40) == WHO_PF, "units of gems");
    /* "1" top row 010 at 24..26 */
    CHECK(at(l, 96) != WHO_PF && at(l, 100) == WHO_PF && at(l, 104) != WHO_PF, "tens of depth");
    /* lives: two blocks of PF0 on the left, none on the right */
    CHECK(at(l, 0) == WHO_PF && at(l, 4) == WHO_PF && at(l, 8) != WHO_PF, "lives bar");
    CHECK(at(l, 80) != WHO_PF && at(l, 84) != WHO_PF, "the right half's PF0 cleared in time");
    CHECK(scr[l][CLK_HBLANK + 16] != scr[l][CLK_HBLANK + 100], "score colours differ by half");
    CHECK(at(l + 10, 16) != WHO_PF, "below the digits");
}

static void play_until(int state, int max)
{
    for (int i = 0; i < max && R.state != state; i++) frame();
}

static void test_play(void)
{
    cart_build(4);
    cart_reset();
    R.input = IN_FIRE;
    frame();
    R.input = 0;
    CHECK(R.state == ST_PLAY && R.lives == 3, "fire starts a game");
    frame();
    CHECK(C.p0 == R.px, "player placed at %d, wants %d", C.p0, R.px);

    /* steering */
    int x0 = R.px;
    R.input = IN_RIGHT;
    frame(); frame(); frame();
    R.input = 0;
    CHECK(R.px == x0 + 6, "right moves 2 a frame: %d -> %d", x0, R.px);
    frame();
    CHECK(C.p0 == R.px, "and the sprite follows");

    /* the player drawn where it is */
    R.timer = 0;
    frame(); frame();
    if (R.pat0 == 1) {
        frame();
        CHECK(leftmost(WHO_P0, TOP_CAVE + PLAYER_S + 8, TOP_CAVE + PLAYER_S + 9) == C.p0 + 1, "miner on screen");
    }

    /* falling: the shaft moves up */
    int s0 = cart_scroll();
    for (int i = 0; i < 60; i++) { R.timer = 50; frame(); }
    CHECK(cart_scroll() > s0 + 30, "fell %d lines in a second", cart_scroll() - s0);
    s0 = cart_scroll();
    R.input = IN_DOWN;
    for (int i = 0; i < 60; i++) { R.timer = 50; frame(); }
    R.input = 0;
    CHECK(cart_scroll() > s0 + 90, "faster with down: %d", cart_scroll() - s0);
    CHECK(R.deep >= 3, "depth counted: %d", R.deep);

    /* into the wall */
    R.timer = 0; R.px = 0;
    frame(); frame();
    CHECK(R.state == ST_CRASH, "a wall crashes the miner");
    CHECK(R.cx & CX_P0PF, "the latch saw it");
    int lives = R.lives;
    play_until(ST_PLAY, 200);
    CHECK(R.state == ST_PLAY && R.lives == lives - 1, "one life lost, playing again");
    CHECK(R.timer > 100, "untouchable for a while: %d", R.timer);
    int row = ((cart_scroll() + PLAYER_S + 8) >> 2) & (ROWS - 1);
    CHECK(R.px > rom_wall[row][0] * 4 && R.px + 8 < PIX_W - rom_wall[row][1] * 4, "respawn in the gap");

    /* a gem: object 1 at world line 72; put it on the miner */
    cart_start();
    R.timer = 200;
    int sc = OBJ_GAP * 1 + OBJ_OFF - PLAYER_S - 2;
    R.scroll_lo = (uint8_t)sc; R.scroll_hi = (uint8_t)(sc >> 8);
    R.px = rom_obj_x[1];
    frame();                    /* prepare places them */
    R.px = R.zone_x[0];
    frame();
    int got = 0;
    for (int i = 0; i < 6; i++) { R.timer = 200; frame(); if (R.gems) { got = 1; break; } }
    CHECK(rom_obj_t[1] == OBJ_GEM, "object 1 is a gem");
    CHECK(got && R.gems == 1, "the gem picked up: %x", R.gems);
    for (int i = 0; i < 10; i++) { R.timer = 200; frame(); }
    CHECK(R.gems == 1, "only once: %x", R.gems);

    /* the last life */
    R.lives = 1; R.timer = 0; R.px = 0;
    frame(); frame();
    play_until(ST_OVER, 200);
    CHECK(R.state == ST_OVER && R.lives == 0, "game over");
    R.input = 0; frame();
    R.input = IN_FIRE; frame(); R.input = 0;
    CHECK(R.state == ST_PLAY && R.lives == 3 && R.gems == 0, "fire again starts anew");
}

static void test_bat(void)
{
    cart_build(4);
    int j = -1;
    for (int i = 3; i < NOBJ; i++) if (rom_obj_t[i] == OBJ_BAT) { j = i; break; }
    CHECK(j >= 0, "the ROM has bats");
    if (j < 0) return;
    cart_reset();
    cart_start();
    int sc = OBJ_GAP * j + OBJ_OFF - PLAYER_S - 2;
    R.scroll_lo = (uint8_t)sc; R.scroll_hi = (uint8_t)(sc >> 8);
    R.timer = 200;
    frame();
    int hit = 0;
    for (int i = 0; i < 6 && !hit; i++) {
        R.px = R.zone_x[0];
        R.timer = i < 2 ? 200 : 0;
        frame();
        hit = R.state == ST_CRASH;
    }
    CHECK(hit, "a bat crashes the miner");
}

static void test_repeatable(void)
{
    uint32_t h[2];
    for (int run = 0; run < 2; run++) {
        cart_build(9);
        R.flags = 0; R.late = 0;
        cart_reset();
        for (int i = 0; i < 400; i++) {
            R.input = (uint8_t)((i == 5 ? IN_FIRE : 0) | ((i / 30) & 1 ? IN_LEFT : IN_RIGHT));
            frame();
        }
        h[run] = picture_hash();
    }
    CHECK(h[0] == h[1], "the same keys make the same picture");
}

int main(void)
{
    test_ram();
    test_positioning();
    test_frame();
    test_scroll_and_buffers();
    test_objects();
    test_experiments();
    test_score();
    test_play();
    test_bat();
    test_repeatable();
    printf("%d checks, %d failed (RAM %d bytes)\n", checks, fails, ram_bytes());
    return fails != 0;
}
