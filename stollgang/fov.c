/*
 * fov.c - recursive shadowcasting (Björn Bergström, 2001).
 *
 * The view is cut into eight octants. Each is scanned row by row outward
 * from the eye, keeping a range of slopes that is still unobstructed. A
 * wall narrows the range; the stretch beyond a wall is handed to a
 * recursive call with the narrower range. Cells in shadow are never
 * looked at, which is what makes it fast: compare "examined" with the
 * number of cells inside the radius.
 */
#include "fov.h"

/* Octant transforms: how row/column steps map to x and y. */
static const int XX[8] = { 1, 0, 0, -1, -1, 0, 0, 1 };
static const int XY[8] = { 0, 1, -1, 0, 0, -1, 1, 0 };
static const int YX[8] = { 0, 1, 1, 0, 0, -1, -1, 0 };
static const int YY[8] = { 1, 0, 0, 1, -1, 0, 0, -1 };

static Fov *F;
static const Map *M;

static void cast(int cx, int cy, int row, float start, float end, int radius, int oct)
{
    float new_start = 0.0f;

    if (start < end) return;
    for (int j = row; j <= radius; j++) {
        int dx = -j - 1, dy = -j, blocked = 0;
        while (dx <= 0) {
            dx++;
            int X = cx + dx * XX[oct] + dy * XY[oct];
            int Y = cy + dx * YX[oct] + dy * YY[oct];
            float l_slope = ((float)dx - 0.5f) / ((float)dy + 0.5f);
            float r_slope = ((float)dx + 0.5f) / ((float)dy - 0.5f);
            if (start < r_slope) continue;
            if (end > l_slope) break;

            if (in_map(X, Y)) {
                if (!F->touched[Y][X]) F->examined++;
                F->touched[Y][X] = 1;
                /* r*r + r rounds the circle out: (r + 1/2)^2 without
                   fractions. It also keeps all eight neighbours in
                   sight at radius 1. */
                if (dx * dx + dy * dy <= radius * radius + radius) F->vis[Y][X] = 1;
            }
            if (blocked) {
                if (opaque(M, X, Y)) {
                    new_start = r_slope;
                    continue;
                }
                blocked = 0;
                start = new_start;
            } else if (opaque(M, X, Y) && j < radius) {
                blocked = 1;
                cast(cx, cy, j + 1, start, l_slope, radius, oct);
                new_start = r_slope;
            }
        }
        if (blocked) break;
    }
}

void fov_compute(Fov *f, const Map *m, int x, int y, int radius)
{
    for (int j = 0; j < MH; j++)
        for (int i = 0; i < MW; i++) f->vis[j][i] = f->touched[j][i] = 0;
    f->examined = 1;
    F = f;
    M = m;
    f->vis[y][x] = f->touched[y][x] = 1;
    for (int oct = 0; oct < 8; oct++) cast(x, y, 1, 1.0f, 0.0f, radius, oct);
    f->visible = 0;
    for (int j = 0; j < MH; j++)
        for (int i = 0; i < MW; i++) f->visible += f->vis[j][i];
}
