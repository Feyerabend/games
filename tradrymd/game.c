/*
 * game.c - the simulation.
 *
 * Every random choice draws from one generator seeded by the sector
 * number, and the step is fixed, so a seed and a sequence of inputs
 * always replay the same game.
 */
#include "game.h"

Game g;
float g_radar[MAXRADAR * 4];
int g_nradar;

static const float ROCK_R[4] = { 0.0f, 20.0f, 38.0f, 66.0f };
static const int ROCK_SCORE[4] = { 0, 100, 50, 20 };

#define LASER_RANGE 1000.0f
#define DUST_HALF 300.0f
#define MAX_SPEED 300.0f
#define START_ROCKS 10

static float rnd(float lo, float hi) { return rng_range(&g.rng, lo, hi); }

static V3 rand_dir(void)
{
    for (;;) {
        V3 d = v3(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1));
        float q = vdot(d, d);
        if (q > 0.01f && q <= 1.0f) return vscale(d, 1.0f / fsqrt(q));
    }
}

static void rand_axes(Axes *a)
{
    a->nose = rand_dir();
    do a->side = vcross(a->nose, rand_dir()); while (vlen(a->side) < 0.1f);
    axes_tidy(a);
}

static void clear_game(void)
{
    uint8_t *p = (uint8_t *)&g;
    for (unsigned i = 0; i < sizeof g; i++) p[i] = 0;
}

int game_count(int type)
{
    int n = 0;
    for (int i = 0; i < MAXOBJ; i++) n += g.obj[i].type == type;
    return n;
}

static int free_obj(void)
{
    for (int i = 0; i < MAXOBJ; i++)
        if (g.obj[i].type == OB_NONE) return i;
    return -1;
}

static const Model *model_of(int i)
{
    return g.obj[i].type == OB_ROCK ? &g.rock_model[i] : &g.drone_model;
}

static int colour_of(const Obj *o)
{
    return o->type == OB_ROCK ? COL_ROCK : COL_DRONE0 + o->row;
}

static int spawn_rock(int size, V3 pos, V3 vel)
{
    int i = free_obj();
    if (i < 0) return -1;
    Obj *o = &g.obj[i];
    o->type = OB_ROCK;
    o->size = size;
    o->row = o->col = 0;
    o->pos = wrapp(pos);
    o->vel = vel;
    rand_axes(&o->ax);
    o->spin_p = rnd(-0.7f, 0.7f);
    o->spin_y = rnd(-0.7f, 0.7f);
    o->spin_r = rnd(-0.7f, 0.7f);
    model_rock(&g.rock_model[i], &g.rng, size == 3, ROCK_R[size], size == 3 ? 0.2f : 0.3f);
    o->radius = g.rock_model[i].radius;
    return i;
}

/* A random place at least mind from the player (across the seam). */
static V3 far_point(float mind)
{
    for (int t = 0; t < 64; t++) {
        V3 p = v3(rnd(0, WORLD), rnd(0, WORLD), rnd(0, WORLD));
        if (vlen(wrapd(vsub(p, g.pos))) > mind) return p;
    }
    return wrapp(vadd(g.pos, v3(HALF, HALF, HALF)));
}

/* Turn an object's edges into flying debris. */
static void shatter(int i)
{
    const Obj *o = &g.obj[i];
    const Model *m = model_of(i);
    int step = m->ne > 40 ? m->ne / 40 + 1 : 1, col = colour_of(o);

    for (int e = 0; e < m->ne; e += step) {
        V3 va = m->v[m->edge[e][0]], vb = m->v[m->edge[e][1]];
        V3 a = vmadd(vmadd(vscale(o->ax.side, va.x), o->ax.roof, va.y), o->ax.nose, va.z);
        V3 b = vmadd(vmadd(vscale(o->ax.side, vb.x), o->ax.roof, vb.y), o->ax.nose, vb.z);
        V3 mid = vscale(vadd(a, b), 0.5f);
        Bit *t = &g.bit[g.bit_next];
        g.bit_next = (g.bit_next + 1) % MAXBITS;
        t->mid = wrapp(vadd(o->pos, mid));
        t->half = vscale(vsub(b, a), 0.5f);
        t->vel = vmadd(vmadd(o->vel, vnorm(mid), rnd(25, 110)), rand_dir(), 15);
        t->life = t->life0 = rnd(0.7f, 1.6f);
        t->col = col;
    }
}

