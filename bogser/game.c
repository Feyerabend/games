/*
 * game.c - Bogser: the rules, and the display list they write.
 *
 * Sixty times a second the processor moves everything, then writes a new
 * display list for the vector generator into whichever buffer it is not
 * drawing. Static things live in ROM as subroutines; moving things are
 * written as vectors computed from their positions.
 */
#include "game.h"

Game G;
Items items[2];
int rom_used;
int64_t next_tick;

#define DT (1.0 / 60.0)

/* ---------------- numbers ---------------- */

static int SIN[256];
int isin(int a) { return SIN[a & 255]; }
static int icos(int a) { return SIN[(a + 64) & 255]; }

static double dsin(double x)                /* for angles that are not whole steps */
{
    const double PI = 3.14159265358979323846;
    while (x > PI) x -= 2 * PI;
    while (x < -PI) x += 2 * PI;
    if (x > PI / 2) x = PI - x;
    if (x < -PI / 2) x = -PI - x;
    double x2 = x * x, t = x, s = x;
    for (int n = 1; n < 9; n++) { t *= -x2 / ((2 * n) * (2 * n + 1)); s += t; }
    return s;
}
static double dcos(double x) { return dsin(x + 1.57079632679489661923); }

static uint32_t rnd(void)
{
    G.rng = G.rng * 1664525u + 1013904223u;
    return G.rng >> 8;
}
static double frnd(void) { return (rnd() & 0xFFFF) / 65536.0; }

