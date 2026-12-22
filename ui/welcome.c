/*
 * frank-ecat — the welcome screen (see welcome.h)
 *
 *   sheet    the frame, wider at the left, where the drawing is bound
 *   model    the area between; nothing else is drawn there
 *   block    at the lower right: the title, the machine, the board
 *
 * The sheet is composed in ui_back and put on screen once; the edges are drawn
 * there too and the box that changed copied after the vertical blank (lines
 * drawn straight on the screen's rows flicker).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "welcome.h"

#include <math.h>
#include <stdio.h>

#include "models.h"
#include "ui_core.h"
#include "wire.h"

#define FRAMES 450

#define SX0 34          /* the frame */
#define SY0 12
#define SX1 628
#define SY1 468
#define BX 154          /* the title block */
#define BY 366
#define BC 390          /* its columns */

#define RGB_LIGHT 0xF4F1EAU
#define PEN (RAMP_TEXT + 15)

static void rule(int x0, int y0, int x1, int y1, int t) { gfx_fill(x0, y0, x1 > x0 ? x1 - x0 + t : t, y1 > y0 ? y1 - y0 + t : t, PEN); }

static const char *shown_notice;
#define NOTICE_RECT SX0 + 8, 436, BX - SX0 - 16, 26
static void draw_notice(const char *t) {
    gfx_target(ui_back);
    gfx_fill(NOTICE_RECT, C_BG);
    if (t) text_draw_wrap(&font_small, SX0 + 10, 447, BX - SX0 - 20, 14, 2, t, RAMP_ACCENT, true);
    shown_notice = t;
}

static void field(int y, const char *name, const char *value) {
    text_draw(&font_body, BX + 8, y + 1, name, RAMP_MUTED);
    text_draw_fit(&font_body, BX + 74, y + 1, BC - BX - 78, value, RAMP_TEXT);
}

static void sheet(const welcome_ctx_t *c) {
    gfx_target(ui_back);
    gfx_fill(0, 0, GFX_W, GFX_H, C_BG);
    rule(SX0, SY0, SX1, SY0, 2), rule(SX0, SY1, SX1, SY1, 2);
    rule(SX0, SY0, SX0, SY1, 2), rule(SX1, SY0, SX1, SY1, 2);
    /* the block */
    rule(BX, BY, SX1, BY, 2), rule(BX, BY, BX, SY1, 2), rule(BC, BY, BC, SY1, 2);
    for (int i = 1; i < 5; i++) gfx_fill(BX, BY + i * 20 + 1, BC - BX, 1, PEN);
    gfx_fill(BX + 67, BY, 1, SY1 - BY, PEN);
    rule(BC, BY + 46, SX1, BY + 46, 2);
    rule(BC, BY + 80, SX1, BY + 80, 2);
    field(BY + 15, "Board", c->board);
    char v[32];
    snprintf(v, sizeof v, "v%s", c->version);
    field(BY + 35, "Version", v);
    field(BY + 55, "Clocks", c->clocks);
    snprintf(v, sizeof v, "%d of %d", c->sheet, c->sheets);
    field(BY + 75, "Model", v);
    field(BY + 95, "Drawn", "rh1.tech");
    const int mid = (BC + SX1) / 2;
    const int x = mid - text_width(&font_title, "FRANK ECAT", -1) / 2;
    text_draw(&font_title, text_draw(&font_title, x, BY + 35, "FRANK ", RAMP_TEXT), BY + 35, "ECAT", RAMP_ACCENT);
    int w = text_width(&font_head, c->machine, -1);
    const font_t *big = w <= SX1 - BC - 16 ? &font_head : &font_bold;
    w = text_width(big, c->machine, -1);
    const int room = SX1 - BC - 16;
    text_draw_fit(big, mid - (w < room ? w : room) / 2, BY + 70, room, c->machine, RAMP_TEXT);
    w = text_width(&font_body, c->machine_en, -1);
    text_draw_fit(&font_body, mid - (w < room ? w : room) / 2, BY + 97, room, c->machine_en, RAMP_MUTED);
    /* the notes at the left of it */
    text_draw(&font_body, SX0 + 12, 392, "F11  files", RAMP_MUTED);
    text_draw(&font_body, SX0 + 12, 412, "F12  menu", RAMP_MUTED);
    draw_notice(c->notice ? c->notice() : NULL);
}

/* a turn in about seven seconds, from the front right; a slow nod */
static float yaw_at(int f) { return -0.75f + (float)f * 0.0143f; }
static float pitch_at(int f) { return 0.36f + 0.05f * sinf((float)f * 0.02f); }

bool welcome_run(const welcome_ctx_t *c) {
    theme_load_palette();
    /* its own colours: light print on black, the machine in red */
    pal_set(C_BG, 0);
    pal_ramp(RAMP_TEXT, 0, RGB_LIGHT);
    pal_ramp(RAMP_ACCENT, 0, RGB_LIGHT);
    pal_ramp(RAMP_MUTED, 0, 0xD2CEC6U);
    pal_ramp(W_INK, 0, 0xE8281EU);
    pal_ramp(W_RED, 0, 0xFF6A5AU);    /* the lamps, the marks */
    pal_ramp(W_BLUE, 0, 0xD0453AU);   /* a picture on the screen */
    const model_t *m = model_build(c->family);
    const wire_box_t area = {SX0 + 4, SY0 + 4, SX1 - 2, BY - 2};
    wire_view(area, (SX0 + SX1) / 2, 190, m->mid_y, m->scale);
    sheet(c);
    ui_show(0);
    ui_present();
    ui_input_flush();
    bool done = false;
    uint32_t before = ui_hal_ms();
    for (int f = 0; f < FRAMES && !done;) {
        if (ui_input(NULL)) done = true;
        const char *note = c->notice ? c->notice() : NULL;
        const bool noted = note != shown_notice;
        if (noted) draw_notice(note);
        model_frame(f);
        ui_show(f < 16 ? ui_ease_io(f + 1, 16) : 256);
        const wire_box_t b = wire_draw(f, yaw_at(f), pitch_at(f));
        ui_hal_wait_vblank();
        ui_copy_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
        if (noted) ui_copy_rect(NOTICE_RECT);
        /* f in 60ths of a second: a slow frame does not slow the turn */
        const uint32_t now = ui_hal_ms(), n = (now - before + 8) * 60 / 1000;
        f += n ? (int)n : 1;
        before = now;
    }
    ui_fade_out(16);
    return done;
}
