/*
 * draw.c - the isometric renderer.
 *
 * Painter's algorithm: tiles are drawn from the back of the view to the
 * front, one diagonal at a time (i + j = 0, 1, 2 ...). Anything drawn
 * later covers what was drawn earlier, so a tall building hides the
 * tiles behind it without any depth test. Rotating the view only changes
 * which map tile sits at view position (i, j).
 */
#include "draw.h"
#include "anim.h"

View V;

static const int D4X[4] = { 1, 0, -1, 0 };
static const int D4Y[4] = { 0, 1, 0, -1 };

/* ---- coordinates ---- */

void map_to_view(float fx, float fy, float *u, float *v)
{
    switch (V.rot & 3) {
    case 0: *u = fx; *v = fy; break;
    case 1: *u = fy; *v = (float)N - fx; break;
    case 2: *u = (float)N - fx; *v = (float)N - fy; break;
    default: *u = (float)N - fy; *v = fx; break;
    }
}

void view_to_map(float u, float v, float *fx, float *fy)
{
    switch (V.rot & 3) {
    case 0: *fx = u; *fy = v; break;
    case 1: *fx = (float)N - v; *fy = u; break;
    case 2: *fx = (float)N - u; *fy = (float)N - v; break;
    default: *fx = v; *fy = (float)N - u; break;
    }
}

static void view_tile(int i, int j, int *x, int *y)
{
    switch (V.rot & 3) {
    case 0: *x = i; *y = j; break;
    case 1: *x = N - 1 - j; *y = i; break;
    case 2: *x = N - 1 - i; *y = N - 1 - j; break;
    default: *x = j; *y = N - 1 - i; break;
    }
}

/* Screen x grows with i - j, screen y with i + j: a 2:1 diamond grid. */
void project(float fx, float fy, float z, int *sx, int *sy)
{
    float u, v;
    map_to_view(fx, fy, &u, &v);
    *sx = (int)((u - v) * 16.0f) + V.ox;
    *sy = (int)((u + v) * 8.0f - z) + V.oy;
}

void view_init(void)
{
    V.rot = 0;
    V.ox = FB_W / 2;
    V.oy = FB_H / 2 - N * 8 + 24;
    V.overlay = OV_NONE;
    V.limit = -1;
    V.hover = -1;
    V.tod = 0.35f;
}

void view_pan(int dx, int dy)
{
    V.ox += dx;
    V.oy += dy;
}

/* Turn a quarter, keeping the map point at the centre of the screen. */
void view_rotate(int dir)
{
    float a = (float)(FB_W / 2 - V.ox) / 16.0f, b = (float)(FB_H / 2 + 20 - V.oy) / 8.0f;
    float u = (a + b) / 2, v = (b - a) / 2, fx, fy;
    view_to_map(u, v, &fx, &fy);
    V.rot = (V.rot + dir + 4) & 3;
    map_to_view(fx, fy, &u, &v);
    V.ox = FB_W / 2 - (int)((u - v) * 16.0f);
    V.oy = FB_H / 2 + 20 - (int)((u + v) * 8.0f);
}

/* Day and night: a smooth rise from the triangle wave of the clock. */
void view_tick(float dt)
{
    V.time += dt;
    if (C.speed > 0) V.tod += dt / 64.0f;
    if (V.tod >= 1.0f) V.tod -= 1.0f;
    float s = 1.0f - 2.0f * (V.tod > 0.5f ? V.tod - 0.5f : 0.5f - V.tod); /* 1 at noon */
    float t = (s - 0.25f) / 0.35f;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    t = t * t * (3 - 2 * t);
    V.light = V.dayonly ? 1.0f : 0.22f + 0.78f * t;
}

int pick(int px, int py)
{
    if (px < 0 || py < 0 || px >= FB_W || py >= FB_H) return -1;
    return (int)idb[py][px] - 1;
}

/* Darken toward a blue night. */
uint32_t lit(uint32_t c)
{
    int f = (int)(V.light * 256.0f);
    return rgb(red(c) * f >> 8, green(c) * f >> 8, blue(c) * (f + (256 - f) / 3) >> 8);
}

static int night(void) { return V.light < 0.55f; }

/* ---- colours ---- */

static uint32_t ramp(float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    if (t < 0.33f) return mix(rgb(40, 70, 170), rgb(40, 170, 90), (int)(t / 0.33f * 256));
    if (t < 0.66f) return mix(rgb(40, 170, 90), rgb(235, 210, 60), (int)((t - 0.33f) / 0.33f * 256));
    return mix(rgb(235, 210, 60), rgb(220, 50, 40), (int)((t - 0.66f) / 0.34f * 256));
}

