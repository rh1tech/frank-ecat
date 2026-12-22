/*
 * frank-ecat — the menus' palette (see theme.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "theme.h"

#include "gfx.h"
#include "palette.h"

void theme_load_palette(void) {
    pal_set(C_BG, RGB_PAGE);
    pal_set(C_BAR, RGB_BAR);
    pal_set(C_CARD, RGB_CARD);
    pal_set(C_DIVIDER, RGB_DIVIDER);
    pal_set(C_ACCENT, RGB_ACCENT);
    pal_set(C_ACCENT_DARK, RGB_ACCENT_DARK);
    pal_set(C_WHITE, RGB_TEXT);
    pal_set(C_BLACK, 0);
    pal_set(C_GREY, RGB_GREY);
    pal_set(C_GREY_MID, RGB_GREY_MID);
    pal_set(C_GREY_DARK, RGB_GREY_DARK);
    pal_set(C_SEL, RGB_SEL);
    pal_set(C_GOLD, RGB_GOLD);
    pal_set(C_SEL_DIM, RGB_SEL_DIM);
    pal_set(C_GOLD_DARK, RGB_GOLD_DARK);
    pal_set(C_SCREEN, RGB_SCREEN);
    pal_ramp(RAMP_TEXT, RGB_PAGE, RGB_TEXT);
    pal_ramp(RAMP_MUTED, RGB_PAGE, RGB_MUTED);
    pal_ramp(RAMP_ACCENT, RGB_PAGE, RGB_ACCENT);
    pal_ramp(RAMP_SHADOW, RGB_PAGE, RGB_SHADOW);
    pal_ramp(RAMP_CARD, RGB_PAGE, RGB_CARD);
    pal_ramp(RAMP_ONCARD, RGB_CARD, RGB_TEXT);
    pal_ramp(RAMP_ONSEL, RGB_SEL, RGB_ONSEL);
    pal_ramp(RAMP_CHROME, RGB_BAR, RGB_CHROME);
    pal_ramp(RAMP_GOLD, RGB_BAR, RGB_GOLD);
    pal_ramp(RAMP_ONWHITE, RGB_CHROME, RGB_BAR);
    pal_ramp(RAMP_BARDARK, RGB_BAR, RGB_ACCENT_DARK);
}

/* five points, one up: inside where all but at most one of its five edges'
 * lines have the point on the centre's side; 4x4 samples a pixel, half covered
 * is enough on the band */
void theme_star(int cx, int cy, int r) {
    static const float nx[5] = {0.0f, 0.95106f, 0.58779f, -0.58779f, -0.95106f}, ny[5] = {1.0f, 0.30902f, -0.80902f, -0.80902f, 0.30902f};
    const float in = (float)r * 0.30902f;
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            int hit = 0;
            for (int s = 0; s < 16; s++) {
                const float fx = (float)x + ((float)(s & 3) - 1.5f) / 4, fy = (float)y + ((float)(s >> 2) - 1.5f) / 4;
                int out = 0;
                for (int i = 0; i < 5; i++) out += fx * nx[i] - fy * ny[i] < -in;
                hit += out < 2;
            }
            if (hit >= 8) gfx_fill(cx + x, cy + y, 1, 1, C_GOLD);
        }
}
