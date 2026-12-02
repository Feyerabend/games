/*
 * game.c - Snöborg. Two forts of snow, a player behind each, snowballs.
 *
 * Everything on the screen is bits in the picture memory, and the game
 * reads them back: a snowball has hit something when the bits it is about
 * to draw over are already set; a flake has landed when the bit below it is
 * set; a wall is wherever there is snow. Nothing else keeps the terrain.
 *
 * Two interrupt handlers do the work. The one at the middle of the screen
 * redraws what is in the top half, which the beam has just finished; the
 * one at the bottom runs the rules and redraws the bottom half. Each part
 * of the screen is changed while the beam is elsewhere.
 */
#include "game.h"

Game G;

/* ---- images ---- */

static const char *PLAYER_ART[NIMG][16] = {
    {   "......####......",
        ".....######.....",
        ".....######.....",
        "......#.##......",
        "......####......",
        ".......##.......",
        ".....######.....",
        "....########....",
        "....#.####.#....",
        "....#.####.#....",
        "......####......",
        "......####......",
        "......#..#......",
        "......#..#......",
        ".....##..##.....",
        ".....##..##....." },
    {   "..#...####......",
        "..#..######.....",
        "..#..######.....",
        "..#...#.##......",
        "...#..####......",
        "...#...##.......",
        "....#######.....",
        ".....#######....",
        "......####.#....",
        "......####.#....",
        "......####......",
        "......####......",
        "......#..#......",
        ".....#....#.....",
        "....##....##....",
        "....##....##...." },
    {   "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "......####......",
        ".....######.....",
        "......#.##......",
        "....########....",
        "....########....",
        "....#.####.#....",
        ".....##..##.....",
        ".....##..##....." },
    {   "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        "..###...........",
        "..###.######....",
        "...#.########...",
        "......#######...",
        ".....##....##...",
        "....##......##..",
        "....##......##.." },
};

static const char *DISC_ART[9] = {
    "...####.........",
    ".########.......",
    ".########.......",
    "##########......",
    "##########......",
    "##########......",
    ".########.......",
    ".########.......",
    "...####.........",
};

static const uint8_t BALL[4] = { 0x60, 0xF0, 0xF0, 0x60 };
static const uint8_t COLUMN[12] = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 };

static const char FONT_CH[] = "0123456789YOUCPRNDW<>o";
static const char *FONT_ART[] = {
    ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###.",
    "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###.",
    ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####",
    "#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###.",
    "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#.",
    "#####", "#....", "####.", "....#", "....#", "#...#", ".###.",
    "..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###.",
    "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#...",
    ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###.",
    ".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##..",
    "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#..",
    ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.",
    "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.",
    ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###.",
    "####.", "#...#", "#...#", "####.", "#....", "#....", "#....",
    "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#",
    "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#",
    "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####.",
    "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#",
    "...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#.",
    ".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#...",
    ".....", ".....", ".###.", "#####", "#####", ".###.", ".....",
};
#define NGLYPH ((int)sizeof FONT_CH - 1)

static uint8_t pimg[2][NIMG][32];  /* facing right, then facing left */
static uint8_t disc[18];
static uint8_t glyph[NGLYPH][8];

static void art16(const char *const *rows, int n, uint8_t *dst, int mirror)
{
    for (int r = 0; r < n; r++) {
        unsigned v = 0;
        for (int c = 0; c < 16; c++) {
            int cc = mirror ? 15 - c : c;
            if (rows[r][cc] == '#') v |= 0x8000u >> c;
        }
        dst[r * 2] = (uint8_t)(v >> 8);
        dst[r * 2 + 1] = (uint8_t)v;
    }
}

static void build_images(void)
{
    for (int k = 0; k < NIMG; k++) {
        art16(PLAYER_ART[k], 16, pimg[0][k], 0);
        art16(PLAYER_ART[k], 16, pimg[1][k], 1);
    }
    art16(DISC_ART, 9, disc, 0);
    for (int g = 0; g < NGLYPH; g++) {
        for (int r = 0; r < 7; r++) {
            uint8_t v = 0;
            for (int c = 0; c < 5; c++) if (FONT_ART[g * 7 + r][c] == '#') v |= (uint8_t)(0x40 >> c);
            glyph[g][r] = v;
        }
        glyph[g][7] = 0;
    }
}

