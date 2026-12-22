/*
 * frank-ecat — a wireframe model (see wire.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "wire.h"

#include <math.h>

#include "ui_core.h"

#define MAX_V 1800
#define MAX_E 1300
#define MAX_P 12
#define DIST 110.0f     /* the eye, from the middle */

/* the menus' own, in PSRAM (ui_hal.h) */
static float vx[MAX_V] UI_PSRAM_BSS, vy[MAX_V] UI_PSRAM_BSS, vz[MAX_V] UI_PSRAM_BSS;
static uint8_t vp[MAX_V] UI_PSRAM_BSS;
static uint16_t ea[MAX_E] UI_PSRAM_BSS, eb[MAX_E] UI_PSRAM_BSS;
static uint8_t eink[MAX_E] UI_PSRAM_BSS, edim[MAX_E] UI_PSRAM_BSS;
static int16_t efrom[MAX_E] UI_PSRAM_BSS;
static float px[MAX_V] UI_PSRAM_BSS, py[MAX_V] UI_PSRAM_BSS, pz[MAX_V] UI_PSRAM_BSS;
static float ox0[MAX_E] UI_PSRAM_BSS, oy0[MAX_E] UI_PSRAM_BSS, ox1[MAX_E] UI_PSRAM_BSS, oy1[MAX_E] UI_PSRAM_BSS;
static bool was_on[MAX_E] UI_PSRAM_BSS;
static struct {
    float x, y, z, c, s;
} part[MAX_P];
static int nv, ne, np, dim, from;
static bool drawn;
static wire_box_t area, last;
static int cx, cy;
static float mid_y, scale;

void wire_begin(void) {
    nv = ne = np = dim = from = 0;
    drawn = false;
    wire_part(0, 0, 0, 0);
}

int wire_part(float x, float y, float z, float yaw) {
    if (np >= MAX_P) return np - 1;
    part[np].c = cosf(yaw), part[np].s = sinf(yaw);
    wire_part_move(np, x, y, z);
    return np++;
}
void wire_part_move(int p, float x, float y, float z) { part[p].x = x, part[p].y = y, part[p].z = z; }
void wire_dim(int n) { dim = n; }
void wire_from(int frame) { from = frame; }

int wire_v(float x, float y, float z) {
    if (nv >= MAX_V) return nv - 1;
    vp[nv] = (uint8_t)(np - 1);
    wire_set(nv, x, y, z);
    return nv++;
}
void wire_set(int v, float x, float y, float z) { vx[v] = x, vy[v] = y, vz[v] = z; }

void wire_e(int a, int b, uint8_t ink) {
    if (ne >= MAX_E) return;
    ea[ne] = (uint16_t)a, eb[ne] = (uint16_t)b, eink[ne] = ink;
    edim[ne] = (uint8_t)dim, efrom[ne] = (int16_t)from;
    ne++;
}
void wire_quad(int a, int b, int c, int d, uint8_t ink) { wire_e(a, b, ink), wire_e(b, c, ink), wire_e(c, d, ink), wire_e(d, a, ink); }

void wire_box(float x0, float x1, float y0, float y1, float z0, float z1, uint8_t ink) {
    const int b = nv;
    for (int i = 0; i < 8; i++) wire_v(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0);
    for (int i = 0; i < 8; i++)
        for (int k = 1; k < 8; k <<= 1)
            if (!(i & k)) wire_e(b + i, b + (i | k), ink);
}
int wire_front(float x0, float x1, float y0, float y1, float z, uint8_t ink) {
    const int a = wire_v(x0, y0, z), b = wire_v(x1, y0, z), c = wire_v(x1, y1, z), d = wire_v(x0, y1, z);
    wire_quad(a, b, c, d, ink);
    return a;
}
int wire_flat(float x0, float x1, float z0, float z1, float y, uint8_t ink) {
    const int a = wire_v(x0, y, z0), b = wire_v(x1, y, z0), c = wire_v(x1, y, z1), d = wire_v(x0, y, z1);
    wire_quad(a, b, c, d, ink);
    return a;
}
static int ring(float x, float y, float z, float r, int n, uint8_t ink, bool flat) {
    const int a = nv;
    for (int i = 0; i < n; i++) {
        const float t = (float)i * 6.28319f / (float)n, c = r * cosf(t), s = r * sinf(t);
        if (flat) wire_v(x + c, y, z + s);
        else wire_v(x + c, y + s, z);
    }
    for (int i = 0; i < n; i++) wire_e(a + i, a + (i + 1) % n, ink);
    return a;
}
int wire_ring_flat(float x, float y, float z, float r, int n, uint8_t ink) { return ring(x, y, z, r, n, ink, true); }
int wire_ring_front(float x, float y, float z, float r, int n, uint8_t ink) { return ring(x, y, z, r, n, ink, false); }

