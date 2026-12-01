/*
 * city.c - terrain, tools, and the monthly simulation.
 *
 * Each month, in order: power spreads from the plants by flood fill;
 * a breadth-first search over the roads gives every tile its distance to
 * jobs; trips run downhill on that distance to make traffic; pollution
 * spreads by diffusion; land value settles; demand is weighed; and zones
 * grow or decline.
 */
#include "city.h"

City C;

static const int D4X[4] = { 1, 0, -1, 0 };
static const int D4Y[4] = { 0, 1, 0, -1 };

/* residents or jobs per tile, by kind and level */
static const int PEOPLE[3][4] = { { 0, 8, 24, 60 }, { 0, 6, 20, 50 }, { 0, 10, 25, 45 } };

#define PLANT_POWER 140
#define OUTSIDE_JOBS 60

void city_say(const char *s)
{
    int i = 0;
    while (s[i] && i < 95) { C.msg[i] = s[i]; i++; }
    C.msg[i] = 0;
    C.msg_timer = 4.0f;
}

/* ---- terrain ---- */

/* Value noise: random heights on a coarse lattice, blended smoothly in
   between, several octaves added together. */
static float lattice(int x, int y, int octave)
{
    return (float)(hash3((uint32_t)x, (uint32_t)y, C.seed * 31u + (uint32_t)octave) & 0xFFFF) / 65535.0f;
}

static float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

static float noise(float x, float y, int octave)
{
    int xi = (int)x, yi = (int)y;
    float fx = smooth(x - (float)xi), fy = smooth(y - (float)yi);
    float a = lattice(xi, yi, octave), b = lattice(xi + 1, yi, octave);
    float c = lattice(xi, yi + 1, octave), d = lattice(xi + 1, yi + 1, octave);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

static float fbm(int x, int y, int salt)
{
    float sum = 0, amp = 1, norm = 0, scale = 1.0f / 24.0f;
    for (int o = 0; o < 4; o++) {
        sum += amp * noise((float)x * scale, (float)y * scale, o + salt * 8);
        norm += amp;
        amp *= 0.5f;
        scale *= 2.0f;
    }
    return sum / norm;
}

/* No step between neighbours may be more than one level: lower any tile
   that stands more than one above a neighbour, and repeat until nothing
   changes. Then a road can join any two neighbouring tiles. */
static void limit_slopes(void)
{
    int changed;
    do {
        changed = 0;
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++)
                for (int k = 0; k < 4; k++) {
                    int nx = x + D4X[k], ny = y + D4Y[k];
                    if (on_map(nx, ny) && C.t[y][x].h > C.t[ny][nx].h + 1) {
                        C.t[y][x].h = (uint8_t)(C.t[ny][nx].h + 1);
                        changed = 1;
                    }
                }
    } while (changed);
}

static void make_terrain(void)
{
    /* Sort the noise to put the sea level at the 22% mark. */
    static float f[N][N];
    float lo = 1, hi = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            f[y][x] = fbm(x, y, 0);
            if (f[y][x] < lo) lo = f[y][x];
            if (f[y][x] > hi) hi = f[y][x];
        }
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float v = (f[y][x] - lo) / (hi - lo + 1e-6f);
            int h = v < 0.22f ? 0 : 1 + (int)((v - 0.22f) / 0.78f * 6.99f);
            C.t[y][x].h = (uint8_t)(h > MAXH ? MAXH : h);
        }
    limit_slopes();
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            Tile *t = &C.t[y][x];
            t->kind = t->h == 0 ? K_WATER : fbm(x, y, 1) > 0.58f ? K_TREES : K_GRASS;
            t->variant = (uint8_t)(hash3((uint32_t)x, (uint32_t)y, C.seed) & 255);
        }

    /* A road comes in from the west edge; it is how the first residents
       reach work, in the next town. */
    int y0 = N / 2;
    for (int x = 0; x < N / 3; x++) {
        Tile *t = &C.t[y0][x];
        if (t->h == 0) t->h = 1;
        t->kind = K_ROAD;
    }
    limit_slopes();
}

