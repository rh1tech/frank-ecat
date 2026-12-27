/*
 * frank-ecat — the file browser (see browser.h)
 *
 * The folder's entries live in PSRAM: an array, their names in a pool.
 * Every frame the loop reads the buttons, moves the choice, and redraws
 * what changed into ui_back, then copies those rectangles in after the
 * vertical blank. The detail column fades: out as soon as the choice moves,
 * in once it has rested (the file is read then).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "browser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "browser_view.h"
#include "ff.h"
#include "ui_core.h"

#define MAX_ENTRIES 2048
#define POOL_BYTES (96 * 1024)
#define REST_MS 120   /* the choice still this long: the file is read */

typedef struct {
    uint32_t name;   /* offset in pool */
    uint32_t size;
    uint8_t kind;    /* bv_kind_t */
    uint8_t file;    /* file_kind_t */
} ent_t;

static ent_t *ents;
static char *pool;
static int nent;
static uint32_t pool_used;
static char dir[192] UI_PSRAM_BSS;
static int sel, top;
static const browser_ctx_t *ctx;

static const char *name_of(int i) { return pool + ents[i].name; }

static const bv_entry_t *entry_at(int i, void *c) {
    (void)c;
    static bv_entry_t e;
    e.name = name_of(i);
    e.kind = (bv_kind_t)ents[i].kind;
    e.file = (file_kind_t)ents[i].file;
    e.size = ents[i].size;
    return &e;
}

/* ---- the folder ---- */

static int cmp_ent(const void *a, const void *b) {
    const ent_t *x = a, *y = b;
    if (x->kind != y->kind) return x->kind - y->kind;   /* .., folders, files */
    return strcasecmp(pool + x->name, pool + y->name);
}

static void add(const char *name, bv_kind_t kind, file_kind_t file, uint32_t size) {
    const size_t l = strlen(name) + 1;
    if (nent >= MAX_ENTRIES || pool_used + l > POOL_BYTES) return;
    memcpy(pool + pool_used, name, l);
    ents[nent].name = pool_used;
    ents[nent].kind = (uint8_t)kind;
    ents[nent].file = (uint8_t)file;
    ents[nent].size = size;
    pool_used += (uint32_t)l;
    nent++;
}

static bool load_dir(const char *path) {
    if (!ents) ents = ui_hal_alloc(MAX_ENTRIES * sizeof *ents);
    if (!pool) pool = ui_hal_alloc(POOL_BYTES);
    FFDIR d;
    if (!ents || !pool || f_opendir(&d, path) != FR_OK) return false;
    nent = 0;
    pool_used = 0;
    if (path != dir) snprintf(dir, sizeof dir, "%s", path);
    if (strcmp(dir, "/")) add("..", BV_UP, FK_OTHER, 0);
    FILINFO fi;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
        if (fi.fname[0] == '.' || fi.fattrib & (AM_HID | AM_SYS)) continue;   /* hidden; macOS's ._ files too */
        if (fi.fattrib & AM_DIR) {
            if (!strcasecmp(fi.fname, "System Volume Information")) continue;
            add(fi.fname, BV_DIR, FK_OTHER, 0);
        } else {
            const file_kind_t k = ctx->kind(fi.fname);
            if (k != FK_OTHER) add(fi.fname, BV_FILE, k, (uint32_t)fi.fsize);
        }
    }
    f_closedir(&d);
    qsort(ents, (size_t)nent, sizeof *ents, cmp_ent);
    sel = top = 0;
    return true;
}

static void child_path(char *out, size_t n, const char *name) {
    snprintf(out, n, "%s%s%s", dir, strcmp(dir, "/") ? "/" : "", name);
}

static int find_name(const char *name) {
    for (int i = 0; i < nent; i++)
        if (!strcasecmp(name_of(i), name)) return i;
    return -1;
}

static void keep_in_view(void) {
    if (sel < top) top = sel;
    if (sel >= top + BV_ROWS) top = sel - BV_ROWS + 1;
    if (top > nent - BV_ROWS) top = nent - BV_ROWS;
    if (top < 0) top = 0;
}

/* "SD / ecat / software" */
static void crumbs(char *out, size_t n) {
    snprintf(out, n, "SD");
    const char *p = dir;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *e = strchr(p, '/');
        const int l = e ? (int)(e - p) : (int)strlen(p);
        snprintf(out + strlen(out), n - strlen(out), " / %.*s", l, p);
        p += l;
    }
}

/* ---- the chosen file ---- */

static fileinfo_t *info;   /* PSRAM */
static bool have_info;