/* ---- drawing ---- */

void wire_view(wire_box_t a, int x, int y, float mid, float k) { area = a, cx = x, cy = y, mid_y = mid, scale = k; }

static void project(float yaw, float pitch) {
    const float c = cosf(yaw), s = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    for (int i = 0; i < nv; i++) {
        const int p = vp[i];
        const float lx = part[p].x + vx[i] * part[p].c + vz[i] * part[p].s, lz = part[p].z - vx[i] * part[p].s + vz[i] * part[p].c;
        const float x = lx * c + lz * s, z = -lx * s + lz * c;
        const float h = part[p].y + vy[i] - mid_y, y = h * cp - z * sp, d = h * sp + z * cp;   /* d: towards the viewer */
        const float k = scale * DIST / (DIST - d);
        px[i] = (float)cx + x * k;
        py[i] = (float)cy - y * k;
        pz[i] = d;
    }
}

/* coverage a (0..15) of an ink at x, y: a pixel keeps the most it has of any;
 * a < 0 puts the paper back */
static inline void plot(int x, int y, uint8_t ink, int a) {
    if (x < area.x0 || x >= area.x1 || y < area.y0 || y >= area.y1) return;
    uint8_t *p = ui_back + y * GFX_W + x;
    if (a < 0) {
        *p = C_BG;
        return;
    }
    const int cur = *p >= W_INK && *p < W_INK + 48 ? (*p - W_INK) & 15 : 0;
    if (a > cur) *p = (uint8_t)(ink + a);
}

/* Wu's line, at most `level` (1..15); level < 0 erases */
static void line(float x0, float y0, float x1, float y1, uint8_t ink, int level) {
    const bool steep = fabsf(y1 - y0) > fabsf(x1 - x0);
    if (steep) {
        float t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
    }
    if (x0 > x1) {
        float t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
    }
    const float dx = x1 - x0, g = dx > 0.001f ? (y1 - y0) / dx : 0;
    const int xs = (int)floorf(x0 + 0.5f), xe = (int)floorf(x1 + 0.5f);
    float y = y0 + g * ((float)xs - x0);
    for (int x = xs; x <= xe; x++, y += g) {
        const int iy = (int)floorf(y);
        const float f = y - (float)iy;
        const int a1 = level < 0 ? -1 : (int)((1.0f - f) * (float)level + 0.5f), a2 = level < 0 ? -1 : (int)(f * (float)level + 0.5f);
        if (steep) plot(iy, x, ink, a1), plot(iy + 1, x, ink, a2);
        else plot(x, iy, ink, a1), plot(x, iy + 1, ink, a2);
    }
}

wire_box_t wire_draw(int f, float yaw, float pitch) {
    if (drawn)
        for (int e = 0; e < ne; e++)
            if (was_on[e]) line(ox0[e], oy0[e], ox1[e], oy1[e], 0, -1);
    project(yaw, pitch);
    float x0 = 1e6f, y0 = 1e6f, x1 = -1e6f, y1 = -1e6f;
    for (int e = 0; e < ne; e++) {
        const int a = ea[e], b = eb[e];
        was_on[e] = f >= efrom[e];
        if (!was_on[e]) continue;
        /* the nearer the edge the darker it is */
        int lv = 15 + (int)((pz[a] + pz[b]) * 0.2f) - edim[e];
        lv = lv < 5 ? 5 : lv > 15 ? 15 : lv;
        line(px[a], py[a], px[b], py[b], eink[e], lv);
        ox0[e] = px[a], oy0[e] = py[a], ox1[e] = px[b], oy1[e] = py[b];
        x0 = fminf(x0, fminf(px[a], px[b])), x1 = fmaxf(x1, fmaxf(px[a], px[b]));
        y0 = fminf(y0, fminf(py[a], py[b])), y1 = fmaxf(y1, fmaxf(py[a], py[b]));
    }
    const wire_box_t now = {(int)fmaxf(x0 - 2, (float)area.x0), (int)fmaxf(y0 - 2, (float)area.y0),
                            (int)fminf(x1 + 3, (float)area.x1), (int)fminf(y1 + 3, (float)area.y1)};
    const wire_box_t was = drawn ? last : now;
    last = now;
    drawn = true;
    const wire_box_t b = {now.x0 < was.x0 ? now.x0 : was.x0, now.y0 < was.y0 ? now.y0 : was.y0,
                          now.x1 > was.x1 ? now.x1 : was.x1, now.y1 > was.y1 ? now.y1 : was.y1};
    return b;
}