static void damage(float d)
{
    if (g.state != ST_PLAY) return;
    g.shield -= d;
    g.flash = 0.3f;
    if (g.shield <= 0) {
        g.shield = 0;
        g.state = ST_OVER;
    }
}

/* Destroy object i; rocks split in two until they are small. */
static void kill(int i, int award)
{
    Obj *o = &g.obj[i];

    shatter(i);
    if (o->type == OB_DRONE) {
        if (award) g.score += 150 - 40 * o->row;
        g.form.alive--;
        o->type = OB_NONE;
        return;
    }
    if (award) g.score += ROCK_SCORE[o->size];
    int size = o->size - 1;
    V3 pos = o->pos, vel = o->vel;
    o->type = OB_NONE;
    if (size < 1) return;
    /* The halves fly apart across the line of sight, so the split shows. */
    V3 k = vnorm(vcross(g.ax.nose, rand_dir()));
    for (int s = -1; s <= 1; s += 2)
        spawn_rock(size, vmadd(pos, k, s * ROCK_R[size] * 0.8f),
                   vmadd(vel, k, s * rnd(30, 70)));
}

/* The laser is a ray: the nearest bounding sphere it passes through is hit. */
static void fire(void)
{
    int best = -1;
    float bt = LASER_RANGE;

    g.cool = 0.16f;
    g.beam = 0.07f;
    for (int i = 0; i < MAXOBJ; i++) {
        const Obj *o = &g.obj[i];
        if (o->type == OB_NONE) continue;
        V3 d = wrapd(vsub(o->pos, g.pos));
        float t = vdot(d, g.ax.nose);
        if (t < 0 || t > bt) continue;
        float r = o->radius * (o->type == OB_ROCK ? 0.85f : 1.0f);
        if (vdot(d, d) - t * t < r * r) { best = i; bt = t; }
    }
    g.beam_len = bt;
    if (best >= 0) kill(best, 1);
}

static V3 slot_pos(const Formation *f, int row, int col)
{
    V3 p = vmadd(f->origin, f->lat, f->offset + ((float)col - (FORM_COLS - 1) * 0.5f) * 75.0f);
    return wrapp(vmadd(p, f->up, ((FORM_ROWS - 1) * 0.5f - (float)row) * 65.0f));
}

static void spawn_wave(void)
{
    Formation *f = &g.form;

    f->origin = wrapp(vmadd(g.pos, g.ax.nose, 850));
    f->fwd = vscale(g.ax.nose, -1);
    f->lat = g.ax.side;
    f->up = g.ax.roof;
    f->offset = 0;
    f->dir = 1;
    f->total = 0;
    for (int r = 0; r < FORM_ROWS; r++)
        for (int c = 0; c < FORM_COLS; c++) {
            int i = free_obj();
            if (i < 0) continue;
            Obj *o = &g.obj[i];
            o->type = OB_DRONE;
            o->size = 1;
            o->row = r;
            o->col = c;
            o->vel = v3(0, 0, 0);
            o->pos = slot_pos(f, r, c);
            o->ax.nose = f->fwd;
            o->ax.side = f->lat;
            o->ax.roof = f->up;
            o->radius = g.drone_model.radius;
            f->total++;
        }
    f->alive = f->total;
    f->active = 1;
    g.fire_timer = 2.0f;
    g.msg_timer = 2.0f;
}