const uint8_t *player_img(int who, int img) { return pimg[who][img]; }

int game_rom_bytes(void)
{
    /* the sprites that move to any pixel, plain or as eight shifted copies */
    int moving[][2] = { { 2, 16 * NIMG * 2 }, { 1, 4 }, { 2, 9 }, { 1, 12 } };
    int n = NGLYPH * 8;
    for (int i = 0; i < 4; i++) {
        int wb = moving[i][0], rows = moving[i][1];
        n += B.mode == SH_TABLE ? 8 * (wb + 1) * rows : wb * rows;
    }
    return n;
}

/* ---- small helpers ---- */

static uint32_t rnd(void)
{
    uint32_t x = G.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return G.rng = x;
}
static int rr(int n) { return (int)(rnd() % (uint32_t)n); }
static int iabs(int v) { return v < 0 ? -v : v; }
static int sgn(int v) { return (v > 0) - (v < 0); }

#define GRAV 23
#define PMIN 512
#define PMAX 1382
#define COSA 147               /* 55 degrees */
#define SINA 210
#define RELEASE_Y 186

static int lo(int i) { return i == 0 ? 4 : 140; }
static int hi(int i) { return i == 0 ? 100 : 236; }
static int home(int i) { return i == 0 ? 26 : 214; }

static void pbox(const Player *p, int *x0, int *y0, int *x1, int *y1)
{
    *x0 = p->x + 4; *x1 = p->x + 11;
    *y0 = p->img == IMG_CROUCH || p->img == IMG_HIT ? FEET - 7 : PTOP;
    *y1 = FEET;
}

static int in_player(int x, int y)
{
    for (int i = 0; i < 2; i++) {
        int x0, y0, x1, y1;
        pbox(&G.p[i], &x0, &y0, &x1, &y1);
        if (x >= x0 - 2 && x <= x1 + 2 && y >= y0 - 1 && y <= y1) return 1;
    }
    return 0;
}

static int in_ball(int x, int y)
{
    for (int i = 0; i < NBALL; i++) {
        const Ball *b = &G.b[i];
        if (b->drawn && x >= b->dx && x < b->dx + 4 && y >= b->dy && y < b->dy + 4) return 1;
    }
    return 0;
}

int nflakes(void) { return G.flags & F_HEAVY ? NSNOW : 30; }

/* ---- the terrain, built between rounds ---- */

static void build_world(void)
{
    __builtin_memset(B.vram, 0, sizeof B.vram);
    for (int y = SNOWTOP; y < SH; y++)
        for (int c = 0; c < ROWB; c++) B.vram[y * ROWB + c] = 0xFF;
    for (int side = 0; side < 2; side++) {
        int x0 = side == 0 ? 64 : 176;
        for (int x = x0; x < x0 + 16; x++) {
            int k = x - x0, top = (k < 4 || (k >= 8 && k < 12)) ? 183 : 187;
            for (int y = top; y < SNOWTOP; y++) B.vram[y * ROWB + (x >> 3)] |= (uint8_t)(0x80 >> (x & 7));
        }
    }
    /* a few drifts */
    for (int k = 0; k < 10; k++) {
        int cx = 8 + rr(240), h = 1 + rr(3), w = 4 + rr(10);
        for (int x = cx - w; x <= cx + w; x++) {
            if (x < 0 || x >= SW) continue;
            int hh = h - iabs(x - cx) * h / (w + 1);
            for (int y = SNOWTOP - hh; y < SNOWTOP; y++) B.vram[y * ROWB + (x >> 3)] |= (uint8_t)(0x80 >> (x & 7));
        }
    }
    __builtin_memset(G.b, 0, sizeof G.b);
    __builtin_memset(G.f, 0, sizeof G.f);
    for (int i = 0; i < nflakes(); i++) {
        G.f[i].on = 1;
        G.f[i].x = (int16_t)rr(SW);
        G.f[i].y = (int16_t)(16 + rr(170));
    }
    for (int i = 0; i < 2; i++) {
        Player *p = &G.p[i];
        int hits = p->hits, ai = p->ai;
        __builtin_memset(p, 0, sizeof *p);
        p->hits = hits; p->ai = ai;
        p->x = home(i); p->face = i == 0 ? 1 : -1;
        p->ammo = 3; p->wander = p->x; p->dimg = -1;
    }
    __builtin_memset(G.text, ' ', sizeof G.text);
    G.bar[0] = G.bar[1] = 0;
    int wmax = G.round < 2 ? 0 : G.round < 4 ? 2 : 3;
    G.wind = wmax ? rr(2 * wmax + 1) - wmax : 0;
    G.windt = 600 + rr(600);
}

