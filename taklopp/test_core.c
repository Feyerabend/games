/*
 * test_core.c - native tests of the C core.
 *
 *   ./test_core                         run the tests
 *   ./test_core snap out.ppm LEVEL VIEW FRAMES   one frame after the solver's
 *                                       keys have played FRAMES frames
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level.h"
#include "player.h"
#include "solve.h"
#include "game.h"
#include "art.h"
#include "render.h"

static int checks, failed;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* A blank street with a floor, for the physics tests. */
static void flat(int floor_row)
{
    memset(L.t, 0, sizeof L.t);
    L.w = 60;
    L.nthing = 0;
    for (int x = 0; x < L.w; x++)
        for (int y = floor_row; y < LH; y++) L.t[y][x] = T_WALL_A;
}

static int box_in_solid(const Body *b)
{
    int px = b->x >> 8, py = b->y >> 8;
    for (int y = py; y < py + PH; y++)
        for (int x = px; x < px + PW; x++)
            if (flags_at(x >> 4, y >> 4) & F_SOLID) return 1;
    return 0;
}

static void test_physics(void)
{
    Body b;
    flat(20);
    int floor_y = 20 * TS - PH;

    /* running: speeds up to VMAX, and friction stops it */
    body_place(&b, 40, floor_y);
    int t = 0;
    while (b.vx < VMAX && t < 200) { body_step(&b, IN_RIGHT); t++; }
    CHECK(b.vx == VMAX, "top speed %d", b.vx);
    printf("physics: top speed %.2f px/frame after %d frames\n", b.vx / 256.0, t);
    t = 0;
    while (b.vx && t < 100) { body_step(&b, 0); t++; }
    CHECK(b.vx == 0 && t < 40, "stopping took %d frames", t);

    /* jump height: held all the way, and tapped */
    int rise[2];
    for (int k = 0; k < 2; k++) {
        body_place(&b, 400, floor_y);
        int top = b.y;
        for (int f = 0; f < 120; f++) {
            body_step(&b, (k == 0 || f < 2) ? IN_JUMP : 0);
            if (b.y < top) top = b.y;
        }
        rise[k] = (floor_y * SUB - top) >> 8;
        CHECK(b.ground && b.y == floor_y * SUB, "jump %d did not land back", k);
    }
    CHECK(rise[0] > 56 && rise[0] < 76, "held jump rises %d px", rise[0]);
    CHECK(rise[1] > 12 && rise[1] < rise[0] / 2, "tapped jump rises %d px", rise[1]);
    printf("physics: a held jump rises %d px, a tap %d px\n", rise[0], rise[1]);

    /* coyote time: off an edge, a jump still works for COYOTE frames */
    for (int late = COYOTE - 2; late <= COYOTE + 3; late += 5) {
        flat(20);
        for (int x = 10; x < L.w; x++)
            for (int y = 20; y < LH; y++) L.t[y][x] = 0;
        body_place(&b, 10 * TS - PW - 4, floor_y);
        b.vx = 300;
        int off = -1, jumped = 0;
        for (int f = 0; f < 60; f++) {
            int in = IN_RIGHT;
            if (off >= 0 && f == off + late) in |= IN_JUMP;
            int ev = body_step(&b, in);
            if (off < 0 && !b.ground) off = f;
            if (ev & EV_JUMP) jumped = 1;
        }
        CHECK(jumped == (late < COYOTE), "coyote: jump %d frames after the edge: jumped %d", late, jumped);
    }

    /* the jump buffer: pressed a few frames before landing still counts */
    for (int early = 3; early <= BUFFER + 4; early += BUFFER + 1) {
        flat(20);
        body_place(&b, 100, floor_y - 60);
        b.ground = 0;
        int land = -1;
        Body probe = b;
        for (int f = 0; f < 120 && land < 0; f++) if (body_step(&probe, 0) & EV_LAND) land = f;
        int jumped_at = -1;
        for (int f = 0; f < 120; f++) {
            int in = (f >= land - early && f < land + 3 && early <= BUFFER) || (f == land - early) ? IN_JUMP : 0;
            if (early > BUFFER) in = f == land - early ? IN_JUMP : 0;
            if (body_step(&b, in) & EV_JUMP) { jumped_at = f; break; }
        }
        CHECK((jumped_at >= 0) == (early <= BUFFER), "buffer: pressed %d frames early, jumped at %d (land %d)", early, jumped_at, land);
    }

    /* one-way: land on a line from above, jump up through it from below,
       and drop through it with down + jump */
    flat(24);
    for (int x = 5; x < 15; x++) L.t[20][x] = T_LINE;
    body_place(&b, 8 * TS, 20 * TS - PH - 30);
    b.ground = 0;
    for (int f = 0; f < 60; f++) body_step(&b, 0);
    CHECK(b.ground && (b.y >> 8) == 20 * TS - PH, "landed on the line at %d", b.y >> 8);
    body_step(&b, IN_DOWN | IN_JUMP);
    for (int f = 0; f < 60; f++) body_step(&b, 0);
    CHECK(b.ground && (b.y >> 8) == 24 * TS - PH, "dropped through to the floor: y %d", b.y >> 8);
    int through = 0;
    for (int f = 0; f < 80; f++) { body_step(&b, IN_JUMP); if ((b.y >> 8) < 20 * TS) through = 1; }
    CHECK(through, "jumped up through the line");

    /* the corner nudge: a head that clips a ledge by 3 px slides past */
    flat(24);
    for (int x = 0; x < 10; x++) L.t[19][x] = T_WALL_A;
    body_place(&b, 10 * TS - 3, 24 * TS - PH);
    int nudged = 0, bonked = 0;
    for (int f = 0; f < 40; f++) {
        int ev = body_step(&b, IN_JUMP);
        nudged |= (ev & EV_NUDGE) != 0;
        bonked |= (ev & EV_BONK) != 0;
    }
    CHECK(nudged && !bonked, "corner nudge: nudged %d bonked %d", nudged, bonked);

    /* walls stop you at their face, to the pixel */
    flat(24);
    for (int y = 0; y < 24; y++) L.t[y][20] = T_BRICK;
    body_place(&b, 100, 24 * TS - PH);
    for (int f = 0; f < 200; f++) body_step(&b, IN_RIGHT);
    CHECK((b.x >> 8) == 20 * TS - PW && b.vx == 0, "against the wall at %d", b.x >> 8);
}

