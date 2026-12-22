/*
 * frank-ecat — the file browser: the card's folders and what this machine can
 * take (programs, tapes, disks), what is in the chosen one beside the list.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#include "browser_view.h"

typedef enum { BROWSER_PICKED, BROWSER_BACK, BROWSER_MENU } browser_result_t;

typedef struct {
    char path[300];
    file_kind_t file;
    int place;      /* the drive (FK_DISK) */
    bool restart;   /* the machine restarted with it, to boot it */
    bool eject;     /* the disk in `place` out, not this one in */
} browser_pick_t;

typedef struct {
    const char *board, *version;
    char *dir;                 /* the folder shown first, and the one left in */
    size_t dir_size;
    file_kind_t (*kind)(const char *name);          /* FK_OTHER: not listed */
    bool (*takes)(int place, const char *name);     /* that drive this image */
    const char *in[BV_PLACES];     /* the file names of what is in, or NULL */
    const char *place[BV_PLACES];  /* the drives' names; NULL: not there */
} browser_ctx_t;

/* Faded in, until a file is chosen (Enter: a program loaded, a tape played, a
 * disk into the first drive that takes it; Insert has the rest that can be
 * done with it), B (back to the machine) or the menu is asked for; faded out. */
browser_result_t browser_run(const browser_ctx_t *c, browser_pick_t *pick);
/* the list's memory given back, until the next browser_run */
void browser_free(void);
