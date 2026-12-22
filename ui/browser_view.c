/*
 * frank-ecat — the file browser's picture (see browser_view.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "browser_view.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "ui_core.h"

/* ---- pixel icons: one character a pixel, '.' clear ---- */

typedef struct {
    int w, h;
    const char *const *rows;
} icon_t;

static const char *const folder_rows[] = {
    "DDDDD.........",
    "DGGGGD........",
    "DDDDDDDDDDDDDD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DGGGGGGGGGGGGD",
    "DDDDDDDDDDDDDD",
};
/* a 5.25" floppy: the label, the hub, the window for the head */
static const char *const disk_rows[] = {
    "BBBBBBBBBBBBB",
    "BWWWWWBBBBBBB",
    "BRRRRRBBBBBBB",
    "BWWWWWBBBBBB.",
    "BBBBBBBBBBBB.",
    "BBBBBMMMBBBBB",
    "BBBBMBBBMBBBB",
    "BBBBMBBBMBBBB",
    "BBBBBMMMBBBBB",
    "BBBBBBBBBBBBB",
    "BBBBBBMBBBBBB",
    "BBBBBBMBBBBBB",
    "BBBBBBBBBBBBB",
};
/* a cassette */
static const char *const tape_rows[] = {
    "BBBBBBBBBBBBBB",
    "BWWWWWWWWWWWWB",
    "BRRRRRRRRRRRRB",
    "BWWWWWWWWWWWWB",
    "BWBBBWWWWBBBWB",
    "BWBMBWWWWBMBWB",
    "BWBBBWWWWBBBWB",
    "BBBBBBBBBBBBBB",
    "BBBMMMMMMMMBBB",
};
/* a program: a listing */
static const char *const prog_rows[] = {
    "BBBBBBBB...",
    "BWWWWWWBB..",
    "BWRRRWWBWB.",
    "BWWWWWWBBBB",
    "BWBBBBWWWWB",
    "BWWWWWWWWWB",
    "BWBBBBBBWWB",
    "BWWWWWWWWWB",
    "BWBBBBBWWWB",
    "BWWWWWWWWWB",
    "BBBBBBBBBBB",
};
static const char *const up_rows[] = {
    "...##...",
    "..####..",
    ".######.",
    "##.##.##",
    "...##...",
    "...##...",
    "...#####",
    "...#####",
};
static const icon_t icon_folder = {14, 9, folder_rows};
static const icon_t icon_disk = {13, 13, disk_rows};
static const icon_t icon_tape = {14, 9, tape_rows};
static const icon_t icon_prog = {11, 11, prog_rows};
static const icon_t icon_up = {8, 8, up_rows};

#define C_PAPER (RAMP_CHROME + 15)
static uint8_t icon_colour(char c) {
    switch (c) {
    case 'W': return C_PAPER;
    case 'R': return C_ACCENT;
    case 'M': return C_GREY;
    case 'B': return C_GREY_DARK;
    case 'G': return C_GOLD;
    case 'D': return C_GOLD_DARK;
    default: return C_GREY_DARK;
    }
}

/* chosen: the arrow in the row's text colour */
static void draw_icon(const icon_t *ic, int x, int y, bool chosen) {
    for (int j = 0; j < ic->h; j++)
        for (int i = 0; i < ic->w; i++)
            if (ic->rows[j][i] != '.')
                gfx_fill(x + i, y + j, 1, 1, chosen && ic == &icon_up ? C_PAPER : icon_colour(ic->rows[j][i]));
}

void bv_clean_name(const char *file, char *out, int n) {
    snprintf(out, (size_t)n, "%s", file);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = 0;
    for (;;) {
        int l = (int)strlen(out);
        while (l > 0 && out[l - 1] == ' ') out[--l] = 0;
        if (l < 3 || (out[l - 1] != ')' && out[l - 1] != ']')) break;
        const char open = out[l - 1] == ')' ? '(' : '[';
        char *o = strrchr(out, open);
        if (!o || o == out) break;
        *o = 0;
    }
    for (char *p = out; *p; p++)
        if (*p == '_') *p = ' ';
    if (!out[0]) snprintf(out, (size_t)n, "%s", file);
}

/* ---- the page ---- */

/* the star, FRANK in cream, ECAT in gold */
void bv_draw_logo(void) {
    theme_star(BV_LOGO_X + 13, 27, 15);
    const int x = text_draw(&font_title, BV_LOGO_X + 38, 38, "FRANK ", RAMP_CHROME);
    text_draw(&font_title, x, 38, "ECAT", RAMP_GOLD);
}

