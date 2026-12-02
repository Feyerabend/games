/*
 * level.c - generating a street.
 *
 * Walk left to right: a building, a gap (an alley), a building... Each
 * building is a solid block with a roof on top, its height a few tiles
 * up or down from the last. The gaps widen and the roofs fill with
 * chimneys, water tanks, skylights and cats as the number grows. Wide
 * gaps get a clothes line to land on. The rules keep most jumps within
 * reach, but they do not prove it; solve() does, by playing the street.
 */
#include "level.h"
#include "solve.h"
#include "rng.h"

Level L;

const uint8_t tile_flags[T_N] = {
    [T_WALL_A] = F_SOLID, [T_WALL_B] = F_SOLID, [T_WALL_C] = F_SOLID,
    [T_WIN_A] = F_SOLID, [T_WIN_B] = F_SOLID, [T_WIN_C] = F_SOLID,
    [T_LIT_A] = F_SOLID, [T_LIT_B] = F_SOLID, [T_LIT_C] = F_SOLID,
    [T_ROOF] = F_SOLID, [T_BRICK] = F_SOLID, [T_CHIMTOP] = F_SOLID,
    [T_TANK] = F_SOLID, [T_TANKTOP] = F_SOLID,
    [T_LINE] = F_ONEWAY, [T_AWNING] = F_ONEWAY,
    [T_GLASS] = F_HAZARD,
    [T_TOWER] = F_SOLID, [T_TOWERTOP] = F_SOLID,
};

static Rng R;
static int busy[LW_MAX];     /* roof columns already used by something */
static int last_check;

static void thing(int kind, int x, int y, int a, int b)
{
    if (L.nthing >= MAXTHING) return;
    Thing *t = &L.th[L.nthing++];
    t->kind = kind; t->x = x; t->y = y; t->a = a; t->b = b;
    if (kind == TH_BUTTON) L.buttons++;
}

static void set(int tx, int ty, int t)
{
    if (tx >= 0 && tx < LW_MAX && ty >= 0 && ty < LH) L.t[ty][tx] = (uint8_t)t;
}

static void building(int x0, int w, int r, int style)
{
    for (int tx = x0; tx < x0 + w; tx++) {
        set(tx, r, T_ROOF);
        for (int ty = r + 1; ty < LH; ty++) {
            int win = (tx - x0) % 3 == 1 && (ty - r) % 3 == 2 && tx > x0 && tx < x0 + w - 1;
            int t = T_WALL_A + style;
            if (win) t = (rng_chance(&R, 30) ? T_LIT_A : T_WIN_A) + style;
            set(tx, ty, t);
        }
        busy[tx] = 0;
    }
    busy[x0] = busy[x0 + w - 1] = 1;
    L.buildings++;
}

static int free_run(int x, int n)
{
    for (int i = -1; i <= n; i++)
        if (busy[x + i]) return 0;
    return 1;
}

static void roof_things(int x0, int w, int r, int d, int first)
{
    int px_roof = r * TS;
    if (first)
        for (int i = 0; i < 6; i++) busy[x0 + i] = 1;   /* room to stand at the start */
    /* a checkpoint now and then, at the start of a roof */
    if (!first && x0 - last_check >= 42) {
        thing(TH_CHECK, (x0 + 1) * TS + 8, px_roof, 0, 0);
        busy[x0 + 1] = 1;
        last_check = x0;
    }
    /* chimneys: jump over them, or stand on them for the buttons */
    int nch = w >= 7 ? 1 + (w >= 13) : 0;
    for (int k = 0; k < nch; k++) {
        for (int tries = 0; tries < 8; tries++) {
            int c = rng_int(&R, x0 + 2, x0 + w - 3);
            if (!free_run(c, 1)) continue;
            int h = 1 + rng_chance(&R, 45) + (d >= 3 && rng_chance(&R, 20));
            for (int i = 1; i < h; i++) set(c, r - i, T_BRICK);
            set(c, r - h, T_CHIMTOP);
            busy[c] = 1;
            thing(TH_BUTTON, c * TS + 8, (r - h) * TS - 10, 0, 0);
            break;
        }
    }
    /* a water tank on wide roofs: a step up */
    if (w >= 11 && rng_chance(&R, 40)) {
        for (int tries = 0; tries < 8; tries++) {
            int c = rng_int(&R, x0 + 3, x0 + w - 6);
            if (!free_run(c, 3)) continue;
            for (int i = 0; i < 3; i++) {
                set(c + i, r - 1, T_TANK);
                set(c + i, r - 2, T_TANKTOP);
                busy[c + i] = 1;
            }
            for (int i = 0; i < 3; i++) thing(TH_BUTTON, (c + i) * TS + 8, (r - 2) * TS - 10, 0, 0);
            break;
        }
    }
    /* skylights: a hole in the roof */
    if (!first && d >= 2 && w >= 8 && rng_chance(&R, 30 + 8 * d)) {
        int n = 1 + (d >= 4 && rng_chance(&R, 40));
        for (int tries = 0; tries < 8; tries++) {
            int c = rng_int(&R, x0 + 2, x0 + w - 3 - n);
            if (!free_run(c, n + 1)) continue;
            for (int i = 0; i < n; i++) { set(c + i, r, T_GLASS); busy[c + i] = 1; }
            busy[c - 1] = busy[c + n] = 1;
            break;
        }
    }
    /* an aerial, for the skyline */
    if (rng_chance(&R, 35)) {
        int c = rng_int(&R, x0 + 1, x0 + w - 2);
        if (!busy[c] && tile_at(c, r - 1) == T_EMPTY) { set(c, r - 1, T_ANTENNA); set(c, r - 2, T_ANTENNA); }
    }
    /* a row of buttons over the open roof */
    if (rng_chance(&R, 50)) {
        int c = rng_int(&R, x0 + 1, x0 + w - 4);
        for (int i = 0; i < 3; i++)
            if (!busy[c + i]) thing(TH_BUTTON, (c + i) * TS + 8, px_roof - 26, 0, 0);
    }
    /* a cat patrols; it turns at the edges and at chimneys */
    if (!first && w >= 8 && rng_chance(&R, 20 + 12 * d)) {
        for (int tries = 0; tries < 8; tries++) {
            int c = rng_int(&R, x0 + 2, x0 + w - 3);
            if (busy[c] || tile_at(c, r) != T_ROOF) continue;
            thing(TH_CAT, c * TS + 8, px_roof, rng_chance(&R, 50) ? 1 : -1, 0);
            break;
        }
    }
}

