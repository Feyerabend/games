/*
 * test_core.c - native tests: closed tracks, the physics of corners and
 * crests, the AI's speed plan, bit-exact replay of a lap, the ghost the
 * game records, hills hiding road, and a whole race.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "race.h"
#include "road.h"
#include "raster.h"
#include "sprites.h"
#include "mathx.h"

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* A driver for the tests: follow the AI's line and speed plan, with the
   same four keys a player has. */
static int autopilot(const Car *c)
{
    int i = track_seg(c->s), n = T.n;
    int ah = (i + 6) % n;
    float v = c->v > 1 ? c->v : 1;
    float kap = (T.s[i].curve + T.s[ah].curve) * 0.5f / T.sl;
    float phit = clampf((T.s[ah].line - c->x) * 0.12f, -0.15f, 0.15f);
    float want = (kap * v + (phit - c->phi) * 2.5f) / v;
    float lim = minf(STEER_MAX, STEER_LAT / (v * v + 1));
    float st = clampf(want / lim, -1, 1);
    int in = 0;
    if (st > c->steer + 0.03f) in |= IN_RIGHT;
    else if (st < c->steer - 0.03f) in |= IN_LEFT;
    float vt = T.s[(i + 4) % n].vprof;
    if (c->v < vt) in |= IN_GAS;
    else if (c->v > vt + 1.5f) in |= IN_BRAKE;
    return in;
}

static float curve[MAXSEG], ys[MAXSEG];

static void flat(int n, float c)
{
    for (int i = 0; i < n; i++) { curve[i] = c; ys[i] = 0; }
    track_custom(n, 4, curve, ys);
}

static void test_tracks(void)
{
    printf("tracks close up, never cross, have no hairpin too tight\n");
    int fallback = 0;
    for (uint32_t seed = 1; seed <= 40; seed++) {
        track_build(seed);
        float sum = 0, x = 0, z = 0, h = T.s[0].head;
        for (int i = 0; i < T.n; i++) {
            sum += T.s[i].curve;
            x += T.sl * sinf(h);
            z += T.sl * cosf(h);
            h += T.s[(i + 1) % T.n].curve;
        }
        CHECK(fabsf(fabsf(sum) - TAU) < 0.02f, "seed %u: curves add to %f, not one turn", seed, sum);
        CHECK(sqrtf(x * x + z * z) < 0.02f * T.len, "seed %u: integrating the curves misses the start by %.0f m",
              seed, sqrtf(x * x + z * z));
        CHECK(T.min_radius >= 23, "seed %u: tightest radius %.1f m", seed, T.min_radius);
        CHECK(T.len > 1600 && T.len < 7200, "seed %u: length %.0f m", seed, T.len);
        CHECK(fabsf(track_y(T.len - 0.01f) - track_y(0)) < 0.05f, "seed %u: the road does not meet itself in height", seed);
        float flat0 = 0;
        for (int i = -10; i <= 10; i++) flat0 = fmaxf(flat0, fabsf(T.s[(i + T.n) % T.n].y - T.s[0].y));
        CHECK(flat0 < 0.3f, "seed %u: the grid is not level (%.2f m)", seed, flat0);
        if (T.attempts > 59) fallback++;
    }
    CHECK(fallback == 0, "%d seeds fell back to a ring", fallback);
}

static void test_straight(void)
{
    printf("on a straight with hands off, the car keeps its line and slows\n");
    flat(1000, 0);
    Car c;
    car_place(&c, 100, 1.5f);
    c.v = 30;
    for (int t = 0; t < 2 * HZ_SIM; t++) car_step(&c, 0, TICK);
    CHECK(fabsf(c.x - 1.5f) < 1e-4f && c.phi == 0, "x %f phi %f", c.x, c.phi);
    CHECK(c.v < 30 && c.v > 27, "v %f", c.v);
    float top = 0;
    car_place(&c, 0, 0);
    for (int t = 0; t < 120 * HZ_SIM; t++) { car_step(&c, IN_GAS, TICK); top = c.v; }
    CHECK(top > 70 && top < 78, "top speed %.1f m/s", top);
}

