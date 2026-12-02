/*
 * player.c - running, jumping and bumping into tiles.
 *
 * Move along x, push out of any solid tile; then along y, the same. One
 * axis at a time means a corner can never be entered diagonally. One-way
 * tiles (clothes lines, awnings) only stop a body moving down whose feet
 * were above them the frame before.
 *
 * The forgiveness that makes a jump feel fair:
 *   coyote time  - a few frames after running off an edge, jump still works
 *   jump buffer  - a jump pressed a few frames before landing still happens
 *   variable height - gravity is light while rising with the button held
 *   corner nudge - a head that clips a ceiling corner by a few pixels slides past
 */
#include "player.h"
#include "level.h"

static inline int iabs(int v) { return v < 0 ? -v : v; }
static inline int floordiv16(int px) { return px >= 0 ? px >> 4 : -((-px + 15) >> 4); }

void body_place(Body *b, int px, int py)
{
    *b = (Body){ 0 };
    b->x = px * SUB;
    b->y = py * SUB;
    b->face = 1;
    b->ground = 1;
}

/* Is any tile under the box at pixel (px, py) solid? */
static int hits_solid(int px, int py)
{
    int c0 = floordiv16(px), c1 = floordiv16(px + PW - 1);
    int r0 = floordiv16(py), r1 = floordiv16(py + PH - 1);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
            if (flags_at(c, r) & F_SOLID) return 1;
    return 0;
}

static int touches_hazard(int px, int py)
{
    /* two pixels of grace on each side: a toe over the glass is fine */
    int c0 = floordiv16(px + 2), c1 = floordiv16(px + PW - 3);
    int r0 = floordiv16(py + 2), r1 = floordiv16(py + PH - 1);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
            if (flags_at(c, r) & F_HAZARD) return 1;
    return 0;
}

static int standing_on(const Body *b)
{
    int px = b->x >> 8, py = (b->y >> 8) + PH;
    if ((py & 15) != 0) return 0;
    int r = py >> 4, c0 = floordiv16(px), c1 = floordiv16(px + PW - 1);
    for (int c = c0; c <= c1; c++) {
        int f = flags_at(c, r);
        if (f & F_SOLID) return 1;
        if ((f & F_ONEWAY) && !b->drop) return 1;
    }
    return 0;
}

int body_step(Body *b, int in)
{
    int ev = 0;
    int dir = ((in & IN_RIGHT) ? 1 : 0) - ((in & IN_LEFT) ? 1 : 0);
    int pressed = (in & IN_JUMP) && !b->held;
    b->held = (in & IN_JUMP) ? 1 : 0;
    if (b->drop) b->drop--;

    /* ---- running ---- */
    b->skid = 0;
    if (dir) {
        b->face = (int8_t)dir;
        if (b->ground && b->vx && (b->vx > 0) != (dir > 0)) {
            b->vx += dir * SKID;              /* turning round on the spot */
            b->skid = 1;
            ev |= EV_SKID;
        } else {
            b->vx += dir * (b->ground ? ACC_GROUND : ACC_AIR);
        }
        if (b->vx > VMAX) b->vx = VMAX;
        if (b->vx < -VMAX) b->vx = -VMAX;
    } else if (b->ground) {
        if (b->vx > 0) b->vx = b->vx > FRICTION ? b->vx - FRICTION : 0;
        else if (b->vx < 0) b->vx = b->vx < -FRICTION ? b->vx + FRICTION : 0;
    }

    /* ---- jumping ---- */
    if (pressed) b->buffer = BUFFER;
    if (b->ground && (in & IN_DOWN) && pressed) {
        /* down + jump on a line or awning: drop through it */
        int px = b->x >> 8, r = ((b->y >> 8) + PH) >> 4, oneway = 1;
        for (int c = floordiv16(px); c <= floordiv16(px + PW - 1); c++)
            if (flags_at(c, r) & F_SOLID) oneway = 0;
        if (oneway) { b->drop = 10; b->ground = 0; b->buffer = 0; }
    }
    if (b->buffer && (b->ground || b->coyote)) {
        b->vy = -(JUMP_V + iabs(b->vx) / 6);  /* a running jump goes a little higher */
        b->ground = 0;
        b->coyote = 0;
        b->buffer = 0;
        b->rising = 1;
        ev |= EV_JUMP;
    }
    if (b->buffer) b->buffer--;

    /* ---- gravity: light while rising with the button held ---- */
    if (!b->ground) {
        if (b->vy >= 0 || !b->held) b->rising = 0;
        b->vy += b->rising ? GRAV_HOLD : GRAV;
        if (b->vy > VFALL) b->vy = VFALL;
    }

    /* ---- move along x ---- */
    int nx = b->x + b->vx;
    int px = nx >> 8, py = b->y >> 8;
    if (hits_solid(px, py)) {
        if (b->vx > 0) px = (floordiv16(px + PW - 1) << 4) - PW;
        else px = (floordiv16(px) + 1) << 4;
        /* keep the subpixels out of the wall too */
        nx = px * SUB + (b->vx > 0 ? SUB - 1 : 0);
        if (hits_solid(nx >> 8, py)) nx = px * SUB;
        b->vx = 0;
    }
    b->x = nx;

    /* ---- move along y ---- */
    int was_bottom = (b->y >> 8) + PH;      /* feet, the frame before */
    int ny = b->y + b->vy;
    px = b->x >> 8;
    py = ny >> 8;
    int landed = 0;
    if (b->vy > 0) {
        int r = floordiv16(py + PH - 1);
        int c0 = floordiv16(px), c1 = floordiv16(px + PW - 1);
        for (int c = c0; c <= c1 && !landed; c++) {
            int f = flags_at(c, r);
            if ((f & F_SOLID) || ((f & F_ONEWAY) && !b->drop && was_bottom <= r * TS)) landed = 1;
        }
        if (landed) {
            ny = ((r << 4) - PH) * SUB;
            if (!b->ground) ev |= EV_LAND;
            b->vy = 0;
        }
    } else if (b->vy < 0 && hits_solid(px, py)) {
        /* the corner nudge: if only an edge of the head is in the ceiling,
           slide sideways out of it rather than stop the jump */
        int nudged = 0;
        for (int k = 1; k <= 4 && !nudged; k++) {
            if (!hits_solid(px + k, py)) { b->x += k * SUB; nudged = 1; }
            else if (!hits_solid(px - k, py)) { b->x -= k * SUB; nudged = 1; }
        }
        if (nudged) ev |= EV_NUDGE;
        else {
            ny = ((floordiv16(py) + 1) << 4) * SUB;
            b->vy = 0;
            b->rising = 0;
            ev |= EV_BONK;
        }
    }
    b->y = ny;

    /* ---- on the ground, or just off it ---- */
    int was_ground = b->ground;
    b->ground = landed || (b->vy == 0 && standing_on(b));
    if (b->ground) b->coyote = COYOTE;
    else if (was_ground && b->vy >= 0) b->coyote = COYOTE;   /* ran off an edge */
    else if (b->coyote) b->coyote--;
    if (b->ground && b->vy > 0) b->vy = 0;
    if (!b->ground && was_ground && !(ev & EV_JUMP)) b->vy = b->vy < 0 ? b->vy : 0;

    if (touches_hazard(b->x >> 8, b->y >> 8)) ev |= EV_HAZARD;
    if ((b->y >> 8) > LH * TS) ev |= EV_FELL;
    return ev;
}
