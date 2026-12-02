/*
 * test_core.c - native checks of the vector generator, the phosphor and
 * the game.
 */
#include <stdio.h>
#include "game.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static double absd(double v) { return v < 0 ? -v : v; }

static void frame_tau(double tau)
{
    int64_t t0 = V.now;
    ph_begin(t0, t0 + FRAME_NS, tau);
    machine_run_until(t0 + FRAME_NS);
    ph_end(0);
}
static void frames(int n) { while (n--) frame_tau(4e6); }

/* Run a hand-written list with the generator alone. */
static void run_list(int64_t until)
{
    int64_t t0 = V.now;
    ph_begin(t0, t0 + until, 4e6);
    vg_run_until(t0 + until);
    ph_end(0);
}

static void test_encoding(void)
{
    uint32_t w = INS(OP_VEC, 9, -300, 1023);
    CHECK(ins_op(w) == OP_VEC && ins_i(w) == 9 && ins_a(w) == -300 && ins_b(w) == 1023, "VEC round trip");
    w = INS(OP_JSR, 0, ROM_BASE + 2000, 0);
    CHECK(ins_ua(w) == ROM_BASE + 2000, "JSR address %d", ins_ua(w));
    w = INS(OP_VEC, 0, -2048, 2047);
    CHECK(ins_a(w) == -2048 && ins_b(w) == 2047, "extremes");
}

static void test_timing(void)
{
    V.slow = 1;
    CHECK(vg_ins_ns(INS(OP_VEC, 15, 100, 30), 0, 0, 16) == T_FETCH + 100 * T_UNIT, "a vector takes its longer side");
    CHECK(vg_ins_ns(INS(OP_VEC, 15, 100, 30), 0, 0, 32) == T_FETCH + 200 * T_UNIT, "scale doubles it");
    CHECK(vg_ins_ns(INS(OP_VEC, 0, -50, 80), 0, 0, 16) == T_FETCH + 80 * T_UNIT, "unlit moves cost the same");
    CHECK(vg_ins_ns(INS(OP_ABS, 0, 600, 500), 500, 500, 16) == T_FETCH + T_SETTLE + 100 * T_UNIT, "a jump settles");
    CHECK(vg_ins_ns(INS(OP_DOT, 15, 7, 0), 0, 0, 16) == T_FETCH + 7000, "a dot dwells");
    CHECK(vg_ins_ns(INS(OP_JSR, 0, 0, 0), 0, 0, 16) == T_FETCH, "a call is a fetch");
}

