/*
 * game.c - the street in play.
 *
 * The clock is the frame, as on the machines this imitates: 60 ticks a
 * second, whatever the screen does. The page's time fills an accumulator.
 */
#include "game.h"
#include "solve.h"
#include "art.h"

Game G;

static void say(const char *s, int frames)
{
    int i = 0;
    while (s[i] && i < 47) { G.msg[i] = s[i]; i++; }
    G.msg[i] = 0;
    G.msg_t = frames;
}

static int rnd(int n)
{
    uint32_t x = G.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    G.rng = x;
    return (int)(x % (uint32_t)n);
}

static void burst(int x, int y, int n, int col, int speed, int life)
{
    for (int i = 0; i < n && G.np < NPART; i++) {
        Part *q = &G.part[G.np++];
        q->x = x * SUB; q->y = y * SUB;
        q->vx = (rnd(2 * speed + 1) - speed);
        q->vy = -(rnd(speed + 1)) - speed / 3;
        q->life = q->max = life / 2 + rnd(life / 2 + 1);
        q->col = col;
    }
}

static void spawn_enemies(void)
{
    G.ne = 0;
    for (int i = 0; i < L.nthing && G.ne < NENEMY; i++) {
        const Thing *t = &L.th[i];
        if (t->kind != TH_CAT && t->kind != TH_PIGEON) continue;
        Enemy *e = &G.e[G.ne++];
        *e = (Enemy){ 0 };
        e->alive = 1;
        e->x = t->x * SUB;
        e->y = t->y * SUB;
        if (t->kind == TH_CAT) { e->kind = EN_CAT; e->vx = t->a * 150; }
        else { e->kind = EN_PIGEON; e->x0 = t->x; e->range = t->a; e->y0 = t->y; e->phase = t->b; }
    }
}

static void snap_camera(void)
{
    int px = (G.p.x >> 8) + PW / 2, py = (G.p.y >> 8) + PH;
    G.cam_x = (px - SCR_W / 2) * SUB;
    G.cam_y = (py - 120) * SUB;
    G.lead = 0;
    int maxx = (L.w * TS - SCR_W) * SUB, maxy = (LH * TS - SCR_H) * SUB;
    if (G.cam_x < 0) G.cam_x = 0;
    if (G.cam_x > maxx) G.cam_x = maxx;
    if (G.cam_y < 0) G.cam_y = 0;
    if (G.cam_y > maxy) G.cam_y = maxy;
    G.pcam_x = G.cam_x;
    G.pcam_y = G.cam_y;
}

void game_restart(void)
{
    body_place(&G.p, L.start_x, L.start_y);
    G.pp = G.p;
    G.check_x = L.start_x;
    G.check_y = L.start_y;
    G.check_i = -1;
    for (int i = 0; i < MAXTHING; i++) G.got[i] = 0;
    G.buttons = G.deaths = G.stomps = 0;
    G.level_frames = 0;
    G.np = 0;
    G.new_best = 0;
    spawn_enemies();
    snap_camera();
    G.state = ST_INTRO;
    G.timer = 90;
    G.rng = L.seed * 2654435761u + 1;
}

void game_level(int number)
{
    level_make(number);
    G.best = 0;
    G.demo = 0;
    game_restart();
}

void game_demo(int on)
{
    G.demo = on && SOL.found;
    game_restart();
    G.timer = 30;
}

/* ---- the camera ----
   Across: a dead zone round the middle of the screen; inside it the
   runner moves and the street does not. The point it frames runs ahead
   of the runner, the way he faces, so you see where you are going.
   Up and down: it settles on the height you land at, and only chases a
   jump if it would leave the screen. */
