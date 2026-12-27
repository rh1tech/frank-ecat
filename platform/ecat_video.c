/*
 * frank-ecat — the picture on frank-sdk's scan-out (see ecat_video.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ecat_video.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ecat_mem.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "pico/stdlib.h"

#define FRAME_NS 20000000u      /* these machines' 50 Hz */

uint8_t ecat_surface[ECAT_SURFACE_W * ECAT_SURFACE_H] __attribute__((aligned(4)));
size_t ecat_surface_bytes(void) { return sizeof(ecat_surface); }

#if ECAT_VIDEO_PIO
#define OUT_W 640
#define OUT_H 480
#define SQUEEZE 0
#elif FRANK_VIDEO_OUT_VGA
#define OUT_MODE FRANK_MODE_800x600_60
#define OUT_W 800
#define OUT_H 600
#define SQUEEZE (ECAT_SURFACE_W > OUT_W)     /* the МС 0585's 1024 dots: four in three */
#else
#define OUT_MODE FRANK_MODE_1024x768
#define OUT_W 1024
#define OUT_H 768
#define SQUEEZE 0
#endif

static int pic_w = 4, pic_h = 1;    /* the machine's */
#if !ECAT_VIDEO_PIO
static int pic_xs = 1, pic_ys = 2;
#endif
/* The menus' own 640x480, scaled up from it their letters' strokes came out
 * uneven. On VGA in the middle of the machines' 800x600: a monitor takes
 * seconds to lock on to another mode, at every menu */
#if FRANK_VIDEO_OUT_VGA
#define MENU_MODE OUT_MODE
#else
#define MENU_MODE FRANK_MODE_640x480_60
#endif
static volatile bool blank = true, menus;
static volatile uint32_t vsyncs;
static uint8_t colours[256][3];
static volatile bool colours_dirty;
static volatile int colours_n;
#if !ECAT_VIDEO_PIO
static int crt_mode, crt_strength = 5;
static uint8_t crt_dim;
#endif
#if ECAT_GRILLE
/* The aperture grille: a line is built here at its output's width, a word at a
 * time, each dot's colour with its column mod 4 in the top two bits, and goes
 * out through a palette of four parts. (The SDK's own grille, a table a column,
 * takes longer than the 25 us of a 1024x768 line.) For 64 colours at most;
 * with more there are only the scanlines. */
static uint16_t __scratch_y("grille") grille[256];      /* (HSTX leaves that bank empty, */
static uint8_t __scratch_y("grille") grille_line[OUT_W + 16] __attribute__((aligned(4)));  /* the heap is full) */
static volatile bool grille_on;

typedef uint32_t u32u __attribute__((aligned(1), may_alias));

/* w dots of s, scaled across by x: the dots written */
static int __not_in_flash_func(grille_row)(const uint8_t *s, int w, int x)
{
    const uint32_t cols = 0xC0804000u;
    uint32_t *d = (uint32_t *)grille_line;
    const uint8_t *const end = s + w;
    switch (x) {
    case 1:
        for (; s < end; s += 4) *d++ = *(const u32u *)s | cols;
        return w;
    case 2:
        for (; s < end; s += 2) {
            const uint32_t t = s[0] | (uint32_t)s[1] << 16;
            *d++ = t | t << 8 | cols;
        }
        return w * 2;
    case 3:
        for (; s < end; s += 4, d += 3) {
            const uint32_t a = s[0], b = s[1], c = s[2], e = s[3];
            d[0] = a | a << 8 | a << 16 | b << 24 | cols;
            d[1] = b | b << 8 | c << 16 | c << 24 | cols;
            d[2] = c | e << 8 | e << 16 | e << 24 | cols;
        }
        return w * 3;
    case 4:
        for (; s < end; s++) *d++ = s[0] * 0x01010101u | cols;
        return w * 4;
    default:            /* FRANK_XSCALE_3_2: two of one dot, one of the next */
        for (; s < end; s += 8, d += 3) {
            d[0] = s[0] | (uint32_t)s[0] << 8 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 24 | cols;
            d[1] = s[2] | (uint32_t)s[3] << 8 | (uint32_t)s[4] << 16 | (uint32_t)s[4] << 24 | cols;
            d[2] = s[5] | (uint32_t)s[6] << 8 | (uint32_t)s[6] << 16 | (uint32_t)s[7] << 24 | cols;
        }
        return w * 3 / 2;
    }
}
#endif

