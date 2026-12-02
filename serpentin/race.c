/*
 * race.c - time, laps, the ghost and the rivals.
 *
 * The page calls game_step with however long the last frame took. The
 * simulation does not use that number directly: it adds it to an
 * accumulator and runs whole ticks of exactly 1/120 s. The car behaves
 * the same on a 60 Hz and a 144 Hz screen, and a list of inputs played
 * back tick by tick reproduces a lap to the last bit. What is left in the
 * accumulator (alpha) lets the renderer draw between two ticks.
 *
 * The ghost: while you drive a lap, every tick's input byte is recorded,
 * along with the car's state as the lap began. When the lap is your best,
 * that recording becomes the ghost. Next lap a second car is started from
 * that state and fed those bytes; it drives your best lap again, exactly.
 */
#include "race.h"
#include "sprites.h"
#include "mathx.h"

Game G;
float car_map[2 * (2 + NRIVAL)];

static void say(const char *s)
{
    int i = 0;
    for (; s[i] && i < 47; i++) G.msg[i] = s[i];
    G.msg[i] = 0;
    G.msg_t = 2.5f;
}

static void grid(void)
{
    G.state = ST_COUNT;
    G.count = 3 * HZ_SIM;
    G.lap = 1;
    G.halfway = 0;
    G.timing = 0;
    G.dist = 0;
    if (G.mode == MODE_TRIAL) {
        car_place(&G.p, T.len - 14, 0);
    } else {
        /* eight cars, two by two; the player starts seventh */
        static const float skill[NRIVAL] = { 0.97f, 0.955f, 0.94f, 0.925f, 0.91f, 0.89f, 0.87f };
        int slot = 0;
        for (int pos = 0; pos < NRIVAL + 1; pos++) {
            float s = T.len - 10 - (pos / 2) * 9.0f, x = pos & 1 ? 2.4f : -2.4f;
            if (pos == 6) { car_place(&G.p, s, x); continue; }
            Rival *r = &G.r[slot];
            r->s = r->ps = s;
            r->x = r->px = r->tx = x;
            r->v = r->dxv = r->dist = 0;
            r->start = T.len - s;
            r->skill = skill[slot];
            r->color = 1 + slot % 6;
            r->finished = r->place = 0;
            slot++;
        }
    }
    G.start = T.len - G.p.s;
    G.pp = G.p;
    for (int i = 0; i < MAXSEG; i++) G.trace[i] = -1;
}

void game_init(uint32_t seed, int mode)
{
    if (T.seed != seed || T.n == 0) track_build(seed);
    Ghost keep = G.gh;
    int keep_on = G.gh_show;
    char *z = (char *)&G;
    for (unsigned i = 0; i < sizeof G; i++) z[i] = 0;
    G.mode = mode;
    G.fx = rng_seed(seed ^ 0xF00D);
    G.gh_show = 1;
    if (keep.magic == GHOST_MAGIC && keep.seed == seed) {   /* restarting the same track keeps the ghost */
        G.gh = keep;
        if (mode == MODE_TRIAL) G.best_ticks = keep.ticks;
        G.gh_show = keep_on;
    }
    for (int i = 0; i < MAXSEG; i++) G.trace_best[i] = -1;
    grid();
}

void game_restart(void) { game_init(T.seed, G.mode); }

/* ---- dust and smoke ---------------------------------------------------- */

static void emit(float s, float x, float y, float vs, float vx, float vy, float life, float size, float grow,
                 float fall, uint32_t color)
{
    Part *p = &G.part[G.part_next];
    G.part_next = (G.part_next + 1) % NPART;
    p->s = s; p->x = x; p->y = y;
    p->vs = vs; p->vx = vx; p->vy = vy;
    p->life = p->max = life;
    p->size = size; p->grow = grow; p->fall = fall;
    p->color = color;
}

static float fr(void) { return rng_unit(&G.fx) * 2 - 1; }

static void effects(void)
{
    Car *c = &G.p;
    float back = c->s - 1.7f;
    if (!c->air && c->slip > 0.08f && c->v > 4 && rng_unit(&G.fx) < 0.3f + c->slip)
        for (int w = -1; w <= 1; w += 2)
            emit(back, c->x + w * 0.75f, c->y + 0.15f, c->v * 0.35f, fr() * 0.6f, 0.4f, 1.0f, 0.22f, 0.8f, -0.2f,
                 0xffd8d8d8);
    if (!c->air && c->surface == 2 && c->v > 4 && rng_unit(&G.fx) < c->v / 40)
        emit(back, c->x + fr(), c->y + 0.1f, c->v * 0.5f, fr() * 1.5f, 1.0f, 0.9f, 0.3f, 1.4f, -0.4f, 0xff4a7a9a);
    if (c->landed && c->impact > 2)
        for (int k = 0; k < 14; k++)
            emit(c->s + fr(), c->x + fr() * 1.2f, c->y, c->v * 0.6f, fr() * 3, 0.5f + rng_unit(&G.fx), 0.8f, 0.3f, 2.0f,
                 -0.2f, 0xff7aa0b8);
    if (c->crashed) {
        G.crashes++;
        for (int k = 0; k < 28; k++)
            emit(c->s + 1, c->x + fr(), c->y + 0.5f + rng_unit(&G.fx), c->v * 0.3f + fr() * 3, fr() * 5,
                 2 + 4 * rng_unit(&G.fx), 1.2f, 0.15f, 0.1f, 9.8f, k & 1 ? 0xff2a6a3a : 0xff3a5a7a);
    }
    G.npart = 0;
    for (int i = 0; i < NPART; i++) {
        Part *p = &G.part[i];
        if (p->life <= 0) continue;
        G.npart++;
        p->life -= TICK;
        p->s = track_wrap(p->s + p->vs * TICK);
        p->x += p->vx * TICK;
        p->vy -= p->fall * TICK;
        p->y += p->vy * TICK;
        p->vs *= 0.985f;
        p->size += p->grow * TICK;
        float ry = track_y(p->s);
        if (p->y < ry) { p->y = ry; p->vy = 0; }
    }
}