static void camera(void)
{
    G.pcam_x = G.cam_x;
    G.pcam_y = G.cam_y;
    int32_t want = G.p.vx > 120 ? 40 * SUB : G.p.vx < -120 ? -40 * SUB : G.lead;
    G.lead += (want - G.lead) / 24;
    int32_t fx = G.p.x + PW / 2 * SUB + G.lead;
    int32_t left = G.cam_x + 140 * SUB, right = G.cam_x + 180 * SUB;
    if (fx > right) G.cam_x += fx - right;
    if (fx < left) G.cam_x -= left - fx;

    int32_t top = G.p.y, feet = G.p.y + PH * SUB;
    if (G.p.ground) G.cam_y += (feet - 120 * SUB - G.cam_y) / 10;
    if (top < G.cam_y + 28 * SUB) G.cam_y = top - 28 * SUB;
    if (feet > G.cam_y + 168 * SUB) G.cam_y = feet - 168 * SUB;

    int32_t maxx = (L.w * TS - SCR_W) * SUB, maxy = (LH * TS - SCR_H) * SUB;
    if (G.cam_x < 0) G.cam_x = 0;
    if (G.cam_x > maxx) G.cam_x = maxx;
    if (G.cam_y < 0) G.cam_y = 0;
    if (G.cam_y > maxy) G.cam_y = maxy;
}

static void die(const char *why)
{
    if (G.state != ST_PLAY) return;
    G.state = ST_DEAD;
    G.timer = 70;
    G.deaths++;
    G.sfx |= SFX_DIE;
    burst((G.p.x >> 8) + PW / 2, (G.p.y >> 8) + PH / 2, 24, P_SUIT_LT, 500, 50);
    say(why, 90);
}

static int overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void enemies(void)
{
    int px = G.p.x >> 8, py = G.p.y >> 8;
    int was_feet = (G.pp.y >> 8) + PH;
    for (int i = 0; i < G.ne; i++) {
        Enemy *e = &G.e[i];
        if (!e->alive) {
            if (e->squash) { e->squash--; e->y += 3 * SUB; }
            continue;
        }
        int ex, ey, ew, eh;
        if (e->kind == EN_CAT) {
            /* walk; turn at a wall or where the roof ends */
            int32_t nx = e->x + e->vx;
            int dir = e->vx > 0 ? 1 : -1;
            int ahead = ((nx >> 8) + dir * 8) >> 4, below = (e->y >> 8) >> 4, at = ((e->y >> 8) - 4) >> 4;
            if ((flags_at(ahead, at) & F_SOLID) || !(flags_at(ahead, below) & F_SOLID) || (flags_at(ahead, below) & F_HAZARD))
                e->vx = -e->vx;
            else e->x = nx;
            ex = (e->x >> 8) - 7; ey = (e->y >> 8) - 10; ew = 14; eh = 10;
        } else {
            /* back and forth over the alley, bobbing */
            int t = (int)(G.level_frames + (uint32_t)e->phase * 4);
            int per = 2 * e->range + 2, k = t % per;
            int off = k <= e->range ? k : per - k;
            e->vx = k <= e->range ? 1 : -1;
            int bob = (t / 6) % 8;
            bob = bob < 4 ? bob : 8 - bob;
            e->x = (e->x0 - e->range / 2 + off) * SUB;
            e->y = (e->y0 + bob) * SUB;
            ex = (e->x >> 8) - 6; ey = (e->y >> 8) - 4; ew = 12; eh = 8;
        }
        if (G.demo || G.state != ST_PLAY) continue;
        if (!overlap(px, py, PW, PH, ex, ey, ew, eh)) continue;
        /* from above, falling: a stomp. Otherwise: a fall from the roof. */
        if (G.p.vy > 0 && was_feet <= ey + 6) {
            e->alive = 0;
            e->squash = 30;
            G.stomps++;
            G.p.vy = G.p.held ? -BOUNCE_V : -800;
            G.p.rising = G.p.held;
            G.sfx |= SFX_STOMP;
            burst(ex + ew / 2, ey, 10, e->kind == EN_CAT ? P_CAT : P_PIGEON_LT, 300, 30);
        } else {
            die(e->kind == EN_CAT ? "The cat was not amused" : "Flapped off the roof");
        }
    }
}