void city_init(uint32_t seed)
{
    uint8_t *p = (uint8_t *)&C;
    for (unsigned i = 0; i < sizeof C; i++) p[i] = 0;
    C.seed = seed;
    C.rng = rng_seed(seed);
    C.money = 8000;
    C.year = 1985;
    C.speed = 1;
    C.tax = 7;
    make_terrain();
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) C.val[y][x] = 80.0f;
    city_month();
    C.month = 0;
    C.months = 0;
    city_say("A road leads into the valley. Zone homes beside it, and build power.");
}

/* ---- tools ---- */

static const int COST[T_N] = { 5, 10, 5, 20, 20, 20, 15, 600, 8, 8 };

int tool_cost(int tool) { return tool >= 0 && tool < T_N ? COST[tool] : 0; }

static int clear_land(int k) { return k == K_GRASS || k == K_TREES; }

/* Raising or lowering one tile may push its neighbours along, so that no
   step grows past one level: work out the whole cascade first, then
   refuse it if it would disturb anything built. */
static int terraform(int x0, int y0, int dir)
{
    static uint8_t mark[N][N];
    static int qx[N * N], qy[N * N];
    static uint8_t newh[N][N];
    int n = 0, head = 0;

    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            mark[y][x] = 0;
            newh[y][x] = C.t[y][x].h;
        }
    int target = C.t[y0][x0].h + dir;
    if (target < 0 || target > MAXH) return R_TERRAIN;
    newh[y0][x0] = (uint8_t)target;
    mark[y0][x0] = 1;
    qx[n] = x0;
    qy[n++] = y0;
    while (head < n) {
        int x = qx[head], y = qy[head++];
        for (int k = 0; k < 4; k++) {
            int nx = x + D4X[k], ny = y + D4Y[k];
            if (!on_map(nx, ny)) continue;
            int d = (int)newh[ny][nx] - (int)newh[y][x];
            if (d * dir >= -1) continue; /* already within one step */
            newh[ny][nx] = (uint8_t)(newh[y][x] - dir);
            if (!mark[ny][nx]) {
                mark[ny][nx] = 1;
                qx[n] = nx;
                qy[n++] = ny;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        Tile *t = &C.t[qy[i]][qx[i]];
        if (!clear_land(t->kind) && t->kind != K_WATER) return R_PLACE;
    }
    if (C.money < n * COST[T_RAISE]) return R_MONEY;
    C.money -= n * COST[T_RAISE];
    for (int i = 0; i < n; i++) {
        Tile *t = &C.t[qy[i]][qx[i]];
        t->h = newh[qy[i]][qx[i]];
        if (t->h == 0) t->kind = K_WATER;
        else if (t->kind == K_WATER) t->kind = K_GRASS;
    }
    return R_OK;
}

int city_tool(int tool, int x, int y)
{
    if (!on_map(x, y) || tool < 0 || tool >= T_N) return R_PLACE;
    Tile *t = &C.t[y][x];

    if (tool == T_RAISE || tool == T_LOWER) {
        int r = terraform(x, y, tool == T_RAISE ? 1 : -1);
        if (r == R_PLACE) city_say("The ground there carries something; clear it first.");
        else if (r == R_TERRAIN) city_say("It will go no further.");
        else if (r == R_MONEY) city_say("Not enough money.");
        return r;
    }
    if (t->kind == K_WATER) {
        city_say("Not on water.");
        return R_PLACE;
    }
    if (tool == T_BULLDOZE) {
        if (clear_land(t->kind) && t->kind == K_GRASS) return R_PLACE;
    } else {
        int ok = clear_land(t->kind) || (tool == T_ROAD && t->kind == K_LINE) ||
                 (tool >= T_RES && tool <= T_IND && is_zone(t->kind) && t->kind != K_RES + tool - T_RES);
        if (!ok) return R_PLACE;
    }
    if (C.money < COST[tool]) {
        city_say("Not enough money.");
        return R_MONEY;
    }
    C.money -= COST[tool];
    static const uint8_t KIND[T_N] = { K_GRASS, K_ROAD, K_LINE, K_RES, K_COM, K_IND, K_PARK, K_PLANT, 0, 0 };
    t->kind = KIND[tool];
    t->level = 0;
    t->pop = 0;
    t->variant = (uint8_t)(rng_next(&C.rng) & 255);
    return R_OK;
}

/* ---- the month ---- */

static int conducts(int k) { return k == K_ROAD || k == K_LINE || is_zone(k) || k == K_PARK || k == K_PLANT; }
static int draws_power(const Tile *t) { return is_zone(t->kind) ? 1 + t->level : 0; }

/* Flood fill from each plant through everything that carries current.
   Each connected network shares the capacity of its plants, handed out
   in the order the fill reaches tiles: when it runs short, the far end of
   the network goes dark first. */
static void spread_power(void)
{
    static uint8_t seen[N][N];
    static int q[N * N];

    C.power_cap = C.power_use = C.powered = C.unpowered = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            seen[y][x] = 0;
            C.t[y][x].powered = 0;
        }
    for (int y0 = 0; y0 < N; y0++)
        for (int x0 = 0; x0 < N; x0++) {
            if (C.t[y0][x0].kind != K_PLANT || seen[y0][x0]) continue;
            int n = 0, head = 0, plants = 0;
            q[n++] = y0 * N + x0;
            seen[y0][x0] = 1;
            while (head < n) {
                int c = q[head++], x = c % N, y = c / N;
                C.bfs_cells++;
                plants += C.t[y][x].kind == K_PLANT;
                for (int k = 0; k < 4; k++) {
                    int nx = x + D4X[k], ny = y + D4Y[k];
                    if (on_map(nx, ny) && !seen[ny][nx] && conducts(C.t[ny][nx].kind)) {
                        seen[ny][nx] = 1;
                        q[n++] = ny * N + nx;
                    }
                }
            }
            int left = plants * PLANT_POWER;
            C.power_cap += left;
            for (int i = 0; i < n; i++) {
                Tile *t = &C.t[q[i] / N][q[i] % N];
                int need = draws_power(t);
                C.power_use += need;
                if (need <= left) {
                    t->powered = 1;
                    left -= need;
                }
            }
        }
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++)
            if (is_zone(C.t[y][x].kind)) {
                if (C.t[y][x].powered) C.powered++;
                else C.unpowered++;
            }
}

