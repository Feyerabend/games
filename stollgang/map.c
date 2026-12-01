/*
 * map.c - two level generators, each in stages that can be stopped
 * part way to show how a level came about.
 *
 * Rooms: split the space in two, again and again (a BSP tree), put a room
 * in each leaf, and join the two halves of every split with a corridor.
 * Because the corridors follow the tree, every room is reachable.
 *
 * Caves: fill the grid with random rock, then let a cellular automaton
 * smooth it: a cell becomes rock when most of its neighbours are. Flood
 * fill finds the separate caves; small ones are filled and the rest are
 * tunnelled to the largest.
 */
#include "map.h"
#include "dmap.h"

const int DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
const int DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

static const char *ROOM_STAGES[] = {
    "split the space in two, again and again (BSP tree)",
    "a room inside each leaf",
    "corridors join the two halves of every split",
    "doors where corridors enter rooms",
    "ladders: down is the farthest point from up",
};
static const char *CAVE_STAGES[] = {
    "random fill, 45% rock",
    "cellular automaton pass 1: rock if 5 of 9 are, or nothing is near",
    "cellular automaton pass 2: the same rule again",
    "cellular automaton pass 3: rock if 5 of the 9 cells are rock",
    "cellular automaton pass 4: the same rule again",
    "flood fill labels each separate cave",
    "fill the specks, tunnel the rest to the largest cave",
    "ladders: down is the farthest point from up",
};

int gen_stages(int kind)
{
    return kind == GEN_ROOMS ? (int)(sizeof ROOM_STAGES / sizeof *ROOM_STAGES)
                             : (int)(sizeof CAVE_STAGES / sizeof *CAVE_STAGES);
}

const char *gen_stage_name(int kind, int stage)
{
    if (stage < 0 || stage >= gen_stages(kind)) return "";
    return kind == GEN_ROOMS ? ROOM_STAGES[stage] : CAVE_STAGES[stage];
}

static void clear_map(Map *m, int kind)
{
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            m->t[y][x] = T_WALL;
            m->seen[y][x] = 0;
            m->region[y][x] = 0;
        }
    m->kind = kind;
    m->nrooms = 0;
    m->upx = m->upy = m->downx = m->downy = 0;
}

/* ---- ladders, shared by both ---- */

static void place_ladders(Map *m, Rng *r, int bottom)
{
    static DMap d;
    int x = 1, y = 1;

    for (int tries = 0; tries < 100000; tries++) {
        x = rng_int(r, 1, MW - 2);
        y = rng_int(r, 1, MH - 2);
        if (m->t[y][x] == T_FLOOR) break;
    }
    m->upx = x;
    m->upy = y;
    m->t[y][x] = T_UP;

    /* A Dijkstra map from the ladder up; the largest number is the
       farthest walk, and that is where the way down goes. */
    dmap_clear(d);
    d[y][x] = 0;
    dmap_bfs(d, m, 0);
    int best = -1;
    for (int j = 0; j < MH; j++)
        for (int i = 0; i < MW; i++)
            if (m->t[j][i] == T_FLOOR && d[j][i] < DINF && d[j][i] > best) {
                best = d[j][i];
                m->downx = i;
                m->downy = j;
            }
    if (!bottom) m->t[m->downy][m->downx] = T_DOWN;
}

/* ---- rooms ---- */

#define MINW 10
#define MINH 6

typedef struct { int x, y, w, h, a, b, room; } Node;
static Node node[64];
static int nnodes;

static int split(Rng *r, int x, int y, int w, int h, int depth)
{
    int i = nnodes++;
    node[i].x = x;
    node[i].y = y;
    node[i].w = w;
    node[i].h = h;
    node[i].a = node[i].b = node[i].room = -1;

    int can_v = w >= 2 * MINW, can_h = h >= 2 * MINH;
    if (depth >= 5 || nnodes > 56 || (!can_v && !can_h)) return i;
    if (depth >= 3 && rng_chance(r, 25)) return i;  /* some leaves stay big */

    /* Cells are twice as tall as wide, so compare w with 2h. */
    int vert = can_v && (!can_h || w > 2 * h || (w * 2 >= h * 2 && rng_chance(r, 50)));
    int a, b;
    if (vert) {
        int s = rng_int(r, MINW, w - MINW);
        a = split(r, x, y, s, h, depth + 1);
        b = split(r, x + s, y, w - s, h, depth + 1);
    } else {
        int s = rng_int(r, MINH, h - MINH);
        a = split(r, x, y, w, s, depth + 1);
        b = split(r, x, y + s, w, h - s, depth + 1);
    }
    node[i].a = a;
    node[i].b = b;
    return i;
}