static double dist(double ax, double ay, double bx, double by)
{
    return vg_sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

static int iround(double v) { return v < 0 ? -(int)(-v + 0.5) : (int)(v + 0.5); }

/* ---------------- the ROM ---------------- */

static int rp;
static int a_glyph[128], a_pod, a_met[3], a_planet, a_stars, a_crowd;
static int planet_x0, planet_y0, stars_x0, stars_y0, crowd_x0, crowd_y0;
static int sx, sy;                          /* the pen while a symbol is built */

static void rom_put(uint32_t w) { if (rp < MEM_LEN) vmem[rp++] = w; }
static int sym_begin(int x, int y) { sx = x; sy = y; return rp; }
static void sym_to(int x, int y, int inten)
{
    int dx = x - sx, dy = y - sy;
    if (dx || dy) rom_put(INS(OP_VEC, inten, dx, dy));
    sx = x; sy = y;
}
static void sym_end(void) { rom_put(INS(OP_RTS, 0, 0, 0)); }

/* A stroke font on a grid 4 wide and 6 high, each step 4 units: strokes
   of digit pairs (x, y), separated by spaces. */
static const char *FONT[][2] = {
    {"0", "0040460600 0046"}, {"1", "2026 1526 1030"}, {"2", "064643030040"}, {"3", "06464000 1343"},
    {"4", "060343 4640"}, {"5", "460603434000"}, {"6", "460600404303"}, {"7", "064620"},
    {"8", "0040460600 0343"}, {"9", "430306464000"},
    {"A", "0004264440 0343"}, {"B", "00063645443303 3342413000"}, {"C", "46060040"},
    {"D", "00062644422000"}, {"E", "46060040 0333"}, {"F", "460600 0333"}, {"G", "45460600404323"},
    {"H", "0006 4640 0343"}, {"I", "1636 2620 1030"}, {"K", "0006 460340"}, {"L", "060040"},
    {"M", "0006244640"}, {"N", "00064046"}, {"O", "0040460600"}, {"P", "0006464303"},
    {"R", "0006464303 2340"}, {"S", "460603434000"}, {"T", "0646 2620"}, {"U", "06004046"},
    {"V", "062046"}, {"W", "0600224046"}, {"X", "0046 0640"}, {"Y", "062346 2320"},
    {"-", "1333"}, {".", "2021"}, {":", "2122 2425"},
    {"^", "002640 1030"},                  /* a small ship, for lives */
};

static void build_rom(void)
{
    rp = ROM_BASE;
    for (int i = 0; i < 128; i++) a_glyph[i] = -1;
    for (unsigned f = 0; f < sizeof FONT / sizeof FONT[0]; f++) {
        a_glyph[(int)FONT[f][0][0]] = sym_begin(0, 0);
        const char *s = FONT[f][1];
        int first = 1;
        while (*s) {
            if (*s == ' ') { first = 1; s++; continue; }
            int x = (s[0] - '0') * 4, y = (s[1] - '0') * 4;
            sym_to(x, y, first ? 0 : 12);
            first = 0;
            s += 2;
        }
        sym_to(24, 0, 0);
        sym_end();
    }
    a_glyph[' '] = sym_begin(0, 0);
    sym_to(24, 0, 0);
    sym_end();

    /* a cargo pod: a diamond around a small square */
    a_pod = sym_begin(0, 0);
    sym_to(0, 9, 0); sym_to(9, 0, 13); sym_to(0, -9, 13); sym_to(-9, 0, 13); sym_to(0, 9, 13);
    sym_to(-3, -3, 0); sym_to(3, -3, 9); sym_to(3, 3, 9); sym_to(-3, 3, 9); sym_to(-3, -3, 9);
    sym_end();

    /* three rocks */
    for (int m = 0; m < 3; m++) {
        int px[9], py[9];
        for (int k = 0; k < 9; k++) {
            double a = k * 6.2831853 / 9, r = 11 + frnd() * 7;
            px[k] = iround(r * dcos(a)); py[k] = iround(r * dsin(a));
        }
        a_met[m] = sym_begin(0, 0);
        sym_to(px[0], py[0], 0);
        for (int k = 1; k <= 9; k++) sym_to(px[k % 9], py[k % 9], 11);
        sym_end();
    }

    /* the planet: never moves, so it is a subroutine, entered at its first corner */
    {
        int n = 48, vx[48], vy[48];
        for (int k = 0; k < n; k++) {
            double a = k * 6.2831853 / n, r = R_PLANET + (frnd() - 0.5) * 7;
            vx[k] = iround(CX + r * dcos(a)); vy[k] = iround(CY + r * dsin(a));
        }
        planet_x0 = vx[0]; planet_y0 = vy[0];
        a_planet = sym_begin(vx[0], vy[0]);
        for (int k = 1; k <= n; k++) sym_to(vx[k % n], vy[k % n], 10);
        for (int c = 0; c < 4; c++) {           /* craters */
            double a = frnd() * 6.2831853, d = 25 + frnd() * 45, r = 6 + frnd() * 6;
            int ox = iround(CX + d * dcos(a)), oy = iround(CY + d * dsin(a));
            for (int k = 0; k <= 7; k++) {
                double b = k * 6.2831853 / 7;
                sym_to(ox + iround(r * dcos(b)), oy + iround(r * dsin(b)), k ? 6 : 0);
            }
        }
        sym_end();
    }

    /* the stars, and a crowd of more: dots joined by unlit moves, in an
       order that keeps the moves short */
    for (int set = 0; set < 2; set++) {
        int n = set ? 90 : 36, x[90], y[90], used[90] = { 0 };
        for (int k = 0; k < n; k++) {
            do { x[k] = 12 + (int)(frnd() * 1000); y[k] = 12 + (int)(frnd() * 1000); }
            while (dist(x[k], y[k], CX, CY) < 140);
        }
        int cur = 0; used[0] = 1;
        int start = sym_begin(x[0], y[0]);
        if (set) { a_crowd = start; crowd_x0 = x[0]; crowd_y0 = y[0]; }
        else { a_stars = start; stars_x0 = x[0]; stars_y0 = y[0]; }
        rom_put(INS(OP_DOT, 4 + (rnd() % 8), 3, 0));
        for (int step = 1; step < n; step++) {
            int best = -1, bd = 1 << 30;
            for (int k = 0; k < n; k++) if (!used[k]) {
                int d = (x[k] - x[cur]) * (x[k] - x[cur]) + (y[k] - y[cur]) * (y[k] - y[cur]);
                if (d < bd) { bd = d; best = k; }
            }
            used[best] = 1; cur = best;
            sym_to(x[cur], y[cur], 0);
            rom_put(INS(OP_DOT, 4 + (rnd() % 8), 3, 0));
        }
        sym_end();
    }
    rom_used = rp - ROM_BASE;
}

/* ---------------- the display list ---------------- */

typedef struct { int kind; double x, y, ex, ey; int a; } Item;
static Item it[NITEM];
static int nit;
static char texts[8][32];
static int text_scale[8], ntext;

static int lp, lbase, lover, penx, peny;

static void emit(uint32_t w)
{
    if (lp < LIST_LEN - 1) vmem[lbase + lp++] = w;
    else lover = 1;
}

static void abs_to(double x, double y)
{
    penx = iround(x < 0 ? 0 : x > DAC - 1 ? DAC - 1 : x);
    peny = iround(y < 0 ? 0 : y > DAC - 1 ? DAC - 1 : y);
    emit(INS(OP_ABS, 0, penx, peny));
}

static void vec_to(double x, double y, int inten)
{
    int tx = iround(x), ty = iround(y);
    if (tx == penx && ty == peny) return;
    emit(INS(OP_VEC, inten, tx - penx, ty - peny));
    penx = tx; peny = ty;
}

/* Call a ROM symbol, or, as an experiment, copy it into the list. */
static void sub(int addr)
{
    if (!(G.flags & F_INLINE)) { emit(INS(OP_JSR, 0, addr, 0)); return; }
    for (int a = addr; a < MEM_LEN && ins_op(vmem[a]) != OP_RTS; a++) emit(vmem[a]);
}

static void add(int kind, double x, double y, double ex, double ey, int a)
{
    if (nit >= NITEM) return;
    Item *p = &it[nit++];
    p->kind = kind; p->x = x; p->y = y; p->ex = ex; p->ey = ey; p->a = a;
}

static void add_text(const char *s, double x, double y, int scale)
{
    if (ntext >= 8) return;
    int k = ntext++, n = 0;
    while (s[n] && n < 31) { texts[k][n] = s[n]; n++; }
    texts[k][n] = 0;
    text_scale[k] = scale;
    add(K_TEXT, x, y, x + n * 24.0 * scale / 16, y, k);
}

static void emit_item(const Item *p)
{
    switch (p->kind) {
    case K_STARS: abs_to(stars_x0, stars_y0); sub(a_stars); break;
    case K_CROWD: abs_to(crowd_x0, crowd_y0); sub(a_crowd); break;
    case K_PLANET: abs_to(planet_x0, planet_y0); sub(a_planet); break;
    case K_POD: abs_to(p->x, p->y); sub(a_pod); break;
    case K_METEOR: abs_to(p->x, p->y); sub(a_met[p->a]); break;
    case K_TEXT: {
        const char *s = texts[p->a];
        abs_to(p->x, p->y);
        emit(INS(OP_SCALE, 0, text_scale[p->a], 0));
        for (; *s; s++) {
            if (*s == '#') {                  /* the fuel gauge */
                int len = iround(G.fuel * 1.6);
                if (len > 0) emit(INS(OP_VEC, 12, len * 16 / text_scale[p->a], 0));
                continue;
            }
            int g = a_glyph[(int)*s & 127];
            if (g >= 0) sub(g);
        }
        emit(INS(OP_SCALE, 0, 16, 0));
        break;
    }
    case K_STATION: {
        int n = 10;
        double r = 20;
        for (int k = 0; k <= n - 1; k++) {         /* a ring with one side open: the dock */
            double a = G.st_rot + k * 6.2831853 / n;
            double x = G.st_x + r * dcos(a), y = G.st_y + r * dsin(a);
            if (k == 0) abs_to(x, y); else vec_to(x, y, 12);
        }
        for (int s = -1; s <= 1; s += 2) {          /* two arms with panels */
            double a = G.st_rot + 3.14159265 * (s > 0 ? 0.3 : 1.3);
            double c = dcos(a), si = dsin(a);
            vec_to(G.st_x + r * c, G.st_y + r * si, 0);
            vec_to(G.st_x + (r + 18) * c, G.st_y + (r + 18) * si, 9);
            vec_to(G.st_x + (r + 18) * c - 8 * si, G.st_y + (r + 18) * si + 8 * c, 9);
            vec_to(G.st_x + (r + 18) * c + 8 * si, G.st_y + (r + 18) * si - 8 * c, 9);
        }
        break;
    }
    case K_SHIP: {
        double x = G.ship.x, y = G.ship.y;
        int off = x < 0 || x > DAC - 1 || y < 0 || y > DAC - 1;
        double c = icos(G.ang) / 16384.0, s = isin(G.ang) / 16384.0;
        if (off) {                                 /* an arrow at the edge, pointing to it */
            double ax = x < 16 ? 16 : x > DAC - 17 ? DAC - 17 : x, ay = y < 16 ? 16 : y > DAC - 17 ? DAC - 17 : y;
            double dx = x - ax, dy = y - ay, d = vg_sqrt(dx * dx + dy * dy);
            dx /= d; dy /= d;
            abs_to(ax + 10 * dx, ay + 10 * dy);
            vec_to(ax - 6 * dx + 6 * dy, ay - 6 * dy - 6 * dx, 10);
            vec_to(ax - 6 * dx - 6 * dy, ay - 6 * dy + 6 * dx, 10);
            vec_to(ax + 10 * dx, ay + 10 * dy, 10);
            break;
        }
        #define P(fx, fy) (x + (fx) * c - (fy) * s), (y + (fx) * s + (fy) * c)
        abs_to(P(11, 0));
        vec_to(P(-7, 7), 15); vec_to(P(-4, 0), 15); vec_to(P(-7, -7), 15); vec_to(P(11, 0), 15);
        if (G.thrusting) {
            double fl = 13 + (G.tick & 3) * 2;
            vec_to(P(-5, 3), 0); vec_to(P(-fl, 0), 10); vec_to(P(-5, -3), 10);
        }
        #undef P
        break;
    }
    case K_LINE: {
        abs_to(G.ship.x, G.ship.y);
        for (int k = 0; k < G.nchain; k++) vec_to(G.pod[G.chain[k]].x, G.pod[G.chain[k]].y, 5);
        break;
    }
    case K_SPARK: {
        const Spark *q = &G.spark[p->a];
        double c = dcos(q->a), s = dsin(q->a);
        abs_to(q->x - q->len * c / 2, q->y - q->len * s / 2);
        vec_to(q->x + q->len * c / 2, q->y + q->len * s / 2, q->life > 45 ? 14 : 3 + q->life / 5);
        break;
    }
    }
}

static double cheb(double ax, double ay, double bx, double by)
{
    double dx = ax - bx, dy = ay - by;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx > dy ? dx : dy;
}

void game_build(void)
{
    nit = 0; ntext = 0;
    char buf[32];

    /* the order things are added in: as they come in memory */
    if (G.mode == M_TITLE) {
        add_text("BOGSER", 512 - 3 * 24 * 40 / 16, 760, 40);
        add_text("PRESS SPACE", 512 - 5.5 * 24 * 14 / 16, 250, 14);
    } else {
        int n = 0, v = G.score;
        char d[12];
        do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v);
        for (int k = 0; k < n; k++) buf[k] = d[n - 1 - k];
        buf[n] = 0;
        add_text(buf, 24, 980, 16);
        for (n = 0; n < G.lives && n < 9; n++) buf[n] = '^';
        buf[n] = 0;
        if (n) add_text(buf, 24, 944, 12);
        const char *w = "WAVE ";
        for (n = 0; w[n]; n++) buf[n] = w[n];
        if (G.wave >= 10) buf[n++] = (char)('0' + G.wave / 10 % 10);
        buf[n++] = (char)('0' + G.wave % 10);
        buf[n] = 0;
        add_text(buf, 1000 - n * 24, 980, 16);
        add_text("FUEL #", 24, 24, 12);
        if (G.mode == M_OVER) add_text("GAME OVER", 512 - 4.5 * 24 * 28 / 16, 760, 28);
    }
    add(K_STARS, stars_x0, stars_y0, stars_x0, stars_y0, 0);
    if (G.flags & F_CROWD) add(K_CROWD, crowd_x0, crowd_y0, crowd_x0, crowd_y0, 0);
    for (int k = 0; k < NPOD; k++)
        if (G.pod[k].state) add(K_POD, G.pod[k].x, G.pod[k].y, G.pod[k].x, G.pod[k].y, k);
    for (int k = 0; k < NMET; k++)
        if (G.met[k].state) add(K_METEOR, G.met[k].x, G.met[k].y, G.met[k].x, G.met[k].y, G.met_shape[k]);
    for (int k = 0; k < NSPARK; k++)
        if (G.spark[k].life > 0) add(K_SPARK, G.spark[k].x, G.spark[k].y, G.spark[k].x, G.spark[k].y, k);
    add(K_STATION, G.st_x + 20, G.st_y, G.st_x, G.st_y, 0);
    add(K_PLANET, planet_x0, planet_y0, planet_x0, planet_y0, 0);
    if (G.mode == M_PLAY) {
        if (G.nchain) {
            Body *t = &G.pod[G.chain[G.nchain - 1]];
            add(K_LINE, G.ship.x, G.ship.y, t->x, t->y, 0);
        }
        add(K_SHIP, G.ship.x, G.ship.y, G.ship.x, G.ship.y, 0);
    }

    /* the order they are drawn in: nearest next, unless the experiment says not */
    int order[NITEM], done[NITEM] = { 0 };
    double cx = DAC / 2, cy = DAC / 2;
    for (int n = 0; n < nit; n++) {
        int best = n;
        if (!(G.flags & F_UNSORTED)) {
            double bd = 1e9;
            for (int k = 0; k < nit; k++) if (!done[k]) {
                double d = cheb(cx, cy, it[k].x, it[k].y);
                if (d < bd) { bd = d; best = k; }
            }
        }
        done[best] = 1; order[n] = best;
        cx = it[best].ex; cy = it[best].ey;
    }

    lbase = V.active == LIST_A ? LIST_B : LIST_A;
    Items *I = &items[lbase == LIST_A ? 0 : 1];
    lp = 0; lover = 0; I->n = 0;
    for (int n = 0; n < nit; n++) {
        if (lp >= LIST_LEN - 1) { lover = 1; break; }
        I->kind[I->n] = it[order[n]].kind;
        I->start[I->n] = lp;
        I->n++;
        emit_item(&it[order[n]]);
    }
    vmem[lbase + lp] = INS(OP_HALT, 0, 0, 0);
    I->used = lp + 1;
    I->overflow = lover;
    vg_submit(lbase);
}