static void new_round(void)
{
    G.p[0].hits = G.p[1].hits = 0;
    build_world();
}

void game_init(uint32_t seed)
{
    build_images();
    board_reset();
    __builtin_memset(&G, 0, sizeof G);
    G.rng = seed * 2654435761u + 1;
    if (!G.rng) G.rng = 1;
    G.round = 3;
    G.state = ST_TITLE;
    G.p[0].ai = G.p[1].ai = 1;
    new_round();
}

void game_start(void)
{
    G.state = ST_PLAY;
    G.round = 1;
    G.score = 0;
    G.p[0].ai = 0;
    G.p[1].ai = 1;
    new_round();
}

/* ---- the snowball's flight, also used by the computer to aim ---- */

static void ball_step(int32_t *fx, int32_t *fy, int32_t *vx, int32_t *vy, int wind)
{
    *vy += GRAV;
    *vx += wind;
    *fx += *vx;
    *fy += *vy;
}

static void launch_v(int face, int charge, int32_t *vx, int32_t *vy)
{
    int p = PMIN + (PMAX - PMIN) * charge / CMAX;
    *vx = face * (p * COSA >> 8);
    *vy = -(p * SINA >> 8);
}

static int release_x(const Player *p) { return p->face > 0 ? p->x + 13 : p->x - 1; }

static void throw_ball(Player *p, int who)
{
    for (int i = 0; i < NBALL; i++) {
        Ball *b = &G.b[i];
        if (b->on || b->drawn) continue;
        b->on = 1; b->owner = who; b->age = 0;
        b->fx = release_x(p) << 8;
        b->fy = RELEASE_Y << 8;
        launch_v(p->face, p->charge, &b->vx, &b->vy);
        p->ammo--;
        p->cool = 20;
        p->throwt = 10;
        G.sfx |= SFX_THROW;
        return;
    }
}

/* ---- the computer ---- */

static int skill(void) { return G.round * 2 + 1 > 10 ? 10 : G.round * 2 + 1; }

static int aim(const Player *p, const Player *e)
{
    int want = e->x + 8 + (rr(2 * (12 - skill()) * 3 + 1) - (12 - skill()) * 3);
    int wind = skill() >= 5 ? G.wind : 0, best = CMAX / 2, bestd = 1 << 30;
    cy(400);                   /* a table lookup on the real thing */
    for (int c = 2; c <= CMAX; c += 2) {
        int32_t fx = release_x(p) << 8, fy = RELEASE_Y << 8, vx, vy;
        launch_v(p->face, c, &vx, &vy);
        for (int k = 0; k < 200; k++) {
            ball_step(&fx, &fy, &vx, &vy, wind);
            if (vy > 0 && fy >= (FEET - 8) << 8) break;
        }
        int d = iabs((fx >> 8) - want);
        if (d < bestd) { bestd = d; best = c; }
    }
    return best;
}