/* Any room in the subtree under node i. */
static int some_room(Rng *r, int i)
{
    while (node[i].a >= 0) i = rng_chance(r, 50) ? node[i].a : node[i].b;
    return node[i].room;
}

static void dig(Map *m, int x, int y, uint8_t tile)
{
    if (in_map(x, y) && x > 0 && y > 0 && x < MW - 1 && y < MH - 1 && m->t[y][x] == T_WALL)
        m->t[y][x] = tile;
}

/* An L-shaped tunnel; which leg comes first is a coin toss. */
static void tunnel(Map *m, Rng *r, int x0, int y0, int x1, int y1, uint8_t tile)
{
    int hfirst = rng_chance(r, 50), x = x0, y = y0;
    if (hfirst) {
        for (; x != x1; x += x1 > x ? 1 : -1) dig(m, x, y, tile);
        for (; y != y1; y += y1 > y ? 1 : -1) dig(m, x, y, tile);
    } else {
        for (; y != y1; y += y1 > y ? 1 : -1) dig(m, x, y, tile);
        for (; x != x1; x += x1 > x ? 1 : -1) dig(m, x, y, tile);
    }
    dig(m, x1, y1, tile);
}

static void room_point(Rng *r, const Rect *q, int *x, int *y)
{
    *x = rng_int(r, q->x, q->x + q->w - 1);
    *y = rng_int(r, q->y, q->y + q->h - 1);
}

static void gen_rooms(Map *m, Rng *r, int stage, int bottom)
{
    nnodes = 0;
    split(r, 1, 1, MW - 2, MH - 2, 0);
    for (int i = 0, leaf = 0; i < nnodes; i++) {
        if (node[i].a >= 0) continue;
        leaf++;
        for (int y = node[i].y; y < node[i].y + node[i].h; y++)
            for (int x = node[i].x; x < node[i].x + node[i].w; x++)
                m->region[y][x] = (uint8_t)leaf;
    }
    if (stage == 0) return;

    for (int i = 0; i < nnodes && m->nrooms < MAXROOMS; i++) {
        Node *n = &node[i];
        if (n->a >= 0) continue;
        Rect q;
        q.w = rng_int(r, 4, n->w - 2);
        q.h = rng_int(r, 3, n->h - 2);
        q.x = rng_int(r, n->x + 1, n->x + n->w - 1 - q.w);
        q.y = rng_int(r, n->y + 1, n->y + n->h - 1 - q.h);
        n->room = m->nrooms;
        m->room[m->nrooms++] = q;
        for (int y = q.y; y < q.y + q.h; y++)
            for (int x = q.x; x < q.x + q.w; x++) m->t[y][x] = T_FLOOR;
    }
    if (stage == 1) return;

    for (int i = 0; i < nnodes; i++) {
        if (node[i].a < 0) continue;
        int x0, y0, x1, y1;
        room_point(r, &m->room[some_room(r, node[i].a)], &x0, &y0);
        room_point(r, &m->room[some_room(r, node[i].b)], &x1, &y1);
        tunnel(m, r, x0, y0, x1, y1, T_CORR);
    }
    /* Two extra corridors between any rooms make loops, so there is more
       than one way round. */
    for (int k = 0; k < 2 && m->nrooms > 2; k++) {
        int x0, y0, x1, y1;
        room_point(r, &m->room[rng_int(r, 0, m->nrooms - 1)], &x0, &y0);
        room_point(r, &m->room[rng_int(r, 0, m->nrooms - 1)], &x1, &y1);
        tunnel(m, r, x0, y0, x1, y1, T_CORR);
    }
    if (stage == 2) return;

    /* A door is a corridor cell on the ring around a room that leads
       straight out, with wall to both sides along the ring. */
    for (int i = 0; i < m->nrooms; i++) {
        const Rect *q = &m->room[i];
        for (int x = q->x; x < q->x + q->w; x++) {
            if (m->t[q->y - 1][x] == T_CORR && m->t[q->y - 1][x - 1] == T_WALL &&
                m->t[q->y - 1][x + 1] == T_WALL)
                m->t[q->y - 1][x] = T_DOOR;
            if (m->t[q->y + q->h][x] == T_CORR && m->t[q->y + q->h][x - 1] == T_WALL &&
                m->t[q->y + q->h][x + 1] == T_WALL)
                m->t[q->y + q->h][x] = T_DOOR;
        }
        for (int y = q->y; y < q->y + q->h; y++) {
            if (m->t[y][q->x - 1] == T_CORR && m->t[y - 1][q->x - 1] == T_WALL &&
                m->t[y + 1][q->x - 1] == T_WALL)
                m->t[y][q->x - 1] = T_DOOR;
            if (m->t[y][q->x + q->w] == T_CORR && m->t[y - 1][q->x + q->w] == T_WALL &&
                m->t[y + 1][q->x + q->w] == T_WALL)
                m->t[y][q->x + q->w] = T_DOOR;
        }
    }
    if (stage == 3) return;

    place_ladders(m, r, bottom);
}

