/*
 * game.c - turns, monsters, items and levels.
 *
 * Each level is built from its own generator, seeded from the game's seed
 * and the depth, so a level is the same whatever happened before it.
 * Combat and wandering monsters draw from a second generator. Both are
 * seeded, so a seed and a list of keys replay a whole game.
 */
#include "game.h"

Game g;

const MonType MT[M_N] = {
    /* glyph colour   name        hp hit dmg   speed depth xp flags */
    { 'r', C_BROWN, "rat", 3, 55, 1, 2, 100, 1, 1, 0 },
    { 'b', C_MAGENTA, "bat", 4, 50, 1, 3, 200, 1, 2, F_ERRATIC },
    { 's', C_RED, "cave spider", 7, 65, 2, 4, 100, 2, 4, 0 },
    { 'g', C_ORANGE, "goblin", 10, 65, 2, 5, 100, 3, 6, F_FLEES },
    { 'T', C_GREEN, "troll", 22, 70, 3, 8, 60, 5, 15, F_REGEN },
    { 'W', C_CYAN, "warden", 34, 75, 4, 9, 100, 99, 40, 0 },
};

/* ---- messages, without printf ---- */

static char sb[128];
static int sbn;

static void sb_reset(void) { sbn = 0; sb[0] = 0; }
static void sb_add(const char *s)
{
    while (*s && sbn < 126) sb[sbn++] = *s++;
    sb[sbn] = 0;
}
static void sb_num(int n)
{
    char t[12];
    int i = 0;
    if (n < 0) { sb_add("-"); n = -n; }
    do t[i++] = (char)('0' + n % 10); while ((n /= 10) && i < 11);
    while (i && sbn < 126) sb[sbn++] = t[--i];
    sb[sbn] = 0;
}

static void say(const char *s)
{
    if (g.msglen && g.msglen < 250) g.msg[g.msglen++] = ' ';
    while (*s && g.msglen < 254) g.msg[g.msglen++] = *s++;
    g.msg[g.msglen] = 0;
}

static void say3(const char *a, const char *b, const char *c)
{
    sb_reset();
    sb_add(a);
    sb_add(b);
    sb_add(c);
    say(sb);
}

/* ---- helpers ---- */

Level *cur(void) { return &g.lv[g.depth]; }

static int cheb(int x0, int y0, int x1, int y1)
{
    int dx = x0 > x1 ? x0 - x1 : x1 - x0, dy = y0 > y1 ? y0 - y1 : y1 - y0;
    return dx > dy ? dx : dy;
}

Mon *mon_at(Level *L, int x, int y)
{
    for (int i = 0; i < MAXMON; i++)
        if (L->mon[i].alive && L->mon[i].x == x && L->mon[i].y == y) return &L->mon[i];
    return 0;
}

Item *item_at(Level *L, int x, int y)
{
    for (int i = 0; i < L->nitem; i++)
        if (!L->item[i].taken && L->item[i].x == x && L->item[i].y == y) return &L->item[i];
    return 0;
}

int lamp_radius(void)
{
    int r = g.oil > 0 ? 2 + (g.oil + 199) / 200 : 1;
    if (g.stone) r += 2;
    return r > 9 ? 9 : r;
}

int xp_needed(int lvl) { return 10 * lvl * lvl; }

/* ---- levels ---- */

static Rng level_rng(int depth, int *kind)
{
    Rng r = rng_seed(mix32(g.seed) ^ (uint32_t)depth * 0x9E3779B9u);
    int k = (int)(rng_next(&r) & 1);
    *kind = depth <= 1 ? GEN_ROOMS : k ? GEN_CAVES : GEN_ROOMS;
    return r;
}

int game_level_kind(int depth)
{
    int kind;
    level_rng(depth < 1 ? 1 : depth, &kind);
    return kind;
}

static int free_spot(Level *L, Rng *r, int mindist, int *ox, int *oy)
{
    for (int tries = 0; tries < 4000; tries++) {
        int x = rng_int(r, 1, MW - 2), y = rng_int(r, 1, MH - 2), t = L->map.t[y][x];
        if (t != T_FLOOR && t != T_CORR) continue;
        if (cheb(x, y, L->map.upx, L->map.upy) < mindist) continue;
        if (mon_at(L, x, y) || item_at(L, x, y)) continue;
        *ox = x;
        *oy = y;
        return 1;
    }
    return 0;
}