static int threatened(int i)
{
    const Player *p = &G.p[i];
    cy(120);
    for (int k = 0; k < NBALL; k++) {
        const Ball *b = &G.b[k];
        if (!b->on || b->owner == i) continue;
        int32_t fx = b->fx, fy = b->fy, vx = b->vx, vy = b->vy;
        for (int t = 0; t < 40; t++) {
            ball_step(&fx, &fy, &vx, &vy, G.wind);
            int x = fx >> 8, y = fy >> 8;
            if (y >= PTOP - 3 && x + 3 >= p->x + 2 && x <= p->x + 13) return 1;
        }
    }
    return 0;
}

static int toward(const Player *p, int x)
{
    if (p->x < x - 1) return IN_R;
    if (p->x > x + 1) return IN_L;
    return 0;
}

static int ai(int i)
{
    Player *p = &G.p[i], *e = &G.p[1 - i];
    cy(200);
    if (p->stun) return 0;
    if (p->dodge > 0) { p->dodge--; return IN_D; }
    if (threatened(i) && rr(12) < skill()) { p->dodge = 18 + rr(10); p->charge = 0; return IN_D; }
    if (p->charge > 0) return p->charge >= p->target ? 0 : IN_F;
    if (p->ammo == 0) {
        if (p->scoopk > 12) { p->scoopk = 0; p->wander = home(i) + rr(31) - 15; }
        int m = toward(p, p->wander);
        return m ? m : IN_D;
    }
    if (p->hold > 0) { p->hold--; return IN_D; }
    if (p->cool == 0 && rr(120 - skill() * 9) == 0) {
        p->target = aim(p, e);
        return IN_F;
    }
    if (p->ammo < 3 && rr(200) == 0) p->hold = 40 + rr(40);
    if (rr(50) == 0) p->wander = home(i) + rr(41) - 20;
    return toward(p, p->wander);
}

/* ---- the rules ---- */

static int blocked(const Player *p, int dir)
{
    int xt = dir > 0 ? p->x + 14 : p->x + 1;
    return spr_op(xt, PTOP, COLUMN, 1, 12, OP_TEST, SH) != 0;
}

/* Take a pixel of snow from the column in front, the highest one. */
static void scoop(Player *p)
{
    int x = (p->face > 0 ? p->x + 14 : p->x + 1) + (p->scoopk % 3) * p->face;
    p->scoopk++;
    for (int y = FEET - 11; y < GROUND; y++) {
        if (pix_get(x, y)) {
            pix_clr(x, y);
            p->scoopk = 0;
            if (++p->scoop >= 12) {
                p->scoop = 0;
                if (p->ammo < 5) { p->ammo++; G.sfx |= SFX_BALL; }
            }
            return;
        }
    }
}

static void control(Player *p, int who, int in)
{
    if (p->cool) p->cool--;
    if (p->throwt) p->throwt--;
    if (p->stun) {
        p->img = --p->stun ? IMG_HIT : IMG_STAND;
        p->charge = 0;
        return;
    }
    if ((in & IN_D) && !p->charge) {
        p->img = IMG_CROUCH;
        if ((G.ticks & 1) == 0) scoop(p);
        return;
    }
    if ((in & IN_L) && p->x > lo(who) && !blocked(p, -1)) p->x--;
    if ((in & IN_R) && p->x < hi(who) && !blocked(p, 1)) p->x++;
    if ((in & IN_F) && p->ammo > 0 && p->cool == 0) {
        if (p->charge < CMAX) p->charge++;
    } else if (p->charge > 0) {
        throw_ball(p, who);
        p->charge = 0;
    }
    p->img = p->throwt ? IMG_THROW : IMG_STAND;
}

static void round_over(int winner)
{
    G.state = G.state == ST_TITLE ? ST_TITLE : ST_ROUND;
    G.timer = 150;
    if (G.state == ST_ROUND) {
        if (winner == 0) { G.score += 500 * G.round; G.sfx |= SFX_WON; }
        else { G.sfx |= SFX_LOST; }
    }
    G.input = 0;
    (void)winner;
}