/* Random keys over real streets: the box must never end up inside a
   solid tile. */
static void test_never_inside(void)
{
    uint32_t s = 12345;
    int bad = 0, frames = 0;
    for (int n = 1; n <= 6; n++) {
        level_generate(n * 31u, n);
        Body b;
        body_place(&b, L.start_x, L.start_y);
        int in = 0;
        for (int f = 0; f < 20000; f++) {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            if (f % 9 == 0) in = (int)(s & 7);
            if (in & IN_LEFT && in & IN_RIGHT) in &= ~IN_LEFT;
            int ev = body_step(&b, in);
            frames++;
            if (box_in_solid(&b)) bad++;
            if (ev & (EV_FELL | EV_HAZARD)) body_place(&b, L.start_x, L.start_y);
        }
    }
    CHECK(bad == 0, "inside a wall on %d of %d frames", bad, frames);
    printf("collision: %d random frames, never inside a solid tile\n", frames);
}

static void test_levels(void)
{
    int total_nodes = 0;
    for (int n = 1; n <= 20; n++) {
        level_make(n);
        CHECK(SOL.found, "street %d: no way found in %d attempts", n, L.attempts);
        total_nodes += SOL.nodes;
        /* the start stands on a roof, the goal is past every gap */
        Body b;
        body_place(&b, L.start_x, L.start_y);
        CHECK(!box_in_solid(&b), "street %d: start inside a wall", n);
        int things[5] = { 0 };
        for (int i = 0; i < L.nthing; i++) things[L.th[i].kind]++;
        CHECK(things[TH_GOAL] == 1, "street %d: %d goals", n, things[TH_GOAL]);
        if (n <= 5 || n == 20)
            printf("street %2d: %d tiles, %d buildings, %d buttons, %d cats, %d pigeons, %d checkpoints; solved in %d states (%d attempt%s), %.0f s of play\n",
                   n, L.w, L.buildings, things[TH_BUTTON], things[TH_CAT], things[TH_PIGEON], things[TH_CHECK], SOL.nodes,
                   L.attempts, L.attempts > 1 ? "s" : "", SOL.frames / 60.0);
    }
    printf("solver: %d states for 20 streets\n", total_nodes);

    /* the solver must say no when there is no way: two roofs of the same
       height, 7 tiles apart, can be jumped; 9 cannot */
    for (int gap = 7; gap <= 9; gap += 2) {
        flat(20);
        L.w = 40;
        for (int c = 10; c < 10 + gap; c++)
            for (int y = 0; y < LH; y++) L.t[y][c] = 0;
        L.start_x = 2 * TS;
        L.start_y = 20 * TS - PH;
        L.goal_x = 30 * TS;
        int ok = solve();
        CHECK(ok == (gap == 7), "a %d-tile alley: solved %d after %d states", gap, ok, SOL.nodes);
    }
    printf("solver: a 7-tile alley is crossed, a 9-tile alley refused after %d states\n", SOL.nodes);
}