static void test_generator(void)
{
    game_init(1);
    vg_reset();
    ph_clear();
    /* a list: jump, a line, a call to a ROM square, a dot, halt */
    int sub = ROM_BASE + ROM_LEN - 8;
    vmem[sub + 0] = INS(OP_VEC, 15, 20, 0);
    vmem[sub + 1] = INS(OP_VEC, 15, 0, 20);
    vmem[sub + 2] = INS(OP_VEC, 15, -20, 0);
    vmem[sub + 3] = INS(OP_VEC, 15, 0, -20);
    vmem[sub + 4] = INS(OP_RTS, 0, 0, 0);
    uint32_t L[] = { INS(OP_ABS, 0, 100, 100), INS(OP_VEC, 15, 300, 0), INS(OP_JSR, 0, sub, 0),
                     INS(OP_SCALE, 0, 32, 0), INS(OP_JSR, 0, sub, 0), INS(OP_DOT, 15, 5, 0), INS(OP_HALT, 0, 0, 0) };
    int n = sizeof L / sizeof L[0];
    for (int i = 0; i < n; i++) vmem[LIST_A + i] = L[i];
    V.active = LIST_A;
    int64_t want = 0;
    double x = DAC / 2, y = DAC / 2;
    want += vg_ins_ns(L[0], x, y, 16);
    want += vg_ins_ns(L[1], 100, 100, 16);
    want += T_FETCH + 4 * (T_FETCH + 20 * T_UNIT) + T_FETCH;
    want += T_FETCH;
    want += T_FETCH + 4 * (T_FETCH + 40 * T_UNIT) + T_FETCH;
    want += vg_ins_ns(L[5], 0, 0, 16);
    run_list(FRAME_NS);
    CHECK(V.refreshes == 1, "one refresh: %d", V.refreshes);
    CHECK(V.draw_ns == want, "drawn in %lld ns, wants %lld", (long long)V.draw_ns, (long long)want);
    CHECK(V.last_ins == 17, "instructions run %d", V.last_ins);
    CHECK(V.last_vec == 9, "lit vectors %d", V.last_vec);
    CHECK(absd(V.last_lit_u - (300 + 80 + 160)) < 1e-6, "lit length %f", V.last_lit_u);
    CHECK(absd(V.x - 400) < 1e-6 && absd(V.y - 100) < 1e-6, "the beam ends at %f %f", V.x, V.y);
    uint32_t sum = 0;
    for (int i = 0; i < LIST_LEN; i++) sum += V.last_top_ns[i];
    CHECK(sum == (uint32_t)want, "time charged to the list's own instructions");
    CHECK(V.last_top_ns[2] == 2 * T_FETCH + 4 * (T_FETCH + 20 * T_UNIT), "a call's time goes to the call: %u", V.last_top_ns[2]);

    /* light where the beam went, none elsewhere */
    int lx = 250 / 2, ly = (DAC - 1 - 100) / 2;
    CHECK(ph_d[ly * PH + lx] > 0.2f, "the line glows: %f", ph_d[ly * PH + lx]);
    CHECK(ph_d[(ly - 100) * PH + lx] == 0, "dark away from it");

    /* repeated at 60 Hz: the same light whatever the phosphor's speed */
    double tot[2];
    double taus[2] = { 1e6, 20e6 };
    for (int k = 0; k < 2; k++) {
        vg_reset(); ph_clear();
        for (int i = 0; i < n; i++) vmem[LIST_A + i] = L[i];
        double s = 0;
        for (int f = 0; f < 40; f++) {
            int64_t t0 = V.now;
            ph_begin(t0, t0 + FRAME_NS, taus[k]);
            vg_run_until(t0 + FRAME_NS);
            ph_end(0);
            if (f >= 20) for (int i = 0; i < PH * PH; i++) s += ph_d[i];
        }
        tot[k] = s;
    }
    CHECK(absd(tot[0] / tot[1] - 1) < 0.02, "light does not depend on persistence: %f %f", tot[0], tot[1]);

    /* a slow phosphor holds the light between refreshes, a fast one does not */
    vg_reset(); ph_clear();
    for (int i = 0; i < n; i++) vmem[LIST_A + i] = L[i];
    int64_t t0 = V.now;
    ph_begin(t0, t0 + FRAME_NS, 1e6); vg_run_until(t0 + FRAME_NS); ph_end(0);
    t0 = V.now;
    ph_begin(t0, t0 + FRAME_NS / 2, 1e6); ph_end(0);       /* between refreshes */
    double fast = ph_s[ly * PH + lx];
    vg_reset(); ph_clear();
    for (int i = 0; i < n; i++) vmem[LIST_A + i] = L[i];
    t0 = V.now;
    ph_begin(t0, t0 + FRAME_NS, 20e6); vg_run_until(t0 + FRAME_NS); ph_end(0);
    t0 = V.now;
    ph_begin(t0, t0 + FRAME_NS / 2, 20e6); ph_end(0);
    double slow = ph_s[ly * PH + lx];
    CHECK(slow > 20 * fast, "persistence: %g vs %g", slow, fast);

    /* a list that takes longer than a frame is refreshed at 30 Hz */
    vg_reset(); ph_clear();
    for (int i = 0; i < 40; i++) vmem[LIST_A + i] = INS(OP_VEC, 15, (i & 1) ? -1000 : 1000, 0);
    vmem[LIST_A] = INS(OP_ABS, 0, 10, 500);
    vmem[LIST_A + 40] = INS(OP_HALT, 0, 0, 0);
    for (int f = 0; f < 4; f++) run_list(FRAME_NS);
    CHECK(V.draw_ns > FRAME_NS && V.period_ns == 2 * FRAME_NS, "long list: drawn in %lld, period %lld",
          (long long)V.draw_ns, (long long)V.period_ns);
}