static void test_corner(void)
{
    printf("a bend: the road turns away from a car going straight; too fast, it slides\n");
    flat(1500, 0.04f);                 /* radius 100 m, turning right */
    Car c;
    car_place(&c, 100, 0);
    c.v = 20;
    for (int t = 0; t < HZ_SIM; t++) car_step(&c, 0, TICK);
    CHECK(c.x < -1.0f, "hands off, it should drift to the outside (left): x %f", c.x);

    car_place(&c, 100, 0);
    c.v = 20;
    float worst = 0;
    for (int t = 0; t < 8 * HZ_SIM; t++) {
        int in = autopilot(&c) & ~(IN_GAS | IN_BRAKE);
        car_step(&c, in, TICK);
        if (t > 3 * HZ_SIM) worst = fmaxf(worst, fabsf(c.x - T.s[track_seg(c.s)].line));
        CHECK(c.slip == 0 || t < 2, "slipping at 20 m/s on a 100 m bend, which needs only 4 m/s^2");
        if (fails) break;
    }
    CHECK(worst < 2.0f, "the autopilot strays %.2f m from its line", worst);

    car_place(&c, 100, 0);
    c.v = 40;                          /* needs 16 m/s^2; the tyres give 11 */
    float slip = 0;
    for (int t = 0; t < HZ_SIM; t++) { car_step(&c, IN_RIGHT, TICK); slip = fmaxf(slip, c.slip); }
    CHECK(slip > 0.2f, "no slide at 40 m/s: slip %f", slip);
    CHECK(c.x < -2, "sliding wide: x %f", c.x);
    CHECK(c.v < 39, "a slide scrubs speed: v %f", c.v);

    /* the inside of a bend is shorter: same speed, more road covered */
    Car in, out;
    car_place(&in, 100, 4);
    car_place(&out, 100, -4);
    in.v = out.v = 15;
    for (int t = 0; t < HZ_SIM; t++) { car_step(&in, 0, TICK); car_step(&out, 0, TICK); }
    CHECK(in.s > out.s + 0.5f, "inside %.2f m, outside %.2f m", in.s, out.s);
}

static void test_jump(void)
{
    printf("over a sharp crest a fast car flies, a slow one does not\n");
    for (int i = 0; i < 600; i++) {
        curve[i] = 0;
        int d = i - 300;
        ys[i] = d > -8 && d < 8 ? 3.5f * 0.5f * (1 + cosf(PI * d / 8)) : 0;
    }
    track_custom(600, 4, curve, ys);
    for (int fast = 0; fast < 2; fast++) {
        Car c;
        car_place(&c, 1100, 0);
        c.v = fast ? 40 : 10;
        int air = 0, landed = 0;
        for (int t = 0; t < 4 * HZ_SIM; t++) {
            car_step(&c, 0, TICK);
            air += c.air;
            landed += c.landed;
            CHECK(c.y >= track_y(c.s) - 1e-3f, "below the road");
        }
        if (fast) CHECK(air > 20 && landed == 1, "at 40 m/s: %d ticks in the air, %d landings", air, landed);
        else CHECK(air == 0, "at 10 m/s: %d ticks in the air", air);
    }
}

static void test_plan(void)
{
    printf("the AI's speed plan never asks for more braking than it has\n");
    track_build(11);
    int bad = 0;
    for (int i = 0; i < T.n; i++) {
        float v = T.s[i].vprof, nx = T.s[(i + 1) % T.n].vprof;
        if (v > T.s[i].vlimit + 1e-3f) bad++;
        if (v * v > nx * nx + 2 * 8.0f * T.sl + 0.01f) bad++;
    }
    CHECK(bad == 0, "%d segments break the plan", bad);
}

/* Drive a lap from the grid with the autopilot, then play the same
   inputs to a second car from the same start. */
static uint8_t inputs[MAXREC];

static void test_replay(void)
{
    printf("a lap replayed from its inputs ends in the same state, to the bit\n");
    track_build(7);
    Car a, start;
    car_place(&a, T.len - 14, 0);
    start = a;
    int n = 0, laps = 0;
    while (n < MAXREC && laps < 2) {
        int in = autopilot(&a);
        inputs[n++] = (uint8_t)in;
        car_step(&a, in, TICK);
        if (a.wrapped == 1) laps++;
    }
    CHECK(laps == 2, "the autopilot did not get round (%d ticks)", n);
    printf("  lap from a standing start in %.2f s (%d input bytes)\n", n / (float)HZ_SIM, n);
    Car b = start;
    for (int i = 0; i < n; i++) car_step(&b, inputs[i], TICK);
    CHECK(memcmp(&a, &b, sizeof a) == 0, "replay ends at s %f x %f, original at s %f x %f", b.s, b.x, a.s, a.x);
    /* one flipped bit early on, and the lap goes elsewhere */
    b = start;
    for (int i = 0; i < n; i++) car_step(&b, inputs[i] ^ (i == 300 ? IN_LEFT : 0), TICK);
    CHECK(memcmp(&a, &b, sizeof a) != 0, "a changed input made no difference");
}

