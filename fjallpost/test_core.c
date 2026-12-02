/*
 * test_core.c - native tests of the C core.
 *
 *   ./test_core                       run the tests
 *   ./test_core snap out.ppm SEED V   write one frame (V: 0 chase, 1 cockpit,
 *                                     2 high, 3 mips, 4 depth, 5 lift)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "terrain.h"
#include "flight.h"
#include "game.h"
#include "render.h"
#include "mathx.h"

static int checks, failed;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define AT(a, x, y) (a)[((y) & TMASK) * TN + ((x) & TMASK)]

static uint32_t hash_floats(const float *a, int n)
{
    uint32_t h = 2166136261u;
    const unsigned char *b = (const unsigned char *)a;
    for (int i = 0; i < n * 4; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

static void calm(void)
{
    TR.wind_x = TR.wind_y = 0;
    TR.wind = 0.001f;
    build_lift();
}

/* ---- terrain ---------------------------------------------------------- */

static float ds_a[TN * TN], ds_b[TN * TN];

static void test_terrain(void)
{
    /* stage k of the generator is a prefix of the whole run */
    diamond_square(ds_a, 77, DS_LEVELS, 0.55f);
    for (int k = 0; k <= DS_LEVELS; k++) {
        int sp = diamond_square(ds_b, 77, k, 0.55f), same = 1;
        for (int y = 0; y < TN; y += sp)
            for (int x = 0; x < TN; x += sp)
                if (AT(ds_a, x, y) != AT(ds_b, x, y)) same = 0;
        CHECK(same, "stage %d (spacing %d) is not a prefix of the full run", k, sp);
        CHECK(sp == DS_START >> k, "stage %d spacing %d", k, sp);
    }

    /* erosion moves material and keeps all of it */
    memcpy(ds_b, ds_a, sizeof ds_a);
    for (int i = 0; i < TN * TN; i++) ds_b[i] *= 560;
    double before = 0, after = 0;
    int steep0 = 0, steep1 = 0;
    for (int i = 0; i < TN * TN; i++) before += ds_b[i];
    for (int y = 0; y < TN; y++)
        for (int x = 0; x < TN; x++) steep0 += AT(ds_b, x, y) - AT(ds_b, x + 1, y) > TALUS + 1;
    float moved = erode(ds_b, 50);
    for (int i = 0; i < TN * TN; i++) after += ds_b[i];
    for (int y = 0; y < TN; y++)
        for (int x = 0; x < TN; x++) steep1 += AT(ds_b, x, y) - AT(ds_b, x + 1, y) > TALUS + 1;
    CHECK(moved > 0, "erosion moved nothing");
    CHECK(fabs(after - before) < before * 1e-5, "erosion changed the total: %.1f -> %.1f", before, after);
    CHECK(steep1 * 10 < steep0 * 8, "erosion left too many steep drops: %d -> %d", steep0, steep1);
    /* a lone spike slumps into a cone no steeper than scree */
    for (int i = 0; i < TN * TN; i++) ds_b[i] = 100;
    AT(ds_b, 200, 200) = 300;
    before = 0;
    for (int i = 0; i < TN * TN; i++) before += ds_b[i];
    erode(ds_b, 400);
    after = 0;
    float worst = 0;
    for (int i = 0; i < TN * TN; i++) after += ds_b[i];
    for (int y = 150; y < 250; y++)
        for (int x = 150; x < 250; x++) {
            worst = maxf(worst, fabsf(AT(ds_b, x, y) - AT(ds_b, x + 1, y)));
            worst = maxf(worst, fabsf(AT(ds_b, x, y) - AT(ds_b, x, y + 1)));
        }
    CHECK(worst < TALUS + 0.05f, "spike: steepest drop left %.2f m", worst);
    CHECK(fabs(after - before) < 1e-2 * TN, "spike: total changed %.3f", after - before);
    printf("erosion: a 200 m spike slumps to a cone %.0f m high\n", AT(ds_b, 200, 200) - 100);

    int jumps_total = 0;
    for (uint32_t seed = 1; seed <= 12; seed++) {
        terrain_build(seed * 7919);
        uint32_t h1 = hash_floats(th, TN * TN);
        terrain_build(seed * 7919);
        CHECK(h1 == hash_floats(th, TN * TN), "seed %u: not deterministic", seed);

        /* the edges join: a step across the seam is like any other step */
        double seam = 0, inner = 0;
        for (int i = 0; i < TN; i++) {
            seam += fabs(AT(th, i, 0) - AT(th, i, TN - 1)) + fabs(AT(th, 0, i) - AT(th, TN - 1, i));
            inner += fabs(AT(th, i, 200) - AT(th, i, 201)) + fabs(AT(th, 200, i) - AT(th, 201, i));
        }
        CHECK(seam < inner * 2.5 + 1, "seed %u: seam %.0f vs inner %.0f", seed, seam, inner);

        int wet = 0;
        for (int i = 0; i < TN * TN; i++) wet += th[i] < TR.sea;
        float frac = (float)wet / (TN * TN);
        CHECK(frac > 0.08f && frac < 0.18f, "seed %u: %.2f under water", seed, frac);
        CHECK(TR.peak > TR.snow && TR.snow > TR.sea, "seed %u: heights out of order", seed);

        /* the airstrip is flat, dry and level */
        int rx = (int)(TR.rx / CELL), ry = (int)(TR.ry / CELL);
        float lo = 1e9f, hi = -1e9f;
        for (int y = ry - 2; y <= ry + 2; y++)
            for (int x = rx; x < rx + RWY_CELLS; x++) { lo = minf(lo, AT(th, x, y)); hi = maxf(hi, AT(th, x, y)); }
        CHECK(hi - lo < 0.3f, "seed %u: runway not flat (%.2f m)", seed, hi - lo);
        CHECK(lo > TR.sea + 3, "seed %u: runway at %.1f, sea %.1f", seed, lo, TR.sea);
        CHECK(on_runway(TR.rx + 100, TR.ry + 3) && !on_runway(TR.rx + 100, TR.ry + 20), "seed %u: on_runway", seed);

        /* eight huts on flat, dry ground, apart from each other */
        CHECK(TR.nhut == NHUT, "seed %u: only %d huts", seed, TR.nhut);
        for (int i = 0; i < TR.nhut; i++) {
            const Hut *h = &TR.hut[i];
            CHECK(h->h > TR.sea + 2, "seed %u hut %d under water", seed, i);
            CHECK(terrain_slope(h->x, h->y) < 0.08f, "seed %u hut %d on a slope %.2f", seed, i, terrain_slope(h->x, h->y));
            for (int j = 0; j < i; j++) {
                float dx = wrapd(h->x - TR.hut[j].x), dy = wrapd(h->y - TR.hut[j].y);
                CHECK(sqrtf(dx * dx + dy * dy) > 180, "seed %u huts %d and %d too close", seed, i, j);
            }
        }
        jumps_total += TR.nhut;

        /* the shadow sweep agrees with a ray marched toward the sun */
        float te = tanf(TR.sun_e);
        int agree = 0, tested = 0;
        for (int k = 0; k < 3000; k++) {
            int x = (int)((k * 2654435761u) >> 7) & TMASK, y = (int)((k * 40503u + 11) * 2246822519u >> 9) & TMASK;
            float g = maxf(AT(th, x, y), TR.sea), margin = -1e9f;
            for (int d = 1; d < TN; d++) {
                float hh = maxf(AT(th, x - d, y), TR.sea);
                margin = maxf(margin, hh - (g + d * CELL * te));
            }
            if (fabsf(margin) < 2.0f) continue;   /* on the edge: either answer is fair */
            tested++;
            agree += (margin > 0) == (AT(shadow, x, y) > 0.5f);
        }
        CHECK(agree == tested, "seed %u: shadow sweep disagrees with ray marching on %d of %d", seed, tested - agree, tested);
    }
    printf("terrain: 12 worlds, %d huts\n", jumps_total);
}

