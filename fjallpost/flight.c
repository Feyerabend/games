/*
 * flight.c - flying, landing, and falling parcels.
 *
 * The plane is a point mass moving along its path. The wings give a
 * force across the path, n times the weight; banking tilts that force
 * sideways, and its sideways part turns the path:
 *
 *   dv/dt   = thrust - drag - g sin(gamma)
 *   dgam/dt = g (n cos(phi) - cos(gamma)) / v
 *   dpsi/dt = -g n sin(phi) / (v cos(gamma))
 *
 * With the stick left alone the wings give just enough lift to hold the
 * path level, even in a bank; the stick asks for more or less. The most
 * they can give grows with v squared and is the weight at the stall
 * speed. Ask for more than that and the plane stalls: n is capped, the
 * path sags, and the nose drops until speed returns.
 */
#include "flight.h"
#include "terrain.h"
#include "mathx.h"

#define TMAX      4.4f      /* full-throttle thrust per unit mass, m/s^2 */
#define CD        9.0e-4f   /* parasitic drag: grows with v^2 */
#define CI        380.0f    /* induced drag: grows with n^2 / v^2 */
#define N_MAX     3.5f
#define ELEV_RATE 4.0f
#define ELEV_GAIN 1.4f
#define ROLL_RATE 1.4f
#define LEVEL_RATE 0.7f
#define PHI_MAX   1.1f
#define FUEL_S    600.0f    /* seconds at full throttle */
#define ROLL_FR   0.35f     /* rolling resistance on the ground */
#define BRAKE     4.5f
#define PARCEL_K  0.0062f   /* drag on a parcel: falls no faster than 40 m/s */

void wind_at(float agl, float *wx, float *wy)
{
    /* slower near the ground, where it rubs */
    float f = clampf(agl / 80, 0.25f, 1);
    *wx = TR.wind_x * f;
    *wy = TR.wind_y * f;
}

void plane_place(Plane *p, float x, float y, float psi)
{
    float fuel = p->fuel;
    *p = (Plane){ 0 };
    p->x = wrapw(x);
    p->y = wrapw(y);
    p->z = terrain_h(p->x, p->y) + GEAR;
    p->psi = psi;
    p->ground = 1;
    p->n = 1;
    p->fuel = fuel > 0 ? fuel : 1;
    p->agl = GEAR;
}

/* For tests and the menu: flying level at speed v. */
void plane_air(Plane *p, float x, float y, float z, float v, float psi)
{
    *p = (Plane){ 0 };
    p->x = x; p->y = y; p->z = z; p->v = v; p->psi = psi;
    p->n = 1; p->fuel = 1; p->thr = 0.5f;
    p->agl = z - terrain_h(x, y);
}

static void touchdown(Plane *p)
{
    float gz = terrain_h(p->x, p->y);
    p->impact = -p->vz;
    if (terrain_water(p->x, p->y)) p->crashed = CR_WATER;
    else if (absf(p->phi) > 0.3f) p->crashed = CR_WING;
    else if (p->vz < -VZ_LAND) p->crashed = CR_HARD;
    else if (terrain_slope(p->x, p->y) > 0.28f) p->crashed = CR_SLOPE;
    if (p->crashed) { p->z = gz + GEAR * 0.5f; return; }
    p->ground = 1;
    p->z = gz + GEAR;
    p->gam = 0;
    p->phi = 0;
    p->vz = 0;
}

static void air_step(Plane *p, int in, float thrust, float dt)
{
    int rl = (in & IN_RIGHT ? 1 : 0) - (in & IN_LEFT ? 1 : 0);
    if (rl) p->phi += rl * ROLL_RATE * dt;
    else p->phi -= p->phi * LEVEL_RATE * dt;
    p->phi = clampf(p->phi, -PHI_MAX, PHI_MAX);

    float v = p->v, cg = cosx(p->gam), sg = sinx(p->gam), cp = cosx(p->phi), sp = sinx(p->phi);
    float nmax = minf(N_MAX, v * v * (1 / (V_STALL * V_STALL)));
    float hold = cg / maxf(cp, 0.3f);
    float ncmd = hold + p->elev * ELEV_GAIN;
    float n = clampf(ncmd, -0.6f * nmax, nmax);
    p->stall = ncmd > nmax + 0.02f;
    p->n = n;
    p->nmax = nmax;

    float vv = maxf(v, 6);
    float drag = CD * v * v + CI * n * n / maxf(v * v, 36);
    p->v = maxf(0, v + (thrust - drag - G_ACC * sg) * dt);
    p->gam = clampf(p->gam + G_ACC * (n * cp - cg) / vv * dt, -1.45f, 1.45f);
    p->psi = wrap_angle(p->psi - G_ACC * n * sp / (vv * maxf(cg, 0.15f)) * dt);

    cg = cosx(p->gam);
    sg = sinx(p->gam);
    float gz = terrain_h(p->x, p->y);
    p->agl = p->z - gz;
    float wx, wy;
    wind_at(p->agl, &wx, &wy);
    p->lift = terrain_lift(p->x, p->y, p->agl);
    p->vx = p->v * cg * cosx(p->psi) + wx;
    p->vy = p->v * cg * sinx(p->psi) + wy;
    p->vz = p->v * sg + p->lift;
    p->x = wrapw(p->x + p->vx * dt);
    p->y = wrapw(p->y + p->vy * dt);
    p->z += p->vz * dt;
    gz = terrain_h(p->x, p->y);
    p->agl = p->z - gz;
    if (p->agl <= GEAR) touchdown(p);
}

