/*
 * frank-ecat — the menus' colours and palette layout: a Soviet manual's,
 * black print on cream paper, a red band with a gold star, what is chosen in
 * white on red.
 *
 *   0..15    flat colours
 *   16..127  seven 16-step ramps for anti-aliased text and shapes, each from
 *            the colour it is drawn on to its own
 *   128..143 the header and footer ramp (bar -> pen): never faded
 *   144..175 two more ramps for the bars: pen -> page, bar -> page
 *   176..239 a picture (the paused machine, the drawing's inks): 64 colours
 *   240..255 the ramp of the logo's gold on the bar
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdint.h>

#define C_BG        0
#define C_BAR       1
#define C_CARD      2
#define C_DIVIDER   3
#define C_ACCENT    4
#define C_ACCENT_DARK 5
#define C_WHITE     6
#define C_BLACK     7
#define C_GREY      8
#define C_GREY_MID  9
#define C_GREY_DARK 10
#define C_SEL       11  /* a chosen row */
#define C_GOLD      12  /* folders, the star */
#define C_SEL_DIM   13
#define C_GOLD_DARK 14
#define C_SCREEN    15  /* a dark screen inside a page (what is in a file) */

#define RAMP_TEXT   16  /* page -> text */
#define RAMP_MUTED  32  /* page -> secondary text: a dimmer green */
#define RAMP_ACCENT 48  /* page -> the phosphor's green */
#define RAMP_SHADOW 64  /* page -> black */
#define RAMP_CARD   80  /* page -> card */
#define RAMP_ONCARD 96  /* card -> text */
#define RAMP_ONSEL  112 /* chosen row -> its black text (inverse) */
#define RAMP_CHROME 128 /* bar -> pen */
#define RAMP_ONWHITE 144 /* pen -> the page: a label on a pen-coloured button */
#define RAMP_GOLD   240 /* bar -> gold: ECAT in the header */
#define RAMP_BARDARK 160 /* bar -> a dark pill on it, and the gold star's edge in its own turn */

#define ART_BASE    176
#define ART_COLORS  64

#define RGB_PAGE      0xF3EBD8U
#define RGB_BAR       0xA51C16U
#define RGB_CARD      0xE4D8BCU
#define RGB_DIVIDER   0xCBBD9CU
#define RGB_TEXT      0x1E1A16U
#define RGB_MUTED     0x4F473DU
#define RGB_ACCENT    0xB01E17U
#define RGB_ACCENT_DARK 0x7A120DU
#define RGB_ONSEL     0xFFF6E2U
#define RGB_GREY      0x8C8270U
#define RGB_GREY_MID  0xA0906FU
#define RGB_GREY_DARK 0x3A332BU
#define RGB_SEL       RGB_ACCENT
#define RGB_SEL_DIM   0xE4D8BCU
#define RGB_GOLD      0xF2B632U
#define RGB_GOLD_DARK 0x9A6A10U
#define RGB_SCREEN    0x14181AU
#define RGB_SHADOW    0x4A3E2CU
#define RGB_CHROME    0xFFF4DCU

/* The menus' palette into pal_master (the art entries left alone) */
void theme_load_palette(void);
/* The gold star: r its points' radius (anti-aliased through a ramp from the bar) */
void theme_star(int cx, int cy, int r);