/* ---- caves ---- */

static int rock_around(const uint8_t t[MH][MW], int x, int y, int rad)
{
    int n = 0;
    for (int j = y - rad; j <= y + rad; j++)
        for (int i = x - rad; i <= x + rad; i++)
            n += !in_map(i, j) || t[j][i] == T_WALL;
    return n;
}

/* Label the separate open areas 1, 2, 3...; returns how many. */
static int label_regions(Map *m, int size[256])
{
    static int q[MW * MH];
    int n = 0;

    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) m->region[y][x] = 0;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            if (m->t[y][x] == T_WALL || m->region[y][x] || n >= 255) continue;
            int id = ++n, head = 0, tail = 0;
            size[id] = 0;
            m->region[y][x] = (uint8_t)id;
            q[tail++] = y * MW + x;
            while (head < tail) {
                int c = q[head++], cx = c % MW, cy = c / MW;
                size[id]++;
                for (int k = 0; k < 8; k++) {
                    int nx = cx + DX[k], ny = cy + DY[k];
                    if (!passable(m, nx, ny) || m->region[ny][nx]) continue;
                    m->region[ny][nx] = (uint8_t)id;
                    q[tail++] = ny * MW + nx;
                }
            }
        }
    return n;
}

static void gen_caves(Map *m, Rng *r, int stage, int bottom)
{
    static uint8_t next[MH][MW];

    for (int y = 1; y < MH - 1; y++)
        for (int x = 1; x < MW - 1; x++) m->t[y][x] = rng_chance(r, 45) ? T_WALL : T_FLOOR;
    if (stage == 0) return;

    for (int pass = 1; pass <= 4; pass++) {
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                if (x == 0 || y == 0 || x == MW - 1 || y == MH - 1) {
                    next[y][x] = T_WALL;
                    continue;
                }
                int n1 = rock_around(m->t, x, y, 1);
                /* Early passes also put rock in the middle of wide open
                   space, which breaks up big empty halls into pillars. */
                int rock = n1 >= 5 || (pass <= 2 && rock_around(m->t, x, y, 2) <= 2);
                next[y][x] = rock ? T_WALL : T_FLOOR;
            }
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) m->t[y][x] = next[y][x];
        if (stage == pass) return;
    }

    int size[256], n = label_regions(m, size);
    if (stage == 5) return;

    int main_id = 1;
    for (int id = 2; id <= n; id++)
        if (size[id] > size[main_id]) main_id = id;
    /* Specks first: filling one after a tunnel ran through it would cut
       the tunnel. */
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (m->region[y][x] && m->region[y][x] != main_id && size[m->region[y][x]] < 8) {
                m->t[y][x] = T_WALL;
                m->region[y][x] = 0;
            }
    for (int id = 1; id <= n; id++) {
        if (id == main_id || size[id] < 8) continue;
        int sx = -1, sy = -1;
        for (int y = 0; y < MH && sx < 0; y++)
            for (int x = 0; x < MW; x++)
                if (m->region[y][x] == id) { sx = x; sy = y; break; }
        /* Tunnel to the nearest cell of the main cave. */
        int bx = sx, by = sy, bd = 1 << 30;
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                if (m->region[y][x] != main_id) continue;
                int d = (x - sx) * (x - sx) + 4 * (y - sy) * (y - sy);
                if (d < bd) { bd = d; bx = x; by = y; }
            }
        tunnel(m, r, sx, sy, bx, by, T_FLOOR);
    }
    label_regions(m, size);
    if (stage == 6) return;

    place_ladders(m, r, bottom);
}

void gen_level(Map *m, Rng *r, int kind, int stage, int bottom)
{
    if (stage < 0 || stage >= gen_stages(kind)) stage = 99;
    clear_map(m, kind);
    if (kind == GEN_ROOMS) gen_rooms(m, r, stage, bottom);
    else gen_caves(m, r, stage, bottom);
}
