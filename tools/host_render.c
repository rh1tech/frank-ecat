/*
 * frank-ecat — the menu screens rendered on the desktop, through the same
 * drawing code as the firmware, to PPM files (tools/host_render.sh makes
 * PNGs of them). The browser's files come from $SD (a copy of the card).
 *
 *   SD=/path/to/card FAMILY=bk host_render OUT_DIR
 *
 * FN_PIO=1 shows the colours of the PIO output (the DC-balanced levels);
 * PAD=1 a gamepad's hints; ONLY=welcome stops after that.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "ff.h"
#include "browser.h"
#include "ingame.h"
#include "settings_ui.h"
#include "ui_core.h"
#include "welcome.h"

/* ---- FatFs on stdio ---- */

static void sd_path(char *out, size_t n, const char *p) {
    const char *root = getenv("SD") ? getenv("SD") : ".";
    snprintf(out, n, "%s/%s", root, p);
}
FRESULT f_open(FIL *f, const char *path, int mode) {
    (void)mode;
    char p[512];
    sd_path(p, sizeof p, path);
    f->fp = fopen(p, "rb");
    return f->fp ? FR_OK : FR_NO_FILE;
}
FRESULT f_read(FIL *f, void *buf, UINT n, UINT *got) {
    *got = (UINT)fread(buf, 1, n, f->fp);
    return FR_OK;
}
FRESULT f_lseek(FIL *f, FSIZE_t pos) { return fseek(f->fp, (long)pos, SEEK_SET) ? FR_NO_FILE : FR_OK; }
FSIZE_t f_size(FIL *f) {
    const long at = ftell(f->fp);
    fseek(f->fp, 0, SEEK_END);
    const long n = ftell(f->fp);
    fseek(f->fp, at, SEEK_SET);
    return (FSIZE_t)n;
}
FRESULT f_close(FIL *f) {
    fclose(f->fp);
    return FR_OK;
}
FRESULT f_stat(const char *path, FILINFO *fi) {
    char p[512];
    sd_path(p, sizeof p, path);
    struct stat st;
    if (stat(p, &st)) return FR_NO_FILE;
    if (fi) fi->fsize = (FSIZE_t)st.st_size;
    return FR_OK;
}
FRESULT f_unlink(const char *path) {
    (void)path;
    return FR_OK;
}
FRESULT f_opendir(FFDIR *d, const char *path) {
    sd_path(d->path, sizeof d->path, path);
    d->d = opendir(d->path);
    return d->d ? FR_OK : FR_NO_FILE;
}
FRESULT f_readdir(FFDIR *d, FILINFO *fi) {
    struct dirent *e = readdir(d->d);
    if (!e) {
        fi->fname[0] = 0;
        return FR_OK;
    }
    snprintf(fi->fname, sizeof fi->fname, "%s", e->d_name);
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", d->path, e->d_name);
    struct stat st;
    stat(p, &st);
    fi->fsize = (FSIZE_t)st.st_size;
    fi->fattrib = S_ISDIR(st.st_mode) ? AM_DIR : 0;
    return FR_OK;
}
FRESULT f_closedir(FFDIR *d) {
    closedir(d->d);
    return FR_OK;
}

/* ---- ui_hal on the desktop ---- */

static uint8_t fb[UI_SCREEN_W * UI_SCREEN_H];
static uint32_t pal_shown[256];
static uint32_t ms;
static int pio;
static const char *out_dir;

typedef struct {
    int frame;
    uint32_t buttons;   /* held from this frame on */
    const char *dump;   /* or the screen saved as this */
} step_t;
static const step_t *script;
static int frame;
static uint32_t held_now;

static void write_ppm(const char *name) {
    char p[512];
    snprintf(p, sizeof p, "%s/%s%s.ppm", out_dir, name, pio ? "_pio" : "");
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", UI_SCREEN_W, UI_SCREEN_H);
    for (int i = 0; i < UI_SCREEN_W * UI_SCREEN_H; i++) {
        const uint32_t c = ui_hal_quantize(pal_shown[fb[i]]);
        fputc((int)(c >> 16 & 255), f), fputc((int)(c >> 8 & 255), f), fputc((int)(c & 255), f);
    }
    fclose(f);
    printf("%s\n", p);
}

