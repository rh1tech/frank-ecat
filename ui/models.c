/*
 * frank-ecat — the welcome screen's machines (see models.h)
 *
 * In inches or so, x to the right, y up, z towards the viewer. Each family's
 * is put together of the same parts: a keyboard's case, a television or a
 * monitor, a floppy drive, a tape recorder, a box.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "models.h"

#include <math.h>
#include <string.h>

#include "ui_hal.h"
#include "wire.h"

#define TAU 6.28319f

/* ---- letters in strokes: a 2 x 4 grid, a point two digits (x, y), a space
 * lifts the pen ---- */

static const struct {
    const char *ch, *p;
} strokes[] = {
    {"A", "0003142320 0222"}, {"D", "0004142321100000"}, {"I", "1014"}, {"R", "0004142322120220 0220"},
    {"0", "0004242000"}, {"1", "031410"}, {"5", "2404021221100000"}, {"6", "2404002022 2202"}, {"8", "0004242000 0222"},
    {"*", "0321 0123 1115"}, {"-", "0222"}, {">", "032201"}, {".", "1011"}, {"]", "04242000"}, {":", "1112 1314"},
    {"А", "0003142320 0222"}, {"Б", "2404002022 2202"}, {"В", "00041423120212 122110 1000"}, {"Г", "000424"}, {"Д", "0010 0020 0114 1421"},
    {"Е", "24040020 0212"}, {"И", "04002420"}, {"Й", "04002420 1415"}, {"К", "0004 2402 0220"}, {"Н", "0004 2420 0222"},
    {"О", "0004242000"}, {"П", "00042420"}, {"Р", "0004242202"}, {"С", "24040020"}, {"Т", "0424 1410"}, {"У", "040222 242000"},
    {"Ц", "04002024 2021"}, {"Ю", "0004 0212 1424201014"}, {"М", "0004122420"}, {"Ш", "04002024 1014"}, {"Э", "04242000 1222"},
};

/* s at x, y, letters w wide and h high, a step apart, on a front plane at z */
static void words(const char *s, float x, float y, float z, float w, float h, float step, uint8_t ink) {
    while (*s) {
        int l = 1;
        while (((uint8_t)s[l] & 0xC0) == 0x80) l++;
        for (unsigned i = 0; i < sizeof strokes / sizeof strokes[0]; i++) {
            if ((int)strlen(strokes[i].ch) != l || strncmp(strokes[i].ch, s, (size_t)l)) continue;
            int last = -1;
            for (const char *p = strokes[i].p; *p; p++) {
                if (*p == ' ') {
                    last = -1;
                    continue;
                }
                const int k = wire_v(x + (float)(p[0] - '0') * w / 2, y + (float)(p[1] - '0') * h / 4, z);
                if (last >= 0) wire_e(last, k, ink);
                last = k;
                p++;
            }
        }
        x += step;
        s += l;
    }
}

/* ---- what moves ---- */

static int reel_v[2], reel_n;           /* a recorder's reels: three spokes each */
static float reel_x[2], reel_y, reel_z, reel_r;
static int flop_part;                   /* the floppy: a part of its own */
static float flop_at[3];
static bool flop_up;                    /* it goes in standing */
static int cursor_v, shown_from;
static float cur_x, cur_y, cur_z, cur_w, cur_step;
static int shown_lines;

#define SHOWN_STEP 14
#define DROP_FROM 50
#define DROP_TO 130

/* ---- the parts ---- */

/* a television (knobs at the right of the screen) or a monitor, standing on
 * the part's origin, its front at z 0; and what it shows */
typedef struct {
    float w, h, d;
    bool tv;          /* knobs, a grille, feet and rabbit ears */
    const char *head, *prompt;
    int lines;
} set_t;