/* ---- rivals ------------------------------------------------------------- */

static void rivals(void)
{
    for (int i = 0; i < NRIVAL; i++) {
        Rival *r = &G.r[i];
        r->ps = r->s;
        r->px = r->x;
        int seg = track_seg(r->s);
        float tgt = T.s[(seg + 2) % T.n].vprof * r->skill;
        if (r->finished) tgt *= 0.6f;
        float tx = T.s[seg].line, cap = 1e9f;
        /* someone slower just ahead in the same lane: go round, or wait */
        for (int j = -1; j < NRIVAL; j++) {
            if (j == i) continue;
            float os = j < 0 ? G.p.s : G.r[j].s, ox = j < 0 ? G.p.x : G.r[j].x, ov = j < 0 ? G.p.v : G.r[j].v;
            float d = track_delta(r->s, os);
            if (d <= 0 || d > 16 || absf(ox - r->x) > 2.4f || ov > r->v + 0.5f) continue;
            tx = ox + (ox > 0 ? -3.2f : 3.2f);
            if (d < 7) cap = minf(cap, ov);
        }
        tx = clampf(tx, -(HALF_W - 1.2f), HALF_W - 1.2f);
        tgt = minf(tgt, cap);
        if (r->v < tgt) r->v = minf(tgt, r->v + (minf(6.5f, 150 / maxf(r->v, 1)) - DRAG * r->v * r->v) * TICK);
        else r->v = maxf(tgt, r->v - 9 * TICK);
        float dx = clampf(tx - r->x, -2.2f * TICK, 2.2f * TICK);
        r->x += dx;
        r->dxv = dx / TICK;
        r->s = track_wrap(r->s + r->v * TICK);
        r->dist += r->v * TICK;
        if (!r->finished && r->dist - r->start >= LAPS * T.len) r->finished = 1, r->place = ++G.nfinished;
    }
    /* bumping into the player: share the speed, push apart */
    for (int i = 0; i < NRIVAL; i++) {
        Rival *r = &G.r[i];
        float d = track_delta(G.p.s, r->s), dx = r->x - G.p.x;
        if (absf(d) >= 4.0f || absf(dx) >= 1.85f || G.p.air) continue;
        if (d > 0 && G.p.v > r->v) {
            float m = (G.p.v + r->v) * 0.5f;
            G.p.v = m - 1; r->v = m + 1;
        } else if (d < 0 && r->v > G.p.v) {
            float m = (G.p.v + r->v) * 0.5f;
            r->v = m - 1; G.p.v = m + 1;
        }
        float push = (1.85f - absf(dx)) * 0.5f * (dx > 0 ? 1 : -1);
        if (absf(d) < 3) { r->x += push; G.p.x -= push; }
        G.bumps++;
    }
}

/* ---- laps --------------------------------------------------------------- */

static void begin_lap(void)
{
    G.lap_tick0 = G.tick;
    G.halfway = 0;
    G.rec_start = G.p;
    G.rec_n = 0;
    G.rec_ok = 1;
    for (int i = 0; i < T.n; i++) G.trace[i] = -1;
    if (G.gh.n > 0) {
        G.gc = G.gcp = G.gh.start;
        G.gh_tick = 0;
        G.gh_on = 1;
    }
}

