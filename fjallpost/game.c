/*
 * game.c - a fixed timestep, the parcels, crashes, the airstrip, dust.
 */
#include "game.h"
#include "mathx.h"
#include "rng.h"

Game G;

static void say(const char *a, int n, const char *b)
{
    int i = 0;
    while (*a && i < 50) G.msg[i++] = *a++;
    if (n >= 0) {
        char t[12];
        int k = 0;
        do { t[k++] = (char)('0' + n % 10); n /= 10; } while (n && k < 11);
        while (k && i < 50) G.msg[i++] = t[--k];
    }
    while (b && *b && i < 55) G.msg[i++] = *b++;
    G.msg[i] = 0;
    G.msg_t = HZ_SIM * 3;
}

static float frand(void)
{
    uint32_t x = G.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    G.rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void puff(int kind, float x, float y, float z, float vx, float vy, float vz, float life, float size)
{
    if (G.npart >= NPART) return;
    Part *q = &G.part[G.npart++];
    q->kind = kind; q->x = x; q->y = y; q->z = z;
    q->vx = vx; q->vy = vy; q->vz = vz;
    q->life = q->max = life; q->size = size;
}

static void at_base(void)
{
    plane_place(&G.p, TR.rx + 10, TR.ry, 0);
    G.p.fuel = 1;
    G.pp = G.p;
    G.camyaw = G.camyawp = 0;
}

void game_restart(void)
{
    uint32_t best = G.best_ticks;
    int cockpit = G.cockpit, input = G.input, paused = G.paused;
    G = (Game){ 0 };
    G.best_ticks = best;
    G.cockpit = cockpit;
    G.input = G.prev = input;
    G.paused = paused;
    G.rng = TR.seed * 747796405u + 1;
    G.parcels = NPARCEL;
    at_base();
    say("Full throttle, lift off at 90 km/h", -1, 0);
}

void game_init(uint32_t seed)
{
    terrain_build(seed);
    G.best_ticks = 0;
    game_restart();
}

int nearest_hut(float x, float y, float *dist)
{
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < TR.nhut; i++) {
        if (G.done[i]) continue;
        float dx = wrapd(TR.hut[i].x - x), dy = wrapd(TR.hut[i].y - y);
        float d = sqrtx(dx * dx + dy * dy);
        if (d < bd) { bd = d; best = i; }
    }
    if (dist) *dist = bd;
    return best;
}

static void land_parcel(Parcel *q)
{
    float d;
    int h = nearest_hut(q->x, q->y, &d);
    int water = terrain_water(q->x, q->y);
    for (int i = 0; i < 10; i++)
        puff(water ? PK_SPLASH : PK_DUST, q->x, q->y, q->z + 0.5f, (frand() - 0.5f) * 6, (frand() - 0.5f) * 6,
             2 + frand() * 4, 0.8f + frand() * 0.6f, 1.2f);
    if (h >= 0 && d < HIT_R) {
        G.done[h] = 1;
        G.ndone++;
        G.hits++;
        if (G.ndone == TR.nhut) say("All delivered! Now land at home", -1, 0);
        else say("Delivered, ", (int)(d + 0.5f), " m from the door");
    } else if (water) say("Splash. That one is for the fish", -1, 0);
    else if (h >= 0 && d < 400) say("Missed by ", (int)(d + 0.5f), " m");
    else say("A parcel for nobody", -1, 0);
}

/* Drop a parcel in a copy of the world and see where it lands: the same
   steps the real one will take, so the mark is exact (until the plane
   moves). */
static void aim(void)
{
    Parcel q = { G.p.x, G.p.y, G.p.z - 1.2f, G.p.vx, G.p.vy, G.p.vz, 0, 1 };
    int n = 0;
    G.aim_ok = 0;
    if (G.p.ground) return;
    while (n < AIM_MAX) {
        n++;
        if (parcel_step(&q, DT)) { G.aim_ok = 1; break; }
    }
    G.aim_steps = n;
    G.aim_x = q.x; G.aim_y = q.y; G.aim_z = q.z; G.aim_t = q.t;
    G.aim_hut = nearest_hut(q.x, q.y, &G.aim_d);
}

static const char *crash_text(int why)
{
    switch (why) {
    case CR_HARD: return "Too hard. The gear folded";
    case CR_WING: return "A wingtip caught the ground";
    case CR_SLOPE: return "Into the hillside";
    case CR_WATER: return "Into the water";
    case CR_GROUND: return "Rough ground, and over she went";
    }
    return "Crashed";
}