static void set_build(const set_t *s) {
    const float hw = s->w / 2, y0 = 0.5f, y1 = y0 + s->h;
    /* the front, the case, the tube's hump behind it */
    const float at[3][5] = {{hw, y0, y1, 0}, {hw, y0, y1, -s->d * 0.45f}, {hw * 0.62f, y0 + s->h * 0.12f, y1 - s->h * 0.2f, -s->d}};
    int c[3][4];
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 4; i++) c[k][i] = wire_v(i == 0 || i == 3 ? -at[k][0] : at[k][0], i < 2 ? at[k][1] : at[k][2], at[k][3]);
    for (int k = 0; k < 3; k++)
        for (int i = 0; i < 4; i++) {
            wire_e(c[k][i], c[k][(i + 1) % 4], W_INK);
            if (k < 2) wire_e(c[k][i], c[k + 1][i], W_INK);
        }
    float x0 = -hw + 0.7f, x1 = hw - 0.7f, sy0 = y0 + 0.8f, sy1 = y1 - 0.7f;
    if (s->tv) {
        x1 = hw - s->w * 0.24f;
        const float kx = (x1 + hw) / 2 + 0.15f;
        wire_ring_front(kx, y1 - 1.5f, 0, 0.62f, 12, W_INK);
        wire_ring_front(kx, y1 - 3.1f, 0, 0.62f, 12, W_INK);
        wire_e(wire_v(kx, y1 - 1.05f, 0), wire_v(kx, y1 - 1.95f, 0), W_INK);
        wire_e(wire_v(kx - 0.4f, y1 - 3.1f, 0), wire_v(kx + 0.4f, y1 - 3.1f, 0), W_INK);
        wire_dim(4);
        for (int i = 0; i < 5; i++) wire_e(wire_v(kx - 0.7f, y0 + 0.9f + (float)i * 0.42f, 0), wire_v(kx + 0.7f, y0 + 0.9f + (float)i * 0.42f, 0), W_INK);
        wire_dim(0);
        for (int i = -1; i <= 1; i += 2) {
            wire_box((float)i * (hw - 1.1f) - 0.4f, (float)i * (hw - 1.1f) + 0.4f, 0, y0, -s->d * 0.4f, -0.4f, W_INK);
            wire_e(wire_v((float)i * 0.3f, y1, -1.8f), wire_v((float)i * 3.6f, y1 + 3.4f, -2.6f), W_INK);
        }
    } else {
        wire_box(-hw * 0.6f, hw * 0.6f, 0, y0, -s->d * 0.75f, -1.0f, W_INK);
        for (int i = 0; i < 3; i++) wire_front(hw - 1.0f - (float)i * 0.55f, hw - 0.7f - (float)i * 0.55f, y0 + 0.2f, y0 + 0.5f, 0, W_INK);
    }
    /* the tube's edge, its corners cut */
    static const float q[8][2] = {{0.6f, 0}, {-0.6f, 0}, {0, 0.6f}, {0, -0.6f}, {-0.6f, 0}, {0.6f, 0}, {0, -0.6f}, {0, 0.6f}};
    int t[8];
    for (int i = 0; i < 8; i++) t[i] = wire_v((i >= 1 && i <= 4 ? x1 : x0) + q[i][0], (i >= 3 && i <= 6 ? sy1 : sy0) + q[i][1], 0);
    for (int i = 0; i < 8; i++) wire_e(t[i], t[(i + 1) % 8], W_BLUE);
    /* what it shows: a heading, then what was typed, lines and the cursor */
    const float z = -0.2f, lh = (sy1 - sy0) / 9.5f;
    float y = sy1 - 1.5f * lh;
    words(s->head, x0 + 0.7f, y, z, 0.36f, lh * 0.8f, 0.56f, W_BLUE);
    y -= 1.6f * lh;
    words(s->prompt, x0 + 0.7f, y, z, 0.32f, lh * 0.7f, 0.5f, W_BLUE);
    static const float len[6] = {0.55f, 0.72f, 0.4f, 0.63f, 0.3f, 0.5f};
    for (int i = 0; i < s->lines; i++) {
        y -= lh;
        wire_from(shown_from + i * SHOWN_STEP);
        wire_e(wire_v(x0 + 0.7f, y + lh * 0.3f, z), wire_v(x0 + 0.7f + 0.22f * (x1 - x0), y + lh * 0.3f, z), W_BLUE);
        wire_e(wire_v(x0 + 1.0f + 0.22f * (x1 - x0), y + lh * 0.3f, z), wire_v(x0 + 1.0f + (0.24f + 0.62f * len[i % 6]) * (x1 - x0) * 0.8f, y + lh * 0.3f, z), W_BLUE);
    }
    wire_from(0);
    shown_lines = s->lines;
    cur_x = x0 + 0.7f, cur_y = y + lh * (float)(s->lines - 1), cur_z = z, cur_w = 0.4f, cur_step = lh;
    cursor_v = wire_front(cur_x, cur_x + cur_w, cur_y, cur_y + 0.1f, z, W_BLUE);
}