void level_generate(uint32_t seed, int number)
{
    for (int y = 0; y < LH; y++)
        for (int x = 0; x < LW_MAX; x++) L.t[y][x] = T_EMPTY;
    L.seed = seed;
    L.number = number;
    L.nthing = L.buttons = L.buildings = L.gaps = 0;
    R = rng_seed(seed);
    int d = number < 1 ? 1 : number;
    int target = 150 + 25 * (d < 6 ? d : 6);
    last_check = 0;

    int x = 0, r = 20, w = 14, style = 0;
    building(x, w, r, style);
    L.start_x = 2 * TS + 3;
    L.start_y = r * TS - 18;
    roof_things(x, w, r, d, 1);
    x += w;

    while (x < target) {
        int gmax = 3 + (d >= 2) + (d >= 4);
        int g = rng_int(&R, 2, gmax);
        if (rng_chance(&R, 12 + 4 * d)) g = 5 + (d >= 3);   /* a wide alley: there will be a line */
        int nr = r + rng_int(&R, -3, 3);
        if (nr < 10) nr = 10;
        if (nr > 24) nr = 24;
        int up = r - nr;
        if (up >= 3 && g > 3) g = 3;
        if (up == 2 && g > 4 && g < 5) g = 4;
        if (g >= 5) {
            /* a clothes line across, a little below the lower roof */
            int lr = (r > nr ? r : nr) - 1;
            if (up > 0) lr = r;          /* climbing: the line is a step */
            for (int i = 1; i < g - 1; i++) set(x + i, lr, T_LINE);
            if (rng_chance(&R, 60)) thing(TH_BUTTON, (x + g / 2) * TS + 8, lr * TS - 12, 0, 0);
        } else if (g >= 3) {
            /* buttons along an arc over the alley */
            int top = (r < nr ? r : nr) * TS - 40;
            for (int i = 0; i < 3; i++) thing(TH_BUTTON, (x + i * (g - 1) / 2) * TS + 8 + (i - 1) * 6, top + (i == 1 ? -12 : 0), 0, 0);
        }
        if (g >= 3 && rng_chance(&R, 10 + 10 * d)) {
            /* a pigeon flaps back and forth over the gap */
            int top = (r < nr ? r : nr) * TS;
            thing(TH_PIGEON, (x + g / 2) * TS + 8, top - 56 - rng_int(&R, 0, 24), g * TS / 2 + 24, rng_int(&R, 0, 255));
        }
        L.gaps++;
        x += g;
        w = rng_int(&R, 6, 16);
        style = rng_int(&R, 0, 2);
        building(x, w, nr, style);
        roof_things(x, w, nr, d, 0);
        x += w;
        r = nr;
    }

    /* the last building, with the church tower and the goal before it */
    int gap = 2;
    x += gap;
    w = 13;
    building(x, w, r, 1);
    int tx = x + 9;
    for (int ty = r - 7; ty < r; ty++) { set(tx, ty, T_TOWER); set(tx + 1, ty, T_TOWER); }
    set(tx, r - 8, T_TOWERTOP);
    set(tx + 1, r - 8, T_TOWERTOP);
    L.goal_x = (x + 6) * TS;
    thing(TH_GOAL, L.goal_x + 8, r * TS, 0, 0);
    L.w = x + w;
}

void level_make(int number)
{
    for (int a = 0; a < 40; a++) {
        level_generate((uint32_t)number * 7919u + (uint32_t)a * 104729u + 17, number);
        L.attempts = a + 1;
        if (solve()) return;
    }
}