static void load_detail(int i) {
    have_info = false;
    if (i < 0 || i >= nent || ents[i].kind != BV_FILE) return;
    if (!info) info = ui_hal_alloc(sizeof *info);
    if (!info) return;
    char path[300];
    child_path(path, sizeof path, name_of(i));
    fileinfo_read(path, name_of(i), (file_kind_t)ents[i].file, info);
    have_info = true;
}

/* ---- drawing ---- */

static char crumb_text[300] UI_PSRAM_BSS;
static const char *footer_note;

static bv_t view(int detail_for) {
    bv_t v = {
        .path = crumb_text,
        .entry = entry_at,
        .count = nent,
        .sel = sel,
        .top = top,
        .in = ctx->in,
        .place = ctx->place,
        .note = footer_note,
        .at_root = !strcmp(dir, "/"),
    };
    if (detail_for >= 0 && have_info) v.info = info;
    return v;
}

static void draw_list(void) {
    ui_back_restore(BV_LIST_RECT);
    const bv_t v = view(-1);
    gfx_target(ui_back);
    bv_draw_list(&v);
}

static void draw_footer(void) {
    ui_back_restore(BV_FOOTER_RECT);
    const bv_t v = view(-1);
    gfx_target(ui_back);
    bv_draw_footer(&v);
}

/* the detail at level 0..15 (0: an empty screen) */
static void draw_detail(int detail_for, int level) {
    ui_back_restore(BV_DETAIL_RECT);
    bv_t v = view(detail_for);
    if (detail_for >= 0 && detail_for < nent && level > 0) v.sel = detail_for;
    else v.info = NULL;
    gfx_target(ui_back);
    text_level_max(level < 1 ? 1 : level);
    bv_draw_detail(&v, level);
    text_level_max(15);
}

/* ---- what to do with a file ---- */

typedef enum { W_LOAD, W_PLAY, W_DRIVE, W_START, W_EJECT, W_DELETE } what_t;

#define WIN_W 324
#define WIN_X ((GFX_W - WIN_W) / 2)

static void window(int y, int h, const char *title) {
    gfx_target(ui_back);
    gfx_fill(WIN_X, y, WIN_W, h, C_ACCENT);
    gfx_fill(WIN_X + 2, y + 34, WIN_W - 4, h - 36, C_BG);
    text_draw(&font_bold, WIN_X + 16, y + 23, title, RAMP_CHROME);
}

static uint32_t wait_input(void) {
    uint32_t in;
    while (!(in = ui_input(NULL))) ui_hal_wait_vblank();
    return in;
}

static int place_of(const char *name) {
    for (int p = 0; p < BV_PLACES; p++)
        if (ctx->place[p] && ctx->in[p] && !strcasecmp(ctx->in[p], name)) return p;
    return -1;
}

/* Enter deletes the chosen file; anything else does not */
static bool delete_it(void) {
    char path[300], hint[64];
    child_path(path, sizeof path, name_of(sel));
    if (place_of(name_of(sel)) >= 0) {
        footer_note = "The machine has it: take it out first";
        return false;
    }
    const int h = 142, y = (GFX_H - h) / 2;
    window(y, h, "DELETE THE FILE");
    text_draw_fit(&font_bold, WIN_X + 20, y + 62, WIN_W - 40, name_of(sel), RAMP_TEXT);
    text_draw(&font_small, WIN_X + 20, y + 84, "from the SD card", RAMP_MUTED);
    text_draw(&font_small, WIN_X + 20, y + 116, ui_hint_line(hint, sizeof hint, "delete", "keep it"), RAMP_TEXT);
    ui_present();
    ui_input_flush();
    if (!(wait_input() & UI_BTN_A)) return false;
    if (f_unlink(path) != FR_OK) {
        footer_note = "It could not be deleted";
        return false;
    }
    return true;
}

/* A small window over the page: what can be done with the chosen file.
 * True: picked; false: nothing, or done here (*deleted) */
