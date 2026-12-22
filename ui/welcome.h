/*
 * frank-ecat — the welcome screen: a sheet of a Soviet technical drawing, its
 * frame and title block, and on it the family's computer in wireframe,
 * turning.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>

typedef struct {
    const char *family;     /* ECAT_FAMILY: whose computer is drawn */
    const char *board, *version;
    const char *clocks;     /* "504 / 168 / 126 MHz" (CPU, PSRAM, flash) */
    const char *machine;    /* the one that starts, by its own (Russian) name */
    const char *machine_en;
    int sheet, sheets;      /* its number among the family's */
    const char *(*notice)(void);   /* a line on the sheet, or NULL; asked every frame */
} welcome_ctx_t;

/* Until a button or about seven seconds; faded out. True: a button ended it */
bool welcome_run(const welcome_ctx_t *c);