static void logic(void)
{
    set_task(T_LOGIC);
    cy(300);
    G.ticks++;
    if (--G.windt <= 0) {
        int wmax = G.round < 2 ? 0 : G.round < 4 ? 2 : 3;
        G.wind = wmax ? rr(2 * wmax + 1) - wmax : 0;
        G.windt = 600 + rr(600);
    }
    /* the flakes that are switched on or off */
    for (int i = 0; i < NSNOW; i++) {
        Flake *f = &G.f[i];
        if (i < nflakes() && !f->on) { f->on = 1; f->x = (int16_t)rr(SW); f->y = 16; f->drawn = 0; }
    }
    if (G.state == ST_ROUND || G.state == ST_OVER || (G.state == ST_TITLE && G.timer > 0)) {
        if (G.timer > 0 && --G.timer == 0) {
            if (G.state == ST_ROUND) {
                if (G.p[0].hits >= FIRST_TO) { G.round++; G.state = ST_PLAY; new_round(); }
                else G.state = ST_OVER;
            } else if (G.state == ST_TITLE) new_round();
        }
        if (G.state == ST_ROUND || G.state == ST_OVER) {
            for (int i = 0; i < 2; i++) control(&G.p[i], i, 0);
        }
    } else {
        int in0 = G.p[0].ai ? ai(0) : G.input;
        int in1 = G.p[1].ai ? ai(1) : 0;
        set_task(T_LOGIC);
        control(&G.p[0], 0, in0);
        control(&G.p[1], 1, in1);
    }
    for (int i = 0; i < NBALL; i++) {
        Ball *b = &G.b[i];
        if (!b->on) continue;
        cy(80);
        ball_step(&b->fx, &b->fy, &b->vx, &b->vy, G.wind);
        b->age++;
    }
}

/* ---- drawing, half a screen at a time ---- */

static void crater(int cx, int cy_)
{
    spr_op(cx - 5, cy_ - 4, disc, 2, 9, OP_ERASE, GROUND);
    for (int k = 0, n = 0; k < NDEBRIS && n < 3; k++) {
        Flake *f = &G.f[NSNOW + k];
        if (f->on) continue;
        f->on = 1; f->debris = 1; f->drawn = 0; f->wait = 0;
        f->x = (int16_t)(cx - 3 + n * 3);
        f->y = (int16_t)(cy_ - 6);
        n++;
    }
    for (int i = 0; i < 2; i++)
        if (iabs(G.p[i].x + 8 - cx) < 16) G.p[i].dirty = 1;   /* repaint it */
}

static void ball_draw(Ball *b, int k)
{
    set_task(T_BALLS);
    if (b->drawn) { spr_op(b->dx, b->dy, BALL, 1, 4, OP_ERASE, SH); b->drawn = 0; }
    if (!b->on) return;
    int x = b->fx >> 8, y = b->fy >> 8;
    if (x < -8 || x >= SW + 4 || y >= SH) { b->on = 0; return; }
    if (y < 16) return;
    if (spr_op(x, y, BALL, 1, 4, OP_TEST, SH)) {
        for (int i = 0; i < 2; i++) {
            Player *p = &G.p[i];
            int x0, y0, x1, y1;
            pbox(p, &x0, &y0, &x1, &y1);
            if (x + 3 < x0 || x > x1 || y + 3 < y0 || y > y1) continue;
            if (i == b->owner && b->age < 12) return;   /* still leaving the hand */
            b->on = 0;
            if (!p->stun) {
                G.p[b->owner].hits++;
                if (b->owner == 0 && G.state == ST_PLAY) G.score += 100;
                p->stun = 50;
                p->charge = 0;
                G.sfx |= b->owner == 0 ? SFX_HIT : SFX_HURT;
                if (G.p[b->owner].hits >= FIRST_TO && (G.state == ST_PLAY || G.state == ST_TITLE))
                    round_over(b->owner);
            }
            p->dirty = 1;
            return;
        }
        /* flakes in the way are swallowed */
        int ate = 0;
        for (int i = 0; i < NFLAKE; i++) {
            Flake *f = &G.f[i];
            if (!f->on || !f->drawn || f->x < x || f->x > x + 3 || f->y < y || f->y > y + 3) continue;
            set_task(T_FLAKES);
            pix_clr(f->x, f->y);
            f->drawn = 0;
            if (f->debris) f->on = 0; else f->y = 16;
            ate = 1;
        }
        set_task(T_BALLS);
        if (ate && !spr_op(x, y, BALL, 1, 4, OP_TEST, SH)) goto draw;
        for (int i = 0; i < NBALL; i++) {
            Ball *o = &G.b[i];
            if (i == k || !o->drawn) continue;
            if (x + 3 < o->dx || x > o->dx + 3 || y + 3 < o->dy || y > o->dy + 3) continue;
            spr_op(o->dx, o->dy, BALL, 1, 4, OP_ERASE, SH);
            o->drawn = 0; o->on = 0; b->on = 0;
            G.sfx |= SFX_SPLAT;
            return;
        }
        crater(x + 2, y + 2);
        b->on = 0;
        G.sfx |= SFX_SPLAT;
        return;
    }
draw:
    spr_op(x, y, BALL, 1, 4, OP_DRAW, SH);
    b->dx = x; b->dy = y; b->drawn = 1;
}