static void step_formation(float dt)
{
    Formation *f = &g.form;

    if (!f->active) return;
    if (f->alive <= 0) {
        f->active = 0;
        g.wave++;
        g.wave_timer = 2.5f;
        return;
    }
    /* Fewer drones, faster march. */
    float lost = 1.0f - (float)f->alive / (float)f->total;
    f->offset += f->dir * (28.0f + 10.0f * (float)g.wave) * (1.0f + 2.5f * lost) * dt;
    if (f->offset * f->dir > 190.0f) {
        f->offset = 190.0f * f->dir;
        f->dir = -f->dir;
        /* Turn the grid to face the player, wherever they went, and step. */
        V3 to = wrapd(vsub(g.pos, f->origin));
        float dist = vlen(to);
        if (dist > 1.0f) {
            f->fwd = vscale(to, 1.0f / dist);
            V3 lat = vcross(f->up, f->fwd);
            if (vlen(lat) < 0.1f) lat = vcross(g.ax.roof, f->fwd);
            f->lat = vnorm(lat);
            f->up = vcross(f->fwd, f->lat);
        }
        /* Longer strides when far away, so running does not shake them. */
        f->origin = wrapp(vmadd(f->origin, f->fwd, 70.0f + 0.25f * dist));
    }

    for (int i = 0; i < MAXOBJ; i++) {
        Obj *o = &g.obj[i];
        if (o->type != OB_DRONE) continue;
        o->pos = slot_pos(f, o->row, o->col);
        V3 to = wrapd(vsub(g.pos, o->pos));
        float dist = vlen(to);
        if (g.state == ST_PLAY && dist < 55.0f) { /* rammed */
            damage(25);
            kill(i, 0);
            continue;
        }
        o->ax.nose = vscale(to, 1.0f / dist);
        o->ax.side = vnorm(vcross(f->up, o->ax.nose));
        o->ax.roof = vcross(o->ax.nose, o->ax.side);
    }

    if (g.state != ST_PLAY || f->alive <= 0) return;
    g.fire_timer -= dt;
    if (g.fire_timer > 0) return;
    float gap = 1.5f - 0.1f * (float)g.wave;
    g.fire_timer = (gap < 0.3f ? 0.3f : gap) * rnd(0.6f, 1.3f);
    int k = (int)(rng_next(&g.rng) % (uint32_t)f->alive);
    for (int i = 0; i < MAXOBJ; i++) {
        const Obj *o = &g.obj[i];
        if (o->type != OB_DRONE || k-- > 0) continue;
        /* Aim where the player will be: distance over bolt speed gives the
           flight time; move the target that far along the player's path.
           The lead is cut short at random, so a steady course is not death. */
        float speed = 230.0f + 14.0f * (float)g.wave;
        V3 to = wrapd(vsub(g.pos, o->pos));
        V3 aim = vmadd(to, g.ax.nose, g.speed * vlen(to) / speed * rnd(0.4f, 1.0f));
        for (int b = 0; b < MAXBOLTS; b++) {
            if (g.bolt[b].life > 0) continue;
            g.bolt[b].pos = o->pos;
            g.bolt[b].vel = vscale(vnorm(aim), speed);
            g.bolt[b].life = 5.0f;
            break;
        }
        break;
    }
}

static float approach(float v, float target, float k) { return v + (target - v) * k; }