#if SQUEEZE
static uint8_t narrow[4][OUT_W];
static uint8_t luma[256];
static uint32_t narrow_at;
static const uint8_t *__not_in_flash_func(squeeze)(const uint8_t *s, int w)
{
    uint8_t *const line = narrow[narrow_at++ & 3], *d = line;
    for (int x = 0; x < w; x += 4, s += 4) {
        /* the middle two dots share one: the brighter stays, or thin strokes go */
        *d++ = s[0];
        *d++ = luma[s[1]] >= luma[s[2]] ? s[1] : s[2];
        *d++ = s[3];
    }
    return line;
}
#endif

#if ECAT_VIDEO_PIO
/* frank-sdk's PIO driver has one mode, 640x480 at 60 Hz, and takes a row of
 * 640 palette indices, expanded as soon as it is returned. The pictures are
 * up to 1024 dots wide, so most scales are not whole: an output dot is then
 * half of one dot and half of its neighbour, and no thin stroke is lost. The
 * machines have 16 colours at most: entry a << 4 | b of the palette is the mix
 * of a and b, and a << 4 | a is a itself. Of a machine with more colours the
 * first of the two dots is shown. */
enum { X2, X3_2, X1, X4_5, X5_8 };
static const uint8_t xs_num[] = {2, 3, 1, 4, 5}, xs_den[] = {1, 2, 1, 5, 8};
static int pic_xk = X1, pic_yn = 2, pic_yd = 1;     /* across, and down as a fraction */
static int out_x, out_y, out_w, out_h;
static uint8_t out_line[OUT_W] __attribute__((aligned(4)));
static uint8_t border;                              /* the palette's black */
static volatile bool mixes = true;
static const uint8_t *line_a, *line_b;              /* what out_line holds */

typedef uint32_t u32u __attribute__((aligned(1), may_alias));

static volatile bool zero_black;                    /* colour 0 is black */

static bool __not_in_flash_func(row_empty)(const uint8_t *p)
{
    const uint32_t *w = (const uint32_t *)p, *const end = w + pic_w / 4;
    while (end - w >= 4) {
        if (w[0] | w[1] | w[2] | w[3]) return false;
        w += 4;
    }
    while (w < end)
        if (*w++) return false;
    return true;
}

static const uint8_t *__not_in_flash_func(row_fn)(uint32_t row)
{
    if (blank) {
        line_a = NULL;
        return NULL;
    }
    if (menus) return ecat_mem_row((int)row);
    int r = (int)row - out_y;
    if (r < 0 || r >= out_h) return NULL;
    int ra, rb;
    if (pic_yd == 2) {          /* three lines of two rows: the first, both, the second */
        const int k = r / 3 * 2, m = r % 3;
        ra = k + (m == 2);
        rb = k + (m != 0);
        if (rb >= pic_h) rb = pic_h - 1;
    } else {
        ra = rb = r / pic_yn;
    }
    const uint8_t *a = ecat_surface + ra * pic_w, *b = ecat_surface + rb * pic_w;
    if (a == line_a && b == line_b) return out_line;
    /* a black line costs the driver a third of a line of dots, and a terminal's
     * screen is mostly those */
    if (zero_black && row_empty(a) && (a == b || row_empty(b))) return NULL;
    line_a = a;
    line_b = b;
    const uint32_t sh = mixes ? 4 : 0, m = mixes ? 0xFF : 0;
    uint8_t *d = out_line + out_x;
    const uint8_t *const end = a + pic_w;
#define MIX(i, j) (uint8_t)((uint32_t)a[i] << sh | (b[j] & m))
    switch (pic_xk) {
    case X1: {
        const u32u *wa = (const u32u *)a, *wb = (const u32u *)b;
        const uint32_t mm = mixes ? 0xFFFFFFFFu : 0;
        volatile uint32_t *wd = (volatile uint32_t *)d;     /* (not memcpy: it is in flash) */
        for (int n = pic_w / 4; n; n--) *wd++ = *wa++ << sh | (*wb++ & mm);
        break;
    }
    case X2:
        for (; a < end; a++, b++, d += 2) d[0] = d[1] = MIX(0, 0);
        break;
    case X3_2:
        for (; a < end; a += 2, b += 2, d += 3) d[0] = MIX(0, 0), d[1] = MIX(0, 1), d[2] = MIX(1, 1);
        break;
    case X4_5: {        /* a0, a1|b2, a2|b3, a4: a word at a time, core 0 of a ДВК has no more */
        volatile uint32_t *wd = (volatile uint32_t *)d;
        const uint32_t mm = mixes ? 0xFFFFFFFFu : 0;
        for (; a + 5 <= end; a += 5, b += 5) {
            const uint32_t wa = (*(const u32u *)a & 0x00FFFFFFu) | (uint32_t)a[4] << 24;
            const uint32_t wb = (*(const u32u *)(b + 1) & 0xFFFFFF00u) | b[0];
            *wd++ = wa << sh | (wb & mm);
        }
        break;
    }
    default: {          /* a0|b1, a2|b2, a3|b4, a5|b5, a6|b7: two words at a time, as above */
        const uint32_t mm = mixes ? 0xFFFFFFFFu : 0;
        for (; a + 8 <= end; a += 8, b += 8, d += 5) {
            const uint32_t a0 = ((const u32u *)a)[0], a1 = ((const u32u *)a)[1];
            const uint32_t b0 = ((const u32u *)b)[0], b1 = ((const u32u *)b)[1];
            const uint32_t wa = (a0 & 0xFF) | (a0 >> 8 & 0x00FFFF00u) | (a1 & 0xFF00) << 16;
            const uint32_t wb = (b0 >> 8 & 0xFFFF) | b1 << 16;
            *(u32u *)d = wa << sh | (wb & mm);
            d[4] = (uint8_t)((a1 >> 16 & 0xFF) << sh | (b1 >> 24 & mm));
        }
    }
    }
#undef MIX
    return out_line;
}

