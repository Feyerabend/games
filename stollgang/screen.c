/*
 * screen.c - compose the 80 x 24 screen: message line, map, status.
 */
#include "screen.h"

Cell scr[SROWS][SCOLS];

static void put(int r, int c, int ch, int fg, int bg)
{
    if (r < 0 || c < 0 || r >= SROWS || c >= SCOLS) return;
    scr[r][c].ch = (uint16_t)ch;
    scr[r][c].fg = (uint8_t)fg;
    scr[r][c].bg = (uint8_t)bg;
}

static int text(int r, int c, const char *s, int fg)
{
    while (*s && c < SCOLS) put(r, c++, (unsigned char)*s++, fg, 0);
    return c;
}

static int num(int r, int c, int n, int fg)
{
    char t[12];
    int i = 0;
    if (n < 0) { put(r, c++, '-', fg, 0); n = -n; }
    do t[i++] = (char)('0' + n % 10); while ((n /= 10) && i < 11);
    while (i) put(r, c++, t[--i], fg, 0);
    return c;
}

static int len(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void centre(int r, const char *s, int fg) { text(r, (SCOLS - len(s)) / 2, s, fg); }

static void clear(void)
{
    for (int r = 0; r < SROWS; r++)
        for (int c = 0; c < SCOLS; c++) put(r, c, ' ', C_WHITE, 0);
}

/* A wall is drawn only where it borders open ground; solid rock stays blank. */
static int wall_face(const Map *m, int x, int y)
{
    for (int k = 0; k < 8; k++)
        if (passable(m, x + DX[k], y + DY[k])) return 1;
    return 0;
}

static int tile_glyph(const Map *m, int x, int y, int lit, int *fg)
{
    switch (m->t[y][x]) {
    case T_WALL:  *fg = lit ? C_WALL : C_MEMWALL; return '#';
    case T_FLOOR: *fg = lit ? C_FLOOR : C_MEM; return '.';
    case T_CORR:  *fg = lit ? C_DIM : C_MEM; return '.';
    case T_DOOR:  *fg = lit ? C_BROWN : C_MEM; return '+';
    case T_DOWN:  *fg = lit ? C_WHITE : C_MEM; return '>';
    case T_UP:    *fg = lit ? C_WHITE : C_MEM; return '<';
    }
    *fg = C_WHITE;
    return '?';
}

static const int ITEM_GLYPH[] = { '$', '!', '~', ')', '*' };
static const int ITEM_COL[] = { C_YELLOW, C_RED, C_ORANGE, C_CYAN, C_YELLOW };

static void draw_preview(void)
{
    const Map *m = &g.pmap;
    int stages = game_preview(g.preview), kind = m->kind;

    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            int fg, ch = tile_glyph(m, x, y, 1, &fg);
            int bg = m->region[y][x] ? C_REGION + m->region[y][x] % 16 : 0;
            if (m->t[y][x] == T_WALL && !wall_face(m, x, y)) ch = ' ';
            put(1 + y, x, ch, fg, bg);
        }
    int c = text(0, 0, kind == GEN_ROOMS ? "Rooms " : "Caves ", C_YELLOW);
    c = num(0, c, g.preview + 1, C_YELLOW);
    c = text(0, c, "/", C_YELLOW);
    c = num(0, c, stages, C_YELLOW);
    c = text(0, c, ": ", C_YELLOW);
    text(0, c, gen_stage_name(kind, g.preview), C_WHITE);
}

static void heat_range(DMap d, const Map *m, int reveal, int *lo, int *hi)
{
    *lo = DINF;
    *hi = -DINF;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            if (!passable(m, x, y) || d[y][x] >= DINF) continue;
            if (!reveal && !m->seen[y][x]) continue;
            if (d[y][x] < *lo) *lo = d[y][x];
            if (d[y][x] > *hi) *hi = d[y][x];
        }
}