static void step_player(float dt)
{
    int in = g.input;
    float k = clampf(dt * 6.0f, 0.0f, 1.0f);

    if (g.state == ST_PLAY) {
        g.rate_p = approach(g.rate_p, 1.5f * (float)(!!(in & IN_UP) - !!(in & IN_DOWN)), k);
        g.rate_y = approach(g.rate_y, 1.5f * (float)(!!(in & IN_RIGHT) - !!(in & IN_LEFT)), k);
        g.rate_r = approach(g.rate_r, 2.2f * (float)(!!(in & IN_ROLL_R) - !!(in & IN_ROLL_L)), k);
        if (in & IN_FAST) g.speed += 180.0f * dt;
        if (in & IN_SLOW) g.speed -= 180.0f * dt;
        g.speed = clampf(g.speed, 0.0f, MAX_SPEED);
    } else if (g.state == ST_TITLE) { /* attract mode: drift and turn */
        g.rate_p = 0.03f;
        g.rate_y = 0.12f;
        g.rate_r = 0.0f;
        g.speed = 50.0f;
    } else {
        g.rate_p = approach(g.rate_p, 0, k);
        g.rate_y = approach(g.rate_y, 0.05f, k);
        g.rate_r = approach(g.rate_r, 0.3f, k);
        g.speed = approach(g.speed, 0, k * 0.2f);
    }

    axes_turn(&g.ax, g.rate_p * dt, g.rate_y * dt, g.rate_r * dt);
    g.axis_err = axes_error(&g.ax);
    /* With tidying off the error is left to grow, up to a point. */
    if (!(g.debug & DBG_NOTIDY) || g.axis_err > 1.5f) axes_tidy(&g.ax);

    V3 move = vscale(g.ax.nose, g.speed * dt);
    g.pos = wrapp(vadd(g.pos, move));
    for (int i = 0; i < MAXDUST; i++) {
        V3 d = vsub(g.dust[i], move);
        d.x = d.x > DUST_HALF ? d.x - 2 * DUST_HALF : d.x < -DUST_HALF ? d.x + 2 * DUST_HALF : d.x;
        d.y = d.y > DUST_HALF ? d.y - 2 * DUST_HALF : d.y < -DUST_HALF ? d.y + 2 * DUST_HALF : d.y;
        d.z = d.z > DUST_HALF ? d.z - 2 * DUST_HALF : d.z < -DUST_HALF ? d.z + 2 * DUST_HALF : d.z;
        g.dust[i] = d;
    }

    g.cool -= dt;
    g.beam -= dt;
    if (g.state == ST_PLAY) {
        if ((in & IN_FIRE) && g.cool <= 0) fire();
        g.shield = clampf(g.shield + 3.0f * dt, 0.0f, 100.0f);
    }
}

static void step_rocks(float dt)
{
    for (int i = 0; i < MAXOBJ; i++) {
        Obj *o = &g.obj[i];
        if (o->type != OB_ROCK) continue;
        o->pos = wrapp(vmadd(o->pos, o->vel, dt));
        axes_turn(&o->ax, o->spin_p * dt, o->spin_y * dt, o->spin_r * dt);
        axes_tidy(&o->ax);
        if (g.state == ST_PLAY && vlen(wrapd(vsub(o->pos, g.pos))) < o->radius * 0.8f + 8.0f) {
            damage(8.0f + 8.0f * (float)o->size);
            kill(i, 0);
        }
    }
    /* Keep the field from emptying: new rocks arrive out of sight. */
    if (game_count(OB_ROCK) < 5)
        spawn_rock(3, far_point(FAR + 70.0f), vscale(rand_dir(), rnd(5, 25)));
}

static void step_bits(float dt)
{
    for (int i = 0; i < MAXBITS; i++) {
        Bit *t = &g.bit[i];
        if (t->life <= 0) continue;
        t->mid = wrapp(vmadd(t->mid, t->vel, dt));
        t->life -= dt;
    }
    for (int i = 0; i < MAXBOLTS; i++) {
        Bolt *b = &g.bolt[i];
        if (b->life <= 0) continue;
        b->pos = wrapp(vmadd(b->pos, b->vel, dt));
        b->life -= dt;
        if (g.state == ST_PLAY && vlen(wrapd(vsub(b->pos, g.pos))) < 16.0f) {
            damage(12);
            b->life = 0;
        }
    }
}

