/*
 * view.c - from models to line segments.
 *
 * For each object: reject it whole if its bounding sphere is out of view;
 * move the viewer into the object's own coordinates and test each face
 * against it (back-face culling); transform the vertices once; draw each
 * edge that borders at least one visible face; clip at the near plane;
 * divide by depth.
 */
#include "view.h"

Line g_lines[MAXLINES];
int g_nlines;
int g_stat[S_N];

void view_begin(void)
{
    g_nlines = 0;
    for (int i = 0; i < S_N; i++) g_stat[i] = 0;
}

V3 view_dir(const Camera *c, V3 d)
{
    return v3(vdot(d, c->ax.side), vdot(d, c->ax.roof), vdot(d, c->ax.nose));
}

V3 view_point(const Camera *c, V3 p)
{
    return view_dir(c, wrapd(vsub(p, c->pos)));
}

void view_line2d(float x0, float y0, float x1, float y1, int col, float alpha)
{
    if (g_nlines >= MAXLINES) return;
    Line *l = &g_lines[g_nlines++];
    l->x0 = x0;
    l->y0 = y0;
    l->x1 = x1;
    l->y1 = y1;
    l->col = (float)col;
    l->alpha = alpha;
    g_stat[S_LINES]++;
}

void view_segment(const Camera *c, V3 a, V3 b, int col, float alpha)
{
    if (alpha <= 0.0f) return;
    if (a.z < NEAR && b.z < NEAR) return;
    /* One end behind the eye: cut the line where it crosses z = NEAR.
       Without this the division below flips it across the screen. */
    if (a.z < NEAR) {
        a = vmadd(a, vsub(b, a), (NEAR - a.z) / (b.z - a.z));
        g_stat[S_CLIPPED]++;
    } else if (b.z < NEAR) {
        b = vmadd(b, vsub(a, b), (NEAR - b.z) / (a.z - b.z));
        g_stat[S_CLIPPED]++;
    }
    float cx = c->w * 0.5f, cy = c->h * 0.5f, f = c->focal;
    view_line2d(cx + f * a.x / a.z, cy - f * a.y / a.z,
                cx + f * b.x / b.z, cy - f * b.y / b.z, col, alpha);
}

/* A 16-sided circle, written out so that no sine is ever computed. */
static const float CIRCLE[17][2] = {
    {1, 0}, {0.92388f, 0.38268f}, {0.70711f, 0.70711f}, {0.38268f, 0.92388f},
    {0, 1}, {-0.38268f, 0.92388f}, {-0.70711f, 0.70711f}, {-0.92388f, 0.38268f},
    {-1, 0}, {-0.92388f, -0.38268f}, {-0.70711f, -0.70711f}, {-0.38268f, -0.92388f},
    {0, -1}, {0.38268f, -0.92388f}, {0.70711f, -0.70711f}, {0.92388f, -0.38268f},
    {1, 0},
};

/* Model point to camera space: origin t plus the model axes mx, my, mz
   (already in camera coordinates) weighted by the point's coordinates. */
static inline V3 to_cam(V3 t, V3 mx, V3 my, V3 mz, V3 p)
{
    return vmadd(vmadd(vmadd(t, mx, p.x), my, p.y), mz, p.z);
}

void view_object(const Camera *c, const Model *m, V3 pos, const Axes *ax, int col, int debug)
{
    g_stat[S_OBJECTS]++;

    V3 rel = wrapd(vsub(pos, c->pos));
    float dist = vlen(rel);
    V3 t = view_dir(c, rel);
    float r = m->radius;
    float kx = c->w * 0.5f / c->focal, ky = c->h * 0.5f / c->focal;

    /* Whole-object rejection: too far, behind, or beside the view. The
       r*(1+k) margin is a little generous, never too tight. */
    if (dist - r > FAR || t.z + r < NEAR ||
        fabsv(t.x) - r * (1.0f + kx) > t.z * kx ||
        fabsv(t.y) - r * (1.0f + ky) > t.z * ky) {
        g_stat[S_REJECTED]++;
        return;
    }
    float alpha = clampf((FAR - dist) / (FAR * 0.3f), 0.0f, 1.0f);

    /* The model's axes seen from the camera: a 3x3 matrix. */
    V3 mx = view_dir(c, ax->side), my = view_dir(c, ax->roof), mz = view_dir(c, ax->nose);

    /* The viewer in the model's own coordinates. One transform here saves
       transforming every face normal into the world. */
    V3 eye = v3(-vdot(rel, ax->side), -vdot(rel, ax->roof), -vdot(rel, ax->nose));

    uint8_t front[MAXF], draw[MAXF];
    for (int f = 0; f < m->nf; f++) {
        front[f] = vdot(m->normal[f], vsub(eye, m->centre[f])) > 0.0f;
        draw[f] = front[f] || (debug & DBG_NOCULL);
        g_stat[S_FACES]++;
        if (!front[f]) g_stat[S_CULLED]++;
    }

    V3 cv[MAXV];
    for (int i = 0; i < m->nv; i++) cv[i] = to_cam(t, mx, my, mz, m->v[i]);
    g_stat[S_VERTS] += m->nv;

    for (int e = 0; e < m->ne; e++) {
        V3 a = cv[m->edge[e][0]], b = cv[m->edge[e][1]];
        if (draw[m->eface[e][0]] || draw[m->eface[e][1]]) {
            view_segment(c, a, b, col, alpha);
            g_stat[S_EDGES]++;
        } else if (debug & DBG_HIDDEN) {
            view_segment(c, a, b, COL_HIDDEN, alpha * 0.7f);
            g_stat[S_HIDDEN]++;
        }
    }

    if (debug & DBG_NORMALS) {
        for (int f = 0; f < m->nf; f++) {
            if (!front[f]) continue;
            V3 p = m->centre[f];
            view_segment(c, to_cam(t, mx, my, mz, p),
                         to_cam(t, mx, my, mz, vmadd(p, m->normal[f], r * 0.4f)),
                         COL_NORMAL, alpha);
        }
    }

    if ((debug & DBG_SPHERES) && t.z > NEAR) {
        float cx = c->w * 0.5f + c->focal * t.x / t.z;
        float cy = c->h * 0.5f - c->focal * t.y / t.z;
        float rr = c->focal * r / t.z;
        for (int i = 0; i < 16; i++)
            view_line2d(cx + rr * CIRCLE[i][0], cy + rr * CIRCLE[i][1],
                        cx + rr * CIRCLE[i + 1][0], cy + rr * CIRCLE[i + 1][1],
                        COL_SPHERE, alpha * 0.8f);
    }
}
