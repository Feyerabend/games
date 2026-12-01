/*
 * test_core.c - checks the core natively, without a browser.
 */
#include <stdio.h>
#include "draw.h"
#include "anim.h"

static int failed, passed;

#define CHECK(cond, ...) do { \
    if (cond) passed++; \
    else { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static int max_step(void)
{
    int worst = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x + 1 < N; x++) {
            int a = C.t[y][x].h - C.t[y][x + 1].h, b = C.t[x][y].h - C.t[x + 1][y].h;
            if (a < 0) a = -a;
            if (b < 0) b = -b;
            if (a > worst) worst = a;
            if (b > worst) worst = b;
        }
    return worst;
}

static void test_terrain(void)
{
    int water = 0, land = 0, bad = 0;
    for (uint32_t s = 1; s <= 40; s++) {
        city_init(s);
        if (max_step() > 1) bad++;
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                water += C.t[y][x].kind == K_WATER;
                land += C.t[y][x].kind != K_WATER;
            }
        if (C.t[N / 2][0].kind != K_ROAD) bad++;
    }
    CHECK(bad == 0, "%d maps with a step over one level or no road in", bad);
    CHECK(water > land / 10 && water < land, "water %d, land %d", water, land);
}

static void test_terraform(void)
{
    city_init(3);
    int x = 40, y = 12;
    while (C.t[y][x].kind != K_GRASS && C.t[y][x].kind != K_TREES) x++;
    C.money = 100000;
    for (int k = 0; k < 5; k++) city_tool(T_RAISE, x, y);
    CHECK(max_step() <= 1, "raising broke the slope rule");
    CHECK(C.t[y][x].h >= 5 || C.t[y][x].h == MAXH, "tile only reached %d", C.t[y][x].h);
    for (int k = 0; k < 9; k++) city_tool(T_LOWER, x, y);
    CHECK(max_step() <= 1, "lowering broke the slope rule");
}

/* Lay out a small town by script; the same script must give the same city. */
static void build_town(uint32_t seed)
{
    city_init(seed);
    C.money = 100000;
    int y0 = N / 2;
    for (int x = N / 3; x < N / 3 + 16; x++) city_tool(T_ROAD, x, y0);
    for (int x = 2; x < N / 3 + 16; x++) {
        city_tool(T_RES, x, y0 - 1);
        city_tool(T_RES, x, y0 - 2);
        city_tool(x % 3 ? T_COM : T_IND, x, y0 + 1);
    }
    city_tool(T_PLANT, N / 3 + 16, y0 + 1);
    city_tool(T_ROAD, N / 3 + 16, y0);
    for (int m = 0; m < 120; m++) city_month();
}

static void test_town(void)
{
    build_town(11);
    int pop = C.pop, money = C.money, jobs = C.jobs_c + C.jobs_i;
    CHECK(pop > 300, "the town only reached %d residents", pop);
    CHECK(jobs > 50, "only %d jobs", jobs);
    CHECK(C.unpowered == 0 || C.power_use > C.power_cap, "%d zones dark with power to spare", C.unpowered);
    printf("  scripted town after ten years: %d residents, %d jobs, %d money, %d/%d power\n",
           pop, jobs, money, C.power_use, C.power_cap);
    build_town(11);
    CHECK(C.pop == pop && C.money == money, "replay differs: %d vs %d", C.pop, pop);
}

/* With too little power, the tiles nearest the plant keep it. */
static void test_brownout(void)
{
    city_init(5);
    C.money = 1000000;
    int y0 = 8;
    for (int x = 1; x < N - 1; x++) {
        C.t[y0][x].kind = K_GRASS;
        C.t[y0][x].h = 3;
        C.t[y0 + 1][x].kind = K_GRASS;
        C.t[y0 + 1][x].h = 3;
    }
    city_tool(T_PLANT, 1, y0);
    for (int x = 2; x < N - 1; x++) city_tool(T_ROAD, x, y0);
    for (int x = 2; x < N - 1; x++) {
        city_tool(T_IND, x, y0 + 1);
        C.t[y0 + 1][x].level = 3;     /* each draws 4 */
    }
    city_month();
    CHECK(C.power_use > C.power_cap, "expected a shortage: %d of %d", C.power_use, C.power_cap);
    CHECK(C.t[y0 + 1][3].powered && !C.t[y0 + 1][N - 3].powered, "the far end should go dark first");
}

/* A frame of the real map: some tiles drawn, the rest culled. */
static void test_frame(void)
{
    city_init(21);
    view_init();
    anim_reset();
    V.dayonly = 1;
    view_tick(0);
    draw_frame();
    CHECK(V.drawn > 300 && V.culled > 0, "drew %d, culled %d", V.drawn, V.culled);
    printf("  frame: %d tiles drawn, %d culled, %d pixels, %d shapes\n", V.drawn, V.culled, r_pixels, r_shapes);
}

/* Exact picking on flat ground, where nothing can be in the way. */
static void test_pick_flat(void)
{
    city_init(22);
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            C.t[y][x].h = 2;
            C.t[y][x].kind = K_GRASS;
        }
    view_init();
    V.dayonly = 1;
    view_tick(0);
    int ok = 0, tried = 0;
    for (int rot = 0; rot < 4; rot++) {
        draw_frame();
        for (int y = 16; y < 48; y += 5)
            for (int x = 16; x < 48; x += 5) {
                int sx, sy;
                project((float)x + 0.5f, (float)y + 0.5f, 2.0f * HU, &sx, &sy);
                if (sx < 0 || sy < 0 || sx >= FB_W || sy >= FB_H) continue;
                tried++;
                ok += pick(sx, sy) == y * N + x;
            }
        view_rotate(1);
    }
    CHECK(tried > 50 && ok == tried, "flat ground: picked %d of %d", ok, tried);
}

int main(void)
{
    test_terrain();
    test_terraform();
    test_town();
    test_brownout();
    test_frame();
    test_pick_flat();
    printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}
