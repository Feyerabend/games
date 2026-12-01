/*
 * dmap.c - Dijkstra maps.
 *
 * With every step costing the same, Dijkstra's algorithm is a plain
 * breadth-first search: the first time a cell is reached is the shortest.
 */
#include "dmap.h"

int dmap_expanded;

void dmap_clear(DMap d)
{
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) d[y][x] = DINF;
}

void dmap_bfs(DMap d, const Map *m, int known_only)
{
    static int q[MW * MH];
    int head = 0, tail = 0;

    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (d[y][x] == 0) q[tail++] = y * MW + x;

    while (head < tail) {
        int c = q[head++], x = c % MW, y = c / MW;
        dmap_expanded++;
        for (int k = 0; k < 8; k++) {
            int nx = x + DX[k], ny = y + DY[k];
            if (!passable(m, nx, ny)) continue;
            if (known_only && !m->seen[ny][nx]) continue;
            if (d[ny][nx] > d[y][x] + STEP) {
                d[ny][nx] = (int16_t)(d[y][x] + STEP);
                q[tail++] = ny * MW + nx;
            }
        }
    }
}

/* A sweep carries a low value any distance along its own direction but
   only one cell against it, so sweeps alternate: forward, then backward.
   One direction alone takes several times as many sweeps. */
int dmap_relax(DMap d, const Map *m)
{
    int passes = 0, changed;

    do {
        changed = 0;
        passes++;
        for (int i = 0; i < MW * MH; i++) {
            int c = passes & 1 ? i : MW * MH - 1 - i, x = c % MW, y = c / MW;
            if (!passable(m, x, y)) continue;
            int best = d[y][x];
            for (int k = 0; k < 8; k++) {
                int nx = x + DX[k], ny = y + DY[k];
                if (passable(m, nx, ny) && d[ny][nx] + STEP < best) best = d[ny][nx] + STEP;
            }
            if (best < d[y][x]) {
                d[y][x] = (int16_t)best;
                changed = 1;
            }
        }
    } while (changed && passes < 500);
    return passes;
}