static Mon *add_mon(Level *L, int type, int x, int y)
{
    for (int i = 0; i < MAXMON; i++) {
        Mon *m = &L->mon[i];
        if (m->alive) continue;
        m->type = type;
        m->x = x;
        m->y = y;
        m->hp = MT[type].hp;
        m->energy = 0;
        m->awake = m->fleeing = 0;
        m->alive = 1;
        return m;
    }
    return 0;
}

static void add_item(Level *L, int type, int x, int y, int n)
{
    if (L->nitem >= MAXITEM) return;
    Item *it = &L->item[L->nitem++];
    it->type = type;
    it->x = x;
    it->y = y;
    it->n = n;
    it->taken = 0;
}

/* Deeper monsters are likelier: the larger of two random picks. */
static int pick_type(Rng *r, int depth)
{
    int list[M_N], n = 0;
    for (int t = 0; t < M_WARDEN; t++)
        if (MT[t].depth <= depth) list[n++] = t;
    int a = rng_int(r, 0, n - 1), b = rng_int(r, 0, n - 1);
    return list[a > b ? a : b];
}

static void populate(Level *L, Rng *r, int depth)
{
    int x, y, n;

    n = 3 + depth + rng_int(r, 0, 3);
    for (int i = 0; i < n; i++)
        if (free_spot(L, r, 8, &x, &y)) add_mon(L, pick_type(r, depth), x, y);

    n = rng_int(r, 2, 4);
    for (int i = 0; i < n; i++)
        if (free_spot(L, r, 2, &x, &y)) add_item(L, I_GOLD, x, y, rng_int(r, 2 + 2 * depth, 6 + 5 * depth));
    n = rng_int(r, depth == 1, 2);
    for (int i = 0; i < n; i++)
        if (free_spot(L, r, 2, &x, &y)) add_item(L, I_DRAUGHT, x, y, 1);
    n = rng_int(r, 1, 2);
    for (int i = 0; i < n; i++)
        if (free_spot(L, r, 2, &x, &y)) add_item(L, I_OIL, x, y, 300);
    if ((depth == 2 || depth == 5) && free_spot(L, r, 2, &x, &y)) add_item(L, I_PICK, x, y, 1);

    if (depth == MAXDEPTH) {
        add_item(L, I_STONE, L->map.downx, L->map.downy, 1);
        for (int k = 0; k < 8; k++) {
            int wx = L->map.downx + DX[k], wy = L->map.downy + DY[k];
            if (passable(&L->map, wx, wy) && !mon_at(L, wx, wy)) {
                add_mon(L, M_WARDEN, wx, wy);
                break;
            }
        }
    }
}

static void make_level(int depth)
{
    Level *L = &g.lv[depth];
    int kind;
    Rng r = level_rng(depth, &kind);

    gen_level(&L->map, &r, kind, -1, depth == MAXDEPTH);
    L->nitem = 0;
    for (int i = 0; i < MAXMON; i++) L->mon[i].alive = 0;
    populate(L, &r, depth);
    L->made = 1;
}

int game_preview(int stage)
{
    int depth = g.depth < 1 ? 1 : g.depth, kind;
    Rng r = level_rng(depth, &kind);

    g.preview = stage;
    if (stage >= 0) gen_level(&g.pmap, &r, kind, stage, depth == MAXDEPTH);
    return gen_stages(kind);
}

/* ---- seeing and the maps ---- */

static void update_fov(void)
{
    Level *L = cur();
    fov_compute(&g.fov, &L->map, g.px, g.py, lamp_radius());
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (g.fov.vis[y][x]) L->map.seen[y][x] = 1;
    g.stat[S_EXAMINED] = g.fov.examined;
    g.stat[S_VISIBLE] = g.fov.visible;
    g.stat[S_RADIUS] = lamp_radius();
}

/* Toward: distance to the player. Flee: the same times -1.2, settled
   again. Downhill then leads away from the player. Settling matters: a
   dead end close by is no longer a low point once its neighbours have
   been compared, so a frightened monster heads for distant ground, even
   slipping past the player, instead of backing into a corner. */