static void test_ghost(void)
{
    printf("the game's ghost is the best lap, replayed\n");
    game_init(7, MODE_TRIAL);
    int guard = 0;
    while (G.new_best == 0 && guard++ < 400 * HZ_SIM) {
        G.input = autopilot(&G.p);
        game_tick();
    }
    CHECK(G.new_best == 1 && G.gh.n > 0, "no lap recorded");
    Car end = G.p;
    Ghost g = G.gh;
    Car r = g.start;
    for (int i = 0; i < g.n; i++) car_step(&r, g.in[i], TICK);
    CHECK(memcmp(&r, &end, sizeof r) == 0, "the recording does not reproduce the lap");
    CHECK(g.ticks == g.n, "ticks %d, inputs %d", g.ticks, g.n);
    /* the ghost on track during the next lap is the same replay */
    r = g.start;
    for (int i = 0; i < 900; i++) {
        G.input = autopilot(&G.p);
        game_tick();
        car_step(&r, g.in[i], TICK);
    }
    CHECK(G.gh_on && memcmp(&G.gc, &r, sizeof r) == 0, "the ghost car has left its lap");
    printf("  best lap %.2f s; ghost %d bytes\n", G.best_ticks / (float)HZ_SIM, ghost_bytes());
    /* a ghost for another track is refused */
    int size = ghost_bytes();
    G.gh.seed ^= 1;
    CHECK(ghost_load(size) == 0 && G.best_ticks == 0, "a ghost from another track was accepted");
}

static void test_render(void)
{
    printf("the road is drawn front to back; hills hide what lies beyond\n");
    sprites_build();
    track_build(3);
    road_init(3);
    game_init(3, MODE_TRIAL);
    road_render();
    CHECK(V.drawn > 40, "only %d segments drawn at the start", V.drawn);
    CHECK(r_sprites > 5, "only %d sprites", r_sprites);
    uint32_t first = fb[FB_H - 1][0];
    int same = 1;
    for (int y = 0; y < FB_H && same; y++)
        for (int x = 0; x < FB_W; x++) if (fb[y][x] != first) { same = 0; break; }
    CHECK(!same, "a blank frame");
    int hidden_at = 0, positions = 0;
    for (float s = 0; s < T.len; s += 25) {
        car_place(&G.p, s, 0);
        G.pp = G.p;
        road_render();
        positions++;
        if (V.hidden > 5) hidden_at++;
        CHECK(V.drawn + V.hidden + V.back <= 300, "more segments than drawn");
    }
    printf("  hills hide part of the road from %d of %d places\n", hidden_at, positions);
    CHECK(hidden_at > positions / 10, "hills hardly ever hide the road");
}

static void test_race(void)
{
    printf("a race: the rivals go round, the player finishes\n");
    game_init(5, MODE_RACE);
    int guard = 0;
    while (G.state != ST_DONE && guard++ < 900 * HZ_SIM) {
        G.input = autopilot(&G.p);
        game_tick();
    }
    CHECK(G.state == ST_DONE, "the player never finished");
    CHECK(G.place >= 1 && G.place <= NRIVAL + 1, "place %d", G.place);
    for (int t = 0; t < 120 * HZ_SIM; t++) { G.input = 0; game_tick(); }
    int done = 0;
    for (int i = 0; i < NRIVAL; i++) done += G.r[i].finished;
    CHECK(done == NRIVAL, "%d of %d rivals finished", done, NRIVAL);
    printf("  the autopilot finished %d of %d in %.1f s, with %d bumps\n", G.place, NRIVAL + 1,
           G.finish_ticks / (float)HZ_SIM, G.bumps);
}

int main(void)
{
    test_tracks();
    test_straight();
    test_corner();
    test_jump();
    test_plan();
    test_replay();
    test_ghost();
    test_render();
    test_race();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
