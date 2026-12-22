/*
 * frank-ecat — what is in a file, for the browser's detail: a disk's catalog
 * (DOS 3.3 with the Агат's 840 KB disks, RT-11, FAT12), else its first bytes,
 * and a line or two about it. Read with FatFs (on the desktop,
 * tools/host_render.c's stdio stand-in).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define FI_COLS 48
#define FI_ROWS 24

/* what a file is to the machine; the firmware tells (ecat_machine.h) */
typedef enum { FK_OTHER, FK_PROGRAM, FK_TAPE, FK_DISK } file_kind_t;

typedef struct {
    char scr[FI_ROWS][FI_COLS + 1];   /* the screen's rows, in the pixel font's codes (KOI-7) */
    int rows;
    char what[48];         /* "DOS 3.3 disk" */
    char detail[80];       /* "12 files, 98 KB free" */
} fileinfo_t;

void fileinfo_read(const char *path, const char *name, file_kind_t kind, fileinfo_t *out);
