/*
 * vg.c - the vector generator, and the phosphor it lights.
 */
#include "vg.h"

VG V;
uint32_t vmem[MEM_LEN];
float ph_s[PH * PH], ph_d[PH * PH], ph_prev[PH * PH];
uint32_t ph_rgba[PH * PH];

double vg_sqrt(double x) { return x > 0 ? __builtin_sqrt(x) : 0; }

double vg_exp(double x)
{
    if (x > 0) x = 0;
    if (x < -60) return 0;
    int k = 0;
    while (x < -0.25) { x *= 0.5; k++; }
    double t = 1, s = 1;
    for (int n = 1; n < 12; n++) { t *= x / n; s += t; }
    while (k--) s *= s;
    return s;
}

/* ---------------- the phosphor ---------------- */

/* The phosphor keeps the energy each cell holds (ph_s) and gives it off as
   light at a rate of 1/tau. For one display frame from t0 to t1 we add up
   the light given off (ph_d), scaled to a sixtieth of a second: energy
   deposited at time t contributes (1 - e^-(t1-t)/tau) of itself. */
static double f_t1, f_tau, f_scale;

void ph_clear(void)
{
    for (int i = 0; i < PH * PH; i++) { ph_s[i] = 0; ph_d[i] = 0; ph_prev[i] = 0; ph_rgba[i] = 0xFF000000u; }
}

void ph_begin(int64_t t0, int64_t t1, double tau_ns)
{
    double f = (double)(t1 - t0);
    f_t1 = (double)t1; f_tau = tau_ns; f_scale = (double)FRAME_NS / f;
    double a = vg_exp(-f / tau_ns), c = (1 - a) * f_scale;
    for (int i = 0; i < PH * PH; i++) { ph_d[i] = (float)(ph_s[i] * c); ph_s[i] = (float)(ph_s[i] * a); }
}