static void test_lists(void)
{
    game_init(3);
    G.flags = 0;
    game_start();
    frames(10);
    Items *I = &items[V.drawn == LIST_A ? 0 : 1];
    CHECK(!I->overflow && I->used < LIST_LEN, "the list fits: %d", I->used);
    CHECK(V.period_ns == FRAME_NS, "60 Hz: %lld", (long long)V.period_ns);
    CHECK(V.draw_ns > FRAME_NS / 2 && V.draw_ns < FRAME_NS, "a busy but timely beam: %lld", (long long)V.draw_ns);
    CHECK(ins_op(vmem[V.drawn + I->used - 1]) == OP_HALT, "ends in HALT");
    int kinds[K_N] = { 0 };
    for (int i = 0; i < I->n; i++) kinds[I->kind[i]]++;
    CHECK(kinds[K_PLANET] == 1 && kinds[K_STATION] == 1 && kinds[K_SHIP] == 1 && kinds[K_STARS] == 1, "the scene");
    CHECK(kinds[K_POD] == 4 && kinds[K_TEXT] >= 3, "pods %d, texts %d", kinds[K_POD], kinds[K_TEXT]);
    CHECK(rom_used < ROM_LEN, "ROM %d of %d", rom_used, ROM_LEN);

    /* copying the symbols instead of calling them overflows the buffer */
    G.flags = F_INLINE;
    frames(3);
    I = &items[V.drawn == LIST_A ? 0 : 1];
    CHECK(I->overflow && I->used == LIST_LEN, "inline: overflow %d, %d words", I->overflow, I->used);
    CHECK(ins_op(vmem[V.drawn + LIST_LEN - 1]) == OP_HALT, "still ends in HALT");

    /* slower beam, crowded sky: over a frame, so 30 Hz */
    G.flags = F_SLOW;
    frames(3);
    CHECK(V.period_ns == 2 * FRAME_NS, "slow beam: %lld", (long long)V.period_ns);
    G.flags = F_CROWD;
    frames(3);
    CHECK(V.period_ns == 2 * FRAME_NS, "crowd: %lld", (long long)V.period_ns);

    /* drawing in nearest order saves unlit travel */
    double sorted = 0, unsorted = 0;
    game_init(5);
    game_start();
    G.wave = 8;
    for (int f = 0; f < 120; f++) {
        G.flags = (f & 1) ? F_UNSORTED : 0;
        frame_tau(4e6);
        if (f > 2) { if ((f & 1) == 0) unsorted += V.last_blank_u; else sorted += V.last_blank_u; }
    }
    CHECK(sorted < unsorted, "sorted %f < unsorted %f", sorted, unsorted);
    G.flags = 0;
}

static void test_orbits(void)
{
    game_init(2);
    double worst = 0;
    int k = 0;
    while (!G.pod[k].state) k++;
    double r0 = vg_sqrt((G.pod[k].x - CX) * (G.pod[k].x - CX) + (G.pod[k].y - CY) * (G.pod[k].y - CY));
    for (int t = 0; t < 1200; t++) {
        game_tick();
        double r = vg_sqrt((G.pod[k].x - CX) * (G.pod[k].x - CX) + (G.pod[k].y - CY) * (G.pod[k].y - CY));
        if (absd(r / r0 - 1) > worst) worst = absd(r / r0 - 1);
    }
    CHECK(worst < 0.01, "a circular orbit stays round: %f", worst);
    double rs = vg_sqrt((G.st_x - CX) * (G.st_x - CX) + (G.st_y - CY) * (G.st_y - CY));
    CHECK(absd(rs - R_STATION) < 1e-6, "the station's orbit");
}

static int free_pod(void) { for (int k = 0; k < NPOD; k++) if (G.pod[k].state == P_FREE) return k; return -1; }