/* ---- rendering -------------------------------------------------------- */

static void test_render(void)
{
    terrain_build(1984);
    Cam c = { TR.rx + 20, TR.ry, TR.rh + 3, 0, 0, 0 };
    V.limit = -1;
    render_terrain(&c);
    CHECK(V.terrain_px + V.sky_px == FB_W * FB_H, "every pixel once: %d + %d", V.terrain_px, V.sky_px);
    int mono = 1;
    for (int x = 0; x < FB_W; x++)
        for (int y = FB_H - 1; y > 0; y--)
            if (zb[y - 1][x] < ZSKY && zb[y - 1][x] < zb[y][x]) mono = 0;
    CHECK(mono, "depth must grow up each column");

    /* high up, looking level: the far mipmaps do the work */
    Cam hi = { 1000, 1000, TR.peak + 300, 0.7f, 0, 0 };
    render_terrain(&hi);
    CHECK(V.level_px[1] > 0 && V.level_px[2] > 0, "mip levels used: %d %d %d", V.level_px[0], V.level_px[1], V.level_px[2]);
    printf("render: %d steps, %d samples, pixels by level %d %d %d %d %d %d\n", V.steps, V.samples,
           V.level_px[0], V.level_px[1], V.level_px[2], V.level_px[3], V.level_px[4], V.level_px[5]);

    /* roll right: the horizon rises on the right */
    Cam r = hi;
    r.roll = 0.3f;
    render_terrain(&r);
    int left = 0, right = 0;
    while (left < FB_H && zb[left][10] == ZSKY) left++;
    while (right < FB_H && zb[right][FB_W - 10] == ZSKY) right++;
    CHECK(right < left - 40, "roll: sky ends at row %d on the left, %d on the right", left, right);

    /* looking down from low: columns fill to the top and stop early */
    Cam d = { TR.rx + 60, TR.ry, TR.rh + 30, 0, -0.9f, 0 };
    render_terrain(&d);
    CHECK(V.full_cols == FB_W && V.sky_px == 0, "looking down: %d full columns, %d sky", V.full_cols, V.sky_px);
    CHECK(V.steps < 300, "looking down should stop early: %d steps", V.steps);

    /* a slow draw stops after `limit` depth steps, nearest first */
    V.limit = 40;
    render_terrain(&c);
    CHECK(V.steps == 40, "limit: %d steps", V.steps);
    V.limit = -1;
}