static void compute_maps(void)
{
    Map *m = &cur()->map;

    dmap_expanded = 0;
    dmap_clear(g.toward);
    g.toward[g.py][g.px] = 0;
    dmap_bfs(g.toward, m, 0);
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            g.flee[y][x] = g.toward[y][x] < DINF ? (int16_t)(-(g.toward[y][x] * 12) / 10) : DINF;
    g.stat[S_PASSES] = dmap_relax(g.flee, m);
    g.stat[S_EXPANDED] = dmap_expanded;
}

/* Explore: distance to the nearest known floor next to something unseen. */
void compute_explore(void)
{
    Map *m = &cur()->map;

    dmap_clear(g.explore);
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            if (!m->seen[y][x] || !passable(m, x, y)) continue;
            for (int k = 0; k < 8; k++) {
                int nx = x + DX[k], ny = y + DY[k];
                if (in_map(nx, ny) && !m->seen[ny][nx]) {
                    g.explore[y][x] = 0;
                    break;
                }
            }
        }
    dmap_bfs(g.explore, m, 1);
}

static void enter_level(int depth, int from_above)
{
    g.depth = depth;
    Level *L = cur();
    if (!L->made) make_level(depth);
    g.px = from_above ? L->map.upx : L->map.downx;
    g.py = from_above ? L->map.upy : L->map.downy;
    Mon *m = mon_at(L, g.px, g.py);
    if (m) { /* shove whoever stands on the ladder aside */
        for (int k = 0; k < 8; k++) {
            int nx = g.px + DX[k], ny = g.py + DY[k];
            if (passable(&L->map, nx, ny) && !mon_at(L, nx, ny)) {
                m->x = nx;
                m->y = ny;
                break;
            }
        }
    }
    update_fov();
    compute_maps();
}

/* ---- combat ---- */

static void player_attacks(Mon *m)
{
    const MonType *t = &MT[m->type];

    m->awake = 1;
    if (!rng_chance(&g.rng, 75 + 3 * g.lvl)) {
        say3("You miss the ", t->name, ".");
        return;
    }
    m->hp -= rng_int(&g.rng, 1, 4) + 2 * g.pick + g.lvl / 2;
    if (m->hp > 0) {
        say3("You hit the ", t->name, ".");
        return;
    }
    m->alive = 0;
    say3("You kill the ", t->name, ".");
    g.xp += t->xp;
    while (g.xp >= xp_needed(g.lvl)) {
        g.lvl++;
        g.maxhp += 4;
        g.hp += 4;
        sb_reset();
        sb_add("You feel stronger: level ");
        sb_num(g.lvl);
        sb_add(".");
        say(sb);
    }
}

static void mon_attacks(Mon *m)
{
    const MonType *t = &MT[m->type];

    if (!rng_chance(&g.rng, t->hit - 2 * g.lvl)) {
        say3("The ", t->name, " misses.");
        return;
    }
    g.hp -= rng_int(&g.rng, t->dmin, t->dmax);
    say3("The ", t->name, " hits you.");
    if (g.hp <= 0) {
        g.hp = 0;
        g.state = ST_DEAD;
        g.killer = t->name;
    }
}

/* ---- monsters ---- */

static int free_for_mon(Level *L, int x, int y)
{
    return passable(&L->map, x, y) && !(x == g.px && y == g.py) && !mon_at(L, x, y);
}

/* Step to the lowest neighbour on a Dijkstra map; stay if none is lower. */
static int roll_downhill(Mon *m, DMap d)
{
    Level *L = cur();
    int best = d[m->y][m->x], bx = -1, by = -1;

    for (int k = 0; k < 8; k++) {
        int nx = m->x + DX[k], ny = m->y + DY[k];
        if (free_for_mon(L, nx, ny) && d[ny][nx] < best) {
            best = d[ny][nx];
            bx = nx;
            by = ny;
        }
    }
    if (bx < 0) return 0;
    m->x = bx;
    m->y = by;
    return 1;
}

