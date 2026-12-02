/*
 * render.c - the picture tube. The machine leaves one byte per pixel saying
 * which signals were on there; this turns that into colours for each view.
 */
#include "render.h"
#include "machine.h"

uint32_t fb[FB_H][FB_W];
int view_mode;

/* colours as the canvas wants them in memory: 0xAABBGGRR */
#define RGB(r, g, b) (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

static const uint32_t BG = RGB(6, 8, 11);
static const uint32_t FG = RGB(232, 238, 244);

static uint32_t mix(uint32_t a, uint32_t b, int t)  /* t of 256 towards b */
{
    uint32_t r = ((a & 255) * (256 - t) + (b & 255) * t) >> 8;
    uint32_t g = (((a >> 8) & 255) * (256 - t) + ((b >> 8) & 255) * t) >> 8;
    uint32_t bl = (((a >> 16) & 255) * (256 - t) + ((b >> 16) & 255) * t) >> 8;
    return RGB(r, g, bl);
}

static uint32_t part_colour(int s)
{
    if (s & SIG_BALL) return RGB(255, 96, 80);
    if (s & SIG_PAD) return RGB(255, 211, 92);
    if (s & SIG_GATE) return RGB(92, 220, 255);
    if (s & SIG_DIGIT) return RGB(120, 255, 140);
    if (s & (SIG_WALL | SIG_LEFT)) return RGB(170, 176, 190);
    return BG;
}

static uint32_t counters_colour(int s, int w)
{
    uint32_t c = BG;
    /* the two windows of each object, faint; where they meet, the object */
    if (w & 1) c = mix(c, RGB(255, 96, 80), 70);       /* ball: horizontal counter < 6 */
    if (w & 2) c = mix(c, RGB(255, 96, 80), 70);       /* ball: vertical counter < 6 */
    if (w & 4) c = mix(c, RGB(255, 211, 92), 45);      /* paddle one-shot on */
    if (w & 16) c = mix(c, RGB(255, 211, 92), 45);     /* paddle column */
    if (w & 8) c = mix(c, RGB(92, 220, 255), 30);      /* gate wall lines */
    if (w & 32) c = mix(c, RGB(92, 220, 255), 30);     /* gate column */
    if (s) c = part_colour(s);
    return c;
}

void render_frame(void)
{
    int beam = -1;
    if (view_mode == VIEW_BEAM) {
        int y = M.v - V_VIS0, x = M.h - H_VIS0;
        if (M.v < V_VIS0) beam = 0;
        else if (M.v >= V_VIS1) beam = FB_W * FB_H;
        else beam = y * FB_W + (x < 0 ? 0 : x > FB_W ? FB_W : x);
    }
    for (int y = 0; y < FB_H; y++) for (int x = 0; x < FB_W; x++) {
        int s = sig[y][x];
        uint32_t c;
        switch (view_mode) {
        case VIEW_PARTS: c = part_colour(s); break;
        case VIEW_COUNTERS: c = counters_colour(s, win[y][x]); break;
        case VIEW_BEAM:
            c = s ? FG : BG;
            /* ahead of the beam the phosphor still holds the last frame, fading */
            if (y * FB_W + x >= beam) c = mix(BG, c, 70);
            break;
        default: c = s ? FG : BG;
        }
        fb[y][x] = c;
    }
    if (view_mode == VIEW_BEAM && M.v >= V_VIS0 && M.v < V_VIS1 && M.h >= H_VIS0 && M.h < H_VIS1) {
        int by = M.v - V_VIS0, bx = M.h - H_VIS0;
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
            int x = bx + dx, y = by + dy;
            if (x < 0 || y < 0 || x >= FB_W || y >= FB_H) continue;
            fb[y][x] = (dx == 0 || dy == 0) ? RGB(255, 255, 255) : mix(fb[y][x], RGB(255, 230, 150), 160);
        }
    }
}