static void draw_map(void)
{
    Level *L = cur();
    const Map *m = &L->map;
    int reveal = g.debug & DBG_REVEAL;
    int16_t (*ov)[MW] = 0;
    int lo = 0, hi = 1;

    if (g.debug & DBG_EXPLORE) { compute_explore(); ov = g.explore; }
    else if (g.debug & DBG_FLEE) ov = g.flee;
    else if (g.debug & DBG_TOWARD) ov = g.toward;
    if (ov) heat_range(ov, m, reveal, &lo, &hi);
    if (hi <= lo) hi = lo + 1;

    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            int vis = g.fov.vis[y][x], known = vis || m->seen[y][x] || reveal;
            int ch = ' ', fg = C_WHITE, bg = 0;
            if (known) {
                ch = tile_glyph(m, x, y, vis, &fg);
                if (m->t[y][x] == T_WALL && !wall_face(m, x, y)) ch = ' ';
                if (ov && passable(m, x, y) && ov[y][x] < DINF) {
                    int v = ov[y][x], steps = (v < 0 ? -v : v) / STEP;
                    bg = C_HEAT + (v - lo) * 15 / (hi - lo);
                    ch = '0' + steps % 10;
                    fg = C_WHITE;
                }
                Item *it = item_at(L, x, y);
                if (it) {
                    ch = ITEM_GLYPH[it->type];
                    fg = vis ? ITEM_COL[it->type] : C_MEM;
                }
            }
            if (g.debug & DBG_FOV) {
                if (vis) bg = C_LIT;
                else if (g.fov.touched[y][x]) bg = C_TOUCHED;
            }
            if ((g.debug & DBG_REGIONS) && m->region[y][x] && known)
                bg = C_REGION + m->region[y][x] % 16;
            put(1 + y, x, ch, fg, bg);
        }

    for (int i = 0; i < MAXMON; i++) {
        const Mon *mo = &L->mon[i];
        if (!mo->alive || !(g.fov.vis[mo->y][mo->x] || reveal)) continue;
        put(1 + mo->y, mo->x, MT[mo->type].glyph, MT[mo->type].col, scr[1 + mo->y][mo->x].bg);
    }
    put(1 + g.py, g.px, '@', g.stone ? C_YELLOW : C_WHITE, scr[1 + g.py][g.px].bg);
}

static void draw_message(void)
{
    if (g.msglen <= SCOLS) {
        text(0, 0, g.msg, C_WHITE);
        return;
    }
    /* Too long for one line: keep the end, which is the latest news. */
    text(0, 0, "..", C_DIM);
    text(0, 2, g.msg + g.msglen - (SCOLS - 2), C_WHITE);
}

static void draw_status(void)
{
    int r = 22, c = 0;

    c = text(r, c, "Depth ", C_DIM);
    c = num(r, c, g.depth, C_WHITE);
    c = text(r, c, "  HP ", C_DIM);
    c = num(r, c, g.hp, g.hp * 3 <= g.maxhp ? C_RED : C_WHITE);
    c = text(r, c, "/", C_DIM);
    c = num(r, c, g.maxhp, C_WHITE);
    c = text(r, c, "  Lv ", C_DIM);
    c = num(r, c, g.lvl, C_WHITE);
    c = text(r, c, "  Gold ", C_DIM);
    c = num(r, c, g.gold, C_YELLOW);
    c = text(r, c, "  Draughts ", C_DIM);
    c = num(r, c, g.draughts, C_RED);
    c = text(r, c, "  Lamp ", C_DIM);
    for (int i = 0; i < 10; i++) put(r, c++, i * 100 < g.oil ? '=' : '-', i * 100 < g.oil ? C_ORANGE : C_MEM, 0);
    if (g.stone) c = text(r, c, "  *glowstone*", C_YELLOW);
    c = text(r, c, "  T ", C_DIM);
    num(r, c, g.turn, C_DIM);
}