static const uint32_t RES_WALL[4] = { 0xFFC8DCE6, 0xFFAABED2, 0xFFE1EBF0, 0xFF8CAAC8 };
static const uint32_t RES_ROOF[4] = { 0xFF323CAA, 0xFF645A5A, 0xFF3C5A96, 0xFF506E3C };
static const uint32_t COM_WALL[4] = { 0xFFD2BEAA, 0xFFBE9678, 0xFFD2C8C8, 0xFFA0785A };
static const uint32_t IND_WALL[3] = { 0xFF6E8296, 0xFF828282, 0xFF5A8CA0 };
static const uint32_t AWNING[4] = { 0xFF3C3CDC, 0xFF3CB4DC, 0xFF64B43C, 0xFFB45AB4 };

/* ---- pieces ---- */

/* A box standing on (cx, base): walls, then the roof face. */
static void box(int cx, int base, int a, int h, uint32_t wall)
{
    uint32_t c = lit(wall);
    r_walls(cx, base - h, a, h, shade(c, 225), shade(c, 165));
    r_diamond(cx, base - h, a, mix(c, lit(rgb(255, 255, 255)), 40));
}

static void windows(int cx, int base, int a, int h, int spacing, int salt)
{
    uint32_t glass = lit(rgb(70, 95, 130)), dark = rgb(18, 22, 34), glow = rgb(255, 214, 120);
    int on = night(), slot = (int)(V.time / 9.0f);
    for (int side = 0; side < 2; side++)
        for (int k = 0; 2 + 3 * k < a - 1; k++) {
            int x = side ? cx + 1 + 3 * k : cx - a + 2 + 3 * k;
            int top = side ? base - h + a / 2 - (x - cx) / 2 : base - h + (x - (cx - a)) / 2;
            for (int y = top + 3, row = 0; y < top + h - 2; y += spacing, row++) {
                uint32_t c = glass;
                if (on) c = (hash3((uint32_t)salt, (uint32_t)(side * 64 + k), (uint32_t)(row + slot * 131)) & 3) ? glow : dark;
                r_pixel(x, y, c);
                r_pixel(x, y + 1, c);
            }
        }
}

static void pyramid_roof(int cx, int top, int a, int rh, uint32_t roof)
{
    uint32_t c = lit(roof);
    int ax = cx, ay = top - rh;
    r_tri(cx - a, top, cx, top - a / 2, ax, ay, shade(c, 255));
    r_tri(cx, top - a / 2, cx + a, top, ax, ay, shade(c, 235));
    r_tri(cx - a, top, cx, top + a / 2, ax, ay, shade(c, 205));
    r_tri(cx, top + a / 2, cx + a, top, ax, ay, shade(c, 150));
}

static void tree(int x, int base, int size, uint32_t leaf)
{
    uint32_t c = lit(leaf);
    r_vspan(x, base - 1, base + 2, lit(rgb(90, 60, 35)));
    r_tri(x - size, base, x, base, x, base - size * 2 - 1, shade(c, 255));
    r_tri(x, base, x + size, base, x, base - size * 2 - 1, shade(c, 175));
}

static void trees(int cx, int cy, int seed, int count)
{
    int px[4], py[4], n = 0;
    for (int k = 0; k < count && n < 4; k++) {
        uint32_t h = hash3((uint32_t)seed, (uint32_t)k, 7u);
        int dx = (int)(h % 19) - 9, dy = (int)(h >> 8) % 9 - 4;
        if ((dx < 0 ? -dx : dx) + 2 * (dy < 0 ? -dy : dy) > 11) continue;
        px[n] = cx + dx;
        py[n++] = cy + dy + 2;
    }
    /* back to front inside the tile too */
    for (int a = 0; a < n; a++)
        for (int b = a + 1; b < n; b++)
            if (py[b] < py[a]) {
                int t = py[a]; py[a] = py[b]; py[b] = t;
                t = px[a]; px[a] = px[b]; px[b] = t;
            }
    for (int k = 0; k < n; k++)
        tree(px[k], py[k], 3 + (int)(hash3((uint32_t)seed, (uint32_t)k, 9u) % 2), rgb(46, 112, 52));
}

/* A neighbour's direction on screen: offset of the shared edge's middle. */
static void edge_offset(int x, int y, int k, int *dx, int *dy)
{
    float u0, v0, u1, v1;
    map_to_view((float)x + 0.5f, (float)y + 0.5f, &u0, &v0);
    map_to_view((float)(x + D4X[k]) + 0.5f, (float)(y + D4Y[k]) + 0.5f, &u1, &v1);
    int di = (int)(u1 - u0 + (u1 > u0 ? 0.5f : -0.5f)), dj = (int)(v1 - v0 + (v1 > v0 ? 0.5f : -0.5f));
    *dx = di * 8 - dj * 8;
    *dy = di * 4 + dj * 4;
}