static void ground_step(Plane *p, int in, float thrust, float dt)
{
    int rl = (in & IN_RIGHT ? 1 : 0) - (in & IN_LEFT ? 1 : 0);
    float v = p->v;
    /* the tail wheel steers; less and less as the speed builds */
    float steer = rl * 0.6f * clampf(v / 3, 0, 1) * (v > 15 ? 15 / v : 1);
    p->psi = wrap_angle(p->psi - steer * dt);
    p->phi = 0;
    p->gam = 0;
    p->n = 1;
    p->stall = 0;
    p->nmax = minf(N_MAX, v * v * (1 / (V_STALL * V_STALL)));

    float c = cosx(p->psi), s = sinx(p->psi), gx, gy;
    terrain_grad(p->x, p->y, &gx, &gy);
    float uphill = gx * c + gy * s;
    float brake = (in & IN_THRDN) && p->thr <= 0 ? BRAKE : 0;
    float nv = v + (thrust - CD * v * v - G_ACC * uphill) * dt;
    nv = nv > 0 ? maxf(0, nv - (ROLL_FR + brake) * dt) : 0;
    p->v = nv;

    float oz = p->z;
    p->x = wrapw(p->x + nv * c * dt);
    p->y = wrapw(p->y + nv * s * dt);
    p->vx = nv * c;
    p->vy = nv * s;
    float gz = terrain_h(p->x, p->y);
    p->lift = 0;
    if (gz + GEAR < oz - 0.4f) {          /* the ground fell away: now flying (or falling) */
        p->ground = 0;
        p->vz = 0;
        p->agl = oz - gz;
        return;
    }
    p->vz = (gz + GEAR - oz) / dt;
    p->z = gz + GEAR;
    p->agl = GEAR;
    if (terrain_water(p->x, p->y)) { p->crashed = CR_WATER; return; }
    if (terrain_slope(p->x, p->y) > 0.3f && nv > 2) { p->crashed = CR_GROUND; return; }
    if (p->elev > 0.5f && nv >= V_ROT) {   /* rotate and lift off */
        p->ground = 0;
        p->gam = 0.06f;
        p->z += 0.05f;
    }
}

void plane_step(Plane *p, int in, float dt)
{
    if (p->crashed) return;
    float et = (in & IN_UP) ? 1.0f : (in & IN_DOWN) ? -1.0f : 0.0f;
    p->elev += clampf(et - p->elev, -ELEV_RATE * dt, ELEV_RATE * dt);
    if (in & IN_THRUP) p->thr = minf(1, p->thr + 0.8f * dt);
    if (in & IN_THRDN) p->thr = maxf(0, p->thr - 0.8f * dt);
    float thrust = p->fuel > 0 ? p->thr * TMAX : 0;
    if (p->thr > 0 || !p->ground) p->fuel = maxf(0, p->fuel - (0.12f + 0.88f * p->thr) * dt / FUEL_S);
    if (p->ground) ground_step(p, in, thrust, dt);
    else air_step(p, in, thrust, dt);
}

/* A parcel keeps the plane's velocity and then falls, with air drag that
   grows with the square of its speed through the air. The air moves, so
   the wind carries it sideways. */
int parcel_step(Parcel *q, float dt)
{
    float gz = terrain_h(q->x, q->y), wx, wy;
    wind_at(q->z - gz, &wx, &wy);
    float rx = q->vx - wx, ry = q->vy - wy, rz = q->vz;
    float sp = sqrtx(rx * rx + ry * ry + rz * rz);
    q->vx -= PARCEL_K * sp * rx * dt;
    q->vy -= PARCEL_K * sp * ry * dt;
    q->vz -= (PARCEL_K * sp * rz + G_ACC) * dt;
    q->x = wrapw(q->x + q->vx * dt);
    q->y = wrapw(q->y + q->vy * dt);
    q->z += q->vz * dt;
    q->t += dt;
    gz = terrain_h(q->x, q->y);
    if (q->z <= gz) { q->z = gz; return 1; }
    return 0;
}