/* ---- flying ----------------------------------------------------------- */

static void test_flight(void)
{
    terrain_build(1984);
    calm();
    Plane p;
    float z0 = TR.peak + 300;

    /* level flight holds its height; speed settles where thrust meets drag */
    plane_air(&p, 500, 500, z0, 40, 0.3f);
    p.thr = 0.5f;
    for (int i = 0; i < 60 * HZ_SIM; i++) plane_step(&p, 0, DT);
    CHECK(fabsf(p.z - z0) < 0.5f, "level flight drifted %.2f m", p.z - z0);
    float v1 = p.v;
    plane_step(&p, 0, DT);
    CHECK(fabsf(p.v - v1) * HZ_SIM < 0.02f, "speed should have settled: %.3f m/s^2", (p.v - v1) * HZ_SIM);
    printf("flight: half throttle cruises at %.1f m/s\n", p.v);

    /* a steady bank turns at radius v^2 / (g tan phi), level */
    for (int b = 1; b <= 3; b++) {
        float phi = 0.25f * b;
        plane_air(&p, 500, 500, z0, 45, 0);
        p.thr = 0.8f;
        p.phi = phi;
        for (int i = 0; i < 4 * HZ_SIM; i++) { p.phi = phi; plane_step(&p, 0, DT); }
        float psi0 = p.psi, zz = p.z;
        int n = 2 * HZ_SIM;
        float vs = 0;
        for (int i = 0; i < n; i++) { p.phi = phi; plane_step(&p, 0, DT); vs += p.v; }
        vs /= n;
        float rate = -wrap_angle(p.psi - psi0) / (n * DT);
        float r_meas = vs / rate, r_th = vs * vs / (G_ACC * tanf(phi));
        CHECK(fabsf(r_meas / r_th - 1) < 0.02f, "bank %.2f: radius %.1f, theory %.1f", phi, r_meas, r_th);
        CHECK(fabsf(p.z - zz) < 0.5f, "bank %.2f: height changed %.2f", phi, p.z - zz);
        CHECK(fabsf(p.n - 1 / cosf(phi)) < 0.01f, "bank %.2f: load factor %.3f", phi, p.n);
    }

    /* pull with the throttle shut: it slows, stalls, the nose drops, and
       letting go brings the speed back */
    plane_air(&p, 500, 500, z0, 40, 0);
    p.thr = 0;
    int stalled = 0;
    float zst = 0;
    for (int i = 0; i < 25 * HZ_SIM; i++) {
        plane_step(&p, IN_UP | IN_THRDN, DT);
        if (p.stall && !stalled) { stalled = 1; zst = p.z; }
    }
    CHECK(stalled, "never stalled");
    CHECK(p.z < zst - 15, "a stall should lose height: %.1f -> %.1f", zst, p.z);
    for (int i = 0; i < 10 * HZ_SIM; i++) plane_step(&p, 0, DT);
    CHECK(p.v > V_STALL && !p.stall, "recovery: %.1f m/s, stall %d", p.v, p.stall);

    /* landings */
    struct { float v, gam, phi; int want; } L[] = {
        { 27, -0.06f, 0, CR_NONE }, { 30, -0.10f, 0.1f, CR_NONE }, { 30, -0.30f, 0, CR_HARD }, { 28, -0.06f, 0.5f, CR_WING },
    };
    for (int k = 0; k < 4; k++) {
        plane_air(&p, TR.rx + 5, TR.ry, TR.rh + GEAR + 6, L[k].v, 0);
        p.gam = L[k].gam;
        p.phi = L[k].phi;
        p.thr = 0;
        int t = 0;
        while (!p.ground && !p.crashed && t++ < 20 * HZ_SIM) { if (k != 3) p.phi = L[k].phi; else p.phi = L[k].phi; plane_step(&p, 0, DT); }
        CHECK(p.crashed == L[k].want, "landing %d: crashed %d, wanted %d (sink %.1f)", k, p.crashed, L[k].want, p.impact);
        if (L[k].want == CR_NONE) {
            float x0 = p.x;
            t = 0;
            while (p.v > 0 && t++ < 60 * HZ_SIM) plane_step(&p, IN_THRDN, DT);
            float roll = wrapd(p.x - x0);
            CHECK(!p.crashed && roll < 200, "landing %d: rolled %.0f m", k, roll);
            CHECK(on_runway(p.x, p.y), "landing %d: stopped off the strip", k);
        }
    }

    /* take-off from the strip, in this world's wind */
    int ok = 0;
    for (uint32_t s = 1; s <= 10; s++) {
        terrain_build(s * 104729);
        plane_place(&p, TR.rx + 10, TR.ry, 0);
        float x0 = p.x;
        int t = 0, off = 0;
        while (t++ < 25 * HZ_SIM && !p.crashed && !(off && p.agl > 40)) {
            int in = IN_THRUP | (p.v > V_ROT + 1 || !p.ground ? IN_UP : 0);
            if (!p.ground && p.vz > 6) in &= ~IN_UP;
            plane_step(&p, in, DT);
            if (!p.ground && !off) {
                off = 1;
                CHECK(wrapd(p.x - x0) < RWY_CELLS * CELL - 10, "seed %u: lift-off after %.0f m", s, wrapd(p.x - x0));
            }
        }
        ok += off && !p.crashed && p.agl > 40;
        if (!off || p.crashed || p.agl <= 40) printf("  take-off seed %u: off %d crashed %d at %.0f m past the start, agl %.1f v %.1f\n", s, off, p.crashed, wrapd(p.x - x0), p.agl, p.v);
    }
    CHECK(ok >= 9, "take-off and climb-out: %d of 10", ok);

    /* parcels: over the sea in calm air, a parcel falls a little short of a
       vacuum's parabola; in wind it drifts */
    terrain_build(1984);
    calm();
    int wx = -1, wy = -1;
    for (int y = 0; y < TN && wx < 0; y += 3)
        for (int x = 0; x < TN && wx < 0; x += 3) {
            int ok2 = 1;
            for (int j = -6; j <= 6 && ok2; j += 2)
                for (int i = -4; i <= 50 && ok2; i += 2)
                    if (AT(th, x + i, y + j) >= TR.sea - 0.5f) ok2 = 0;
            if (ok2) { wx = x; wy = y; }
        }
    CHECK(wx >= 0, "no open water to drop into");
    if (wx >= 0) {
        Parcel q = { wx * CELL, wy * CELL, TR.sea + 100, 40, 0, 0, 0, 1 };
        while (!parcel_step(&q, DT) && q.t < 30) {}
        float range = wrapd(q.x - wx * CELL), vac = 40 * sqrtf(2 * 100 / G_ACC);
        CHECK(range < vac && range > vac * 0.6f, "range %.1f m, vacuum %.1f m", range, vac);
        CHECK(fabsf(q.y - wy * CELL) < 0.01f, "no wind, no drift: %.3f", q.y - wy * CELL);
        TR.wind_x = 0; TR.wind_y = 8; TR.wind = 8;
        Parcel w = { wx * CELL, wy * CELL, TR.sea + 100, 40, 0, 0, 0, 1 };
        while (!parcel_step(&w, DT) && w.t < 30) {}
        CHECK(wrapd(w.y - wy * CELL) > 5, "wind drift %.1f m", wrapd(w.y - wy * CELL));
        printf("parcel: %.1f m forward from 100 m at 40 m/s (vacuum %.1f), %.1f m sideways in 8 m/s wind\n",
               range, vac, wrapd(w.y - wy * CELL));
    }
}