static bool more(browser_pick_t *pick, bool *deleted) {
    struct {
        what_t what;
        int place;
        char label[48];
    } way[2 * BV_PLACES + 2];
    int n = 0;
#define WAY(w, p, ...) (way[n].what = (w), way[n].place = (p), snprintf(way[n].label, sizeof way[n].label, __VA_ARGS__), n++)
    const file_kind_t k = (file_kind_t)ents[sel].file;
    const int out = place_of(name_of(sel));
    if (k == FK_PROGRAM) WAY(W_LOAD, 0, "Load it into memory");
    if (k == FK_TAPE) WAY(W_PLAY, BV_TAPE, "Put the tape in and play it");
    if (k == FK_DISK) {
        int first = -1;
        for (int p = 0; p < BV_TAPE; p++) {
            if (!ctx->place[p] || !ctx->takes(p, name_of(sel))) continue;
            if (first < 0) first = p;
            WAY(W_DRIVE, p, "Into %s", ctx->place[p]);
        }
        if (first >= 0) WAY(W_START, first, "Into %s, and restart", ctx->place[first]);
        if (out >= 0) WAY(W_EJECT, out, "Take it out");
    }
    WAY(W_DELETE, 0, "Delete it");
    const int h = 46 + n * 28 + 8, y = (GFX_H - h) / 2;
    gfx_target(ui_back);
    if (ui_hal_shadow()) gfx_shadow(WIN_X, y + 8, WIN_W, h, 2, 16, 12, RAMP_SHADOW);
    int at = 0;
    for (;;) {
        window(y, h, "THIS FILE");
        for (int i = 0; i < n; i++) {
            const int ry = y + 42 + i * 28;
            if (i == at) gfx_fill(WIN_X + 10, ry, WIN_W - 20, 25, C_ACCENT);
            text_draw_fit(&font_body, WIN_X + 20, ry + 17, WIN_W - 40, way[i].label, i == at ? RAMP_ONSEL : RAMP_TEXT);
        }
        ui_present();
        const uint32_t in = wait_input();
        if (in & UI_BTN_UP) at = (at + n - 1) % n;
        if (in & UI_BTN_DOWN) at = (at + 1) % n;
        if (in & UI_BTN_A) {
            const what_t w = way[at].what;
            if (w == W_DELETE) {
                *deleted = delete_it();
                return false;
            }
            pick->place = way[at].place;
            pick->eject = w == W_EJECT;
            pick->restart = w == W_START;
            return true;
        }
        if (in & (UI_BTN_B | UI_BTN_X | UI_BTN_START | UI_BTN_MENU | UI_BTN_FILES)) return false;
    }
}

/* ---- the loop ---- */