/* a keyboard in a case: w wide, from z 0 (its front) back to -d, hf high at the
 * front and hb at the back of the keys, level behind them */
typedef struct {
    float w, d, hf, hb;
    float keys_w, keys_d;   /* the keys' field */
    float x;                /* its left edge from the case's middle */
    int rows, cols;
    bool space;
} kbd_t;

static float kb_y(const kbd_t *k, float z) {   /* the slope's height at z (0..-d) */
    const float t = -z / (k->keys_d + 1.2f);
    return k->hf + (k->hb - k->hf) * (t > 1 ? 1 : t);
}
static int kb_v(const kbd_t *k, float x, float z) { return wire_v(x, kb_y(k, z) + 0.06f, z); }

static void kbd_build(const kbd_t *k) {
    const float hw = k->w / 2, zb = -(k->keys_d + 1.2f);
    int l[2][5];
    for (int s = 0; s < 2; s++) {
        const float x = s ? hw : -hw;
        l[s][0] = wire_v(x, 0, 0), l[s][1] = wire_v(x, k->hf, 0), l[s][2] = wire_v(x, k->hb, zb);
        l[s][3] = wire_v(x, k->hb, -k->d), l[s][4] = wire_v(x, 0, -k->d);
    }
    for (int i = 0; i < 5; i++) {
        if (i == 2 && k->d + zb < 0.05f) {
            continue;   /* the slope goes to the back */
        }
        wire_e(l[0][i], l[0][(i + 1) % 5], W_INK);
        wire_e(l[1][i], l[1][(i + 1) % 5], W_INK);
        wire_e(l[0][i], l[1][i], W_INK);
    }
    if (k->d + zb < 0.05f)
        for (int s = 0; s < 2; s++) wire_e(l[s][2], l[s][4], W_INK);
    wire_dim(4);
    const float px = k->keys_w / (float)k->cols, rz = k->keys_d / (float)(k->rows + (k->space ? 1 : 0));
    for (int r = 0; r < k->rows; r++) {
        const float z0 = -0.6f - (float)(r + (k->space ? 1 : 0)) * rz, z1 = z0 - rz * 0.78f;
        float x = k->x;
        const float shift = (float)(k->rows - 1 - r) * 0.25f * px;
        for (int c = 0; c < k->cols; c++) {
            float w = px;
            if (c == 0) w += shift;
            if (c == k->cols - 1) w = k->x + k->keys_w - x;
            wire_quad(kb_v(k, x, z0), kb_v(k, x + w - px * 0.16f, z0), kb_v(k, x + w - px * 0.16f, z1), kb_v(k, x, z1), W_INK);
            x += w;
        }
    }
    if (k->space) {
        const float a = k->x + k->keys_w * 0.24f, b = k->x + k->keys_w * 0.74f;
        wire_quad(kb_v(k, a, -0.6f), kb_v(k, b, -0.6f), kb_v(k, b, -0.6f - rz * 0.78f), kb_v(k, a, -0.6f - rz * 0.78f), W_INK);
    }
    wire_dim(0);
}

/* a 5.25" drive's front in a rectangle at x, y, z: its slot, the lever, the lamp;
 * standing or lying */