static void mon_act(Mon *m)
{
    const MonType *t = &MT[m->type];
    int d = g.toward[m->y][m->x];
    int adjacent = cheb(m->x, m->y, g.px, g.py) == 1;

    if (!m->awake) {
        /* Wakes when it is in your light, or when you come close. */
        if ((g.fov.vis[m->y][m->x] && rng_chance(&g.rng, 50)) || d <= 3 * STEP) m->awake = 1;
        else return;
    }
    if (t->flags & F_FLEES) {
        if (m->hp * 3 <= t->hp) m->fleeing = 1;
        else if (m->hp * 3 >= t->hp * 2) m->fleeing = 0;
    }
    if ((t->flags & F_ERRATIC) && rng_chance(&g.rng, 50)) {
        int k = rng_int(&g.rng, 0, 7);
        if (adjacent && m->x + DX[k] == g.px && m->y + DY[k] == g.py) mon_attacks(m);
        else if (free_for_mon(cur(), m->x + DX[k], m->y + DY[k])) { m->x += DX[k]; m->y += DY[k]; }
        return;
    }
    if (m->fleeing) {
        if (!roll_downhill(m, g.flee) && adjacent) mon_attacks(m); /* cornered */
        return;
    }
    if (adjacent) {
        mon_attacks(m);
        return;
    }
    roll_downhill(m, g.toward);
}

/* Every so often something wanders in, far off and out of sight. */
static void wander_in(void)
{
    Level *L = cur();
    for (int tries = 0; tries < 200; tries++) {
        int x = rng_int(&g.rng, 1, MW - 2), y = rng_int(&g.rng, 1, MH - 2);
        if (!free_for_mon(L, x, y) || g.fov.vis[y][x] || g.toward[y][x] < 20 * STEP) continue;
        Mon *m = add_mon(L, pick_type(&g.rng, g.depth), x, y);
        if (m) m->awake = 1;
        return;
    }
}

/* Everyone else's turn. Speed works as energy: a monster gains its speed
   each turn and acts once for every 100, so a bat (200) acts twice and a
   troll (60) skips two turns in five. */
static void world_turn(void)
{
    Level *L = cur();

    g.turn++;
    if (g.oil > 0) {
        g.oil--;
        if (g.oil == 0) say("Your lamp gutters out.");
        else if (g.oil == 100) say("Your lamp is running low.");
    }
    if (g.turn % 12 == 0 && g.hp < g.maxhp) g.hp++;
    compute_maps();

    for (int i = 0; i < MAXMON && g.state == ST_PLAY; i++) {
        Mon *m = &L->mon[i];
        if (!m->alive) continue;
        const MonType *t = &MT[m->type];
        if ((t->flags & F_REGEN) && g.turn % 4 == 0 && m->hp < t->hp) m->hp++;
        m->energy += t->speed;
        while (m->energy >= 100 && g.state == ST_PLAY) {
            m->energy -= 100;
            mon_act(m);
        }
    }
    if (g.turn % 100 == 0) wander_in();
    update_fov();

    int awake = 0, alive = 0;
    for (int i = 0; i < MAXMON; i++) {
        alive += L->mon[i].alive;
        awake += L->mon[i].alive && L->mon[i].awake;
    }
    g.stat[S_AWAKE] = awake;
    g.stat[S_MONSTERS] = alive;
    g.stat[S_TURN] = g.turn;
}

/* ---- the player ---- */

static void pick_up(void)
{
    Item *it;
    while ((it = item_at(cur(), g.px, g.py)) != 0) {
        it->taken = 1;
        switch (it->type) {
        case I_GOLD:
            g.gold += it->n;
            sb_reset();
            sb_add("You find ");
            sb_num(it->n);
            sb_add(" gold.");
            say(sb);
            break;
        case I_DRAUGHT:
            g.draughts++;
            say("You find a healing draught.");
            break;
        case I_OIL:
            g.oil = g.oil + it->n > 1000 ? 1000 : g.oil + it->n;
            say("You refill your lamp.");
            break;
        case I_PICK:
            g.pick++;
            say("You find a sturdier pick.");
            break;
        case I_STONE:
            g.stone = 1;
            say("You take the glowstone. It lights the rock around you. Now climb out!");
            break;
        }
    }
}