static void player_erase(Player *p, int who)
{
    if (!p->drawn) return;
    if (!p->dirty && p->dx == p->x && p->dimg == p->img) return;
    set_task(T_PLAYERS);
    spr_op(p->dx, PTOP, pimg[who][p->dimg], 2, 16, OP_ERASE, SH);
    p->drawn = 0;
    p->dirty = 0;
}

static void player_draw(Player *p, int who)
{
    if (p->drawn) return;
    set_task(T_PLAYERS);
    spr_op(p->x, PTOP, pimg[who][p->img], 2, 16, OP_DRAW, SH);
    p->dx = p->x; p->dimg = p->img; p->drawn = 1;
}

static void flake_respawn(Flake *f)
{
    f->drawn = 0; f->wait = 0;
    if (f->debris) { f->on = 0; return; }
    f->x = (int16_t)rr(SW);
    f->y = 16;
}

static void flake_step(Flake *f)
{
    cy(40);
    int x = f->x, y = f->y;
    if (f->drawn) pix_clr(x, y);
    int d = 0;
    if (G.wind && rr(6) < iabs(G.wind)) d = sgn(G.wind);
    else if (rr(5) == 0) d = rr(2) ? 1 : -1;
    int nx = (x + d) & (SW - 1), ny = y + 1;
    if (in_player(nx, ny)) { flake_respawn(f); return; }
    if (!pix_get(nx, ny)) goto move;
    if (in_ball(nx, ny)) goto stay;
    if (ny + 1 < GROUND && !pix_get(nx, ny + 1) && f->wait++ < 8) goto stay;
    {
        int s = rr(2) ? 1 : -1;
        if (x + s >= 0 && x + s < SW && !pix_get(x + s, ny)) { nx = x + s; goto move; }
        if (x - s >= 0 && x - s < SW && !pix_get(x - s, ny)) { nx = x - s; goto move; }
    }
    pix_set(x, y);             /* it stays: snow */
    flake_respawn(f);
    return;
stay:
    pix_set(x, y);
    f->drawn = 1;
    return;
move:
    f->x = (int16_t)nx; f->y = (int16_t)ny;
    pix_set(nx, ny);
    f->drawn = 1;
    f->wait = 0;
}

/* h: 0 the top half, 1 the bottom, -1 everything */
static void flakes(int h)
{
    set_task(T_FLAKES);
    int n = nflakes();
    for (int i = 0; i < NFLAKE; i++) {
        Flake *f = &G.f[i];
        if (!f->on) continue;
        if (i < NSNOW && i >= n) {
            if (f->drawn) pix_clr(f->x, f->y);
            f->on = 0; f->drawn = 0;
            continue;
        }
        if (!f->debris && ((i + G.ticks) & 1)) continue;   /* half of them each tick */
        if (h >= 0 && (f->y < MID_LINE) != (h == 0)) continue;
        flake_step(f);
    }
}