/* The best road within two tiles of (x, y), by commute, or -1. */
static int near_road(int x, int y)
{
    int best = -1, bc = FAR_AWAY + 1;
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) {
            int nx = x + dx, ny = y + dy;
            if (!on_map(nx, ny) || C.t[ny][nx].kind != K_ROAD) continue;
            if ((int)C.t[ny][nx].commute < bc) {
                bc = C.t[ny][nx].commute;
                best = ny * N + nx;
            }
        }
    return best;
}

/* Distance along the roads to the nearest jobs: a breadth-first search
   from every road tile beside a workplace, and from the roads that leave
   the map, which lead to jobs in the next town. */
static void find_commutes(void)
{
    static int q[N * N];
    int n = 0, head = 0, edge = 0;

    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) C.t[y][x].commute = FAR_AWAY;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            Tile *t = &C.t[y][x];
            if (t->kind != K_ROAD) continue;
            int src = x == 0 || y == 0 || x == N - 1 || y == N - 1;
            edge |= src;
            for (int dy = -2; dy <= 2 && !src; dy++)
                for (int dx = -2; dx <= 2 && !src; dx++) {
                    int nx = x + dx, ny = y + dy;
                    if (on_map(nx, ny) && (C.t[ny][nx].kind == K_COM || C.t[ny][nx].kind == K_IND) &&
                        C.t[ny][nx].level > 0)
                        src = 1;
                }
            if (src) {
                t->commute = 0;
                q[n++] = y * N + x;
            }
        }
    C.outside_jobs = edge ? OUTSIDE_JOBS : 0;
    while (head < n) {
        int c = q[head++], x = c % N, y = c / N;
        C.bfs_cells++;
        for (int k = 0; k < 4; k++) {
            int nx = x + D4X[k], ny = y + D4Y[k];
            if (!on_map(nx, ny) || C.t[ny][nx].kind != K_ROAD || C.t[ny][nx].commute != FAR_AWAY) continue;
            C.t[ny][nx].commute = (uint16_t)(C.t[y][x].commute + 1);
            q[n++] = ny * N + nx;
        }
    }
    /* Zones take the commute of their best road; so does access. */
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            Tile *t = &C.t[y][x];
            if (t->kind == K_ROAD) continue;
            int r = near_road(x, y);
            t->access = r >= 0;
            if (r >= 0 && t->kind != K_ROAD) t->commute = C.t[r / N][r % N].commute;
        }
}