void bv_draw_page(const char *board, const char *version) {
    gfx_fill(0, 0, GFX_W, BV_HEADER_H, C_BAR);
    gfx_fill(0, BV_HEADER_H - 5, GFX_W, 1, C_GOLD);
    gfx_fill(0, BV_HEADER_H, GFX_W, BV_FOOTER_Y - BV_HEADER_H, C_BG);
    gfx_fill(0, BV_FOOTER_Y, GFX_W, GFX_H - BV_FOOTER_Y, C_BAR);
    gfx_fill(0, BV_FOOTER_Y + 4, GFX_W, 1, C_GOLD);
    bv_draw_logo();
    char right[48];
    snprintf(right, sizeof right, "%s  \xC2\xB7  v%s", board, version);
    text_level_max(12);
    text_draw(&font_small, GFX_W - 24 - text_width(&font_small, right, -1), 31, right, RAMP_CHROME);
    text_level_max(15);
}

/* ---- the list ---- */

static void size_text(char *buf, size_t n, uint32_t size) {
    if (size >= 1024 * 1024)
        snprintf(buf, n, "%lu.%lu MB", (unsigned long)(size >> 20), (unsigned long)((size >> 10) % 1024 * 10 / 1024));
    else
        snprintf(buf, n, "%lu KB", (unsigned long)((size + 1023) >> 10));
}

void bv_draw_row(const bv_t *v, int i, int y, bool chosen) {
    const bv_entry_t *e = v->entry(i, v->ctx);
    const int x = BV_LIST_X;
    uint8_t text_ramp = RAMP_TEXT, dim_ramp = RAMP_MUTED;
    if (chosen) {
        gfx_fill(x - 8, y, BV_LIST_W + 16, BV_ROW_H - 2, C_ACCENT);
        text_ramp = dim_ramp = RAMP_ONSEL;
    }
    const icon_t *ic = e->kind == BV_DIR ? &icon_folder : e->kind == BV_UP ? &icon_up : e->file == FK_DISK ? &icon_disk : e->file == FK_TAPE ? &icon_tape : &icon_prog;
    draw_icon(ic, x + (14 - ic->w) / 2, y + (BV_ROW_H - 2 - ic->h) / 2, chosen);
    const int name_x = x + 22;
    int name_w = BV_LIST_W - 22;
    if (e->kind == BV_FILE && !text_is_crisp()) {
        char s[16];
        size_text(s, sizeof s, e->size);
        const int sw = text_width(&font_small, s, -1);
        text_level_max(chosen ? 12 : 15);
        text_draw(&font_small, x + BV_LIST_W - sw, y + 16, s, dim_ramp);
        text_level_max(15);
        name_w -= sw + 10;
    }
    if (e->kind == BV_FILE) {
        char n[256];
        snprintf(n, sizeof n, "%s", e->name);
        text_draw_fit(&font_body, name_x, y + 17, name_w, n, text_ramp);
    } else {
        text_draw_fit(&font_bold, name_x, y + 17, name_w, e->kind == BV_UP ? ".." : e->name, text_ramp);
    }
}

void bv_draw_list(const bv_t *v) {
    char count[24];
    snprintf(count, sizeof count, "%d", v->count);
    const int cw = text_width(&font_small, count, -1);
    text_draw(&font_small, BV_LIST_X + BV_LIST_W - cw, 80, count, RAMP_MUTED);
    text_draw_fit(&font_small, BV_LIST_X, 80, BV_LIST_W - cw - 20, v->path, RAMP_ACCENT);
    for (int r = 0; r < BV_ROWS && v->top + r < v->count; r++) {
        const int i = v->top + r;
        bv_draw_row(v, i, BV_LIST_Y + r * BV_ROW_H, i == v->sel);
    }
    const int tx = BV_LIST_X + BV_LIST_W + 12;
    if (v->count <= BV_ROWS) {
        gfx_fill(tx, BV_HEADER_H + 16, 1, BV_FOOTER_Y - BV_HEADER_H - 32, C_DIVIDER);
    } else {
        const int ty = BV_LIST_Y, th = BV_ROWS * BV_ROW_H - 2;
        gfx_fill(tx, ty, 2, th, C_DIVIDER);
        int h = th * BV_ROWS / v->count;
        if (h < 16) h = 16;
        gfx_fill(tx, ty + (th - h) * v->top / (v->count - BV_ROWS), 2, h, C_GREY_MID);
    }
    if (v->count == 0)
        text_draw_wrap(&font_body, BV_LIST_X, BV_LIST_Y + 17, BV_LIST_W, 20, 3,
                       "Nothing here for this machine", RAMP_MUTED, true);
}

