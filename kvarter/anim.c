/*
 * anim.c - cars and smoke.
 *
 * Cars are not simulated people: the simulation counts trips per road
 * tile each month, and this file keeps about one car on the roads for
 * every twenty trips, wandering and preferring the busier way at each
 * junction. Smoke rises from chimneys and drifts with the wind.
 */
#include "anim.h"
#include "draw.h"

static const int D4X[4] = { 1, 0, -1, 0 };
static const int D4Y[4] = { 0, 1, 0, -1 };

typedef struct { int x, y, dir, alive; float t, speed; uint32_t col; } Car;
typedef struct { float fx, fy, z, life, life0; } Puff;

static Car car[MAXCARS];
static Puff puff[MAXSMOKE];
static int head[N * N], next_on[MAXCARS];
static Rng arng;
int anim_cars, anim_smoke;

static const uint32_t CAR_COL[6] = { 0xFF3030D0, 0xFFD0D0D0, 0xFF30A0E0, 0xFF404040, 0xFFC06030, 0xFF40B050 };

void anim_reset(void)
{
    for (int i = 0; i < MAXCARS; i++) car[i].alive = 0;
    for (int i = 0; i < MAXSMOKE; i++) puff[i].life = 0;
    arng = rng_seed(C.seed ^ 0x5151u);
}

static int is_road(int x, int y) { return on_map(x, y) && C.t[y][x].kind == K_ROAD; }

/* At a junction: any way but back, weighted by traffic. */
static int choose(int x, int y, int from)
{
    int w[4], total = 0;
    for (int k = 0; k < 4; k++) {
        w[k] = 0;
        if (k == (from + 2) % 4 || !is_road(x + D4X[k], y + D4Y[k])) continue;
        w[k] = 1 + C.t[y + D4Y[k]][x + D4X[k]].traffic / 8;
        total += w[k];
    }
    if (!total) return (from + 2) % 4; /* dead end: turn round */
    int r = (int)(rng_next(&arng) % (uint32_t)total);
    for (int k = 0; k < 4; k++) {
        if (r < w[k]) return k;
        r -= w[k];
    }
    return from;
}

void anim_step(float dt)
{
    long trips = 0;
    int roads = 0;
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++)
            if (C.t[y][x].kind == K_ROAD) {
                trips += C.t[y][x].traffic;
                roads++;
            }
    int want = (int)(trips / 20);
    if (want > MAXCARS) want = MAXCARS;

    anim_cars = 0;
    for (int i = 0; i < MAXCARS; i++) {
        Car *c = &car[i];
        if (!c->alive) continue;
        if (!is_road(c->x, c->y)) { c->alive = 0; continue; }
        anim_cars++;
        c->t += c->speed * dt * (C.speed ? 1.0f : 0.0f);
        if (c->t < 1.0f) continue;
        c->t -= 1.0f;
        int nx = c->x + D4X[c->dir], ny = c->y + D4Y[c->dir];
        if (!on_map(nx, ny) || !is_road(nx, ny) || anim_cars > want + 4) {
            c->alive = 0; /* drove out of town, or there are too many */
            continue;
        }
        c->x = nx;
        c->y = ny;
        c->dir = choose(nx, ny, c->dir);
    }
    for (int tries = 0; anim_cars < want && tries < 40 && roads; tries++) {
        int x = rng_int(&arng, 0, N - 1), y = rng_int(&arng, 0, N - 1);
        if (!is_road(x, y) || C.t[y][x].traffic == 0) continue;
        for (int i = 0; i < MAXCARS; i++) {
            if (car[i].alive) continue;
            car[i].alive = 1;
            car[i].x = x;
            car[i].y = y;
            car[i].dir = choose(x, y, rng_int(&arng, 0, 3));
            car[i].t = rng_unit(&arng);
            car[i].speed = 1.2f + rng_unit(&arng);
            car[i].col = CAR_COL[rng_int(&arng, 0, 5)];
            anim_cars++;
            break;
        }
    }

    /* smoke */
    if (C.speed)
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                const Tile *t = &C.t[y][x];
                int top = t->kind == K_PLANT ? 38 : t->kind == K_IND && t->level >= 2 ? (t->level == 2 ? 28 : 34) : 0;
                if (!top || rng_unit(&arng) > dt * 3.0f) continue;
                for (int i = 0; i < MAXSMOKE; i++) {
                    if (puff[i].life > 0) continue;
                    puff[i].fx = (float)x + 0.5f;
                    puff[i].fy = (float)y + 0.5f;
                    puff[i].z = (float)(t->h * HU + top);
                    puff[i].life = puff[i].life0 = 2.5f + rng_unit(&arng) * 2.0f;
                    break;
                }
            }
    anim_smoke = 0;
    for (int i = 0; i < MAXSMOKE; i++) {
        Puff *p = &puff[i];
        if (p->life <= 0) continue;
        anim_smoke++;
        p->life -= dt;
        p->z += 9.0f * dt;
        p->fx += 0.35f * dt;
        p->fy -= 0.15f * dt;
    }
}

void anim_index(void)
{
    for (int i = 0; i < N * N; i++) head[i] = -1;
    for (int i = 0; i < MAXCARS; i++) {
        if (!car[i].alive) continue;
        int k = car[i].y * N + car[i].x;
        next_on[i] = head[k];
        head[k] = i;
    }
}

void anim_draw_cars(int x, int y)
{
    for (int i = head[y * N + x]; i >= 0; i = next_on[i]) {
        const Car *c = &car[i];
        /* Along the road from edge to edge, keeping to the right. */
        float s = c->t - 0.5f;
        float fx = (float)x + 0.5f + (float)D4X[c->dir] * s - (float)D4Y[c->dir] * 0.18f;
        float fy = (float)y + 0.5f + (float)D4Y[c->dir] * s + (float)D4X[c->dir] * 0.18f;
        int sx, sy;
        project(fx, fy, (float)(C.t[y][x].h * HU), &sx, &sy);
        uint32_t col = lit(c->col);
        r_pixel(sx, sy, col);
        r_pixel(sx + 1, sy, col);
        r_pixel(sx, sy - 1, shade(col, 200));
        r_pixel(sx + 1, sy - 1, shade(col, 200));
        if (V.light < 0.55f) {
            int hx, hy;
            project(fx + (float)D4X[c->dir] * 0.12f, fy + (float)D4Y[c->dir] * 0.12f,
                    (float)(C.t[y][x].h * HU), &hx, &hy);
            r_add(hx, hy, rgb(255, 240, 180), 200);
            r_add(hx + (hx - sx), hy + (hy - sy), rgb(255, 230, 160), 90);
        }
    }
}

void anim_draw_smoke(void)
{
    for (int i = 0; i < MAXSMOKE; i++) {
        const Puff *p = &puff[i];
        if (p->life <= 0) continue;
        int sx, sy;
        project(p->fx, p->fy, p->z, &sx, &sy);
        float f = p->life / p->life0;
        int a = (int)(f * 150.0f), size = 1 + (int)((1.0f - f) * 3.0f);
        uint32_t c = lit(rgb(200, 200, 200));
        for (int dy = 0; dy < size; dy++)
            for (int dx = 0; dx < size; dx++) r_blend(sx + dx, sy + dy, c, a);
    }
}