/* Every household walks downhill on the commute map to work, adding to
   the traffic on each road tile it passes. */
static void run_traffic(void)
{
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) C.t[y][x].traffic = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            Tile *t = &C.t[y][x];
            if (t->kind != K_RES || t->pop == 0) continue;
            int c = near_road(x, y);
            for (int steps = 0; c >= 0 && steps < 120; steps++) {
                Tile *r = &C.t[c / N][c % N];
                if (r->commute == FAR_AWAY) break;
                int v = r->traffic + t->pop / 3 + 1;
                r->traffic = (uint16_t)(v > 60000 ? 60000 : v);
                if (r->commute == 0) break;
                int cx = c % N, cy = c / N, next = -1;
                for (int k = 0; k < 4; k++) {
                    int nx = cx + D4X[k], ny = cy + D4Y[k];
                    if (on_map(nx, ny) && C.t[ny][nx].kind == K_ROAD && C.t[ny][nx].commute < r->commute) {
                        next = ny * N + nx;
                        break;
                    }
                }
                c = next;
            }
        }
}

/* Each cell becomes a weighted average of itself and its four
   neighbours: heat spreading through a plate. Sources are added first,
   and green things and water soak some up. */
static void spread_pollution(void)
{
    static float next[N][N];
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            const Tile *t = &C.t[y][x];
            float src = 0;
            if (t->kind == K_IND) src = 14.0f * (float)t->level;
            else if (t->kind == K_PLANT) src = 30.0f;
            else if (t->kind == K_ROAD) src = (float)(t->traffic > 400 ? 400 : t->traffic) / 40.0f;
            C.pol[y][x] += src;
        }
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                float sum = C.pol[y][x] * 4.0f;
                for (int k = 0; k < 4; k++) {
                    int nx = x + D4X[k], ny = y + D4Y[k];
                    sum += on_map(nx, ny) ? C.pol[ny][nx] : 0.0f;
                }
                float v = sum / 8.0f * 0.93f;
                int k = C.t[y][x].kind;
                if (k == K_TREES || k == K_PARK || k == K_WATER) v *= 0.8f;
                next[y][x] = v > 255.0f ? 255.0f : v;
                C.diffusion_cells++;
            }
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) C.pol[y][x] = next[y][x];
    }
}

/* What a tile is worth: views from high ground, water and green nearby,
   minus pollution. It moves part of the way toward that each month. */
static void settle_values(void)
{
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float target = 50.0f + 16.0f * (float)C.t[y][x].h;
            int water = 0, green = 0;
            for (int dy = -3; dy <= 3; dy++)
                for (int dx = -3; dx <= 3; dx++) {
                    int nx = x + dx, ny = y + dy;
                    if (!on_map(nx, ny)) continue;
                    int k = C.t[ny][nx].kind;
                    water |= k == K_WATER;
                    green += (k == K_PARK ? 3 : k == K_TREES) * (dx * dx + dy * dy <= 5);
                }
            target += water ? 35.0f : 0.0f;
            target += (float)(green > 12 ? 12 : green) * 4.0f;
            target -= C.pol[y][x] * 1.2f;
            target = target < 0 ? 0 : target > 255 ? 255 : target;
            C.val[y][x] += (target - C.val[y][x]) * 0.35f;
        }
}

static float squash(float v, float k) { return v / ((v < 0 ? -v : v) + k); }