static void borders(void)
{
    for (int x = 0; x < OUT_W; x++)
        if (x < out_x || x >= out_x + out_w) out_line[x] = border;
}
#else
static void __not_in_flash_func(line)(uint32_t row, uint32_t sub, frank_line_t *ln)
{
    ln->pal = ln->pal_odd = NULL;
    ln->fmt = FRANK_PX_PAL8;
    ln->flags = 0;
    ln->pal_n = 0;
    ln->mask = 0;
    if (blank) {
        ln->px = NULL;
        ln->w = 4;
        ln->xscale = 1;
        return;
    }
    if (menus) {
        ln->w = 640;
        ln->px = ecat_mem_row((int)row);
        ln->xscale = 1;
        return;
    }
    const uint8_t *s = ecat_surface + row * (uint32_t)pic_w;
#if SQUEEZE
    if (pic_w > OUT_W) {
        static const uint8_t *last;
        if (sub == 0 || !last) last = squeeze(s, pic_w);
        ln->px = last;
        ln->w = (uint16_t)(pic_w * 3 / 4);
    } else
#endif
    {
        ln->px = s;
        ln->w = (uint16_t)pic_w;
    }
    ln->xscale = (uint8_t)pic_xs;
    if (sub == (uint32_t)pic_ys - 1) ln->flags = crt_dim;
#if ECAT_GRILLE
    if (grille_on && colours_n <= 64) {
        static const uint8_t *built;
        static int built_w;
        if (sub == 0 || built != s) {
            built_w = grille_row(s, pic_w, pic_xs);
            built = s;
        }
        ln->px = grille_line;
        ln->w = (uint16_t)built_w;
        ln->xscale = 1;
        ln->pal = grille;
    }
#endif
}
#endif

static void __not_in_flash_func(on_vsync)(void) { vsyncs++; }

uint32_t ecat_video_vsyncs(void) { return vsyncs; }

void ecat_video_wait_vsync(void)
{
    const uint32_t v = vsyncs;
    const uint64_t t0 = time_us_64();
    while (vsyncs == v && time_us_64() - t0 < 40000) tight_loop_contents();
}

#if ECAT_VIDEO_PIO
static void window(void) {}
#define mode(m) ((void)0)      /* the one it has */
#else
/* the window for what is shown now */
static void window(void)
{
    frank_window_t w = {.yscale = 1};
    if (menus) {
        w.w = 640, w.h = 480;
    } else {
        const int sw = SQUEEZE && pic_w > OUT_W ? pic_w * 3 / 4 : pic_w;
        w.w = (int16_t)(pic_xs == FRANK_XSCALE_3_2 ? sw * 3 / 2 : sw * pic_xs);
        w.h = (int16_t)(pic_h * pic_ys);
        w.yscale = (uint8_t)pic_ys;
    }
    const frank_timing_t *t = frank_video_cur_timing();
    w.x = (int16_t)((t->h_active - w.w) / 2);
    w.y = (int16_t)((t->v_active - w.h) / 2);
    frank_video_set_window(&w);
}

/* the machines' mode, or the menus' own 640x480: scaled up from it their
 * letters' strokes came out uneven */
static void mode(int m)
{
    if (frank_video_mode() == m) return;
    if (!frank_video_select_mode(m)) printf("video: no %s here\n", frank_mode_name(m));
#if !FRANK_VIDEO_OUT_VGA
    else if (m == OUT_MODE) frank_video_fit_frame(FRAME_NS);
#endif
}
#endif