static void road(int x, int y, int cx, int cy)
{
    uint32_t mark = lit(rgb(225, 215, 150));
    int links = 0;
    for (int k = 0; k < 4; k++) {
        int nx = x + D4X[k], ny = y + D4Y[k];
        int out = !on_map(nx, ny);
        if (!out && C.t[ny][nx].kind != K_ROAD) continue;
        links++;
        int ex, ey;
        edge_offset(x, y, k, &ex, &ey);
        for (int s = 2; s <= 6; s += 2) r_pixel(cx + ex * s / 8, cy + ey * s / 8, mark);
    }
    if (!links) r_pixel(cx, cy, mark);
    if (night() && (hash3((uint32_t)x, (uint32_t)y, 3u) & 1)) {
        int lx = cx + 6, ly = cy - 1;
        r_vspan(lx, ly - 5, ly, rgb(60, 60, 60));
        for (int dy = -4; dy <= 4; dy++)
            for (int dx = -7; dx <= 7; dx++) {
                int d = dx * dx / 4 + dy * dy;
                if (d < 16) r_add(lx + dx, ly + 1 + dy / 2, rgb(255, 170, 70), (16 - d) * 7);
            }
        r_pixel(lx, ly - 6, rgb(255, 230, 160));
    }
}

static void power_line(int x, int y, int cx, int cy)
{
    uint32_t pole = lit(rgb(110, 95, 80)), wire = lit(rgb(40, 40, 40));
    r_vspan(cx, cy - 13, cy + 1, pole);
    r_rect(cx - 3, cy - 13, 7, 1, pole);
    for (int k = 0; k < 4; k++) {
        int nx = x + D4X[k], ny = y + D4Y[k];
        if (!on_map(nx, ny)) continue;
        int nk = C.t[ny][nx].kind;
        if (nk != K_LINE && nk != K_PLANT) continue;
        int ex, ey;
        edge_offset(x, y, k, &ex, &ey);
        int dh = ((int)C.t[ny][nx].h - (int)C.t[y][x].h) * HU / 2;
        r_line(cx, cy - 13, cx + ex, cy - 12 + ey - dh, wire);
    }
}

/* Returns the height of what was drawn, for the no-power marker. */
static int building(const Tile *t, int cx, int cy, int salt)
{
    int v = t->variant;
    switch (t->kind) {
    case K_RES:
        if (t->level == 1) {
            box(cx, cy + 2, 8, 6, RES_WALL[v & 3]);
            pyramid_roof(cx, cy + 2 - 6, 8, 6, RES_ROOF[(v >> 2) & 3]);
            if (v & 16) tree(cx + 10, cy + 2, 3, rgb(60, 130, 60));
            return 14;
        }
        if (t->level == 2) {
            box(cx, cy + 1, 11, 11, RES_WALL[v & 3]);
            windows(cx, cy + 1, 11, 11, 5, salt);
            pyramid_roof(cx, cy + 1 - 11, 11, 5, RES_ROOF[(v >> 2) & 3]);
            return 18;
        }
        box(cx, cy, 12, 28, RES_WALL[v & 3]);
        windows(cx, cy, 12, 28, 4, salt);
        return 30;
    case K_COM:
        if (t->level == 1) {
            box(cx, cy + 1, 12, 9, COM_WALL[v & 3]);
            r_walls(cx, cy + 1 - 9, 12, 2, lit(AWNING[(v >> 2) & 3]), shade(lit(AWNING[(v >> 2) & 3]), 180));
            windows(cx, cy + 1, 12, 9, 5, salt);
            return 11;
        }
        if (t->level == 2) {
            box(cx, cy, 11, 22, COM_WALL[v & 3]);
            windows(cx, cy, 11, 22, 3, salt);
            return 24;
        }
        box(cx, cy, 9, 46, mix(COM_WALL[v & 3], rgb(120, 150, 190), 140));
        windows(cx, cy, 9, 46, 3, salt);
        r_vspan(cx, cy - 46 - 4 - 9, cy - 46 - 4, lit(rgb(170, 170, 170)));
        if (night() && ((int)(V.time * 2) & 1)) r_pixel(cx, cy - 46 - 4 - 10, rgb(255, 40, 40));
        return 56;
    case K_IND: {
        uint32_t w = IND_WALL[v % 3];
        if (t->level == 1) {
            box(cx, cy + 1, 13, 7, w);
            box(cx + 4, cy - 6, 3, 3, rgb(90, 90, 90));
            return 10;
        }
        box(cx - 4, cy + 3, 6, 8, rgb(150, 150, 140));   /* tank */
        box(cx, cy, t->level == 2 ? 12 : 14, t->level == 2 ? 10 : 13, w);
        box(cx, cy - 2, 2, t->level == 2 ? 26 : 32, rgb(120, 70, 60));
        return t->level == 2 ? 28 : 34;
    }
    case K_PLANT:
        box(cx, cy, 13, 12, rgb(160, 160, 165));
        for (int s = 0; s < 36; s += 6) box(cx, cy - 2 - s, 3, 6, (s / 6) & 1 ? rgb(230, 230, 230) : rgb(200, 50, 40));
        return 38;
    }
    return 0;
}

