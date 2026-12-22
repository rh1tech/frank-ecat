/*
 * frank-ecat — the picture on frank-sdk's scan-out
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The machine draws palette indices into the surface, one byte a dot; the
 * line callback scans it out, each machine's picture at the largest whole
 * scale that fits the output (1024x768 on HSTX's HDMI, 800x600 on VGA). The
 * menus have a mode of their own, 640x480; PIO's HDMI has only that one, and
 * the machines' pictures are scaled to it.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "frank/video.h"

#ifdef __cplusplus
extern "C" {
#endif

extern uint8_t ecat_surface[];
size_t ecat_surface_bytes(void);

/* the mode (the menus' if they come first), black; then on the core that is to scan out: the start */
void ecat_video_init(bool menus_first);
void ecat_video_start_here(void);

/* the machine's picture is w x h from now on (w a multiple of 4), black */
void ecat_video_set_size(int w, int h);
int ecat_video_w(void);
int ecat_video_h(void);
/* a colour of the machine's; shown by ecat_video_task */
void ecat_video_set_colour(int i, uint32_t rgb);
/* main loop, core 0: a changed palette to the scan-out, once a frame at most */
void ecat_video_task(void);

uint32_t ecat_video_vsyncs(void);
void ecat_video_wait_vsync(void);

/* 0 off, 1 scanlines, 2 with the aperture grille; strength 0..10 */
void ecat_video_set_crt(int mode, int strength);
bool ecat_video_crt_available(int mode);

/* ---- the menus ---- */
/* the output black: the surface may change hands (ecat_mem.c) */
void ecat_video_menus_begin(void);
/* what the machine's picture goes out as (the menus have a mode of their own) */
const frank_timing_t *ecat_video_machine_timing(void);
/* the menus' rows on the screen, still black until their palette comes */
void ecat_video_menus_show(void);
void ecat_video_menus_end(void);
/* the machine's picture, its memory back */
void ecat_video_resume(void);
void ecat_video_menus_palette(const uint8_t *rgb);
/* a dot of the menus in 1/256 of the machine's dots, and its colours */
void ecat_video_shot_scale(int *xk, int *yk);
const uint8_t (*ecat_video_rgb(void))[3];

#ifdef __cplusplus
}
#endif
