/*
 * frank-ecat — the menu over the paused machine (F12, a pad's Select + Start or
 * Home): resume, the files, restart, settings.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const uint8_t *shot;          /* the paused picture's palette indices, shot_w to a row */
    int shot_w, shot_h;
    int xk, yk;                   /* 1/256 of its dots for a dot of the screen */
    const uint8_t (*rgb)[3];      /* its 256 colours */
    const char *title;            /* the machine */
    const char *sub;              /* under it: what is in the drives and on the tape */
    const char *note;             /* what did not work, or NULL */
} ingame_ctx_t;

typedef enum { IG_RESUME, IG_FILES, IG_RESET, IG_SETTINGS, IG_ITEMS } ig_result_t;

/* Shown over the paused machine (the screen in its 640x480 mode), until one of
 * those is chosen; faded out. */
ig_result_t ingame_menu(const ingame_ctx_t *c);
