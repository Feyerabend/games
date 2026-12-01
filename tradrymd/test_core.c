/*
 * test_core.c - checks the core natively, without a browser.
 */
#include <math.h>
#include <stdio.h>
#include "game.h"

static int failed, passed;

#define CHECK(cond, ...) do { \
    if (cond) passed++; \
    else { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* Closed surface: every edge between two different faces; V - E + F = 2. */
static void check_closed(const Model *m, const char *name)
{
    int ok = 1;
    for (int e = 0; e < m->ne; e++) ok &= m->eface[e][0] != m->eface[e][1];
    CHECK(ok, "%s: an edge borders only one face", name);
    CHECK(m->nv - m->ne + m->nf == 2, "%s: V-E+F = %d", name, m->nv - m->ne + m->nf);
}

static void test_models(void)
{
    Model m;
    Rng r = rng_seed(7);

    model_drone(&m);
    check_closed(&m, "drone");
    CHECK(m.nf == 9 && m.ne == 16, "drone: %d faces, %d edges", m.nf, m.ne);
    /* Convex: no vertex lies in front of any face. Back-face culling is
       exact only for convex shapes. */
    int convex = 1;
    for (int f = 0; f < m.nf; f++)
        for (int i = 0; i < m.nv; i++)
            if (vdot(m.normal[f], vsub(m.v[i], m.centre[f])) > 1e-3f) convex = 0;
    CHECK(convex, "drone is not convex");

    model_rock(&m, &r, 0, 30, 0.3f);
    check_closed(&m, "small rock");
    CHECK(m.nv == 12 && m.nf == 20 && m.ne == 30, "icosahedron %d/%d/%d", m.nv, m.nf, m.ne);
    model_rock(&m, &r, 1, 60, 0.2f);
    check_closed(&m, "large rock");
    CHECK(m.nv == 42 && m.nf == 80 && m.ne == 120, "subdivided %d/%d/%d", m.nv, m.nf, m.ne);
}

static void test_axes(void)
{
    Axes a, b;
    axes_identity(&a);
    b = a;
    for (int i = 0; i < 5000; i++) {
        axes_turn(&a, 0.025f, -0.02f, 0.03f);
        axes_tidy(&a);
        axes_turn(&b, 0.025f, -0.02f, 0.03f);
    }
    CHECK(axes_error(&a) < 1e-4f, "tidied axes drift: %g", axes_error(&a));
    CHECK(axes_error(&b) > 0.5f, "untidied axes should drift, error %g", axes_error(&b));
}

/* A fixed script of inputs, so two runs must agree exactly. */
static void play(uint32_t seed, int steps)
{
    game_init(seed);
    game_start();
    for (int i = 0; i < steps; i++) {
        int in = IN_FIRE;
        if ((i / 90) % 3 == 0) in |= IN_RIGHT;
        if ((i / 150) % 4 == 1) in |= IN_UP | IN_ROLL_L;
        if (i % 400 < 50) in |= IN_FAST;
        g.input = in;
        game_step(1.0f / 60.0f);
    }
}

static void test_replay(void)
{
    play(1984, 3000);
    int score = g.score, state = g.state;
    V3 pos = g.pos;
    play(1984, 3000);
    CHECK(g.score == score && g.state == state, "replay differs: score %d vs %d", g.score, score);
    CHECK(g.pos.x == pos.x && g.pos.y == pos.y && g.pos.z == pos.z, "replay position differs");
    CHECK(score > 0, "scripted play scored nothing");
    printf("  replay of sector 1984: score %d, wave %d, shield %.0f\n", g.score, g.wave, g.shield);

    /* Another seed, another sector: the rocks lie elsewhere. */
    game_init(1984);
    V3 rock = g.obj[0].pos;
    game_init(1985);
    CHECK(g.obj[0].pos.x != rock.x || g.obj[0].pos.y != rock.y, "two seeds gave the same sector");
}

static void test_render(void)
{
    play(42, 60);
    /* Look straight at the nearest object. */
    int near = -1;
    float best = 1e9f;
    for (int i = 0; i < MAXOBJ; i++) {
        if (g.obj[i].type == OB_NONE) continue;
        float d = vlen(wrapd(vsub(g.obj[i].pos, g.pos)));
        if (d < best) { best = d; near = i; }
    }
    CHECK(near >= 0 && best < FAR, "nothing in range");
    if (near >= 0) {
        g.ax.nose = vnorm(wrapd(vsub(g.obj[near].pos, g.pos)));
        g.ax.side = vcross(v3(0, 1, 0), g.ax.nose);
        axes_tidy(&g.ax);
    }
    g.debug = DBG_HIDDEN | DBG_NORMALS | DBG_SPHERES;
    game_render(1280, 720);
    int finite = 1;
    for (int i = 0; i < g_nlines; i++) {
        const Line *l = &g_lines[i];
        finite &= isfinite(l->x0) && isfinite(l->y0) && isfinite(l->x1) && isfinite(l->y1);
    }
    CHECK(finite, "a line has a NaN or infinite end");
    CHECK(g_nlines > 0, "nothing drawn");
    CHECK(g_stat[S_CULLED] > 0 && g_stat[S_CULLED] < g_stat[S_FACES], "culled %d of %d",
          g_stat[S_CULLED], g_stat[S_FACES]);
    printf("  frame: %d objects, %d rejected, %d faces, %d culled, %d edges, %d lines\n",
           g_stat[S_OBJECTS], g_stat[S_REJECTED], g_stat[S_FACES], g_stat[S_CULLED],
           g_stat[S_EDGES], g_stat[S_LINES]);

    /* A rock straddling the eye must be clipped, not mirrored. */
    Camera c;
    c.pos = v3(0, 0, 0);
    axes_identity(&c.ax);
    c.w = 800;
    c.h = 600;
    c.focal = 540;
    view_begin();
    view_segment(&c, v3(-10, 5, -20), v3(10, 5, 40), COL_ROCK, 1);
    CHECK(g_nlines == 1 && g_stat[S_CLIPPED] == 1, "near clip: %d lines", g_nlines);
    CHECK(g_nlines == 1 && g_lines[0].x0 < 400 && g_lines[0].x1 > 400, "clipped line flipped");
}

int main(void)
{
    test_models();
    test_axes();
    test_replay();
    test_render();
    printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}