static void test_play(void)
{
    game_init(4);
    G.keys = IN_FIRE; game_tick(); G.keys = 0;
    CHECK(G.mode == M_PLAY && G.lives == 3 && G.wave == 1, "fire starts");

    /* hook a pod: put it on the ship, away from the station */
    {
        /* on the far side of the planet, in a circular orbit */
        double r = 250, v = vg_sqrt(GM / r);
        double cs = (G.st_x - CX) / R_STATION, sn = (G.st_y - CY) / R_STATION;
        G.ship.x = CX - r * cs; G.ship.y = CY - r * sn; G.ship.vx = v * sn; G.ship.vy = -v * cs;
    }
    int k = free_pod();
    G.pod[k].x = G.ship.x + 5; G.pod[k].y = G.ship.y; G.pod[k].vx = G.ship.vx; G.pod[k].vy = G.ship.vy;
    game_tick();
    CHECK(G.pod[k].state == P_TOWED && G.nchain == 1, "hooked");
    int j = free_pod();
    G.pod[j].x = G.ship.x - 5; G.pod[j].y = G.ship.y; G.pod[j].vx = G.ship.vx; G.pod[j].vy = G.ship.vy;
    game_tick();
    CHECK(G.nchain == 2 && G.chain[0] == j && G.chain[1] == k, "the new pod goes next to the ship");

    /* fly away from the station, the line stays within its length */
    double worst = 0;
    for (int t = 0; t < 200; t++) {
        G.keys = (t % 40) < 25 ? IN_THRUST : IN_LEFT;
        game_tick();
        for (int i = 0; i < G.nchain; i++) {
            Body *a = i ? &G.pod[G.chain[i - 1]] : &G.ship, *b = &G.pod[G.chain[i]];
            double d = vg_sqrt((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y));
            if (d - LINK > worst) worst = d - LINK;
        }
        if (G.mode != M_PLAY) break;
    }
    G.keys = 0;
    CHECK(G.mode == M_PLAY, "still flying");
    CHECK(worst < 1.0, "the line stretches at most %f", worst);
    CHECK(G.fuel < 100, "thrust uses fuel: %f", G.fuel);

    /* deliver: bring the ship to the station at its speed */
    int n = G.nchain, score = G.score;
    G.ship.x = G.st_x + 25; G.ship.y = G.st_y; G.ship.vx = G.st_vx; G.ship.vy = G.st_vy;
    for (int i = 0; i < n; i++) { Body *b = &G.pod[G.chain[i]]; b->x = G.ship.x + 20 * (i + 1); b->y = G.ship.y; b->vx = G.st_vx; b->vy = G.st_vy; }
    game_tick();
    CHECK(n == 2 && G.nchain == 0 && G.score == score + 150, "delivered %d pods for %d", n, G.score - score);
    CHECK(G.fuel == 100, "refuelled");
    CHECK(G.delivered == 2, "counted");

    /* too fast at the station */
    G.ship.x = G.st_x + 10; G.ship.y = G.st_y; G.ship.vx = G.st_vx + 150; G.ship.vy = G.st_vy;
    game_tick();
    CHECK(G.mode == M_DEAD && G.lives == 2, "rammed the station");
    for (int t = 0; t < 130; t++) game_tick();
    CHECK(G.mode == M_PLAY, "back at the station");

    /* into the planet */
    G.ship.x = CX + R_PLANET + 3; G.ship.y = CY; G.ship.vx = 0; G.ship.vy = 0;
    game_tick();
    CHECK(G.mode == M_DEAD && G.lives == 1, "into the planet");
    for (int t = 0; t < 130; t++) game_tick();

    /* a rock hits a pod */
    k = free_pod();
    G.met[0].state = 1; G.met[0].x = G.pod[k].x; G.met[0].y = G.pod[k].y; G.met[0].vx = G.pod[k].vx; G.met[0].vy = G.pod[k].vy;
    game_tick();
    CHECK(G.pod[k].state == 0, "a rock destroys a pod");
    G.met[0].state = 0;

    /* clear the wave */
    for (int i = 0; i < NPOD; i++) G.pod[i].state = 0;
    G.nchain = 0;
    game_tick();
    CHECK(G.wave == 2, "next wave");
    int pods = 0;
    for (int i = 0; i < NPOD; i++) pods += G.pod[i].state != 0;
    CHECK(pods == 5, "wave 2 has %d pods", pods);

    /* the last life */
    G.ship.x = CX; G.ship.y = CY + R_PLANET; game_tick();
    for (int t = 0; t < 130; t++) game_tick();
    CHECK(G.mode == M_OVER, "game over");
    G.keys = IN_FIRE; game_tick(); G.keys = 0;
    CHECK(G.mode == M_PLAY && G.lives == 3 && G.score == 0, "again");
}

static void test_meteors(void)
{
    game_init(6);
    game_start();
    G.wave = 4;
    int seen = 0;
    for (int t = 0; t < 2000; t++) {
        if (G.mode != M_PLAY) { G.mode = M_PLAY; G.lives = 3; }
        G.ship.x = G.st_x + 30; G.ship.y = G.st_y; G.ship.vx = G.st_vx; G.ship.vy = G.st_vy;
        game_tick();
        int n = 0;
        for (int k = 0; k < NMET; k++) n += G.met[k].state != 0;
        if (n > seen) seen = n;
    }
    CHECK(seen >= 2 && seen <= 3, "rocks at wave 4: at most %d", seen);
}

static uint32_t hash_fb(void)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < PH * PH; i++) h = (h ^ ph_rgba[i]) * 16777619u;
    return h;
}

static void test_repeatable(void)
{
    uint32_t h[2];
    for (int r = 0; r < 2; r++) {
        G.flags = 0;
        game_init(9);
        for (int f = 0; f < 300; f++) {
            G.keys = (f == 3 ? IN_FIRE : 0) | ((f / 20) % 3 == 0 ? IN_THRUST : (f / 20) % 3 == 1 ? IN_LEFT : 0);
            frames(1);
        }
        h[r] = hash_fb();
    }
    CHECK(h[0] == h[1], "the same keys make the same picture");
}

int main(void)
{
    test_encoding();
    test_timing();
    test_generator();
    test_lists();
    test_orbits();
    test_play();
    test_meteors();
    test_repeatable();
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
