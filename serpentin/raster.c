/*
 * raster.c - filling the framebuffer.
 */
#include "raster.h"
#include "sprites.h"

uint32_t fb[FB_H][FB_W];
int r_pixels, r_rows, r_sprites;

void r_reset(void) { r_pixels = r_rows = r_sprites = 0; }

void r_row(int y, int x0, int x1, uint32_t c)
{
    if ((unsigned)y >= FB_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 > FB_W) x1 = FB_W;
    uint32_t *p = fb[y];
    for (int x = x0; x < x1; x++) p[x] = c;
    if (x1 > x0) r_pixels += x1 - x0;
}

void r_row_blend(int y, int x0, int x1, uint32_t c, int alpha)
{
    if ((unsigned)y >= FB_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 > FB_W) x1 = FB_W;
    for (int x = x0; x < x1; x++) fb[y][x] = mix(fb[y][x], c, alpha);
}

void r_vspan(int x, int y0, int y1, uint32_t c)
{
    if ((unsigned)x >= FB_W) return;
    if (y0 < 0) y0 = 0;
    if (y1 > FB_H) y1 = FB_H;
    for (int y = y0; y < y1; y++) fb[y][x] = c;
}

void r_line(int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (int n = 0; n < 4000; n++) {
        if ((unsigned)x0 < FB_W && (unsigned)y0 < FB_H) fb[y0][x0] = c;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void r_ellipse(float cx, float cy, float rx, float ry, uint32_t c, int alpha, int clip)
{
    if (rx < 0.5f || ry < 0.3f) return;
    int y0 = (int)(cy - ry), y1 = (int)(cy + ry) + 1;
    if (y1 > clip) y1 = clip;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < FB_H; y++) {
        float t = (y + 0.5f - cy) / ry;
        float q = 1 - t * t;
        if (q <= 0) continue;
        /* sqrt by two Newton steps from a decent guess: plenty for pixels */
        float w = q > 0.5f ? 0.85f : 0.5f;
        w = 0.5f * (w + q / w);
        w = 0.5f * (w + q / w);
        r_row_blend(y, (int)(cx - rx * w), (int)(cx + rx * w), c, alpha);
    }
}

void r_disc(float cx, float cy, float r, uint32_t c, int alpha) { r_ellipse(cx, cy, r, r, c, alpha, FB_H); }

void r_puff(float cx, float cy, float r, uint32_t c, int alpha, int clip)
{
    if (r < 0.5f) return;
    int y0 = (int)(cy - r), y1 = (int)(cy + r) + 1, x0 = (int)(cx - r), x1 = (int)(cx + r) + 1;
    if (y1 > clip) y1 = clip;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < FB_H; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < FB_W; x++) {
            float dx = (x + 0.5f - cx) / r, dy = (y + 0.5f - cy) / r;
            float q = 1 - (dx * dx + dy * dy);
            if (q > 0) fb[y][x] = mix(fb[y][x], c, (int)(q * alpha));
        }
}

void r_glow(float cx, float cy, float r, uint32_t c, int amount)
{
    if (r < 0.5f) return;
    int y0 = (int)(cy - r), y1 = (int)(cy + r) + 1, x0 = (int)(cx - r), x1 = (int)(cx + r) + 1;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < FB_H; y++)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < FB_W; x++) {
            float dx = (x + 0.5f - cx) / r, dy = (y + 0.5f - cy) / r;
            float q = 1 - (dx * dx + dy * dy);
            if (q <= 0) continue;
            int k = (int)(q * q * amount);
            uint32_t p = fb[y][x];
            fb[y][x] = rgb(red(p) + (red(c) * k >> 8), green(p) + (green(c) * k >> 8), blue(p) + (blue(c) * k >> 8));
        }
}

/*
 * Scaling a sprite: for each screen pixel, which source pixel? Step through
 * the source in 16.16 fixed point, du per screen column and dv per row,
 * so the inner loop is an add and a shift. Rows at or below `clip` belong
 * to something nearer (the brow of a hill) and are skipped.
 */
void r_sprite(int id, float cx, float by, float scale, int clip, int flip, int alpha, uint32_t fogc, int fog)
{
    const Sprite *sp = &SP[id];
    float dw = sp->ww * scale, dh = dw * sp->h / sp->w;
    if (dw < 0.6f || dh < 0.6f) return;
    if (cx + dw < -FB_W || cx - dw > 2 * FB_W || by - dh > FB_H || by < -FB_H) return;
    int x0 = (int)(cx - dw * 0.5f), x1 = (int)(cx + dw * 0.5f), y0 = (int)(by - dh), y1 = (int)by;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    int du = (int)((float)sp->w * 65536.0f / (x1 - x0)), dv = (int)((float)sp->h * 65536.0f / (y1 - y0));
    int ys = y0 < 0 ? 0 : y0, ye = y1 < clip ? y1 : clip, xs = x0 < 0 ? 0 : x0, xe = x1 > FB_W ? FB_W : x1;
    if (ye > FB_H) ye = FB_H;
    if (ys >= ye || xs >= xe) return;
    r_sprites++;
    const uint32_t *src = atlas + sp->off;
    for (int y = ys; y < ye; y++) {
        int v = ((y - y0) * dv) >> 16;
        if (v >= sp->h) v = sp->h - 1;
        const uint32_t *row = src + v * sp->w;
        uint32_t *dst = fb[y];
        int u = (xs - x0) * du;
        for (int x = xs; x < xe; x++, u += du) {
            int col = u >> 16;
            if (col >= sp->w) col = sp->w - 1;
            uint32_t p = row[flip ? sp->w - 1 - col : col];
            if (!(p >> 24)) continue;
            if (fog) p = mix(p, fogc, fog);
            dst[x] = alpha >= 256 ? p : mix(dst[x], p, alpha);
            r_pixels++;
        }
    }
}