browser_result_t browser_run(const browser_ctx_t *c, browser_pick_t *pick) {
    ctx = c;
    footer_note = NULL;
    /* the folder left last time, the library, the card's root */
    if (!load_dir(c->dir) && !load_dir("/ecat/software") && !load_dir("/")) nent = 0;
    for (int p = 0; p < BV_PLACES; p++) {
        const int i = c->in[p] ? find_name(c->in[p]) : -1;
        if (i >= 0) {
            sel = i;
            break;
        }
    }
    keep_in_view();
    crumbs(crumb_text, sizeof crumb_text);

    theme_load_palette();
    bv_detail_palette();
    gfx_target(ui_bg);
    bv_draw_page(c->board, c->version);
    memcpy(ui_back, ui_bg, GFX_W * GFX_H);
    load_detail(sel);
    int detail_for = sel, level = 15, target = 15;
    draw_list();
    draw_footer();
    draw_detail(detail_for, level);
    ui_show(0);
    ui_present();
    ui_fade_in(12);
    ui_input_flush();

    uint32_t moved_at = ui_hal_ms();
    char typed[16] = "";
    uint32_t typed_at = 0;
    browser_result_t result;
    for (;;) {
        uint32_t held;
        const uint32_t in = ui_input(&held), now = ui_hal_ms();
        bool list_dirty = false, footer_dirty = ui_hints_stale(), detail_dirty = false;
        int old = sel;

        if (in & UI_BTN_UP) sel--;
        if (in & UI_BTN_DOWN) sel++;
        if (in & (UI_BTN_L | UI_BTN_LEFT)) sel -= BV_ROWS;
        if (in & (UI_BTN_R | UI_BTN_RIGHT)) sel += BV_ROWS;
        if (in & (UI_BTN_UP | UI_BTN_DOWN)) {   /* the ends wrap round */
            if (sel < 0) sel = nent - 1;
            if (sel >= nent) sel = 0;
        }
        if (sel < 0) sel = 0;
        if (sel >= nent) sel = nent ? nent - 1 : 0;

        /* typing: the first entry that starts with what was typed */
        const int ch = ui_hal_char();
        if (ch) {
            if (now - typed_at > 1000) typed[0] = 0;
            typed_at = now;
            const size_t l = strlen(typed);
            if (l + 1 < sizeof typed) typed[l] = (char)ch, typed[l + 1] = 0;
            for (int i = 0; i < nent; i++)
                if (ents[i].kind != BV_UP && !strncasecmp(name_of(i), typed, strlen(typed))) {
                    sel = i;
                    break;
                }
        }

        const bool open = (in & UI_BTN_A) && nent;
        const bool file = nent && ents[sel].kind == BV_FILE;
        bool picked = open && file;
        if (picked) {
            pick->place = 0;
            while (ents[sel].file == FK_DISK && pick->place < BV_TAPE - 1 &&
                   !(ctx->place[pick->place] && ctx->takes(pick->place, name_of(sel)))) pick->place++;
            pick->restart = pick->eject = false;
        } else if ((in & UI_BTN_X) && file) {
            bool deleted = false;
            footer_note = NULL;
            picked = more(pick, &deleted);
            if (deleted) {
                const int was = sel, first = top;
                load_dir(dir);
                sel = was < nent ? was : nent ? nent - 1 : 0;
                top = first;
                keep_in_view();
                load_detail(sel);
                detail_for = sel, level = target = 15;
            }
            if (!picked) {   /* the page without the window */
                memcpy(ui_back, ui_bg, GFX_W * GFX_H);
                draw_list();
                draw_footer();
                draw_detail(detail_for, level);
                ui_present();
                ui_input_flush();
                continue;
            }
        }
        if (picked) {
            child_path(pick->path, sizeof pick->path, name_of(sel));
            pick->file = (file_kind_t)ents[sel].file;
            result = BROWSER_PICKED;
            break;
        }
        if (in & UI_BTN_MENU) {
            result = BROWSER_MENU;
            break;
        }
        if (in & (UI_BTN_FILES | UI_BTN_START)) {
            result = BROWSER_BACK;
            break;
        }
        const bool at_root = !strcmp(dir, "/");
        const bool up = ((in & UI_BTN_B) && !at_root) || (open && ents[sel].kind == BV_UP);
        if ((in & UI_BTN_B) && at_root) {
            result = BROWSER_BACK;
            break;
        }
        if ((open && ents[sel].kind == BV_DIR) || up) {
            char next[192], from[96] = "";
            if (up) {
                /* up: the folder we leave is chosen there */
                snprintf(next, sizeof next, "%s", dir);
                char *slash = strrchr(next, '/');
                snprintf(from, sizeof from, "%s", slash ? slash + 1 : "");
                if (slash == next) next[1] = 0;
                else if (slash) *slash = 0;
            } else {
                child_path(next, sizeof next, name_of(sel));
            }
            for (; level > 0; level = level > 5 ? level - 5 : 0) {
                draw_detail(detail_for, level);
                ui_hal_wait_vblank();
                ui_copy_rect(BV_DETAIL_RECT);
            }
            if (load_dir(next)) {
                const int i = from[0] ? find_name(from) : -1;
                if (i >= 0) sel = i;
                keep_in_view();
                crumbs(crumb_text, sizeof crumb_text);
            }
            detail_for = -1;
            target = 0;
            moved_at = now;
            list_dirty = footer_dirty = detail_dirty = true;
            old = -1;
        }

        if (sel != old) {
            footer_note = NULL;
            keep_in_view();
            list_dirty = footer_dirty = true;
            moved_at = now;
            target = 0;   /* the old details out */
        }

        /* the details of a choice that has rested, read once the old ones are out */
        if (detail_for != sel && level == 0 && now - moved_at >= REST_MS && !(held & (UI_BTN_UP | UI_BTN_DOWN))) {
            load_detail(sel);
            detail_for = sel;
            target = 15;
        }
        if (detail_for == sel && level == 0 && target == 0) target = 15;   /* moved back to it */
        if (level != target) {
            level = target > level ? (level + 3 > 15 ? 15 : level + 3) : (level > 5 ? level - 5 : 0);
            detail_dirty = true;
        }

        if (list_dirty) draw_list();
        if (footer_dirty) draw_footer();
        if (detail_dirty) draw_detail(detail_for, level);
        ui_hal_wait_vblank();
        if (list_dirty) ui_copy_rect(BV_LIST_RECT);
        if (footer_dirty) ui_copy_rect(BV_FOOTER_RECT);
        if (detail_dirty) ui_copy_rect(BV_DETAIL_RECT);
    }
    if (nent) snprintf(c->dir, c->dir_size, "%s", dir);
    ui_fade_out(result == BROWSER_MENU ? 8 : 12);
    return result;
}

void browser_free(void) {
    ui_hal_free(ents);
    ui_hal_free(pool);
    ui_hal_free(info);
    ents = NULL, pool = NULL, info = NULL;
}