/* ---- the game --------------------------------------------------------- */

static int autopilot(int target_hut)
{
    Plane *p = &G.p;
    int in = 0;
    if (p->ground) {
        in |= IN_THRUP;
        if (p->v > V_ROT + 1) in |= IN_UP;
        return in;
    }
    float tx, ty;
    if (target_hut >= 0) { tx = TR.hut[target_hut].x; ty = TR.hut[target_hut].y; }
    else { tx = TR.rx; ty = TR.ry; }
    float dx = wrapd(tx - p->x), dy = wrapd(ty - p->y);
    float b = atan2f(dy, dx);
    /* steer the predicted landing point, not the plane: it moves with the
       plane, so head the way it must go to reach the hut */
    float want = b;
    if (G.aim_ok && target_hut >= 0) {
        float ex = wrapd(tx - G.aim_x), ey = wrapd(ty - G.aim_y);
        want = atan2f(ey, ex);
    }
    float he = wrap_angle(want - p->psi);
    float bank = p->agl < 40 ? 0 : clampf(-he * 1.8f, -0.8f, 0.8f);
    if (p->phi < bank - 0.04f) in |= IN_RIGHT;
    else if (p->phi > bank + 0.04f) in |= IN_LEFT;
    /* stay 80 m above the highest ground anywhere within 600 m: a turn
       can carry the plane over any of it */
    float top = 0;
    for (int k = 0; k < 24; k++) {
        float a = k * (TAU / 24), ca = cosf(a), sa = sinf(a);
        for (int j = 0; j <= 12; j++)
            top = maxf(top, terrain_h(p->x + ca * j * 50, p->y + sa * j * 50));
    }
    float alt = top + 80;
    float climb = clampf((alt - p->z) * 0.2f, -5, 10);
    /* trade height for speed, never speed for height below 34 m/s */
    if (p->v < 34) climb = minf(climb, 0);
    if (p->vz < climb - 0.4f && p->v > 30) in |= IN_UP;
    else if (p->vz > climb + 0.4f) in |= IN_DOWN;
    float want_thr = climb > 1 || p->v < 45 ? 1.0f : 0.7f;
    if (p->thr < want_thr - 0.02f) in |= IN_THRUP;
    else if (p->thr > want_thr + 0.02f) in |= IN_THRDN;
    if (target_hut >= 0 && G.aim_ok && G.aim_hut == target_hut && G.aim_d < 12) in |= IN_DROP;
    return in;
}