void game_init(uint32_t seed)
{
    clear_game();
    g.seed = seed;
    g.rng = rng_seed(seed);
    g.state = ST_TITLE;
    g.pos = v3(HALF, HALF, HALF);
    axes_identity(&g.ax);
    g.shield = 100.0f;
    g.wave = 1;
    model_drone(&g.drone_model);
    /* A few rocks ahead so there is something to see, the rest anywhere. */
    for (int i = 0; i < START_ROCKS; i++) {
        V3 p = i < 4 ? vmadd(vmadd(vmadd(g.pos, g.ax.nose, rnd(350, 800)), g.ax.side, rnd(-260, 260)),
                             g.ax.roof, rnd(-160, 160))
                     : far_point(350.0f);
        spawn_rock(3, p, vscale(rand_dir(), rnd(5, 25)));
    }
    for (int i = 0; i < MAXDUST; i++)
        g.dust[i] = v3(rnd(-DUST_HALF, DUST_HALF), rnd(-DUST_HALF, DUST_HALF), rnd(-DUST_HALF, DUST_HALF));
}

void game_start(void)
{
    int debug = g.debug;
    game_init(g.seed);
    g.debug = debug;
    g.state = ST_PLAY;
    g.speed = 60.0f;
    g.wave_timer = 1.5f;
}

void game_step(float dt)
{
    g.time += dt;
    g.flash -= dt;
    g.msg_timer -= dt;
    step_player(dt);
    step_rocks(dt);
    step_formation(dt);
    step_bits(dt);
    if (g.state == ST_PLAY && !g.form.active) {
        g.wave_timer -= dt;
        if (g.wave_timer <= 0) spawn_wave();
    }
}

static void radar_add(const Camera *c, V3 pos, int col)
{
    if (g_nradar >= MAXRADAR) return;
    V3 p = view_point(c, pos);
    if (vlen(p) > FAR) return;
    float *r = &g_radar[g_nradar++ * 4];
    r[0] = p.x / FAR;
    r[1] = p.y / FAR;
    r[2] = p.z / FAR;
    r[3] = (float)col;
}

void game_render(float w, float h)
{
    Camera c;
    c.pos = g.pos;
    c.ax = g.ax;
    c.w = w;
    c.h = h;
    c.focal = h * 0.9f;
    view_begin();
    g_nradar = 0;

    /* Dust: a streak from where each mote is to where it was, so the
       length shows speed. It lives in the camera's own box. */
    for (int i = 0; i < MAXDUST; i++) {
        V3 p = view_dir(&c, g.dust[i]);
        float a = 0.7f * (1.0f - vlen(p) / (DUST_HALF * 1.7f));
        V3 tail = v3(p.x, p.y, p.z + (g.speed * 0.05f > 0.6f ? g.speed * 0.05f : 0.6f));
        view_segment(&c, p, tail, COL_DUST, a);
    }

    for (int i = 0; i < MAXOBJ; i++) {
        const Obj *o = &g.obj[i];
        if (o->type == OB_NONE) continue;
        view_object(&c, model_of(i), o->pos, &o->ax, colour_of(o), g.debug);
        radar_add(&c, o->pos, colour_of(o));
    }

    for (int i = 0; i < MAXBITS; i++) {
        const Bit *t = &g.bit[i];
        if (t->life <= 0) continue;
        float f = t->life / t->life0;
        V3 m = view_point(&c, t->mid), hh = view_dir(&c, vscale(t->half, 0.4f + 0.6f * f));
        view_segment(&c, vsub(m, hh), vadd(m, hh), t->col, f);
    }

    for (int i = 0; i < MAXBOLTS; i++) {
        const Bolt *b = &g.bolt[i];
        if (b->life <= 0) continue;
        V3 p = view_point(&c, b->pos);
        float a = clampf((FAR - vlen(p)) / (FAR * 0.3f), 0.0f, 1.0f);
        view_segment(&c, p, vsub(p, view_dir(&c, vscale(vnorm(b->vel), 18.0f))), COL_BOLT, a);
        radar_add(&c, b->pos, COL_BOLT);
    }

    /* The beam runs along the nose, so it ends at the centre of the view. */
    if (g.beam > 0) {
        view_line2d(w * 0.28f, h, w * 0.5f, h * 0.5f, COL_LASER, 1.0f);
        view_line2d(w * 0.72f, h, w * 0.5f, h * 0.5f, COL_LASER, 1.0f);
    }
}