static void drive_face(float x, float y, float z, bool up) {
    if (up) {
        wire_front(x, x + 2.6f, y, y + 5.9f, z, W_INK);
        wire_dim(2);
        wire_front(x + 1.2f, x + 1.4f, y + 0.3f, y + 5.6f, z, W_INK);
        wire_box(x + 0.9f, x + 1.7f, y + 2.0f, y + 3.9f, z, z + 0.35f, W_INK);
        wire_dim(0);
        wire_front(x + 0.3f, x + 0.6f, y + 0.5f, y + 0.8f, z, W_RED);
    } else {
        wire_front(x, x + 5.9f, y, y + 2.6f, z, W_INK);
        wire_dim(2);
        wire_front(x + 0.3f, x + 5.6f, y + 1.2f, y + 1.4f, z, W_INK);
        wire_box(x + 2.0f, x + 3.9f, y + 0.9f, y + 1.7f, z, z + 0.35f, W_INK);
        wire_dim(0);
        wire_front(x + 0.5f, x + 0.8f, y + 0.35f, y + 0.65f, z, W_RED);
    }
}

/* the floppy that goes into the drive whose face is at x, y, z of the model's */
static void floppy_build(float x, float y, float z, bool up) {
    flop_at[0] = x + (up ? 1.3f : 0.33f), flop_at[1] = y + (up ? 0.33f : 1.3f), flop_at[2] = z;
    flop_up = up;
    flop_part = wire_part(flop_at[0], flop_at[1], flop_at[2], 0);
#define FV(a, b) (up ? wire_v(0, a, b) : wire_v(a, 0, b))
    wire_quad(FV(0, 0), FV(5.25f, 0), FV(5.25f, 5.25f), FV(0, 5.25f), W_RED);
    for (int k = 0; k < 2; k++) {
        int p[12];
        for (int i = 0; i < 12; i++) p[i] = FV(2.62f + (0.42f + 0.22f * (float)k) * cosf((float)i * TAU / 12), 2.62f + (0.42f + 0.22f * (float)k) * sinf((float)i * TAU / 12));
        for (int i = 0; i < 12; i++) wire_e(p[i], p[(i + 1) % 12], W_RED);
    }
    wire_quad(FV(2.4f, 0.25f), FV(2.85f, 0.25f), FV(2.85f, 1.55f), FV(2.4f, 1.55f), W_RED);
    wire_quad(FV(0.4f, 3.9f), FV(3.4f, 3.9f), FV(3.4f, 5.0f), FV(0.4f, 5.0f), W_INK);
    wire_e(FV(0.7f, 4.45f), FV(2.8f, 4.45f), W_INK);
#undef FV
}

/* a tape recorder lying flat, its keys at the front, the cassette's window
 * with the reels in it; 5.2 wide, 9 deep */
static void recorder_build(void) {
    wire_box(-2.7f, 2.7f, 0, 1.7f, -9.0f, 0, W_INK);
    wire_dim(2);
    for (int i = 0; i < 6; i++) wire_box(-2.35f + (float)i * 0.8f, -1.65f + (float)i * 0.8f, 1.7f, 2.0f, -1.1f, -0.2f, W_INK);
    for (int i = 0; i < 7; i++) wire_e(wire_v(-2.1f, 1.7f, -5.6f - (float)i * 0.42f), wire_v(2.1f, 1.7f, -5.6f - (float)i * 0.42f), W_INK);
    wire_dim(0);
    wire_flat(-2.2f, 2.2f, -4.9f, -1.6f, 1.72f, W_INK);
    wire_flat(-2.0f, 2.0f, -4.5f, -2.0f, 1.76f, W_RED);
    reel_y = 1.8f, reel_z = -3.2f, reel_r = 0.55f, reel_n = 2;
    for (int k = 0; k < 2; k++) {
        reel_x[k] = k ? 0.95f : -0.95f;
        wire_ring_flat(reel_x[k], reel_y, reel_z, k ? 0.62f : 0.86f, 12, W_RED);
        reel_v[k] = wire_v(reel_x[k], reel_y, reel_z);
        for (int i = 0; i < 3; i++) wire_v(reel_x[k], reel_y, reel_z);
        for (int i = 0; i < 3; i++) wire_e(reel_v[k], reel_v[k] + 1 + i, W_RED);
    }
}