void ecat_video_init(bool menus_first)
{
    frank_video_init();
    frank_video_set_vsync_callback(on_vsync);
#if ECAT_VIDEO_PIO
    (void)menus_first;
    frank_video_set_row_callback(row_fn);
    if (!frank_video_set_mode(OUT_W, OUT_H)) printf("video: no SRAM for 640x480\n");
#else
    if (!menus_first || MENU_MODE == OUT_MODE) mode(OUT_MODE);
    if (!frank_video_set_line_callback(line)) printf("video: %s takes no lines\n", frank_video_backend());
#endif
    ecat_video_set_size(4 * (ECAT_SURFACE_W / 4), ECAT_SURFACE_H);
}

void ecat_video_start_here(void) { frank_video_start(); }

/* the largest whole scale that fits, x1..x4 across and x2..x4 down; x1.5
 * across where x1 would leave a narrow strip (the 560 dots of an Apple II) */
void ecat_video_set_size(int w, int h)
{
    if (w > ECAT_SURFACE_W) w = ECAT_SURFACE_W;
    if (h > ECAT_SURFACE_H) h = ECAT_SURFACE_H;
    if (w < 4) w = 4;
    if (h < 1) h = 1;
    w &= ~3;
#if ECAT_VIDEO_PIO
    const int xk = w * 2 <= OUT_W ? X2 : w * 3 / 2 <= OUT_W ? X3_2 : w <= OUT_W ? X1 : w <= 800 ? X4_5 : X5_8;
    const int yd = h * 2 > OUT_H && h * 3 / 2 <= OUT_H ? 2 : 1;
    const int yn = yd == 2 ? 3 : h * 3 <= OUT_H ? 3 : h * 2 <= OUT_H ? 2 : 1;
    blank = true;
    __dmb();
    ecat_video_wait_vsync();
    memset(ecat_surface, 0, sizeof(ecat_surface));
    pic_w = w, pic_h = h, pic_xk = xk, pic_yn = yn, pic_yd = yd;
    out_w = w * xs_num[xk] / xs_den[xk];
    out_h = h * yn / yd;
    if (out_h > OUT_H) out_h = OUT_H;
    out_x = (OUT_W - out_w) / 2 & ~3;
    out_y = (OUT_H - out_h) / 2;
    borders();
    ecat_video_wait_vsync();
    if (!menus) blank = false;
    printf("video: %dx%d in %dx%d\n", w, h, out_w, out_h);
}
#else
    const int sw = SQUEEZE && w > OUT_W ? w * 3 / 4 : w;
    int x = OUT_W / sw, y = OUT_H / h;
    x = x < 1 ? 1 : x > 4 ? 4 : x;
    if (x == 1 && sw * 3 / 2 <= OUT_W) x = FRANK_XSCALE_3_2;
    y = y < 2 ? 2 : y > 4 ? 4 : y;
    blank = true;
    __dmb();
    ecat_video_wait_vsync();
    memset(ecat_surface, 0, sizeof(ecat_surface));
    pic_w = w, pic_h = h, pic_xs = x, pic_ys = y;
    window();
    ecat_video_wait_vsync();
    if (!menus) blank = false;
    printf("video: %dx%d x%d/x%d\n", w, h, x == FRANK_XSCALE_3_2 ? 5 : x, y);
}
#endif
int ecat_video_w(void) { return pic_w; }
int ecat_video_h(void) { return pic_h; }

void ecat_video_set_colour(int i, uint32_t rgb)
{
    colours[i][0] = (uint8_t)(rgb >> 16);
    colours[i][1] = (uint8_t)(rgb >> 8);
    colours[i][2] = (uint8_t)rgb;
    if (i >= colours_n) colours_n = i + 1;
#if SQUEEZE
    luma[i] = (uint8_t)((colours[i][0] * 77 + colours[i][1] * 150 + colours[i][2] * 29) >> 8);
#endif
    __dmb();
    colours_dirty = true;
}
const uint8_t (*ecat_video_rgb(void))[3] { return (const uint8_t (*)[3])colours; }

