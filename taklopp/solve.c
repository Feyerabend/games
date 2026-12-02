/*
 * solve.c - a best-first search over what the player can do.
 *
 * A state is the player's whole Body. From each state try six choices of
 * keys (nothing, left, right; each with or without jump) held for MACRO
 * frames, stepping the real body_step(). States that die are dropped.
 * States already seen, to within a couple of pixels and a little speed,
 * are dropped too, which keeps the search finite. The most promising
 * state, the one farthest along the street, is expanded first, so a
 * street with an easy way through is solved after a few thousand states;
 * a street with a dead end costs more, and one with no way through runs
 * out of states and is thrown away.
 */
#include "solve.h"
#include "player.h"
#include "level.h"

Solution SOL;

typedef struct { Body b; int32_t parent; uint8_t keys; int32_t frames; } Node;
static Node nodes[MAXNODE];
static int heap[MAXNODE], nheap;
#define HBITS 19
#define HSIZE (1 << HBITS)
static uint64_t seen[HSIZE];
static uint32_t gen_tag[HSIZE], tag;

static const uint8_t choices[6] = { 0, IN_LEFT, IN_RIGHT, IN_JUMP, IN_LEFT | IN_JUMP, IN_RIGHT | IN_JUMP };

/* Farther right is better; among equals, less time is. */
static inline int64_t prio(int i) { return (int64_t)nodes[i].b.x * 4 - nodes[i].frames * 64; }

static void push(int i)
{
    int k = nheap++;
    heap[k] = i;
    while (k > 0) {
        int p = (k - 1) / 2;
        if (prio(heap[p]) >= prio(heap[k])) break;
        int t = heap[p]; heap[p] = heap[k]; heap[k] = t;
        k = p;
    }
}

static int pop(void)
{
    int top = heap[0];
    heap[0] = heap[--nheap];
    int k = 0;
    for (;;) {
        int l = 2 * k + 1, r = l + 1, m = k;
        if (l < nheap && prio(heap[l]) > prio(heap[m])) m = l;
        if (r < nheap && prio(heap[r]) > prio(heap[m])) m = r;
        if (m == k) break;
        int t = heap[m]; heap[m] = heap[k]; heap[k] = t;
        k = m;
    }
    return top;
}

/* The state, coarsely: 2 px of position, a quarter pixel a frame of
   speed, and the flags that change what can happen next. */
static uint64_t key_of(const Body *b)
{
    uint64_t k = (uint64_t)(uint32_t)(b->x >> 9);
    k = k * 1024 + (uint64_t)((b->y >> 9) + 256);
    k = k * 64 + (uint64_t)((b->vx >> 6) + 32);
    k = k * 64 + (uint64_t)((b->vy >> 7) + 32);
    k = k * 2 + (uint64_t)b->ground;
    k = k * 2 + (uint64_t)b->held;
    k = k * 2 + (uint64_t)(b->coyote > 0);
    k = k * 2 + (uint64_t)b->rising;
    k = k * 2 + (uint64_t)(b->drop > 0);
    return k + 1;
}

static int visit(uint64_t k)
{
    uint32_t h = (uint32_t)((k * 0x9E3779B97F4A7C15ull) >> (64 - HBITS));
    for (;;) {
        if (gen_tag[h] != tag) { gen_tag[h] = tag; seen[h] = k; return 1; }
        if (seen[h] == k) return 0;
        h = (h + 1) & (HSIZE - 1);
    }
}

int solve(void)
{
    tag++;
    nheap = 0;
    int n = 0;
    SOL.found = 0;
    SOL.npath = 0;
    body_place(&nodes[0].b, L.start_x, L.start_y);
    nodes[0].parent = -1;
    nodes[0].keys = 0;
    nodes[0].frames = 0;
    visit(key_of(&nodes[0].b));
    push(0);
    n = 1;
    int goal = -1;
    while (nheap && n < MAXNODE - 6 && goal < 0) {
        int i = pop();
        for (int c = 0; c < 6 && goal < 0; c++) {
            Body b = nodes[i].b;
            int dead = 0;
            for (int f = 0; f < MACRO && !dead; f++) {
                int ev = body_step(&b, choices[c]);
                if (ev & (EV_HAZARD | EV_FELL)) dead = 1;
            }
            if (dead || !visit(key_of(&b))) continue;
            Node *m = &nodes[n];
            m->b = b;
            m->parent = i;
            m->keys = choices[c];
            m->frames = nodes[i].frames + MACRO;
            if ((b.x >> 8) >= L.goal_x && b.ground) goal = n;
            push(n++);
        }
    }
    SOL.nodes = n;
    if (goal < 0) return 0;
    /* walk back from the goal to the start */
    int len = 0;
    for (int i = goal; nodes[i].parent >= 0; i = nodes[i].parent) len++;
    if (len > MAXPATH) return 0;
    SOL.npath = len;
    SOL.frames = len * MACRO;
    for (int i = goal, k = len - 1; nodes[i].parent >= 0; i = nodes[i].parent, k--) {
        SOL.keys[k] = nodes[i].keys;
        SOL.px[k] = (int16_t)((nodes[i].b.x >> 8) + PW / 2);
        SOL.py[k] = (int16_t)((nodes[i].b.y >> 8) + PH / 2);
    }
    SOL.found = 1;
    return 1;
}
