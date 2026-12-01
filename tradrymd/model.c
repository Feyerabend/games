/*
 * model.c - building wireframe models.
 */
#include "model.h"

static void add_face(Model *m, int n, int a, int b, int c, int d)
{
    int f = m->nf++;

    m->fn[f] = (uint8_t)n;
    m->fv[f][0] = (uint8_t)a;
    m->fv[f][1] = (uint8_t)b;
    m->fv[f][2] = (uint8_t)c;
    m->fv[f][3] = (uint8_t)d;
}

void model_finish(Model *m)
{
    m->ne = 0;
    m->radius = 0.0f;
    for (int i = 0; i < m->nv; i++) {
        float l = vlen(m->v[i]);
        if (l > m->radius) m->radius = l;
    }
    for (int f = 0; f < m->nf; f++) {
        int n = m->fn[f];
        V3 a = m->v[m->fv[f][0]], b = m->v[m->fv[f][1]], c = m->v[m->fv[f][2]];
        V3 centre = v3(0, 0, 0);
        for (int i = 0; i < n; i++) centre = vadd(centre, m->v[m->fv[f][i]]);
        centre = vscale(centre, 1.0f / (float)n);
        V3 normal = vnorm(vcross(vsub(b, a), vsub(c, a)));
        /* The models are star-shaped around the origin, so "out" is the
           side of the face that faces away from it. */
        if (vdot(normal, centre) < 0.0f) normal = vscale(normal, -1.0f);
        m->normal[f] = normal;
        m->centre[f] = centre;

        /* Every edge is shared by exactly two faces: find it or add it. */
        for (int i = 0; i < n; i++) {
            int lo = m->fv[f][i], hi = m->fv[f][(i + 1) % n], k;
            if (lo > hi) { int t = lo; lo = hi; hi = t; }
            for (k = 0; k < m->ne; k++)
                if (m->edge[k][0] == lo && m->edge[k][1] == hi) break;
            if (k < m->ne) {
                m->eface[k][1] = (uint8_t)f;
            } else if (m->ne < MAXE) {
                m->edge[k][0] = (uint8_t)lo;
                m->edge[k][1] = (uint8_t)hi;
                m->eface[k][0] = m->eface[k][1] = (uint8_t)f;
                m->ne++;
            }
        }
    }
}

static const uint8_t ICO_FACES[20][3] = {
    {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11},
    {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
    {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9},
    {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1},
};

/* The midpoint of edge a-b on the unit sphere, made once and shared. */
static int midpoint(Model *m, uint8_t pairs[][3], int *np, int a, int b)
{
    if (a > b) { int t = a; a = b; b = t; }
    for (int i = 0; i < *np; i++)
        if (pairs[i][0] == a && pairs[i][1] == b) return pairs[i][2];
    int v = m->nv++;
    m->v[v] = vnorm(vscale(vadd(m->v[a], m->v[b]), 0.5f));
    pairs[*np][0] = (uint8_t)a;
    pairs[*np][1] = (uint8_t)b;
    pairs[*np][2] = (uint8_t)v;
    (*np)++;
    return v;
}

void model_rock(Model *m, Rng *r, int detail, float radius, float jitter)
{
    const float p = 1.6180340f; /* the golden ratio */
    const float ico[12][3] = {
        {-1, p, 0}, {1, p, 0}, {-1, -p, 0}, {1, -p, 0},
        {0, -1, p}, {0, 1, p}, {0, -1, -p}, {0, 1, -p},
        {p, 0, -1}, {p, 0, 1}, {-p, 0, -1}, {-p, 0, 1},
    };

    m->nv = 12;
    m->nf = 0;
    for (int i = 0; i < 12; i++) m->v[i] = vnorm(v3(ico[i][0], ico[i][1], ico[i][2]));

    if (!detail) {
        for (int f = 0; f < 20; f++)
            add_face(m, 3, ICO_FACES[f][0], ICO_FACES[f][1], ICO_FACES[f][2], 0);
    } else {
        /* Split each triangle in four: 42 vertices, 80 faces, 120 edges. */
        uint8_t pairs[30][3];
        int np = 0;
        for (int f = 0; f < 20; f++) {
            int a = ICO_FACES[f][0], b = ICO_FACES[f][1], c = ICO_FACES[f][2];
            int ab = midpoint(m, pairs, &np, a, b);
            int bc = midpoint(m, pairs, &np, b, c);
            int ca = midpoint(m, pairs, &np, c, a);
            add_face(m, 3, a, ab, ca, 0);
            add_face(m, 3, b, bc, ab, 0);
            add_face(m, 3, c, ca, bc, 0);
            add_face(m, 3, ab, bc, ca, 0);
        }
    }
    for (int i = 0; i < m->nv; i++)
        m->v[i] = vscale(m->v[i], radius * (1.0f + jitter * rng_range(r, -1.0f, 1.0f)));
    model_finish(m);
}

void model_drone(Model *m)
{
    /* Front rectangle, larger back rectangle, a tip. Each side is a plane
       because the rectangles are centred; the tip sits inside every side
       plane, so the whole shape is convex. */
    const float s = 1.3f;
    const float v[9][3] = {
        {-8, 4, 8}, {8, 4, 8}, {8, -4, 8}, {-8, -4, 8},
        {-22, 8, -12}, {22, 8, -12}, {22, -8, -12}, {-22, -8, -12},
        {0, 0, 18},
    };

    m->nv = 9;
    m->nf = 0;
    for (int i = 0; i < 9; i++) m->v[i] = v3(v[i][0] * s, v[i][1] * s, v[i][2] * s);
    add_face(m, 3, 8, 0, 1, 0);
    add_face(m, 3, 8, 1, 2, 0);
    add_face(m, 3, 8, 2, 3, 0);
    add_face(m, 3, 8, 3, 0, 0);
    add_face(m, 4, 0, 1, 5, 4);
    add_face(m, 4, 1, 2, 6, 5);
    add_face(m, 4, 2, 3, 7, 6);
    add_face(m, 4, 3, 0, 4, 7);
    add_face(m, 4, 4, 5, 6, 7);
    model_finish(m);
}