static void crossed(void)
{
    if (G.mode == MODE_TRIAL) {
        if (!G.timing) { G.timing = 1; begin_lap(); return; }
        if (!G.halfway) { begin_lap(); return; }   /* a short cut is no lap */
        int t = G.tick - G.lap_tick0;
        G.last_ticks = t;
        if (G.rec_ok && (G.best_ticks == 0 || t < G.best_ticks)) {
            G.best_ticks = t;
            G.gh.magic = GHOST_MAGIC;
            G.gh.seed = T.seed;
            G.gh.n = G.rec_n;
            G.gh.ticks = t;
            G.gh.start = G.rec_start;
            for (int i = 0; i < G.rec_n; i++) G.gh.in[i] = G.rec[i];
            for (int i = 0; i < T.n; i++) G.trace_best[i] = G.trace[i];
            G.new_best++;
            say(G.lap == 1 ? "FIRST LAP: NOW RACE YOUR GHOST" : "NEW BEST LAP");
        }
        G.lap++;
        begin_lap();
        return;
    }
    if (!G.halfway) return;
    G.halfway = 0;
    G.last_ticks = G.tick - G.lap_tick0;
    if (G.best_ticks == 0 || G.last_ticks < G.best_ticks) G.best_ticks = G.last_ticks;
    G.lap_tick0 = G.tick;
    for (int i = 0; i < T.n; i++) G.trace[i] = -1;
    if (++G.lap > LAPS) {
        G.state = ST_DONE;
        G.place = ++G.nfinished;
        G.finish_ticks = G.tick - G.go_tick;
        static const char *pl[8] = { "1ST", "2ND", "3RD", "4TH", "5TH", "6TH", "7TH", "8TH" };
        char m[32] = "FINISHED ";
        int k = 9;
        for (const char *q = pl[G.place - 1]; *q; q++) m[k++] = *q;
        m[k] = 0;
        say(m);
        G.msg_t = 6;
    } else if (G.lap == LAPS) say("FINAL LAP");
}

void game_tick(void)
{
    G.tick++;
    G.pp = G.p;
    G.gcp = G.gc;
    if (G.state == ST_COUNT) {
        if (--G.count <= 0) { G.state = ST_RUN; G.go_tick = G.lap_tick0 = G.tick; say("GO"); G.msg_t = 1; }
        return;
    }
    int in = G.input;
    if (G.state == ST_DONE) in &= IN_LEFT | IN_RIGHT | IN_BRAKE;   /* past the flag: coast */
    if (G.timing && G.rec_ok) {
        if (G.rec_n < MAXREC) G.rec[G.rec_n++] = (uint8_t)in;
        else G.rec_ok = 0;
    }
    /* the ghost first: if the player crosses the line this tick, the
       ghost restarts and takes its first step together with the player's */
    if (G.gh_on) {
        if (G.gh_tick < G.gh.n) car_step(&G.gc, G.gh.in[G.gh_tick++], TICK);
        else G.gh_on = 0;
    }
    float s0 = G.p.s;
    car_step(&G.p, in, TICK);
    G.dist += track_delta(s0, G.p.s);
    float f = G.p.s / T.len;
    if (f > 0.4f && f < 0.6f) G.halfway = 1;
    if (G.p.wrapped == 1) crossed();
    else if (G.p.wrapped == -1) G.halfway = 0;
    G.trace[track_seg(G.p.s)] = G.p.v;
    if (G.mode == MODE_RACE) rivals();
    effects();
}

void game_step(float dt)
{
    G.ticks_frame = 0;
    if (G.msg_t > 0) G.msg_t -= dt;
    if (G.paused) return;
    G.acc += dt > 0.1f ? 0.1f : dt;
    while (G.acc >= TICK) {
        game_tick();
        G.acc -= TICK;
        G.ticks_frame++;
    }
    G.alpha = G.acc / TICK;
}

int game_position(void)
{
    if (G.mode != MODE_RACE) return 0;
    if (G.place) return G.place;
    float me = G.dist - G.start;
    int pos = 1;
    for (int i = 0; i < NRIVAL; i++)
        if (G.r[i].finished || G.r[i].dist - G.r[i].start > me) pos++;
    return pos;
}

int ghost_bytes(void) { return G.gh.n > 0 ? (int)((char *)G.gh.in - (char *)&G.gh) + G.gh.n : 0; }

int ghost_load(int nbytes)
{
    Ghost *g = &G.gh;
    int head = (int)((char *)g->in - (char *)g);
    if (g->magic != GHOST_MAGIC || g->seed != T.seed || g->n <= 0 || g->n > MAXREC || nbytes < head + g->n ||
        g->ticks != g->n) {
        ghost_clear();
        return 0;
    }
    if (G.mode == MODE_TRIAL) G.best_ticks = g->ticks;
    return 1;
}

void ghost_clear(void)
{
    G.gh.magic = 0;
    G.gh.n = 0;
    G.gh_on = 0;
    G.best_ticks = 0;
}

static void to_map(float s, float x, float *out)
{
    int i = track_seg(s);
    const Seg *a = &T.s[i], *b = &T.s[(i + 1) % T.n];
    float t = (s - i * T.sl) / T.sl;
    float h = a->head;
    out[0] = lerpf(a->mx, b->mx, t) + x * cosx(h);
    out[1] = lerpf(a->mz, b->mz, t) - x * sinx(h);
}

void game_map(void)
{
    to_map(G.p.s, G.p.x, car_map);
    if (G.gh_on && G.gh_show) to_map(G.gc.s, G.gc.x, car_map + 2);
    else car_map[2] = car_map[3] = 1e9f;
    for (int i = 0; i < NRIVAL; i++) {
        if (G.mode == MODE_RACE) to_map(G.r[i].s, G.r[i].x, car_map + 4 + 2 * i);
        else car_map[4 + 2 * i] = car_map[5 + 2 * i] = 1e9f;
    }
}