/* ---------------- the rules ---------------- */

static void gravity(double x, double y, double *ax, double *ay)
{
    double dx = x - CX, dy = y - CY, r2 = dx * dx + dy * dy, r = vg_sqrt(r2);
    if (r < 1) r = 1;
    double a = -GM / (r2 * r);
    *ax = a * dx; *ay = a * dy;
}

static void fall(Body *b, double tx, double ty)
{
    double ax, ay;
    gravity(b->x, b->y, &ax, &ay);
    b->ox = b->x; b->oy = b->y;
    b->vx += (ax + tx) * DT; b->vy += (ay + ty) * DT;
    b->x += b->vx * DT; b->y += b->vy * DT;
}

static void sparks_at(double x, double y, double vx, double vy, int n, double sp)
{
    for (int k = 0; k < NSPARK && n > 0; k++) {
        Spark *q = &G.spark[k];
        if (q->life > 0) continue;
        double a = frnd() * 6.2831853, v = sp * (0.3 + frnd());
        q->x = x; q->y = y; q->vx = vx + v * dcos(a); q->vy = vy + v * dsin(a);
        q->a = frnd() * 6.2831853; q->va = (frnd() - 0.5) * 8; q->len = 6 + frnd() * 9;
        q->life = 60 + (int)(frnd() * 40);
        n--;
    }
}

