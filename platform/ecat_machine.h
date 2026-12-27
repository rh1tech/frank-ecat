/*
 * frank-ecat — the emulated machine as the menus see it: plain C, no strings
 * of the C++ library, since nothing may be allocated while a menu is up
 * (ecat_mem.h).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "browser_view.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the family's machines, by their configurations (any time) ---- */
unsigned machine_count(void);
/* its own name ("ДВК-3"), and in Latin letters ("DVK-3") */
const char *machine_name(unsigned i);
const char *machine_name_en(unsigned i);
/* a terminal with an ИЕ15 of its own: it takes the whole second core, and
 * the first scans the picture out */
bool machine_needs_core1(unsigned i);
extern unsigned machine_running;
extern bool machine_failed;     /* it did not start: ecat_file_missing (frank_vfs.h) */

/* ---- the running one: what the menus show, gathered before they take the
 * memory (machine_gather), then valid until the next time ---- */
void machine_gather(void);
extern const char *machine_place[BV_PLACES];  /* "drive 1".., "the tape recorder"; NULL: not there */
extern const char *machine_in[BV_PLACES];     /* the file name of what is in, or NULL */
file_kind_t machine_file_kind(const char *name);
bool machine_drive_takes(int place, const char *name);
/* "stopped, 12% of GAME.RKR" */
const char *machine_tape_text(void);
const char *machine_speed_text(void);
const char *machine_screen_text(void);
/* the card's folder with its software */
const char *machine_software_dir(void);

/* ---- to it: only while it has its memory ---- */
/* NULL: done; else what went wrong */
const char *machine_load(const char *path, file_kind_t kind, int place);
const char *machine_eject(int place);
const char *machine_tape(const char *command);   /* play, stop, rewind */
void machine_reset(void);
void machine_volume(int v);                       /* 0..16 */

#ifdef __cplusplus
}
#endif
