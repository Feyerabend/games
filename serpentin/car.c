/*
 * car.c - one tick of driving.
 *
 * Longitudinal: engine power over speed (capped by traction), brakes, air
 * drag, rolling resistance, and gravity along the slope.
 *
 * Sideways: the wheel asks for a path of some curvature; that needs a
 * sideways acceleration of v^2 times the curvature. The tyres can give at
 * most `grip`. Ask for more and the car slides: it turns only as much as
 * the grip allows, and the excess scrubs off speed.
 *
 * In the road's frame (Frenet frame):
 *     ds/dt   = v cos(phi) / (1 - kappa x)   the inside of a bend is shorter
 *     dphi/dt = omega - kappa ds/dt          the road turns under the car
 *     dx/dt   = v sin(phi)
 *
 * Vertically: on the ground the car follows the road, which needs a
 * downward acceleration of v^2 times the road's curvature over a crest.
 * Gravity can supply at most g. When the road asks for more, the car
 * leaves it and flies on a parabola until the road comes back up to meet
 * it.
 */
#include "car.h"
#include "track.h"
#include "sprites.h"
#include "mathx.h"

void car_place(Car *c, float s, float x)
{
    Car z = { 0 };
    *c = z;
    c->s = track_wrap(s);
    c->x = x;
    c->y = track_y(c->s);
}

static void obstacles(Car *c, float ry)
{
    int i = track_seg(c->s);
    if (c->s - i * T.sl > 1.3f || c->y - ry > 1.8f) return;
    const Seg *g = &T.s[i];
    for (int side = 0; side < 2; side++) {
        int id = g->spr[side];
        if (!id) continue;
        float at[2], hw;
        int k = 1;
        if (id == SP_GANTRY) { at[0] = -GANTRY_POST; at[1] = GANTRY_POST; hw = 0.45f; k = 2; }
        else { at[0] = g->sx[side]; hw = SP[id].hit; }
        if (hw <= 0) continue;
        for (int q = 0; q < k; q++) {
            float d = c->x - at[q];
            if (absf(d) >= hw + 0.9f) continue;
            c->x = at[q] + (d < 0 ? -(hw + 0.95f) : hw + 0.95f);
            c->impact = c->v;
            c->v *= 0.25f;
            c->phi *= 0.2f;
            c->crashed = 1;
        }
    }
}

void car_step(Car *c, int in, float dt)
{
    c->crashed = c->landed = c->wrapped = 0;
    c->impact = 0;

    /* the wheel turns at a finite rate, faster back to the centre */
    float target = (float)((in & IN_RIGHT ? 1 : 0) - (in & IN_LEFT ? 1 : 0));
    float rate = target == 0 || target * c->steer < 0 ? 6.0f : 3.0f;
    c->steer += clampf(target - c->steer, -rate * dt, rate * dt);

    float ax = absf(c->x);
    c->surface = ax <= HALF_W ? 0 : ax <= HALF_W + RUMBLE ? 1 : 2;
    float grip = c->surface == 0 ? GRIP_ROAD : c->surface == 1 ? GRIP_RUMBLE : GRIP_GRASS;
    float kappa = track_kappa(c->s);

    float v = c->v, a = 0;
    if (!c->air) {
        if (in & IN_GAS) a += minf(A_MAX, POWER / maxf(v, 1));
        if ((in & IN_BRAKE) && v > 0) a -= c->surface == 2 ? BRAKE * 0.5f : BRAKE;
        a -= G_ACC * track_slope(c->s);
        if (c->surface == 2) a -= 1.5f + 0.006f * v * v;
    }
    a -= DRAG * v * v + (v > 0 ? ROLL : 0);

    float want = c->steer * minf(STEER_MAX, STEER_LAT / (v * v + 1));
    float lat = c->air ? 0 : v * v * want;
    c->slip = 0;
    if (absf(lat) > grip) {
        float ex = absf(lat) - grip;
        c->slip = clampf(ex / grip, 0, 1);
        a -= 0.45f * ex;
        lat = lat > 0 ? grip : -grip;
    }
    c->lat = lat;
    float omega = v > 0.1f ? lat / v : 0;

    v += a * dt;
    if (v < 0) v = 0;
    c->v = v;

    float sdot = v * cosx(c->phi) / (1 - kappa * c->x);
    float dphi = omega - kappa * sdot;
    if (!c->air && target == 0) dphi -= c->phi * ASSIST;
    c->phi = clampf(c->phi + dphi * dt, -1.2f, 1.2f);
    c->x += v * sinx(c->phi) * dt;

    float s = c->s + sdot * dt;
    if (s >= T.len) { s -= T.len; c->wrapped = 1; }
    else if (s < 0) { s += T.len; c->wrapped = -1; }
    c->s = s;

    if (absf(c->x) > 24) {   /* a fence well out in the fields */
        c->x = c->x > 0 ? 24 : -24;
        c->phi *= -0.3f;
        c->v *= 0.97f;
    }

    float ry = track_y(s), slope = track_slope(s);
    float bend = sdot * sdot * track_bend(s);
    if (c->air) {
        c->y += c->vy * dt - 0.5f * G_ACC * dt * dt;   /* the parabola, exactly */
        c->vy -= G_ACC * dt;
        if (c->y <= ry && bend < -G_ACC) {
            /* grazing: the road is still falling away faster than we are */
            c->y = ry;
            c->vy = maxf(c->vy, sdot * slope);
        } else if (c->y <= ry) {
            float hit = sdot * slope - c->vy;   /* closing speed with the road */
            if (hit > 5) c->v *= 0.94f;
            c->impact = hit;
            c->y = ry;
            c->vy = sdot * slope;
            c->air = 0;
            c->landed = 1;
        }
    } else if (bend < -G_ACC) {
        /* the road falls away faster than gravity can follow: take off */
        c->air = 1;
        c->vy = sdot * slope;
        c->y = ry;
    } else {
        c->y = ry;
        c->vy = sdot * slope;
    }
    obstacles(c, ry);
}