static void spawn_pods(void)
{
    int n = 3 + G.wave;
    if (n > NPOD) n = NPOD;
    for (int k = 0; k < NPOD; k++) G.pod[k].state = 0;
    for (int k = 0; k < n; k++) {
        Body *p = &G.pod[k];
        double r, a, x, y;
        do {
            r = 170 + frnd() * 290; a = frnd() * 6.2831853;
            x = CX + r * dcos(a); y = CY + r * dsin(a);
        } while (dist(x, y, G.st_x, G.st_y) < 80);
        double v = vg_sqrt(GM / r) * ((G.wave >= 3 && (rnd() & 3) == 0) ? -1 : 1);
        p->x = x; p->y = y; p->vx = -v * dsin(a); p->vy = v * dcos(a);
        p->state = P_FREE;
    }
    G.nchain = 0;
}

static void place_ship(void)
{
    double ra = G.st_a, c = dcos(ra), s = dsin(ra);
    G.ship.x = G.st_x + 34 * c; G.ship.y = G.st_y + 34 * s;
    double v = vg_sqrt(GM / (R_STATION + 34));
    G.ship.vx = -v * s; G.ship.vy = v * c;
    G.ang = ((int)(ra / 6.2831853 * 256) + 64) & 255;       /* facing along the orbit */
    G.fuel = 100;
    G.nchain = 0;
}

