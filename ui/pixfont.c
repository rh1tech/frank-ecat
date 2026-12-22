/*
 * frank-ecat — the menus' pixel font (see pixfont.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "pixfont.h"

#include "fonts/rk_font.h"
#include "gfx.h"

/* А..Я in KOI-7 (0x60..0x7E): Ю А Б Ц Д Е Ф Г Х И Й К Л М Н О П Я Р С Т У Ж В
 * Ь Ы З Ш Э Щ Ч; Ъ, which it has not, as Ь */
static const uint8_t koi7[32] = {0x61, 0x62, 0x77, 0x67, 0x64, 0x65, 0x76, 0x7A, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70,
                                 0x72, 0x73, 0x74, 0x75, 0x66, 0x68, 0x63, 0x7E, 0x7B, 0x7D, 0x78, 0x79, 0x78, 0x7C, 0x60, 0x71};

uint8_t pix_code(const char **s) {
    const uint8_t c = (uint8_t)*(*s)++;
    if (c < 0x20) return ' ';
    if (c < 0x60) return c;
    if (c < 0x80) return c <= 'z' ? (uint8_t)(c == 0x60 ? 0x27 : c - 0x20) : c == '|' ? '!' : '-';
    if ((c & 0xE0) != 0xC0) {   /* longer than two bytes: a dash */
        while (((uint8_t)**s & 0xC0) == 0x80) (*s)++;
        return '-';
    }
    if (((uint8_t)**s & 0xC0) != 0x80) return '?';
    int u = (c & 31) << 6 | ((uint8_t)*(*s)++ & 63);
    if (u == 0x401 || u == 0x451) u = 0x415;   /* Ё */
    if (u == 0xB7) return '.';
    if (u < 0x410 || u > 0x44F) return '?';
    return koi7[(u - 0x410) & 31];
}

static int length(const char *s) {
    int n = 0;
    while (*s) pix_code(&s), n++;
    return n;
}

int pix_width(const char *s, int scale) { return length(s) * PIX_W * scale; }

void pix_draw_code(int x, int y, uint8_t code, int k, uint8_t c) {
    const uint8_t *g = rk_font[code >= 0x20 && code < 0x80 ? code - 0x20 : 0];
    for (int j = 0; j < PIX_H; j++)
        for (int i = 0; i < PIX_W; i++)
            if (g[j] >> (5 - i) & 1) gfx_fill(x + i * k, y + j * k, k, k, c);
}

int pix_draw(int x, int y, const char *s, int k, uint8_t c) {
    for (; *s; x += PIX_W * k) pix_draw_code(x, y, pix_code(&s), k, c);
    return x;
}

void pix_draw_center(int cx, int y, const char *s, int k, uint8_t c) { pix_draw(cx - pix_width(s, k) / 2, y, s, k, c); }