/* a cable on the table from one place to another, sagging towards the viewer */
static void cable(float x0, float z0, float x1, float z1, float bow) {
    int last = -1;
    wire_dim(4);
    for (int i = 0; i <= 8; i++) {
        const float t = (float)i / 8;
        const int v = wire_v(x0 + (x1 - x0) * t, 0.1f, z0 + (z1 - z0) * t + bow * 4 * t * (1 - t));
        if (last >= 0) wire_e(last, v, W_INK);
        last = v;
    }
    wire_dim(0);
}

/* the table: a thin ring under it all with the sheet's axes through it */
static void ground(float r) {
    wire_dim(8);
    wire_ring_flat(0, 0, 0, r, 48, W_INK);
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 13; i++) {   /* dash, dot */
            const float a = -r * 1.08f + (float)i * r * 2.16f / 13, b = a + r * 2.16f / 13 * 0.62f, c = a + r * 2.16f / 13 * 0.78f, d = c + 0.25f;
            wire_e(k ? wire_v(a, 0, 0) : wire_v(0, 0, a), k ? wire_v(b, 0, 0) : wire_v(0, 0, b), W_RED);
            wire_e(k ? wire_v(c, 0, 0) : wire_v(0, 0, c), k ? wire_v(d, 0, 0) : wire_v(0, 0, d), W_RED);
        }
    wire_dim(0);
}

/* ---- the families ---- */

static void rk86(void) {        /* a home-made keyboard case, a portable TV, a recorder */
    ground(13.5f);
    wire_part(-2.6f, 0, 7.6f, 0);
    const kbd_t k = {14, 8.2f, 0.9f, 2.4f, 12.6f, 4.6f, -6.3f, 5, 13, true};
    kbd_build(&k);
    wire_part(-3.2f, 0, -2.0f, 0.08f);
    const set_t s = {12.4f, 9.2f, 8.6f, true, "*РАДИО-86РК*", "-->", 4};
    set_build(&s);
    wire_part(8.6f, 0, 6.6f, -0.3f);
    recorder_build();
    wire_part(0, 0, 0, 0);
    cable(4.4f, 1.5f, 8.0f, -2.2f, -2.0f);
}

static void unior(void) {       /* the keyboard is the computer, a drive for its tapes */
    ground(13.5f);
    wire_part(-2.4f, 0, 7.8f, 0);
    const kbd_t k = {15, 9.4f, 1.0f, 2.8f, 12.2f, 5.0f, -7.0f, 5, 14, true};
    kbd_build(&k);
    wire_part(-2.4f, 0, 7.8f, 0);
    wire_dim(3);
    for (int i = 0; i < 9; i++) wire_e(wire_v(-6.6f + (float)i * 0.45f, 2.82f, -6.7f), wire_v(-6.6f + (float)i * 0.45f, 2.82f, -9.0f), W_INK);
    wire_dim(0);
    wire_part(-3.0f, 0, -2.6f, 0.05f);
    const set_t s = {12.0f, 9.4f, 9.0f, false, "ЮНИОР", "", 4};
    set_build(&s);
    wire_part(9.0f, 0, 6.8f, -0.25f);
    recorder_build();
    wire_part(0, 0, 0, 0);
    cable(5.2f, 1.2f, 8.4f, -2.0f, -2.0f);
}

static void bk(void) {          /* the flat grey keyboard, a television */
    ground(12.5f);
    wire_part(0, 0, 8.6f, 0);
    const kbd_t k = {17.6f, 7.6f, 1.0f, 2.2f, 13.6f, 5.0f, -8.0f, 5, 14, true};
    kbd_build(&k);
    wire_part(0, 0, 8.6f, 0);
    wire_quad(kb_v(&k, 6.2f, -1.0f), kb_v(&k, 8.2f, -1.0f), kb_v(&k, 8.2f, -5.4f), kb_v(&k, 6.2f, -5.4f), W_INK);
    words("БК0010", 5.95f, 0.25f, 0.02f, 0.26f, 0.5f, 0.4f, W_RED);
    wire_part(0, 0, -0.8f, 0);
    const set_t s = {14.4f, 10.4f, 9.6f, true, "БЕЙСИК", "ОК", 4};
    set_build(&s);
}