static void balls(int h)
{
    for (int i = 0; i < NBALL; i++) {
        Ball *b = &G.b[i];
        if (!b->on && !b->drawn) continue;
        int y = b->on ? b->fy >> 8 : b->dy;
        if (h >= 0 && (y < MID_LINE) != (h == 0)) continue;
        ball_draw(b, i);
    }
}

static int glyph_of(char c)
{
    for (int g = 0; g < NGLYPH; g++) if (FONT_CH[g] == c) return g;
    return -1;
}

static void text(void)
{
    set_task(T_TEXT);
    cy(150);
    char want[ROWB];
    __builtin_memset(want, ' ', sizeof want);
    want[1] = 'Y'; want[2] = 'O'; want[3] = 'U';
    if (G.state == ST_TITLE) { want[1] = 'C'; want[2] = 'P'; want[3] = 'U'; }
    want[5] = (char)('0' + G.p[0].hits % 10);
    for (int k = 0; k < G.p[0].ammo; k++) want[7 + k] = 'o';
    want[14] = 'R'; want[15] = (char)('0' + (G.round > 9 ? 9 : G.round));
    int w = G.wind < -3 ? -3 : G.wind > 3 ? 3 : G.wind;
    for (int k = 0; k < iabs(w); k++) want[w < 0 ? 19 - k : 17 + k] = w < 0 ? '<' : '>';
    for (int k = 0; k < G.p[1].ammo; k++) want[24 - k] = 'o';
    want[26] = (char)('0' + G.p[1].hits % 10);
    want[28] = 'C'; want[29] = 'P'; want[30] = 'U';
    for (int c = 0; c < ROWB; c++) {
        if (want[c] == G.text[c]) continue;
        int g0 = glyph_of(G.text[c]), g1 = glyph_of(want[c]);
        if (g0 >= 0) spr_op(c * 8, 4, glyph[g0], 1, 8, OP_ERASE, 16);
        if (g1 >= 0) spr_op(c * 8, 4, glyph[g1], 1, 8, OP_DRAW, 16);
        G.text[c] = want[c];
    }
    for (int i = 0; i < 2; i++) {
        int len = G.p[i].charge * 10 / CMAX;
        if (len == G.bar[i]) continue;
        for (int k = 0; k < 10; k++) {
            int col = i == 0 ? 1 + k : 30 - k;
            uint8_t v = k < len ? 0xFF : 0;
            put_byte(col, 13, v);
            put_byte(col, 14, v);
        }
        G.bar[i] = len;
    }
}

static void handler_mid(void)
{
    if (G.flags & F_ATEND) return;
    text();
    balls(0);
    flakes(0);
}

static void handler_end(void)
{
    logic();
    if (G.flags & F_ATEND) {
        /* the plain way: wait for the bottom, then rub everything out and
         * draw it all again */
        for (int i = 0; i < 2; i++) { G.p[i].dirty = 1; player_erase(&G.p[i], i); }
        set_task(T_BALLS);
        for (int i = 0; i < NBALL; i++) {
            Ball *b = &G.b[i];
            if (b->drawn) { spr_op(b->dx, b->dy, BALL, 1, 4, OP_ERASE, SH); b->drawn = 0; }
        }
        flakes(-1);
        for (int i = 0; i < 2; i++) player_draw(&G.p[i], i);
        balls(-1);
        text();
        return;
    }
    for (int i = 0; i < 2; i++) { player_erase(&G.p[i], i); player_draw(&G.p[i], i); }
    balls(1);
    flakes(1);
}

int game_frame(void)
{
    G.sfx = 0;
    __builtin_memset(B.touched, 0, sizeof B.touched);
    uint32_t f0 = B.frames, t0 = G.ticks;
    while (B.frames == f0) {
        if (B.pending) {
            int k = board_take();
            if (k == 1) handler_mid(); else handler_end();
            board_ei();
        } else board_idle();
    }
    G.ticklog[G.tickpos++ & 63] = (uint8_t)(G.ticks - t0);
    return G.sfx;
}