uint8_t *ui_hal_row(int y) { return fb + y * UI_SCREEN_W; }
void ui_hal_wait_vblank(void) {
    ms += 16;
    frame++;
    for (const step_t *st = script; st && st->frame >= 0; st++) {
        if (st->frame != frame) continue;
        if (st->dump) write_ppm(st->dump);
        else held_now = st->buttons;
    }
}
void ui_hal_palette(const uint32_t *rgb) { memcpy(pal_shown, rgb, sizeof pal_shown); }
void *ui_hal_alloc(size_t n) { return calloc(1, n); }
void ui_hal_free(void *p) { free(p); }
uint32_t ui_hal_ms(void) { return ms; }
uint32_t ui_hal_buttons(void) { return held_now; }
bool ui_hal_kbd_hints(void) { return getenv("PAD") == NULL; }
bool ui_hal_shadow(void) { return !getenv("NOSHADOW"); }
bool ui_hal_text_crisp(void) { return false; }
int ui_hal_char(void) { return 0; }
int ui_hal_key_pressed(void) { return 0; }
void ui_hal_reset_keys(void) {}
uint32_t ui_hal_quantize(uint32_t c) {
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        int v = (c >> sh) & 255;
        v = pio ? ui_balanced_level(v) : (v >> 3) * 255 / 31;
        out |= (uint32_t)v << sh;
    }
    return out;
}

static void run(const step_t *s) {
    script = s;
    frame = 0;
    held_now = 0;
}

/* ---- a settings page to look at (the firmware's are platform/ecat_menu.c's) ---- */

static int v_vol = 9, v_crt = 1, v_model = 1, v_on = 1;
static const char *const crt_opts[] = {"Off", "Scanlines", "Aperture grille"};
static const char *const model_opts[] = {"Agat-7 140 KB", "Agat-7 840 KB", "Agat-9"};
static const char *txt_in(void) { return "GAMES.DSK"; }
static const char *txt_speed(void) { return "0.88 MHz"; }
static void nothing(void) {}
static const si_item_t machine[] = {
    {"Model", SI_RADIO, 0, 2, model_opts, .var = &v_model, .help = "The board restarts as it on leaving."},
    {"Speed", SI_INFO, .text = txt_speed, .help = "The processor's, as it runs."},
    {"Drive 1", SI_INFO, .text = txt_in, .help = "The disk in the first drive."},
    {"Take out drive 1", SI_ACTION, .run = nothing, .help = "Its changes are not kept."},
    {"Welcome screen", SI_BOOL, .var = &v_on, .help = "The turning computer when the board starts."},
};
static const si_item_t picture[] = {
    {"CRT effect", SI_RADIO, 0, 2, crt_opts, .var = &v_crt, .help = "A tube's look on the machine's picture."}};
static const si_item_t sound[] = {{"Volume", SI_INT, 0, 16, .var = &v_vol, .help = "The machine's loudness."}};
static const si_cat_t cats[] = {
    {"Machine", machine, 5, NULL}, {"Picture", picture, 1, NULL}, {"Sound", sound, 1, NULL}, {"System", sound, 1, NULL},
};

static bool ends(const char *n, const char *e) {
    const size_t l = strlen(n), k = strlen(e);
    return l > k && !strcasecmp(n + l - k, e);
}
static file_kind_t kind(const char *n) {
    static const char *const disks[] = {".dsk", ".img", ".odi", ".gmd", ".cpm"}, *const tapes[] = {".bt", ".tap", ".cas", ".rko"},
                             *const progs[] = {".rk", ".rkr", ".rkm", ".rka", ".gam", ".ord", ".bru", ".bin"};
    for (unsigned i = 0; i < 5; i++) if (ends(n, disks[i])) return FK_DISK;
    for (unsigned i = 0; i < 4; i++) if (ends(n, tapes[i])) return FK_TAPE;
    for (unsigned i = 0; i < 8; i++) if (ends(n, progs[i])) return FK_PROGRAM;
    return FK_OTHER;
}
static bool takes(int p, const char *n) { return p < 2 && kind(n) == FK_DISK; }
static const char *notice(void) { return getenv("NOTICE"); }