static void uknc(void) {        /* deep behind the keys, the cartridges' two slots, a monitor */
    ground(13.0f);
    wire_part(0, 0, 9.0f, 0);
    const kbd_t k = {18.6f, 11.0f, 0.9f, 2.7f, 16.8f, 4.8f, -8.4f, 5, 16, true};
    kbd_build(&k);
    wire_part(0, 0, 9.0f, 0);
    for (int i = 0; i < 2; i++) wire_flat(1.0f + (float)i * 4.0f, 4.4f + (float)i * 4.0f, -9.6f, -7.6f, 2.72f, W_INK);
    wire_box(1.3f, 4.1f, 2.7f, 5.0f, -9.3f, -7.9f, W_RED);
    wire_dim(3);
    for (int i = 0; i < 12; i++) wire_e(wire_v(-8.4f + (float)i * 0.6f, 2.72f, -7.4f), wire_v(-8.4f + (float)i * 0.6f, 2.72f, -10.2f), W_INK);
    wire_dim(0);
    wire_part(0, 0, -3.4f, 0);
    const set_t s = {13.2f, 10.2f, 9.6f, false, "УК-НЦ", ".", 4};
    set_build(&s);
}

static void poisk(void) {       /* the modules standing at its back */
    ground(13.0f);
    wire_part(0, 0, 9.0f, 0);
    const kbd_t k = {18.0f, 11.6f, 1.0f, 3.0f, 16.4f, 5.0f, -8.2f, 5, 15, true};
    kbd_build(&k);
    wire_part(0, 0, 9.0f, 0);
    for (int i = 0; i < 4; i++) wire_flat(-7.6f + (float)i * 4.0f, -4.4f + (float)i * 4.0f, -10.9f, -9.4f, 3.02f, W_INK);
    wire_box(-7.3f, -4.7f, 3.0f, 6.6f, -10.7f, -9.6f, W_RED);
    wire_box(-3.3f, -0.7f, 3.0f, 6.6f, -10.7f, -9.6f, W_INK);
    wire_part(0, 0, -4.2f, 0);
    const set_t s = {13.0f, 10.4f, 9.4f, false, "ПОИСК", "А:>", 4};
    set_build(&s);
}

static void orion(void) {       /* a keyboard, a television, a drive in a box */
    ground(13.5f);
    wire_part(-2.6f, 0, 8.0f, 0);
    const kbd_t k = {14.6f, 6.6f, 0.9f, 2.2f, 13.0f, 4.8f, -6.5f, 5, 13, true};
    kbd_build(&k);
    wire_part(-3.0f, 0, -1.4f, 0.06f);
    const set_t s = {12.6f, 9.4f, 8.8f, true, "ОРИОН", ">", 4};
    set_build(&s);
    const float x = 5.9f, z = 4.4f;
    wire_part(0, 0, 0, 0);
    wire_box(x, x + 6.3f, 0, 3.0f, z - 9.0f, z, W_INK);
    wire_box(x, x + 6.3f, 3.0f, 6.0f, z - 9.0f, z, W_INK);
    drive_face(x + 0.2f, 0.2f, z, false);
    drive_face(x + 0.2f, 3.2f, z, false);
    floppy_build(x + 0.2f, 3.2f, z, false);
}

static void pravetz(void) {     /* an Apple's wedge, its monitor on it, two drives */
    ground(13.5f);
    wire_part(-3.6f, 0, 8.4f, 0);
    const kbd_t k = {15.3f, 16.0f, 1.2f, 4.2f, 12.0f, 4.4f, -6.0f, 4, 13, true};
    kbd_build(&k);
    wire_part(-3.6f, 4.2f, 0.6f, 0);
    const set_t s = {11.8f, 8.6f, 8.4f, false, "ПРАВЕЦ", "]", 4};
    set_build(&s);
    const float x = 5.3f, z = 4.6f;
    wire_part(0, 0, 0, 0);
    wire_box(x, x + 6.3f, 0, 3.4f, z - 8.6f, z, W_INK);
    wire_box(x, x + 6.3f, 3.5f, 6.9f, z - 8.6f, z, W_INK);
    drive_face(x + 0.2f, 0.4f, z, false);
    drive_face(x + 0.2f, 3.9f, z, false);
    floppy_build(x + 0.2f, 3.9f, z, false);
}