static void things(void)
{
    int px = G.p.x >> 8, py = G.p.y >> 8;
    for (int i = 0; i < L.nthing; i++) {
        const Thing *t = &L.th[i];
        if (G.got[i]) continue;
        switch (t->kind) {
        case TH_BUTTON:
            if (overlap(px, py, PW, PH, t->x - 5, t->y - 5, 10, 10)) {
                G.got[i] = 1;
                G.buttons++;
                G.sfx |= SFX_BUTTON;
                burst(t->x, t->y, 6, P_BRASS_LT, 250, 20);
            }
            break;
        case TH_CHECK:
            if (overlap(px, py, PW, PH, t->x - 4, t->y - 24, 12, 24)) {
                G.got[i] = 1;
                G.check_i = i;
                G.check_x = t->x - PW / 2;
                G.check_y = t->y - PH;
                G.sfx |= SFX_CHECK;
                say("Checkpoint", 60);
            }
            break;
        case TH_GOAL:
            if (px >= L.goal_x && G.p.ground && G.state == ST_PLAY) {
                G.state = ST_CLEAR;
                G.timer = 240;
                G.sfx |= SFX_CLEAR;
                if (!G.demo && (!G.best || G.level_frames < G.best)) { G.best = G.level_frames; G.new_best++; }
                say(G.demo ? "The way the search found" : "The bell rings. Street done!", 200);
            }
            break;
        }
    }
}

static void particles(void)
{
    for (int i = 0; i < G.np;) {
        Part *q = &G.part[i];
        if (--q->life <= 0) { G.part[i] = G.part[--G.np]; continue; }
        q->vy += 24;
        q->x += q->vx;
        q->y += q->vy;
        i++;
    }
}

static void animate(int ev)
{
    int f;
    if (!G.p.ground) f = G.p.vy < 0 ? F_JUMP : F_FALL;
    else if (G.p.skid) f = F_SKID;
    else if (G.p.vx == 0) f = F_IDLE;
    else {
        int spd = G.p.vx < 0 ? -G.p.vx : G.p.vx;
        G.anim_t += spd;
        f = F_RUN1 + (G.anim_t / 1800) % 4;
    }
    G.anim = f;
    int fx = (G.p.x >> 8) + PW / 2, fy = (G.p.y >> 8) + PH;
    if (ev & EV_LAND) { burst(fx, fy, 6, P_MORTAR, 200, 14); G.sfx |= SFX_LAND; }
    if ((ev & EV_SKID) && (G.frame & 3) == 0) { burst(fx - G.p.face * 4, fy, 1, P_MORTAR, 120, 10); G.sfx |= SFX_SKID; }
    if (ev & EV_JUMP) G.sfx |= SFX_JUMP;
    if (ev & EV_BONK) G.sfx |= SFX_BONK;
}

void game_tick(void)
{
    G.pp = G.p;
    G.frame++;
    int in = G.input;
    if (G.demo) {
        uint32_t k = G.level_frames / MACRO;
        in = k < (uint32_t)SOL.npath ? SOL.keys[k] : 0;
    }
    switch (G.state) {
    case ST_INTRO:
        if (--G.timer <= 0) G.state = ST_PLAY;
        break;
    case ST_PLAY: {
        int ev = body_step(&G.p, in);
        G.level_frames++;
        animate(ev);
        if (ev & EV_HAZARD) die("Through the skylight!");
        else if (ev & EV_FELL) die("Down the alley");
        if (G.state == ST_PLAY) things();
        break;
    }
    case ST_DEAD:
        if (--G.timer <= 0) {
            body_place(&G.p, G.check_x, G.check_y);
            G.pp = G.p;
            snap_camera();
            G.state = ST_PLAY;
        }
        break;
    case ST_CLEAR:
        if (G.p.vx) body_step(&G.p, 0);
        G.anim = F_IDLE;
        if (--G.timer <= 0) {
            int demo = G.demo;
            game_level(L.number + (demo ? 0 : 1));
        }
        break;
    }
    enemies();
    particles();
    camera();
    if (G.msg_t > 0) G.msg_t--;
    G.prev_input = in;
}

void game_step(float dt)
{
    G.ticks_frame = 0;
    if (G.paused) {
        if (G.step_once) { G.step_once = 0; game_tick(); G.ticks_frame = 1; G.alpha = 1; }
        return;
    }
    G.acc += dt;
    while (G.acc >= 1.0f / HZ && G.ticks_frame < 8) {
        G.acc -= 1.0f / HZ;
        game_tick();
        G.ticks_frame++;
    }
    if (G.acc > 1.0f / HZ) G.acc = 0;
    G.alpha = G.acc * HZ;
}