static void effects(void)
{
    for (int i = 0; i < G.npart;) {
        Part *q = &G.part[i];
        q->life -= DT;
        if (q->life <= 0) { G.part[i] = G.part[--G.npart]; continue; }
        float drag = q->kind == PK_FIRE ? 1.5f : 0.8f;
        q->vx -= q->vx * drag * DT;
        q->vy -= q->vy * drag * DT;
        q->vz += (q->kind == PK_SPLASH || q->kind == PK_SNOW ? -6.0f : q->kind == PK_DUST ? -1.0f : 2.2f) * DT;
        q->x = wrapw(q->x + (q->vx + TR.wind_x * 0.3f) * DT);
        q->y = wrapw(q->y + (q->vy + TR.wind_y * 0.3f) * DT);
        q->z += q->vz * DT;
        i++;
    }
    Plane *p = &G.p;
    if (p->ground && p->v > 6 && (G.tick & 3) == 0) {
        float c = cosx(p->psi), s = sinx(p->psi);
        int snow = terrain_h(p->x, p->y) > TR.snow;
        if (!on_runway(p->x, p->y) || snow)
            puff(snow ? PK_SNOW : PK_DUST, p->x - c * 2, p->y - s * 2, p->z - GEAR + 0.3f,
                 (frand() - 0.5f) * 2, (frand() - 0.5f) * 2, 1 + frand(), 1.0f, 1.0f + p->v * 0.03f);
    }
    /* the propeller blows up snow and dust when flying very low */
    if (!p->ground && p->agl < 6 && p->v > 20 && (G.tick & 3) == 0)
        puff(terrain_water(p->x, p->y) ? PK_SPLASH : PK_DUST, p->x, p->y, p->z - p->agl + 0.3f,
             (frand() - 0.5f) * 4, (frand() - 0.5f) * 4, 2, 0.8f, 1.5f);
    if (G.state == ST_CRASH && (G.tick & 1) == 0) {
        int fire = G.crash_t > HZ_SIM * 2;
        puff(fire ? PK_FIRE : PK_SMOKE, p->x + (frand() - 0.5f) * 3, p->y + (frand() - 0.5f) * 3, p->z + 0.5f,
             (frand() - 0.5f) * 3, (frand() - 0.5f) * 3, 3 + frand() * 3, fire ? 0.7f : 2.5f, fire ? 1.6f : 2.5f);
    }
}

void game_tick(void)
{
    G.pp = G.p;
    G.camyawp = G.camyaw;
    int in = G.input;
    Plane *p = &G.p;

    if (G.state == ST_FLY) {
        plane_step(p, in, DT);
        if (!G.timing && p->v > 1) { G.timing = 1; G.t0 = G.tick; }
        if ((in & IN_DROP) && !(G.prev & IN_DROP)) {
            if (p->ground) say("Drop them from the air", -1, 0);
            else if (G.parcels <= 0) say("No parcels left. Land at home", -1, 0);
            else {
                for (int i = 0; i < NFLY; i++)
                    if (!G.fly[i].live) {
                        G.fly[i] = (Parcel){ p->x, p->y, p->z - 1.2f, p->vx, p->vy, p->vz, 0, 1 };
                        G.parcels--;
                        G.drops++;
                        break;
                    }
            }
        }
        if (p->crashed) {
            G.state = ST_CRASH;
            G.crash_t = HZ_SIM * 3;
            G.crash_why = p->crashed;
            G.crashes++;
            say(crash_text(p->crashed), -1, 0);
            for (int i = 0; i < 40; i++)
                puff(i & 1 ? PK_FIRE : PK_SMOKE, p->x, p->y, p->z, (frand() - 0.5f) * 14, (frand() - 0.5f) * 14,
                     frand() * 10, 0.6f + frand(), 2 + frand() * 2);
        } else if (p->ground && p->v < 0.5f && on_runway(p->x, p->y)) {
            if (G.ndone == TR.nhut && TR.nhut > 0) {
                G.state = ST_DONE;
                G.finish_ticks = G.tick - G.t0;
                if (!G.best_ticks || G.finish_ticks < G.best_ticks) { G.best_ticks = G.finish_ticks; G.new_best++; }
                say("Home. Every hut has its post", -1, 0);
            } else if (p->fuel < 0.999f || G.parcels < NPARCEL) {
                p->fuel = 1;
                G.parcels = NPARCEL;
                say("Refuelled and loaded", -1, 0);
            }
        } else if (p->fuel <= 0 && !p->ground && (G.tick % (HZ_SIM * 4)) == 0) {
            say("Out of fuel: glide, and use the rising air", -1, 0);
        }
    } else if (G.state == ST_CRASH) {
        if (--G.crash_t <= 0) {
            G.state = ST_FLY;
            float fuel = p->fuel;
            at_base();
            G.p.fuel = maxf(fuel, 0.35f);
        }
    } else {
        p->v = 0;
    }

    for (int i = 0; i < NFLY; i++)
        if (G.fly[i].live && parcel_step(&G.fly[i], DT)) {
            G.fly[i].live = 0;
            land_parcel(&G.fly[i]);
        }

    /* the chase camera swings round after the heading, not with it */
    G.camyaw = wrap_angle(G.camyaw + wrap_angle(p->psi - G.camyaw) * minf(1, 2.5f * DT));
    if ((G.tick & 1) == 0) aim();
    effects();
    if (G.msg_t > 0) G.msg_t--;
    G.prev = in;
    G.tick++;
}

void game_step(float dt)
{
    G.ticks_frame = 0;
    if (G.paused) return;
    G.acc += dt;
    while (G.acc >= DT && G.ticks_frame < 24) {
        G.acc -= DT;
        game_tick();
        G.ticks_frame++;
    }
    if (G.acc > DT) G.acc = 0;
    G.alpha = G.acc / DT;
}

void game_plane(Plane *o)
{
    float a = G.alpha;
    const Plane *p0 = &G.pp, *p1 = &G.p;
    *o = *p1;
    o->x = wrapw(p0->x + wrapd(p1->x - p0->x) * a);
    o->y = wrapw(p0->y + wrapd(p1->y - p0->y) * a);
    o->z = lerpf(p0->z, p1->z, a);
    o->psi = wrap_angle(p0->psi + wrap_angle(p1->psi - p0->psi) * a);
    o->gam = lerpf(p0->gam, p1->gam, a);
    o->phi = lerpf(p0->phi, p1->phi, a);
}