static void agat(void) {        /* the red box with its drives, a colour TV on it, the keyboard before it */
    ground(13.5f);
    const float x0 = -10.0f, x1 = 10.0f, z1 = 2.6f, z0 = -11.0f, h = 6.4f;
    wire_part(0, 0, 0, 0);
    wire_box(x0, x1, 0.4f, h, z0, z1, W_RED);
    wire_front(x0 + 0.4f, x1 - 0.4f, 0.8f, h - 0.4f, z1, W_INK);
    wire_dim(3);
    for (int i = 0; i < 8; i++) wire_e(wire_v(x0 + 1.0f, 1.3f + (float)i * 0.5f, z1), wire_v(x0 + 6.4f, 1.3f + (float)i * 0.5f, z1), W_INK);
    wire_dim(0);
    words("АГАТ", x0 + 1.0f, h - 1.3f, z1 + 0.02f, 0.5f, 0.6f, 0.75f, W_RED);
    drive_face(3.4f, 0.65f, z1, false);
    drive_face(3.4f, 3.35f, z1, false);
    wire_part(0, 0, 9.8f, 0);
    const kbd_t k = {16.4f, 5.8f, 0.8f, 1.9f, 14.8f, 4.6f, -7.4f, 5, 15, true};
    kbd_build(&k);
    wire_part(-1.2f, h, 0.4f, 0);
    const set_t s = {13.6f, 9.4f, 9.4f, true, "** АГАТ **", "*", 4};
    set_build(&s);
    floppy_build(3.4f, 3.35f, z1, false);
}

static void dvk(void) {         /* the 15ИЭ terminal: a tube and its keys in one, on the drives' box */
    ground(13.5f);
    wire_part(0, 0, 0, 0);
    wire_box(-9.2f, 9.2f, 0.3f, 6.6f, -10.4f, 2.0f, W_INK);
    for (int i = 0; i < 2; i++) drive_face(2.6f, 0.6f + (float)i * 2.95f, 2.0f, false);
    wire_dim(3);
    for (int i = 0; i < 12; i++) wire_e(wire_v(-8.4f + (float)i * 0.75f, 1.2f, 2.0f), wire_v(-8.4f + (float)i * 0.75f, 5.6f, 2.0f), W_INK);
    wire_dim(0);
    wire_part(-0.6f, 6.6f, 0.6f, 0);
    const set_t s = {14.4f, 10.0f, 10.2f, false, "ДВК", ".DIR", 5};
    set_build(&s);
    wire_part(0, 0, 10.0f, 0);
    const kbd_t k = {17.0f, 6.0f, 0.9f, 2.2f, 15.6f, 4.8f, -7.8f, 5, 16, true};
    kbd_build(&k);
    floppy_build(2.6f, 3.55f, 2.0f, false);
}

static void e85(void) {         /* the professional: a low desktop box, drives at its right */
    ground(13.5f);
    wire_part(0, 0, 0, 0);
    wire_box(-10.0f, 10.0f, 0.3f, 6.2f, -11.4f, 2.4f, W_INK);
    wire_e(wire_v(-10.0f, 1.2f, 2.4f), wire_v(10.0f, 1.2f, 2.4f), W_INK);
    drive_face(3.2f, 1.9f, 2.4f, false);
    wire_front(-9.2f, 2.4f, 1.9f, 5.5f, 2.4f, W_INK);
    words("МС 0585", -8.6f, 4.5f, 2.42f, 0.42f, 0.6f, 0.66f, W_RED);
    wire_part(-0.6f, 6.2f, 0.2f, 0);
    const set_t s = {12.6f, 9.6f, 9.6f, false, "ЭВМ МС 0585", ">", 5};
    set_build(&s);
    wire_part(0, 0, 10.0f, 0);
    const kbd_t k = {19.0f, 6.0f, 0.7f, 1.8f, 17.8f, 4.8f, -8.9f, 5, 18, true};
    kbd_build(&k);
    floppy_build(3.2f, 1.9f, 2.4f, false);
}