int main(int argc, char **argv) {
    out_dir = argc > 1 ? argv[1] : ".";
    pio = getenv("FN_PIO") != NULL;
    const char *family = getenv("FAMILY") ? getenv("FAMILY") : "rk86", *ru = getenv("RU") ? getenv("RU") : "Радио-86РК";
    ui_init();
    static char wn[5][24];
    static step_t s_welcome[8];
    static const int at[5] = {20, 110, 210, 300, 400};
    for (int i = 0; i < 5; i++) {
        snprintf(wn[i], sizeof wn[i], "w_%s_%d", family, i);
        s_welcome[i] = (step_t){at[i], 0, wn[i]};
    }
    s_welcome[5] = (step_t){405, UI_BTN_A, NULL};
    s_welcome[6] = (step_t){-1, 0, NULL};
    run(s_welcome);
    const welcome_ctx_t wc = {.family = family, .board = "M2", .version = "1.01", .clocks = "504 / 168 / 126 MHz", .machine = ru,
                              .machine_en = "The firmware's machine", .sheet = 1, .sheets = 4, .notice = notice};
    welcome_run(&wc);
    if (getenv("ONLY")) return 0;

    static char dir[128];
    snprintf(dir, sizeof dir, "%s", getenv("DIR0") ? getenv("DIR0") : "/agat");
    browser_pick_t pick;
    const browser_ctx_t bc = {.board = "M2", .version = "1.01", .dir = dir, .dir_size = sizeof dir, .kind = kind, .takes = takes,
                              .in = {[0] = "GAMES.DSK"}, .place = {"drive 1", "drive 2"}};
#define N 5
    static char names[N][24];
    static step_t s_browser[N * 5 + 16];
    int n = 0;
    for (int i = 0; i < N; i++) {
        const int t = 60 + i * 60;
        snprintf(names[i], sizeof names[i], "browser_%s_%d", family, i);
        s_browser[n++] = (step_t){t, 0, names[i]};
        s_browser[n++] = (step_t){t + 2, UI_BTN_DOWN, NULL};
        s_browser[n++] = (step_t){t + 4, 0, NULL};
    }
    s_browser[n++] = (step_t){60 + N * 60, UI_BTN_X, NULL};
    s_browser[n++] = (step_t){62 + N * 60, 0, NULL};
    s_browser[n++] = (step_t){70 + N * 60, 0, "browser_more"};
    s_browser[n++] = (step_t){81 + N * 60, UI_BTN_B, NULL};
    s_browser[n++] = (step_t){83 + N * 60, 0, NULL};
    s_browser[n++] = (step_t){87 + N * 60, UI_BTN_FILES, NULL};
    s_browser[n++] = (step_t){-1, 0, NULL};
    run(s_browser);
    browser_run(&bc, &pick);

    static const step_t s_settings[] = {
        {30, UI_BTN_A, NULL}, {32, 0, NULL}, {60, 0, "settings"},
        {62, UI_BTN_B, NULL}, {64, 0, NULL}, {66, UI_BTN_B, NULL}, {68, 0, NULL}, {-1, 0, NULL}};
    run(s_settings);
    static const settings_ui_ctx_t sc = {.board = "M2", .version = "1.01", .cats = cats, .ncats = 4};
    settings_ui_run(&sc);

    /* a screen of letters for the paused machine */
    static uint8_t shot[468 * 300];
    static uint8_t rgb[256][3];
    rgb[1][0] = rgb[1][1] = rgb[1][2] = 0xC0;
    gfx_target(ui_bg);
    memset(ui_bg, 0, 640 * 480);
    for (int y = 0; y < 30; y++) pix_draw(0, y * 10, "*РАДИО-86РК* 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ --> ПРИВЕТ", 1, 1);
    for (int y = 0; y < 300; y++) memcpy(shot + y * 468, ui_bg + y * 640, 468);
    static const step_t s_ingame[] = {{30, 0, "ingame"}, {52, UI_BTN_B, NULL}, {-1, 0, NULL}};
    run(s_ingame);
    const ingame_ctx_t ic = {.shot = shot, .shot_w = 468, .shot_h = 300, .xk = 187, .yk = 160, .rgb = (const uint8_t (*)[3])rgb,
                             .title = ru, .sub = "GAMES.DSK in drive 1"};
    ingame_menu(&ic);
    return 0;
}