/* The solver's keys, played through the whole game (buttons, checkpoints,
   the goal), reach the bell. */
static void test_demo(void)
{
    for (int n = 1; n <= 8; n++) {
        game_level(n);
        game_demo(1);
        int t = 0;
        while (G.state != ST_CLEAR && t++ < 60 * 300) game_tick();
        CHECK(G.state == ST_CLEAR, "street %d: the demo did not finish (state %d, x %d of %d)", n, G.state, G.p.x >> 8, L.goal_x);
        CHECK(G.deaths == 0, "street %d: the demo died %d times", n, G.deaths);
    }
}

static void test_enemies(void)
{
    /* a cat under a falling sweep is stomped; one met side-on is not */
    for (int k = 0; k < 2; k++) {
        flat(20);
        L.nthing = 0;
        L.th[L.nthing++] = (Thing){ TH_CAT, 200, 20 * TS, 1, 0 };
        L.th[L.nthing++] = (Thing){ TH_GOAL, 900, 20 * TS, 0, 0 };
        L.goal_x = 890;
        L.start_x = k == 0 ? 197 : 120;
        L.start_y = k == 0 ? 20 * TS - PH - 40 : 20 * TS - PH;
        G.demo = 0;
        game_restart();
        G.state = ST_PLAY;
        if (k == 0) G.p.ground = 0;
        G.e[0].vx = 0;
        G.input = k == 0 ? 0 : IN_RIGHT;
        for (int f = 0; f < 120 && G.state == ST_PLAY; f++) game_tick();
        if (k == 0) CHECK(G.stomps == 1 && G.deaths == 0, "stomp: %d stomps, %d deaths", G.stomps, G.deaths);
        else CHECK(G.deaths == 1 && G.stomps == 0, "side-on: %d stomps, %d deaths", G.stomps, G.deaths);
    }
}

/* The ring buffer, scrolled a pixel at a time, must show exactly what
   drawing every tile straight to the screen would. */
static void test_ring(void)
{
    game_level(2);
    G.state = ST_PLAY;
    int max_new = 0, bad = 0, frames = 0;
    render_frame();
    for (int f = 0; f < 600; f++) {
        G.pcam_x = G.cam_x = (f * 3) * SUB;
        int k = f % 240;
        G.pcam_y = G.cam_y = (140 + (k < 120 ? k : 240 - k)) * SUB;
        V.mode = 0;
        render_frame();
        frames++;
        if (f > 0 && V.tiles_drawn > max_new) max_new = V.tiles_drawn;
        int cx = V.cam_x, cy = V.cam_y;
        for (int y = 0; y < FB_H; y += 3)
            for (int x = 0; x < FB_W; x += 3) {
                int t = tile_at((cx + x) >> 4, (cy + y) >> 4);
                int i = tile_px[t][(cy + y) & 15][(cx + x) & 15];
                if (vram[(cy + y) % VR_H][(cx + x) % VR_W] != i) bad++;
            }
    }
    CHECK(bad == 0, "ring buffer: %d pixels differ from the tiles they should show", bad);
    CHECK(max_new <= 13 + 22 + 1, "ring buffer: up to %d new tiles in a frame", max_new);
    printf("ring buffer: %d frames scrolled, at most %d tiles painted in a frame (a full screen is %d), %d in all\n",
           frames, max_new, 21 * 12, V.tiles_total);
}

static int snap(const char *out, int n, int mode, int frames)
{
    art_build();
    game_level(n);
    game_demo(1);
    for (int f = 0; f < frames; f++) game_tick();
    V.mode = mode;
    G.alpha = 0;
    render_frame();
    FILE *fp = fopen(out, "wb");
    if (!fp) return 1;
    fprintf(fp, "P6\n%d %d\n255\n", FB_W, FB_H);
    for (int y = 0; y < FB_H; y++)
        for (int x = 0; x < FB_W; x++) {
            uint32_t c = fb[y][x];
            unsigned char p[3] = { (unsigned char)(c & 255), (unsigned char)(c >> 8 & 255), (unsigned char)(c >> 16 & 255) };
            fwrite(p, 1, 3, fp);
        }
    fclose(fp);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "snap"))
        return snap(argv[2], argc > 3 ? atoi(argv[3]) : 1, argc > 4 ? atoi(argv[4]) : 0, argc > 5 ? atoi(argv[5]) : 300);
    art_build();
    test_physics();
    test_never_inside();
    test_levels();
    test_demo();
    test_enemies();
    test_ring();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
