/*
 * frank-ecat — the menu over the paused machine (see ingame.h)
 *
 * The paused picture fills the screen, every other dot dark, its colours
 * folded into the art entries. Over it a sheet of paper with a red band.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ingame.h"

#include <string.h>

#include "ui_core.h"

#define CARD_W 336
#define CARD_X ((640 - CARD_W) / 2)
#define ITEM_H 30

static const ingame_ctx_t *ctx;
static uint8_t map[256] UI_PSRAM_BSS;

/* the shot's colours into the art entries: each used index its own entry
 * while there is room, the nearest one taken after */
static void palette(void) {
    theme_load_palette();
    bool used[256] = {false};
    for (int i = 0; i < ctx->shot_w * ctx->shot_h; i++) used[ctx->shot[i]] = true;
    uint32_t col[ART_COLORS];
    int n = 0;
    for (int i = 0; i < 256; i++) {
        if (!used[i]) continue;
        const uint32_t c = (uint32_t)ctx->rgb[i][0] << 16 | (uint32_t)ctx->rgb[i][1] << 8 | ctx->rgb[i][2];
        int j = 0;
        while (j < n && col[j] != c) j++;
        if (j == n && n < ART_COLORS) col[n++] = c;
        if (j == n) {   /* full: the nearest */
            int best = 1 << 30;
            for (int k = 0; k < n; k++) {
                const int dr = (int)(col[k] >> 16) - (int)(c >> 16), dg = (int)(col[k] >> 8 & 255) - (int)(c >> 8 & 255),
                          db = (int)(col[k] & 255) - (int)(c & 255);
                const int e = dr * dr + dg * dg + db * db;
                if (e < best) best = e, j = k;
            }
        }
        map[i] = (uint8_t)j;
    }
    for (int i = 0; i < n; i++) pal_set(ART_BASE + i, col[i]);
}

static void draw_backdrop(void) {
    const int w = ctx->shot_w * 256 / ctx->xk, h = ctx->shot_h * 256 / ctx->yk;
    const int x0 = (GFX_W - w) / 2, y0 = (GFX_H - h) / 2;
    for (int y = 0; y < GFX_H; y++) {
        uint8_t *d = ui_bg + y * GFX_W;
        const int sy = y < y0 ? -1 : ((y - y0) * ctx->yk) >> 8;
        const uint8_t *s = sy >= 0 && sy < ctx->shot_h ? ctx->shot + sy * ctx->shot_w : NULL;
        for (int x = 0; x < GFX_W; x++) {
            const int sx = x < x0 ? -1 : ((x - x0) * ctx->xk) >> 8;
            d[x] = (x + y) & 1 || !s || sx < 0 || sx >= ctx->shot_w ? C_BLACK : (uint8_t)(ART_BASE + map[s[sx]]);
        }
    }
}

#define CARD_H (108 + IG_ITEMS * ITEM_H + 40)

static void draw_card(int sel, const char *note) {
    static const char *const labels[IG_ITEMS] = {"Resume", "Files", "Restart", "Settings"};
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    gfx_target(ui_back);
    const int y0 = (GFX_H - CARD_H) / 2;
    gfx_fill(CARD_X, y0, CARD_W, CARD_H, C_BAR);
    gfx_fill(CARD_X + 3, y0 + 50, CARD_W - 6, CARD_H - 53, C_BG);
    gfx_fill(CARD_X + 3, y0 + 46, CARD_W - 6, 1, C_GOLD);
    theme_star(CARD_X + 30, y0 + 25, 13);
    text_draw_center(&font_head, GFX_W / 2, y0 + 33, "Paused", RAMP_CHROME);
    const int room = CARD_W - 32;
    int w = text_width(&font_bold, ctx->title, -1);
    text_draw_fit(&font_bold, GFX_W / 2 - (w < room ? w : room) / 2, y0 + 74, room, ctx->title, RAMP_TEXT);
    const char *t = note ? note : ctx->sub;
    w = text_width(&font_small, t, -1);
    text_draw_fit(&font_small, GFX_W / 2 - (w < room ? w : room) / 2, y0 + 92, room, t, note ? RAMP_ACCENT : RAMP_MUTED);
    for (int i = 0; i < IG_ITEMS; i++) {
        const int y = y0 + 106 + i * ITEM_H;
        const bool chosen = i == sel;
        if (chosen) gfx_fill(CARD_X + 14, y, CARD_W - 28, ITEM_H - 4, C_ACCENT);
        text_draw(&font_body, CARD_X + 28, y + 18, labels[i], chosen ? RAMP_ONSEL : RAMP_TEXT);
    }
    char line[64];
    text_draw_center(&font_small, GFX_W / 2, y0 + CARD_H - 16, ui_hint_line(line, sizeof line, "choose", "resume"), RAMP_MUTED);
}

ig_result_t ingame_menu(const ingame_ctx_t *c) {
    ctx = c;
    const char *note = c->note;
    palette();
    draw_backdrop();
    int sel = IG_RESUME;
    draw_card(sel, note);
    ui_show(0);
    ui_present();
    ui_fade_in(10);
    ui_input_flush();
    for (;;) {
        uint32_t in = ui_input(NULL);
        if (!in) {
            if (ui_hints_stale()) draw_card(sel, note), ui_present();
            ui_hal_wait_vblank();
            continue;
        }
        if (in & (UI_BTN_B | UI_BTN_START | UI_BTN_MENU)) sel = IG_RESUME, in = UI_BTN_A;
        if (in & UI_BTN_FILES) sel = IG_FILES, in = UI_BTN_A;
        if (in & UI_BTN_UP) sel = (sel + IG_ITEMS - 1) % IG_ITEMS;
        if (in & UI_BTN_DOWN) sel = (sel + 1) % IG_ITEMS;
        if (in & UI_BTN_A) {
            ui_fade_out(8);
            return (ig_result_t)sel;
        }
        note = NULL;
        draw_card(sel, note);
        ui_present();
    }
}
