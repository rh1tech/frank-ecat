/*
 * frank-ecat — the menus' pixel font: the Радио-86РК's own characters, 6x8
 * cells, out of its character ROM (fonts/rk_font.h), each dot drawn as a box.
 * It has the Latin and the Russian capitals; small letters are drawn as
 * capitals. For what stands on a machine's screen: the files' insides and the
 * drawing's monitor; the menus' own text is all Inter (font.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define PIX_W 6
#define PIX_H 8

/* Width of s (UTF-8) at scale, in pixels (every character PIX_W) */
int pix_width(const char *s, int scale);
/* s with its top at y, each dot scale x scale; the x after it */
int pix_draw(int x, int y, const char *s, int scale, uint8_t c);
/* Centred on cx */
void pix_draw_center(int cx, int y, const char *s, int scale, uint8_t c);
/* One character by its code in the ROM (KOI-7: 0x60.. the Russian ones) */
void pix_draw_code(int x, int y, uint8_t code, int scale, uint8_t c);
/* The ROM's code of the character at *s, *s moved past it */
uint8_t pix_code(const char **s);