static int player_move(int dx, int dy)
{
    Level *L = cur();
    int nx = g.px + dx, ny = g.py + dy;
    Mon *m = mon_at(L, nx, ny);

    if (m) {
        player_attacks(m);
        return 1;
    }
    if (!passable(&L->map, nx, ny)) return 0;
    g.px = nx;
    g.py = ny;
    pick_up();
    if (L->map.t[ny][nx] == T_DOWN) say("There is a ladder down here.");
    if (L->map.t[ny][nx] == T_UP) say(g.depth == 1 ? "The ladder up leads out of the mine." : "There is a ladder up here.");
    return 1;
}

static int monster_in_sight(void)
{
    Level *L = cur();
    for (int i = 0; i < MAXMON; i++)
        if (L->mon[i].alive && g.fov.vis[L->mon[i].y][L->mon[i].x]) {
            say3("You see a ", MT[L->mon[i].type].name, ".");
            return 1;
        }
    return 0;
}

/* Walk downhill on the explore map until something happens. */
static void explore(void)
{
    for (int steps = 0; steps < 500 && g.state == ST_PLAY; steps++) {
        if (monster_in_sight()) return;
        compute_explore();
        if (g.explore[g.py][g.px] >= DINF) {
            say(steps ? "Done exploring." : "Nothing left to explore here.");
            return;
        }
        int best = g.explore[g.py][g.px], bk = -1;
        for (int k = 0; k < 8; k++) {
            int nx = g.px + DX[k], ny = g.py + DY[k];
            if (in_map(nx, ny) && g.explore[ny][nx] < best && !mon_at(cur(), nx, ny)) {
                best = g.explore[ny][nx];
                bk = k;
            }
        }
        if (bk < 0) {
            say("The way on is blocked.");
            return;
        }
        int hp = g.hp, len = g.msglen;
        player_move(DX[bk], DY[bk]);
        world_turn();
        if (g.msglen != len || g.hp < hp) return;
    }
}

static void start(void)
{
    g.state = ST_PLAY;
    g.hp = g.maxhp = 20;
    g.lvl = 1;
    g.oil = 600;
    g.draughts = 1;
    enter_level(1, 1);
    say("You climb down into the old mine. The glowstone lies on depth 8.");
}

void game_init(uint32_t seed)
{
    uint8_t *p = (uint8_t *)&g;
    int debug = g.debug;
    for (unsigned i = 0; i < sizeof g; i++) p[i] = 0;
    g.seed = seed;
    g.rng = rng_seed(seed ^ 0xA5A5A5A5u);
    g.state = ST_TITLE;
    g.preview = -1;
    g.debug = debug;
}

void game_key(int key)
{
    if (g.state == ST_TITLE) {
        if (key == K_START) start();
        return;
    }
    if (g.state != ST_PLAY) {
        if (key == K_START) {
            game_init(g.seed);
            start();
        }
        return;
    }

    g.msglen = 0;
    g.msg[0] = 0;
    int took = 0, tile = cur()->map.t[g.py][g.px];

    if (key >= K_N && key <= K_NW) {
        took = player_move(DX[key], DY[key]);
    } else if (key == K_WAIT) {
        took = 1;
    } else if (key == K_DOWN) {
        if (tile != T_DOWN) {
            say("There is no ladder down here.");
        } else {
            enter_level(g.depth + 1, 1);
            sb_reset();
            sb_add("You climb down to depth ");
            sb_num(g.depth);
            sb_add(".");
            say(sb);
            took = 1;
        }
    } else if (key == K_UP) {
        if (tile != T_UP) {
            say("There is no ladder up here.");
        } else if (g.depth == 1) {
            if (g.stone) g.state = ST_WON;
            else say("You will not leave without the glowstone.");
        } else {
            enter_level(g.depth - 1, 0);
            sb_reset();
            sb_add("You climb up to depth ");
            sb_num(g.depth);
            sb_add(".");
            say(sb);
            took = 1;
        }
    } else if (key == K_QUAFF) {
        if (!g.draughts) {
            say("You have no draughts.");
        } else {
            g.draughts--;
            g.hp += 6 + g.maxhp / 4;
            if (g.hp > g.maxhp) g.hp = g.maxhp;
            say("You drink a draught and feel better.");
            took = 1;
        }
    } else if (key == K_EXPLORE) {
        explore();
    }
    if (took) world_turn();
}