static void station(void)
{
    double w = vg_sqrt(GM / (R_STATION * R_STATION * R_STATION));
    G.st_a += w * DT;
    if (G.st_a > 6.2831853) G.st_a -= 6.2831853;
    G.st_rot += 0.5 * DT;
    G.st_x = CX + R_STATION * dcos(G.st_a); G.st_y = CY + R_STATION * dsin(G.st_a);
    G.st_vx = -R_STATION * w * dsin(G.st_a); G.st_vy = R_STATION * w * dcos(G.st_a);
}

/* Take pod k off the line; the pods behind it drift free. */
static void cut(int k)
{
    for (int i = 0; i < G.nchain; i++) if (G.chain[i] == k) {
        for (int j = i + 1; j < G.nchain; j++) G.pod[G.chain[j]].state = P_FREE;
        G.nchain = i;
        break;
    }
}

static void lose_pod(int k)
{
    Body *p = &G.pod[k];
    if (p->state == P_TOWED) cut(k);
    sparks_at(p->x, p->y, p->vx, p->vy, 3, 30);
    p->state = 0;
    G.sfx |= SND_LOST;
}

static void crash(void)
{
    sparks_at(G.ship.x, G.ship.y, G.ship.vx, G.ship.vy, 8, 50);
    for (int i = 0; i < G.nchain; i++) G.pod[G.chain[i]].state = P_FREE;
    G.nchain = 0;
    G.thrusting = 0;
    G.lives--;
    G.mode = M_DEAD;
    G.timer = 120;
    G.sfx |= SND_CRASH;
}