static void irisha(void) {      /* the cards' box beside the monitor, its drives upright */
    ground(13.5f);
    wire_part(0, 0, 0, 0);
    const float x = 3.6f, z = 2.6f;
    wire_box(x, x + 7.4f, 0.3f, 9.8f, z - 11.0f, z, W_INK);
    drive_face(x + 0.9f, 3.2f, z, true);
    drive_face(x + 3.9f, 3.2f, z, true);
    words("ИРИША", x + 0.9f, 1.4f, z + 0.02f, 0.5f, 0.8f, 0.8f, W_RED);
    wire_part(-4.4f, 0, 1.0f, 0.06f);
    const set_t s = {13.0f, 10.4f, 9.6f, false, "ИРИША", "А>DIR", 5};
    set_build(&s);
    wire_part(-2.4f, 0, 9.6f, 0);
    const kbd_t k = {16.6f, 5.8f, 0.8f, 2.0f, 15.0f, 4.6f, -7.5f, 5, 15, true};
    kbd_build(&k);
    floppy_build(x + 0.9f, 3.2f, z, true);
}

static const struct {
    const char *family;
    void (*build)(void);
    model_t m;
    bool tape;
} models[] = {
    {"rk86", rk86, {4.6f, 15.0f}, true},      {"agat", agat, {7.0f, 12.6f}, false},
    {"bk", bk, {5.0f, 15.2f}, false},       {"dvk", dvk, {7.4f, 12.8f}, false},
    {"uknc", uknc, {5.0f, 14.8f}, false},   {"e85", e85, {7.0f, 12.8f}, false},
    {"poisk", poisk, {5.0f, 14.8f}, false},  {"orion", orion, {4.6f, 15.0f}, false},
    {"irisha", irisha, {5.0f, 14.8f}, false}, {"unior", unior, {4.6f, 15.0f}, true},
    {"pravetz", pravetz, {6.0f, 14.0f}, false},
};

const model_t *model_build(const char *family) {
    unsigned i = 0;
    for (unsigned k = 0; k < sizeof models / sizeof models[0]; k++)
        if (!strcmp(models[k].family, family)) i = k;
    reel_n = 0;
    flop_part = -1;
    cursor_v = -1;
    const bool still = !strcmp(family, "bk") || !strcmp(family, "uknc") || !strcmp(family, "poisk");
    shown_from = models[i].tape || still ? 60 : DROP_TO + 20;
    wire_begin();
    models[i].build();
    return &models[i].m;
}

void model_frame(int f) {
    for (int k = 0; k < reel_n; k++)
        for (int i = 0; i < 3; i++) {
            const float a = (float)f * 0.05f + (float)i * TAU / 3;
            wire_set(reel_v[k] + 1 + i, reel_x[k] + reel_r * cosf(a), reel_y, reel_z + reel_r * sinf(a));
        }
    if (flop_part >= 0) {
        float t = (float)(f - DROP_FROM) / (DROP_TO - DROP_FROM);
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        t = t * t * (3 - 2 * t);
        wire_part_move(flop_part, flop_at[0], flop_at[1], flop_at[2] + 2.8f - 8.2f * t);
    }
    if (cursor_v >= 0) {
        int n = f < shown_from ? 0 : (f - shown_from) / SHOWN_STEP + 1;
        if (n > shown_lines) n = shown_lines;
        const float y = cur_y - (float)n * cur_step, h = f / 16 & 1 ? cur_step * 0.7f : 0.0f;
        for (int i = 0; i < 4; i++) wire_set(cursor_v + i, cur_x + (i == 1 || i == 2 ? cur_w : 0), y + (i >= 2 ? h : 0), cur_z);
    }
}