static void splat(double px, double py, float es, float ed)
{
    if (px < 0 || py < 0 || px >= PH - 1 || py >= PH - 1) return;
    int ix = (int)px, iy = (int)py;
    float fx = (float)(px - ix), fy = (float)(py - iy);
    float w[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    int idx[4] = { iy * PH + ix, iy * PH + ix + 1, (iy + 1) * PH + ix, (iy + 1) * PH + ix + 1 };
    for (int k = 0; k < 4; k++) { ph_s[idx[k]] += es * w[k]; ph_d[idx[k]] += ed * w[k]; }
}

/* Light along a segment, all of it at time t. */
static void deposit(double x0, double y0, double x1, double y1, double energy, double t)
{
    if (energy <= 0) return;
    double cs = vg_exp(-(f_t1 - t) / f_tau), cd = (1 - cs) * f_scale;
    double X0 = x0 * 0.5, Y0 = (DAC - 1 - y0) * 0.5, X1 = x1 * 0.5, Y1 = (DAC - 1 - y1) * 0.5;
    double dx = X1 - X0, dy = Y1 - Y0, len = vg_sqrt(dx * dx + dy * dy);
    int n = (int)(len * 2) + 1;
    float e = (float)(energy / n);
    for (int i = 0; i < n; i++) {
        double u = n == 1 ? 0.5 : (double)i / (n - 1);
        splat(X0 + dx * u, Y0 + dy * u, (float)(e * cs), (float)(e * cd));
    }
}

/* Light as the eye sees it: a white with a little blue, its core going
   white where it is bright. smooth: average with the last frame, as the
   eye does, so a 30 Hz refresh shows as a shimmer rather than a strobe. */
void ph_end(int smooth)
{
    for (int i = 0; i < PH * PH; i++) {
        float v = ph_d[i];
        if (smooth) { float p = ph_prev[i]; ph_prev[i] = v; v = 0.5f * (v + p); }
        else ph_prev[i] = v;
        float L = v / (1 + v);
        float core = L > 0.55f ? (L - 0.55f) * 1.6f : 0;
        float r = L * 0.80f + core, g = L * 0.92f + core, b = L * 1.05f + core;
        int R = (int)(r > 1 ? 255 : r * 255), G = (int)(g > 1 ? 255 : g * 255), B = (int)(b > 1 ? 255 : b * 255);
        ph_rgba[i] = 0xFF000000u | ((uint32_t)B << 16) | ((uint32_t)G << 8) | (uint32_t)R;
    }
}

/* ---------------- the generator ---------------- */

void vg_reset(void)
{
    VG z = { 0 };
    int slow = V.slow;
    V = z;
    V.slow = slow ? slow : 1;
    V.active = LIST_A; V.pending = -1;
    V.x = V.y = DAC / 2;
    V.scale = 16;
    for (int i = 0; i < 2 * LIST_LEN; i++) vmem[i] = INS(OP_HALT, 0, 0, 0);
}

void vg_submit(int base) { V.pending = base; }

static double clampd(double v) { return v < 0 ? 0 : v > DAC - 1 ? DAC - 1 : v; }
static double absd(double v) { return v < 0 ? -v : v; }

int64_t vg_ins_ns(uint32_t w, double x, double y, int scale)
{
    int slow = V.slow ? V.slow : 1;
    switch (ins_op(w)) {
    case OP_VEC: {
        double dx = ins_a(w) * scale / 16.0, dy = ins_b(w) * scale / 16.0;
        double len = absd(dx) > absd(dy) ? absd(dx) : absd(dy);
        return T_FETCH + (int64_t)(len * T_UNIT * slow);
    }
    case OP_ABS: {
        double dx = ins_a(w) - x, dy = ins_b(w) - y;
        double len = absd(dx) > absd(dy) ? absd(dx) : absd(dy);
        return T_FETCH + T_SETTLE + (int64_t)(len * T_UNIT * slow);
    }
    case OP_DOT: return T_FETCH + (int64_t)ins_ua(w) * 1000 * slow;
    default: return T_FETCH;
    }
}

static void end_refresh(void)
{
    V.draw_ns = V.now - V.start;
    V.last_ins = V.n_ins; V.last_vec = V.n_vec;
    V.last_lit_u = V.lit_u; V.last_blank_u = V.blank_u;
    for (int i = 0; i < LIST_LEN; i++) { V.last_top_ns[i] = V.top_ns[i]; V.top_ns[i] = 0; }
    V.drawn = V.active;
    V.refreshes++;
    if (V.pending >= 0) { V.active = V.pending; V.pending = -1; }
    int64_t go = (V.now + FRAME_NS - 1) / FRAME_NS * FRAME_NS;
    V.period_ns = go - V.start;
    V.go_at = go;
    V.phase = 0;
}

static void begin(int64_t dur, double x1, double y1, double rate)
{
    V.t0 = V.now; V.t1 = V.now + (dur > 0 ? dur : 1);
    V.x0 = V.x; V.y0 = V.y; V.x1 = x1; V.y1 = y1; V.rate = rate;
    V.phase = 2;
}

/* Light per nanosecond at intensity 15: a line drawn 60 times a second
   then shows about 1 in each cell it crosses. */
#define LIGHT (1.4 / (2.0 * T_UNIT))

void vg_run_until(int64_t t)
{
    while (V.now < t) {
        if (V.phase == 0) {
            if (V.go_at >= t) { V.now = t; return; }
            if (V.now < V.go_at) V.now = V.go_at;
            V.pc = V.active; V.sp = 0; V.scale = 16; V.start = V.now;
            V.n_ins = V.n_vec = 0; V.lit_u = V.blank_u = 0;
            V.phase = 1;
            continue;
        }
        if (V.phase == 2) {
            int64_t e = t < V.t1 ? t : V.t1;
            double span = (double)(V.t1 - V.t0);
            double ua = (V.now - V.t0) / span, ub = (e - V.t0) / span;
            double xa = V.x0 + (V.x1 - V.x0) * ua, ya = V.y0 + (V.y1 - V.y0) * ua;
            double xb = V.x0 + (V.x1 - V.x0) * ub, yb = V.y0 + (V.y1 - V.y0) * ub;
            if (V.rate > 0) deposit(xa, ya, xb, yb, V.rate * (double)(e - V.now), 0.5 * (double)(V.now + e));
            if (V.top >= 0 && V.top < LIST_LEN) V.top_ns[V.top] += (uint32_t)(e - V.now);
            V.x = xb; V.y = yb;
            V.now = e;
            if (e == V.t1) V.phase = 1;
            continue;
        }
        /* fetch */
        if (V.pc < 0 || V.pc >= MEM_LEN) { end_refresh(); continue; }
        if (V.sp == 0) V.top = V.pc - V.active;
        uint32_t w = vmem[V.pc++];
        V.n_ins++;
        int64_t dur = vg_ins_ns(w, V.x, V.y, V.scale);
        switch (ins_op(w)) {
        case OP_VEC: {
            double x1 = clampd(V.x + ins_a(w) * V.scale / 16.0), y1 = clampd(V.y + ins_b(w) * V.scale / 16.0);
            double len = absd(x1 - V.x) > absd(y1 - V.y) ? absd(x1 - V.x) : absd(y1 - V.y);
            if (ins_i(w)) { V.lit_u += len; V.n_vec++; } else V.blank_u += len;
            begin(dur, x1, y1, ins_i(w) * LIGHT / 15.0);
            break;
        }
        case OP_ABS: {
            double x1 = clampd(ins_a(w)), y1 = clampd(ins_b(w));
            V.blank_u += absd(x1 - V.x) > absd(y1 - V.y) ? absd(x1 - V.x) : absd(y1 - V.y);
            begin(dur, x1, y1, 0);
            break;
        }
        case OP_DOT: begin(dur, V.x, V.y, ins_i(w) * LIGHT / 15.0); break;
        case OP_SCALE: V.scale = ins_ua(w); begin(dur, V.x, V.y, 0); break;
        case OP_JSR:
            if (V.sp < 4) { V.stack[V.sp++] = V.pc; V.pc = ins_ua(w); }
            begin(dur, V.x, V.y, 0);
            break;
        case OP_RTS:
            if (V.sp > 0) V.pc = V.stack[--V.sp];
            else { end_refresh(); break; }
            begin(dur, V.x, V.y, 0);
            break;
        default: end_refresh(); break;
        }
    }
}