static void test_game(void)
{
    /* the drop mark is exactly where the parcel lands */
    game_init(1984);
    calm();
    int t = 0;
    while (t++ < 30 * HZ_SIM && (G.p.ground || G.p.agl < 60)) { G.input = autopilot(0) & ~IN_DROP; game_tick(); }
    while (G.tick & 1) { G.input = autopilot(0) & ~IN_DROP; game_tick(); }
    CHECK(!G.p.ground && G.state == ST_FLY, "drop test: still on the ground (state %d, crash %d)", G.state, G.crash_why);
    G.input = IN_DROP;
    game_tick();
    float ax = G.aim_x, ay = G.aim_y;
    Parcel *q = 0;
    for (int i = 0; i < NFLY; i++) if (G.fly[i].live) q = &G.fly[i];
    CHECK(q != 0, "no parcel in the air");
    if (q) {
        Parcel c = *q;
        while (!parcel_step(&c, DT) && c.t < 30) {}
        CHECK(c.x == ax && c.y == ay, "aim (%.2f, %.2f), landed (%.2f, %.2f)", ax, ay, c.x, c.y);
    }

    /* the same keys give the same flight, to the bit */
    uint32_t hs[2];
    for (int run = 0; run < 2; run++) {
        game_init(4242);
        for (int i = 0; i < 40 * HZ_SIM; i++) { G.input = autopilot(nearest_hut(G.p.x, G.p.y, 0)); game_tick(); }
        hs[run] = hash_floats((const float *)&G.p, sizeof G.p / 4) ^ hash_floats((const float *)G.fly, sizeof G.fly / 4);
    }
    CHECK(hs[0] == hs[1], "replay differs");

    /* an autopilot can deliver the round in each world */
    int total = 0, worlds = 0;
    for (uint32_t s = 1; s <= 6; s++) {
        game_init(s * 31337);
        int t2 = 0;
        while (t2++ < 8 * 60 * HZ_SIM && G.ndone < TR.nhut && G.crashes == 0) {
            int h = nearest_hut(G.p.x, G.p.y, 0);
            G.input = autopilot(h);
            game_tick();
            if (G.parcels == 0) break;
        }
        CHECK(G.crashes == 0, "seed %u: autopilot crashed (%d) at agl %.1f v %.1f vz %.1f phi %.2f lift %.1f ground %d", s, G.crash_why, G.p.agl, G.p.v, G.p.vz, G.p.phi, G.p.lift, G.p.ground);
        total += G.ndone;
        worlds++;
        printf("game: world %u, %d of %d delivered with %d drops in %.0f s, fuel left %.0f%%\n", s * 31337, G.ndone, TR.nhut,
               G.drops, G.tick / (float)HZ_SIM, G.p.fuel * 100);
    }
    CHECK(total >= worlds * NHUT * 3 / 4, "autopilot delivered only %d", total);

    /* the full frame draws with the plane, the huts and the smoke */
    game_init(1984);
    for (int i = 0; i < 3 * HZ_SIM; i++) { G.input = IN_THRUP; game_tick(); }
    render_frame();
    CHECK(V.tris > 0, "the plane was not drawn");
}

