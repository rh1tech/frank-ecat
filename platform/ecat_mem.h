/*
 * frank-ecat — the emulator's SRAM lent to the menus' screen
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A 640x480 screen is 300 KB, which has to be SRAM (the line interrupt reads
 * it) and is nowhere free while a machine runs. So a menu takes the
 * machine's: the surface, the hot functions (.ram_hot), then the SRAM heap
 * from its top down as far as is needed, all copied to PSRAM and copied back
 * after. While they are out nothing of the emulator may run, on either core,
 * and nothing may use malloc (the SRAM heap's own lists are among them):
 * frank_psram_malloc only.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool ecat_mem_out(void);
void ecat_mem_in(void);
/* a row of the screen (SRAM code: the line interrupt's) */
uint8_t *ecat_mem_row(int y);
/* where p's bytes are now: their copy while they are out */
const void *ecat_mem_aside(const void *p);

#ifdef __cplusplus
}
#endif