/* ---- one tile ---- */

static float overlay_value(const Tile *t, int x, int y, int order, int *show)
{
    *show = 1;
    switch (V.overlay) {
    case OV_POWER:
        if (t->kind == K_PLANT) return 1.0f;
        if (is_zone(t->kind) || t->kind == K_ROAD || t->kind == K_LINE || t->kind == K_PARK)
            return t->powered ? 0.6f : 0.95f;
        *show = 0;
        return 0;
    case OV_POLLUTION: return C.pol[y][x] / 90.0f;
    case OV_VALUE: return C.val[y][x] / 200.0f;
    case OV_TRAFFIC:
        if (t->kind != K_ROAD) { *show = 0; return 0; }
        return (float)t->traffic / 250.0f;
    case OV_COMMUTE:
        if (t->kind != K_ROAD && !is_zone(t->kind)) { *show = 0; return 0; }
        return t->commute == FAR_AWAY ? 1.0f : (float)t->commute / 40.0f;
    case OV_ORDER: return (float)order / (float)(N * N);
    }
    *show = 0;
    return 0;
}

static void draw_tile(int i, int j, int x, int y, int order)
{
    const Tile *t = &C.t[y][x];
    int sx = (i - j) * 16 + V.ox;
    int top = (i + j) * 8 + V.oy - t->h * HU;
    int cx = sx, cy = top + 8;

    if (sx + 16 < 0 || sx - 16 >= FB_W || cy - 64 >= FB_H || cy + 8 + (t->h + 1) * HU < 0) {
        V.culled++;
        return;
    }
    V.drawn++;
    r_id = (uint16_t)(y * N + x + 1);

    /* The column below the tile, down to the neighbours in front. */
    int fl = -1, fr = -1, nx, ny;
    if (j + 1 < N) { view_tile(i, j + 1, &nx, &ny); fl = C.t[ny][nx].h; }
    if (i + 1 < N) { view_tile(i + 1, j, &nx, &ny); fr = C.t[ny][nx].h; }
    uint32_t rock = lit(rgb(150, 118, 84));
    int dl = (t->h - fl) * HU, dr = (t->h - fr) * HU;
    /* The two walls can differ in depth, so each is drawn on its own:
       vertical spans whose top steps down one pixel every two columns. */
    for (int px = cx - 16; px < cx && dl > 0; px++) {
        int yt = cy + (px - (cx - 16)) / 2;
        r_vspan(px, yt, yt + dl + 1, shade(rock, 230));
    }
    for (int px = cx; px < cx + 16 && dr > 0; px++) {
        int yt = cy + 8 - (px - cx) / 2;
        r_vspan(px, yt, yt + dr + 1, shade(rock, 165));
    }
    /* terrace lines, one per level, on both walls */
    for (int lv = 1; lv * HU < (dl > dr ? dl : dr); lv++) {
        for (int px = cx - 16; px < cx; px++)
            if (lv * HU < dl) r_pixel(px, cy + (px - (cx - 16)) / 2 + lv * HU, shade(rock, 180));
        for (int px = cx; px < cx + 16; px++)
            if (lv * HU < dr) r_pixel(px, cy + 8 - (px - cx) / 2 + lv * HU, shade(rock, 120));
    }

    /* The top. */
    uint32_t ground;
    switch (t->kind) {
    case K_WATER: ground = rgb(40, 92, 168); break;
    case K_ROAD: ground = rgb(82, 82, 88); break;
    case K_PARK: ground = rgb(104, 170, 80); break;
    case K_RES: ground = t->level ? rgb(118, 150, 96) : mix(rgb(96, 150, 70), rgb(80, 210, 90), 120); break;
    case K_COM: ground = t->level ? rgb(150, 150, 150) : mix(rgb(96, 150, 70), rgb(80, 150, 240), 120); break;
    case K_IND: ground = t->level ? rgb(140, 130, 110) : mix(rgb(96, 150, 70), rgb(230, 200, 60), 120); break;
    case K_PLANT: ground = rgb(130, 130, 125); break;
    default: ground = rgb(80 + 8 * t->h, 136 + 6 * t->h, 62 + 3 * t->h); break;
    }
    int show;
    float ov = overlay_value(t, x, y, order, &show);
    if (show) ground = mix(ground, ramp(ov), 200);
    else if (V.overlay != OV_NONE && V.overlay != OV_PICK) ground = shade(ground, 150);
    ground = V.overlay == OV_NONE || V.overlay == OV_PICK ? lit(ground) : ground;
    r_diamond(cx, cy, 16, ground);

    if (t->kind == K_WATER) {
        uint32_t h = hash3((uint32_t)x, (uint32_t)y, (uint32_t)(V.time * 2.0f));
        if (h & 1) r_pixel(cx - 8 + (int)(h >> 4 & 15), cy - 2 + (int)(h >> 8 & 3), lit(rgb(150, 200, 240)));
    } else if (t->kind == K_GRASS) {
        for (int k = 0; k < 3; k++) {
            uint32_t h = hash3((uint32_t)x, (uint32_t)y, (uint32_t)k);
            r_pixel(cx - 8 + (int)(h & 15), cy - 3 + (int)(h >> 4 & 7), shade(ground, 215));
        }
    }

    int flat = V.overlay != OV_NONE && V.overlay != OV_PICK;
    if (t->kind == K_ROAD) {
        road(x, y, cx, cy);
        anim_draw_cars(x, y);
    } else if (flat) {
        /* data views show the ground, not what stands on it */
    } else if (t->kind == K_TREES) {
        trees(cx, cy, x * 131 + y, 4);
    } else if (t->kind == K_PARK) {
        trees(cx, cy, x * 71 + y * 3, 3);
        r_pixel(cx, cy + 1, lit(rgb(120, 180, 230)));
    } else if (t->kind == K_LINE) {
        power_line(x, y, cx, cy);
    } else if (is_zone(t->kind) && t->level == 0) {
        uint32_t z = t->kind == K_RES ? rgb(80, 220, 90) : t->kind == K_COM ? rgb(90, 160, 255) : rgb(240, 210, 60);
        if (((x + y) & 1) == 0) r_diamond_outline(cx, cy, 10, lit(z));
    }
    if (!flat && ((is_zone(t->kind) && t->level > 0) || t->kind == K_PLANT)) {
        int h = building(t, cx, cy, x * 977 + y * 31);
        if (is_zone(t->kind) && !t->powered && ((int)(V.time * 2) & 1)) {
            r_pixel(cx, cy - h - 6, rgb(255, 220, 40));
            r_pixel(cx - 1, cy - h - 5, rgb(255, 220, 40));
            r_pixel(cx, cy - h - 4, rgb(255, 220, 40));
        }
    } else if (is_zone(t->kind) && t->level == 0 && !t->powered && !flat && ((int)(V.time * 2) & 1)) {
        r_pixel(cx, cy - 6, rgb(255, 220, 40));
    }
    if (V.hover == y * N + x) r_diamond_outline(cx, cy, 16, rgb(255, 255, 255));
}