/* ---- snapshot --------------------------------------------------------- */

static int snap(const char *out, uint32_t seed, int mode)
{
    game_init(seed);
    int t = 0;
    while (t++ < 25 * HZ_SIM && (G.p.ground || G.p.agl < 50)) { G.input = autopilot(nearest_hut(G.p.x, G.p.y, 0)) & ~IN_DROP; game_tick(); }
    for (int i = 0; i < 12 * HZ_SIM; i++) { G.input = autopilot(nearest_hut(G.p.x, G.p.y, 0)) & ~IN_DROP; game_tick(); }
    G.cockpit = mode == 1;
    V.mode = mode >= 3 ? mode - 2 : 0;
    if (mode == 2) {
        G.p.z += 250;
        G.pp = G.p;
    }
    render_frame();
    FILE *f = fopen(out, "wb");
    if (!f) return 1;
    fprintf(f, "P6\n%d %d\n255\n", FB_W, FB_H);
    for (int y = 0; y < FB_H; y++)
        for (int x = 0; x < FB_W; x++) {
            uint32_t c = fb[y][x];
            unsigned char px[3] = { (unsigned char)(c & 255), (unsigned char)(c >> 8 & 255), (unsigned char)(c >> 16 & 255) };
            fwrite(px, 1, 3, f);
        }
    fclose(f);
    printf("%s: %d steps, %d samples, %d tris\n", out, V.steps, V.samples, V.tris);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "snap")) return snap(argv[2], argc > 3 ? (uint32_t)atoi(argv[3]) : 1984, argc > 4 ? atoi(argv[4]) : 0);
    test_terrain();
    test_render();
    test_flight();
    test_game();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