static void spawn_meteor(void)
{
    for (int k = 0; k < NMET; k++) {
        Body *m = &G.met[k];
        if (m->state) continue;
        int side = (int)(rnd() & 3);
        double t = frnd() * DAC;
        m->x = side == 0 ? -20 : side == 1 ? DAC + 20 : t;
        m->y = side == 2 ? -20 : side == 3 ? DAC + 20 : t;
        double a = frnd() * 6.2831853, tx = CX + 300 * dcos(a), ty = CY + 300 * dsin(a);
        double d = dist(m->x, m->y, tx, ty), v = 70 + frnd() * 50;
        m->vx = (tx - m->x) / d * v; m->vy = (ty - m->y) / d * v;
        m->state = 1;
        G.met_shape[k] = (int)(rnd() % 3);
        return;
    }
}

void game_start(void)
{
    G.mode = M_PLAY;
    G.score = 0; G.lives = 3; G.wave = 1; G.delivered = 0;
    for (int k = 0; k < NMET; k++) G.met[k].state = 0;
    spawn_pods();
    place_ship();
    G.met_timer = 300;
    G.sfx |= SND_START;
}

void game_tick(void)
{
    int down = G.keys & ~G.held;
    G.held = G.keys;
    G.tick++;
    V.slow = (G.flags & F_SLOW) ? 2 : 1;
    station();

    for (int k = 0; k < NSPARK; k++) {
        Spark *q = &G.spark[k];
        if (q->life <= 0) continue;
        q->life--; q->x += q->vx * DT; q->y += q->vy * DT; q->a += q->va * DT;
    }

    if ((G.mode == M_TITLE || G.mode == M_OVER) && (down & IN_FIRE)) game_start();
    if (G.mode == M_DEAD && --G.timer <= 0) {
        if (G.lives > 0) { G.mode = M_PLAY; place_ship(); }
        else { G.mode = M_OVER; G.sfx |= SND_OVER; }
    }

    /* the ship and the line */
    G.thrusting = 0;
    if (G.mode == M_PLAY) {
        if (G.keys & IN_LEFT) G.ang = (G.ang + 3) & 255;
        if (G.keys & IN_RIGHT) G.ang = (G.ang - 3) & 255;
        double tx = 0, ty = 0;
        if ((G.keys & IN_THRUST) && G.fuel > 0) {
            G.thrusting = 1;
            G.fuel -= 0.12;
            if (G.fuel < 0) G.fuel = 0;
            tx = THRUST * icos(G.ang) / 16384.0; ty = THRUST * isin(G.ang) / 16384.0;
        }
        if (down & IN_FIRE) {                     /* let go of the line */
            for (int i = 0; i < G.nchain; i++) G.pod[G.chain[i]].state = P_FREE;
            G.nchain = 0;
        }
        fall(&G.ship, tx, ty);
    }
    for (int k = 0; k < NPOD; k++) if (G.pod[k].state) fall(&G.pod[k], 0, 0);

    if (G.mode == M_PLAY && G.nchain) {
        /* the line: each link may be slack but never longer than LINK.
           The ship weighs as much as four pods. */
        for (int it_ = 0; it_ < 6; it_++)
            for (int i = 0; i < G.nchain; i++) {
                Body *a = i ? &G.pod[G.chain[i - 1]] : &G.ship, *b = &G.pod[G.chain[i]];
                double wa = i ? 1.0 : 0.25, wb = 1.0;
                double dx = b->x - a->x, dy = b->y - a->y, d = vg_sqrt(dx * dx + dy * dy);
                if (d <= LINK || d < 1e-9) continue;
                double k = (d - LINK) / d / (wa + wb);
                a->x += dx * k * wa; a->y += dy * k * wa;
                b->x -= dx * k * wb; b->y -= dy * k * wb;
            }
        G.ship.vx = (G.ship.x - G.ship.ox) / DT; G.ship.vy = (G.ship.y - G.ship.oy) / DT;
        for (int i = 0; i < G.nchain; i++) {
            Body *b = &G.pod[G.chain[i]];
            b->vx = (b->x - b->ox) / DT; b->vy = (b->y - b->oy) / DT;
        }
    }

    /* meteors */
    if (G.mode == M_PLAY && G.wave >= 2) {
        int active = 0;
        for (int k = 0; k < NMET; k++) active += G.met[k].state != 0;
        int most = G.wave - 1 < NMET ? G.wave - 1 : NMET;
        if (--G.met_timer <= 0) {
            if (active < most) spawn_meteor();
            G.met_timer = 240 - G.wave * 15 < 90 ? 90 : 240 - G.wave * 15;
        }
    }
    for (int k = 0; k < NMET; k++) {
        Body *m = &G.met[k];
        if (!m->state) continue;
        fall(m, 0, 0);
        if (dist(m->x, m->y, CX, CY) < R_PLANET + 8) { sparks_at(m->x, m->y, 0, 0, 4, 40); m->state = 0; continue; }
        if (m->x < -200 || m->x > DAC + 200 || m->y < -200 || m->y > DAC + 200) { m->state = 0; continue; }
        if (G.mode == M_PLAY && dist(m->x, m->y, G.ship.x, G.ship.y) < 16) { crash(); }
        for (int j = 0; j < NPOD; j++)
            if (G.pod[j].state && dist(m->x, m->y, G.pod[j].x, G.pod[j].y) < 15) lose_pod(j);
    }

    /* pods: the planet, the edge, the hook */
    for (int k = 0; k < NPOD; k++) {
        Body *p = &G.pod[k];
        if (!p->state) continue;
        if (dist(p->x, p->y, CX, CY) < R_PLANET + 6 || p->x < -400 || p->x > DAC + 400 || p->y < -400 || p->y > DAC + 400) {
            lose_pod(k);
            continue;
        }
        if (G.mode == M_PLAY && p->state == P_FREE && G.nchain < NPOD && dist(p->x, p->y, G.ship.x, G.ship.y) < 20) {
            for (int i = G.nchain; i > 0; i--) G.chain[i] = G.chain[i - 1];
            G.chain[0] = k; G.nchain++;
            p->state = P_TOWED;
            G.sfx |= SND_HOOK;
        }
    }

    if (G.mode == M_PLAY) {
        double r = dist(G.ship.x, G.ship.y, CX, CY);
        double ds = dist(G.ship.x, G.ship.y, G.st_x, G.st_y);
        double rv = vg_sqrt((G.ship.vx - G.st_vx) * (G.ship.vx - G.st_vx) + (G.ship.vy - G.st_vy) * (G.ship.vy - G.st_vy));
        if (r < R_PLANET + 7) crash();
        else if (G.ship.x < -250 || G.ship.x > DAC + 250 || G.ship.y < -250 || G.ship.y > DAC + 250) { G.sfx |= SND_LOST; crash(); }
        else if (ds < 16 && rv >= 80) crash();
        else if (ds < 40 && rv < 80) {
            if (G.nchain) {
                int n = G.nchain;
                G.score += 50 * n * (n + 1) / 2;
                G.delivered += n;
                for (int i = 0; i < n; i++) G.pod[G.chain[i]].state = 0;
                G.nchain = 0;
                G.sfx |= SND_DELIVER;
            }
            G.fuel = 100;
        }
    }

    if (G.mode == M_PLAY) {
        int left = 0;
        for (int k = 0; k < NPOD; k++) left += G.pod[k].state != 0;
        if (!left) {
            G.score += 100 * G.wave;
            G.wave++;
            spawn_pods();
            G.sfx |= SND_WAVE;
        }
    }
}

void game_init(uint32_t seed)
{
    for (int a = 0; a < 256; a++) SIN[a] = iround(16384 * dsin(a * 6.283185307179586 / 256));
    int flags = G.flags;
    Game z = { 0 };
    G = z;
    G.flags = flags;
    G.rng = seed * 2654435761u + 7;
    build_rom();
    G.mode = M_TITLE;
    G.wave = 1;
    station();
    spawn_pods();
    machine_reset();
}

void machine_reset(void)
{
    vg_reset();
    ph_clear();
    next_tick = 0;
}

void machine_run_until(int64_t t)
{
    while (V.now < t) {
        if (next_tick <= V.now) {
            game_tick();
            game_build();
            next_tick += FRAME_NS;
            continue;
        }
        vg_run_until(next_tick < t ? next_tick : t);
    }
}