static void draw_hint(void)
{
    int r = 23, c = 0;

    if (g.debug & DBG_EXPLORE) {
        text(r, 0, "explore map: steps to the edge of what you know; x walks downhill", C_CYAN);
    } else if (g.debug & DBG_FLEE) {
        c = text(r, 0, "flee map: distance x -1.2, settled in ", C_CYAN);
        c = num(r, c, g.stat[S_PASSES], C_WHITE);
        text(r, c, " sweeps; a frightened goblin walks downhill", C_CYAN);
    } else if (g.debug & DBG_TOWARD) {
        c = text(r, 0, "distance to you, steps mod 10: ", C_CYAN);
        c = num(r, c, g.stat[S_EXPANDED], C_WHITE);
        text(r, c, " cells searched; monsters walk downhill", C_CYAN);
    } else if (g.debug & DBG_FOV) {
        c = text(r, 0, "shadowcasting: ", C_CYAN);
        c = num(r, c, g.fov.examined, C_WHITE);
        c = text(r, c, " cells examined, ", C_CYAN);
        c = num(r, c, g.fov.visible, C_WHITE);
        c = text(r, c, " visible, lamp radius ", C_CYAN);
        num(r, c, lamp_radius(), C_WHITE);
    } else if (g.debug & DBG_REGIONS) {
        text(r, 0, cur()->map.kind == GEN_ROOMS ? "generator layer: the leaves of the BSP tree"
                                                : "generator layer: the caves found by flood fill", C_CYAN);
    } else if (g.debug & DBG_REVEAL) {
        text(r, 0, "the whole level, monsters included", C_CYAN);
    } else {
        text(r, 0, "arrows/hjklyubn move  x explore  q drink  > < ladders  1-6 overlays  ? panel", C_DIM);
    }
}

static void draw_box(int top, int h)
{
    for (int r = top; r < top + h; r++)
        for (int c = 14; c < 66; c++) {
            int edge_r = r == top || r == top + h - 1, edge_c = c == 14 || c == 65;
            put(r, c, edge_r && edge_c ? '+' : edge_r ? '-' : edge_c ? '|' : ' ', C_DIM, 0);
        }
}

static void draw_title(void)
{
    static const uint16_t name[] = { 'S', ' ', 'T', ' ', 'O', ' ', 'L', ' ', 'L', ' ', 'G', ' ',
                                     0xC5, ' ', 'N', ' ', 'G' };
    int n = (int)(sizeof name / sizeof *name);
    for (int i = 0; i < n; i++) put(4, (SCOLS - n) / 2 + i, name[i], C_YELLOW, 0);
    centre(6, "an old mine, eight levels deep, built anew from one number", C_DIM);
    centre(9, "Somewhere on depth 8 lies the glowstone.", C_WHITE);
    centre(10, "Bring it up the ladders and out of the mine.", C_WHITE);
    centre(13, "move   arrows, or h j k l  y u b n for diagonals", C_DIM);
    centre(14, "x explore    q drink a draught    > < climb ladders", C_DIM);
    centre(15, "your lamp burns oil; the darker it gets, the less you see", C_DIM);
    centre(18, "press Enter to climb down", C_GREEN);
    int c = text(20, 33, "mine no. ", C_DIM);
    num(20, c, (int)g.seed, C_WHITE);
}

void screen_draw(void)
{
    clear();
    if (g.preview >= 0) {
        draw_preview();
        if (g.state != ST_TITLE) draw_status();
        text(23, 0, "the level as the generator left it at this stage; play resumes on any key", C_CYAN);
        return;
    }
    if (g.state == ST_TITLE) {
        draw_title();
        return;
    }
    draw_map();
    draw_message();
    draw_status();
    draw_hint();

    if (g.state == ST_DEAD) {
        draw_box(7, 8);
        centre(8, "R. I. P.", C_RED);
        int c = text(10, 18, "Killed by a ", C_WHITE);
        c = text(10, c, g.killer ? g.killer : "mishap", C_WHITE);
        c = text(10, c, " on depth ", C_WHITE);
        num(10, c, g.depth, C_WHITE);
        c = text(11, 18, "with ", C_DIM);
        c = num(11, c, g.gold, C_YELLOW);
        c = text(11, c, " gold, after ", C_DIM);
        c = num(11, c, g.turn, C_DIM);
        text(11, c, " turns.", C_DIM);
        centre(13, "Enter: the same mine again    N: another mine", C_GREEN);
    } else if (g.state == ST_WON) {
        draw_box(7, 8);
        centre(8, "DAYLIGHT", C_YELLOW);
        centre(10, "You climb out of the mine with the glowstone.", C_WHITE);
        int c = text(11, 24, "Gold ", C_DIM);
        c = num(11, c, g.gold, C_YELLOW);
        c = text(11, c, ", turns ", C_DIM);
        num(11, c, g.turn, C_DIM);
        centre(13, "Enter: the same mine again    N: another mine", C_GREEN);
    }
}