void draw_frame(void)
{
    uint32_t sky_top = mix(rgb(6, 8, 26), rgb(110, 160, 225), (int)(V.light * 256));
    uint32_t sky_bot = mix(rgb(26, 30, 64), rgb(205, 225, 240), (int)(V.light * 256));
    r_clear_sky(sky_top, sky_bot);
    V.drawn = V.culled = 0;
    anim_index();

    int order = 0;
    for (int s = 0; s <= 2 * (N - 1); s++) {
        int i0 = s < N ? 0 : s - N + 1, i1 = s < N ? s : N - 1;
        for (int i = i0; i <= i1; i++, order++) {
            if (V.limit >= 0 && order >= V.limit) continue;
            int x, y;
            view_tile(i, s - i, &x, &y);
            draw_tile(i, s - i, x, y, order);
        }
    }
    r_id = 0;
    if (V.overlay == OV_NONE) anim_draw_smoke();

    if (V.overlay == OV_PICK) {
        for (int y = 0; y < FB_H; y++)
            for (int x = 0; x < FB_W; x++) {
                uint32_t id = idb[y][x];
                fb[y][x] = id ? (0xFF000000u | (hash3(id, 1, 2) & 0x00FFFFFFu)) : rgb(0, 0, 0);
            }
    }
}