static void weigh_demand(void)
{
    float workers = (float)C.pop * 0.5f;
    float jobs = (float)(C.jobs_c + C.jobs_i + C.outside_jobs);
    float taxes = (float)(C.tax - 7) * 0.06f;
    C.dr = squash((jobs - workers) * 1.4f + 20.0f, 60.0f) - taxes;
    C.dc = squash((float)C.pop * 0.20f - (float)C.jobs_c + 5.0f, 40.0f) - taxes;
    C.di = squash((float)C.pop * 0.22f + 30.0f - (float)C.jobs_i, 40.0f) - taxes;
}

static void grow(void)
{
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            Tile *t = &C.t[y][x];
            if (!is_zone(t->kind) || !rng_chance(&C.rng, 35)) continue;
            if (!t->powered || !t->access) {
                if (t->level > 0 && rng_chance(&C.rng, 30)) t->level--;
                t->pop = (uint16_t)PEOPLE[t->kind - K_RES][t->level];
                continue;
            }
            float reach = t->commute == FAR_AWAY ? -0.8f : t->commute < 20 ? 0.2f : -0.1f;
            float v = C.val[y][x], p = C.pol[y][x], score;
            if (t->kind == K_RES) score = C.dr + (v - 100.0f) / 160.0f - p / 90.0f + reach;
            else if (t->kind == K_COM) score = C.dc + (v - 80.0f) / 220.0f + reach;
            else score = C.di + reach * 0.8f;
            if (score > 0.12f * (float)t->level + 0.02f && t->level < 3 && rng_chance(&C.rng, 50)) {
                t->level++;
                t->variant = (uint8_t)(rng_next(&C.rng) & 255);
            } else if (score < -0.35f && t->level > 0 && rng_chance(&C.rng, 30)) {
                t->level--;
            }
            t->pop = (uint16_t)PEOPLE[t->kind - K_RES][t->level];
        }
}

static void count_people(void)
{
    C.pop = C.jobs_c = C.jobs_i = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            const Tile *t = &C.t[y][x];
            if (t->kind == K_RES) C.pop += t->pop;
            else if (t->kind == K_COM) C.jobs_c += t->pop;
            else if (t->kind == K_IND) C.jobs_i += t->pop;
        }
}

static void pay(void)
{
    int roads = 0, lines = 0, plants = 0, parks = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            int k = C.t[y][x].kind;
            roads += k == K_ROAD;
            lines += k == K_LINE;
            plants += k == K_PLANT;
            parks += k == K_PARK;
        }
    int income = (C.pop + C.jobs_c + C.jobs_i) * C.tax / 40;
    int costs = roads / 3 + lines / 6 + plants * 20 + parks;
    C.money += income - costs;
}

static void advise(void)
{
    int zones = 0, plants = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            zones += is_zone(C.t[y][x].kind);
            plants += C.t[y][x].kind == K_PLANT;
        }
    if (C.msg_timer > 0) return;
    if (zones && !plants) city_say("Zones need power. Build a power plant and connect it.");
    else if (C.power_use > C.power_cap && C.power_cap > 0) city_say("Brownout: the far end of the grid is dark. Build another plant.");
    else if (C.unpowered > C.powered && zones > 4) city_say("Many zones have no power. Roads and lines carry it.");
    else if (C.money < 0) city_say("The city is in debt. Raise taxes or cut costs.");
    else if (C.dr < -0.3f && C.pop > 50) city_say("Residents want jobs: zone commerce or industry.");
}

void city_month(void)
{
    C.bfs_cells = C.diffusion_cells = 0;
    spread_power();
    find_commutes();
    count_people();
    run_traffic();
    spread_pollution();
    settle_values();
    weigh_demand();
    grow();
    count_people();
    pay();
    advise();
    C.months++;
    if (++C.month == 12) {
        C.month = 0;
        C.year++;
    }
}

void city_step(float dt)
{
    static const float MONTH[4] = { 0.0f, 1.6f, 0.7f, 0.25f };
    if (C.msg_timer > 0) C.msg_timer -= dt;
    if (C.speed <= 0 || C.speed > 3) return;
    C.clock += dt;
    if (C.clock >= MONTH[C.speed]) {
        C.clock = 0;
        city_month();
    }
}
