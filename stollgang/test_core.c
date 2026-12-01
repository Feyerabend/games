/*
 * test_core.c - checks the core natively, without a browser.
 */
#include <stdio.h>
#include "screen.h"

static int failed, passed;

#define CHECK(cond, ...) do { \
    if (cond) passed++; \
    else { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* Every open cell reachable from the ladder up, and the way down present. */
static void test_levels(void)
{
    static DMap d;
    int bad_reach = 0, bad_ladder = 0, levels = 0, caves = 0, open_min = MW * MH;

    for (uint32_t seed = 1; seed <= 300; seed++) {
        game_init(seed);
        for (int depth = 1; depth <= MAXDEPTH; depth++) {
            int kind;
            Map m;
            kind = game_level_kind(depth);
            Rng r = rng_seed(mix32(seed) ^ (uint32_t)depth * 0x9E3779B9u);
            rng_next(&r);
            gen_level(&m, &r, kind, -1, depth == MAXDEPTH);
            levels++;
            caves += kind == GEN_CAVES;
            dmap_clear(d);
            d[m.upy][m.upx] = 0;
            dmap_bfs(d, &m, 0);
            int open = 0;
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (!passable(&m, x, y)) continue;
                    open++;
                    if (d[y][x] >= DINF) bad_reach++;
                }
            if (open < open_min) open_min = open;
            if (m.t[m.upy][m.upx] != T_UP) bad_ladder++;
            if (depth < MAXDEPTH && m.t[m.downy][m.downx] != T_DOWN) bad_ladder++;
            for (int x = 0; x < MW; x++)
                if (m.t[0][x] != T_WALL || m.t[MH - 1][x] != T_WALL) bad_reach++;
        }
    }
    CHECK(bad_reach == 0, "%d open cells cut off or border breached", bad_reach);
    CHECK(bad_ladder == 0, "%d missing ladders", bad_ladder);
    CHECK(caves > levels / 4 && caves < levels * 3 / 4, "%d caves of %d levels", caves, levels);
    CHECK(open_min > 150, "a level with only %d open cells", open_min);
    printf("  %d levels, %d of them caves; smallest has %d open cells\n", levels, caves, open_min);
}

/* Stopping early must not change what comes before. */
static void test_stages(void)
{
    for (int kind = 0; kind < 2; kind++) {
        int n = gen_stages(kind), same = 1;
        Map full, part;
        Rng r1 = rng_seed(77), r2 = rng_seed(77);
        gen_level(&full, &r1, kind, -1, 0);
        gen_level(&part, &r2, kind, n - 1, 0);
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) same &= full.t[y][x] == part.t[y][x];
        CHECK(same, "kind %d: last stage differs from the full run", kind);
    }
}

static void test_fov(void)
{
    static Map m;
    static Fov f;

    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            m.t[y][x] = (x == 0 || y == 0 || x == MW - 1 || y == MH - 1) ? T_WALL : T_FLOOR;
    fov_compute(&f, &m, 40, 10, 6);
    int ok = 1;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            int d2 = (x - 40) * (x - 40) + (y - 10) * (y - 10);
            if ((d2 <= 36 + 6) != f.vis[y][x]) ok = 0;
        }
    CHECK(ok, "open room: visible set is not the disc of radius 6");
    fov_compute(&f, &m, 40, 10, 1);
    CHECK(f.visible == 9, "radius 1 should show the eight neighbours, got %d", f.visible - 1);

    m.t[10][42] = T_WALL;                 /* a pillar two steps east */
    fov_compute(&f, &m, 40, 10, 8);
    CHECK(f.vis[10][42], "the pillar itself should be visible");
    CHECK(!f.vis[10][44] && !f.vis[10][46], "cells behind the pillar should be hidden");
    CHECK(f.vis[10][38], "the other way should be clear");
    /* In a corridor almost everything is in shadow and never looked at. */
    for (int y = 1; y < MH - 1; y++)
        for (int x = 1; x < MW - 1; x++) m.t[y][x] = y == 10 ? T_FLOOR : T_WALL;
    fov_compute(&f, &m, 40, 10, 8);
    CHECK(f.examined < 60, "corridor: examined %d of the 289 cells in the square", f.examined);
    printf("  corridor, radius 8: %d cells examined, %d visible\n", f.examined, f.visible);
}

static void test_dmap(void)
{
    static Map m;
    static DMap d;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            m.t[y][x] = (x == 0 || y == 0 || x == MW - 1 || y == MH - 1) ? T_WALL : T_FLOOR;
    dmap_clear(d);
    d[5][5] = 0;
    dmap_bfs(d, &m, 0);
    CHECK(d[5][15] == 10 * STEP && d[15][15] == 10 * STEP, "diagonal steps should cost one");
    int smooth = 1;
    for (int y = 1; y < MH - 1; y++)
        for (int x = 1; x < MW - 2; x++) {
            int diff = d[y][x] - d[y][x + 1];
            if (diff > STEP || diff < -STEP) smooth = 0;
        }
    CHECK(smooth, "neighbours differ by more than a step");
}

/* The same keys on the same seed must play out the same. */
static int play(uint32_t seed, int keys)
{
    Rng r = rng_seed(5);
    game_init(seed);
    game_key(K_START);
    for (int i = 0; i < keys && g.state == ST_PLAY; i++) {
        int k;
        if (i % 7 == 0) k = K_EXPLORE;
        else if (cur()->map.t[g.py][g.px] == T_DOWN) k = K_DOWN;
        else if (g.hp * 2 < g.maxhp && g.draughts) k = K_QUAFF;
        else k = rng_int(&r, K_N, K_NW);
        game_key(k);
    }
    return g.turn * 1000 + g.depth * 100 + g.hp;
}

static void test_replay(void)
{
    int a = play(1984, 3000), turn = g.turn, depth = g.depth, state = g.state;
    int b = play(1984, 3000);
    CHECK(a == b, "replay differs");
    CHECK(turn > 100, "only %d turns played", turn);
    printf("  scripted game on mine 1984: %d turns, reached depth %d, %s\n", turn, depth,
           state == ST_DEAD ? "died" : "alive");

    screen_draw();
    int printable = 1;
    for (int r = 0; r < SROWS; r++)
        for (int c = 0; c < SCOLS; c++) printable &= scr[r][c].ch >= 32;
    CHECK(printable, "a control character on screen");
}

int main(void)
{
    test_levels();
    test_stages();
    test_fov();
    test_dmap();
    test_replay();
    printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}