/* ---- the detail ---- */

/* the phosphor, fading in from the dark screen in 16 steps, through the
 * art entries */
void bv_detail_palette(void) { pal_ramp(ART_BASE, RGB_SCREEN, 0xF2C25AU); }

static void draw_text(const fileinfo_t *in, int level) {
    const int x = BV_DETAIL_X + (BV_DETAIL_W - FI_COLS * PIX_W) / 2, y = BV_SCREEN_Y + (BV_SCREEN_H - FI_ROWS * PIX_H) / 2;
    for (int r = 0; r < in->rows; r++)
        for (int c = 0; in->scr[r][c]; c++)
            if (in->scr[r][c] != ' ') pix_draw_code(x + c * PIX_W, y + r * PIX_H, (uint8_t)in->scr[r][c], 1, (uint8_t)(ART_BASE + level));
}

void bv_draw_detail(const bv_t *v, int level) {
    const bv_entry_t *e = v->count ? v->entry(v->sel, v->ctx) : NULL;
    const int sx = BV_DETAIL_X, sy = BV_SCREEN_Y;
    /* the terminal: its grey case, the dark screen */
    gfx_round_rect(sx - BV_BORDER, sy - BV_BORDER, BV_DETAIL_W + 2 * BV_BORDER, BV_SCREEN_H + 2 * BV_BORDER, 6, RAMP_CARD);
    gfx_fill(sx - 4, sy - 4, BV_DETAIL_W + 8, BV_SCREEN_H + 8, C_GREY_DARK);
    gfx_fill(sx - 1, sy - 1, BV_DETAIL_W + 2, BV_SCREEN_H + 2, C_SCREEN);
    if (!e || e->kind != BV_FILE || !v->info) return;
    const fileinfo_t *in = v->info;
    char clean[256];
    bv_clean_name(e->name, clean, sizeof clean);
    if (level > 0) draw_text(in, level);

    /* under it: the title, what it is, the facts */
    const int w = BV_DETAIL_W + 2 * BV_BORDER;
    int y = sy + BV_SCREEN_H + BV_BORDER + 34;
    const int lines = text_draw_wrap(&font_head, sx - BV_BORDER, y, w, 26, 2, clean, RAMP_TEXT, true);
    y += (lines - 1) * 26 + 24;
    text_draw_fit(&font_bold, sx - BV_BORDER, y, w, in->what, RAMP_MUTED);
    text_draw_fit(&font_small, sx - BV_BORDER, y + 20, w, in->detail, RAMP_MUTED);
    for (int p = 0; p < BV_PLACES; p++)
        if (v->in[p] && v->place[p] && !strcmp(v->in[p], e->name)) {
            char t[64];
            snprintf(t, sizeof t, "In: %s", v->place[p]);
            text_draw(&font_bold, sx - BV_BORDER, y + 42, t, RAMP_ACCENT);
            break;
        }
}

/* ---- the footer ---- */

void bv_draw_footer(const bv_t *v) {
    const int y = BV_FOOTER_Y + 13;
    const bv_entry_t *e = v->count ? v->entry(v->sel, v->ctx) : NULL;
    int x = 24;
    const bool file = e && e->kind == BV_FILE;
    if (e) x = ui_hint(x, y, UI_BTN_A, !file ? "Open" : e->file == FK_DISK ? "Insert" : e->file == FK_TAPE ? "Play" : "Load");
    if (file) x = ui_hint(x, y, UI_BTN_X, "More");
    x = ui_hint(x, y, UI_BTN_B, v->at_root ? "Close" : "Up");
    if (!v->at_root) x = ui_hint(x, y, UI_BTN_FILES, "Close");
    if (v->note || v->count) {
        char pos[24];
        const char *t = v->note;
        if (!t) {
            snprintf(pos, sizeof pos, "%d / %d", v->sel + 1, v->count);
            t = pos;
        }
        text_level_max(12);
        text_draw(&font_small, GFX_W - 24 - text_width(&font_small, t, -1), y + 18, t, RAMP_CHROME);
        text_level_max(15);
    }
}