static void commit(void)
{
    colours_dirty = false;
    __dmb();
#if ECAT_GRILLE
    if (crt_mode == 2)      /* a red, a green and a blue column, and the gap */
        for (int k = 0; k < 4; k++)
            for (int i = 0; i < 64; i++) {
                uint32_t v = 0;
                for (int c = 0; c < 3; c++) {
                    int a = colours[i][c];
                    if (k == 3) a = a * (256 - crt_strength * 10) >> 8;
                    else if (k != c) a = a * (256 - crt_strength * 7) >> 8;
                    else a = a * 9 / 8 > 255 ? 255 : a * 9 / 8;
                    v = v << 4 | (uint32_t)(a >> 4);
                }
                grille[k << 6 | i] = (uint16_t)v;
            }
#endif
#if ECAT_VIDEO_PIO
    static uint8_t pal[256][3];
    const bool mix = colours_n <= 16;
    int dark = 0;
    for (int i = 0, least = 1 << 30; i < (mix ? 16 : 256); i++) {
        const int l = colours[i][0] * 2 + colours[i][1] * 5 + colours[i][2];
        if (l < least) least = l, dark = i;
    }
    for (int i = 0; i < 256; i++)
        for (int c = 0; c < 3; c++) {
            if (!mix) {
                pal[i][c] = colours[i][c];
                continue;
            }
            /* half the light of each, not half the number: a stroke keeps its weight */
            const float a = colours[i >> 4][c], b = colours[i & 15][c];
            pal[i][c] = (uint8_t)(sqrtf((a * a + b * b) / 2) + 0.5f);
        }
    zero_black = !(colours[0][0] | colours[0][1] | colours[0][2]);
    mixes = mix;
    border = (uint8_t)(mix ? dark * 17 : dark);
    borders();
    line_a = NULL;
    frank_video_set_palette(pal[0], 3);
#else
    frank_video_set_palette(colours[0], 3);
#endif
}

void ecat_video_task(void)
{
    static uint32_t at;
    if (!colours_dirty || menus || vsyncs == at) return;    /* set_palette waits for the one before */
    at = vsyncs;
    commit();
}

bool ecat_video_crt_available(int mode)
{
#if ECAT_VIDEO_PIO
    return mode == 0;       /* its rows are plain indices */
#elif FRANK_VIDEO_OUT_VGA
    return mode < 2;
#else
    return mode <= 1 || ECAT_GRILLE;
#endif
}

#if ECAT_VIDEO_PIO
void ecat_video_set_crt(int mode, int strength) { (void)mode, (void)strength; }
#else
void ecat_video_set_crt(int mode, int strength)
{
    if (!ecat_video_crt_available(mode)) mode = 1;
    crt_mode = mode;
    crt_strength = strength;
    crt_dim = !mode || !strength ? 0 : strength > 5 ? FRANK_LINE_DIM2 : FRANK_LINE_DIM;
    colours_dirty = true;
#if ECAT_GRILLE
    grille_on = false;
    if (mode == 2) {
        __dmb();
        ecat_video_wait_vsync();
        commit();
        __dmb();
        grille_on = true;
    }
#endif
}
#endif

/* ---- the menus ---- */

static void black(void)
{
    static const uint8_t none[256 * 3];
    blank = true;
    __dmb();
    ecat_video_wait_vsync();
    ecat_video_wait_vsync();    /* the lines asked for ahead are out */
    frank_video_set_palette(none, 3);
}

void ecat_video_menus_begin(void) { black(); }

static frank_timing_t machine_out;
const frank_timing_t *ecat_video_machine_timing(void) { return machine_out.h_active ? &machine_out : frank_video_cur_timing(); }

void ecat_video_menus_show(void)
{
    if (!menus) machine_out = *frank_video_cur_timing();
    menus = true;
    mode(MENU_MODE);
    window();
    ecat_video_wait_vsync();
    ecat_video_wait_vsync();
    blank = false;
}

void ecat_video_menus_end(void)
{
    black();
    menus = false;
    mode(OUT_MODE);
    window();
    ecat_video_wait_vsync();
}

void ecat_video_resume(void)
{
    commit();
    ecat_video_wait_vsync();
    ecat_video_wait_vsync();
    __dmb();
    blank = false;
}

void ecat_video_menus_palette(const uint8_t *rgb)
{
    if (menus) frank_video_set_palette(rgb, 3);
}

void ecat_video_shot_scale(int *xk, int *yk)
{
#if ECAT_VIDEO_PIO
    *xk = 256 * xs_den[pic_xk] / xs_num[pic_xk];
    *yk = 256 * pic_yd / pic_yn;
#else
    const int dot = 256 * OUT_W / 640;     /* the whole screen in the menus' */
    const int xs2 = pic_xs == FRANK_XSCALE_3_2 ? 3 : pic_xs * 2;
    *xk = dot * 2 / xs2;
    if (SQUEEZE && pic_w > OUT_W) *xk = *xk * 4 / 3;
    *yk = dot / pic_ys;
#endif
}
