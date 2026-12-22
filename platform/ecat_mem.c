/*
 * frank-ecat — the emulator's SRAM lent to the menus' screen (see ecat_mem.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ecat_mem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ecat_video.h"
#include "frank/platform.h"
#include "hardware/sync.h"
#include "pico.h"

#define ROW 640
#define ROWS 480
#define KEEP (12 * 1024)    /* the heap's first blocks, from before the emulator, stay */

extern uint8_t __ram_hot_start__[], __ram_hot_end__[], end[], __HeapLimit[];

typedef struct {
    uint8_t *p;
    int rows;
} region_t;
static region_t reg[3];     /* read by the line interrupt */
static uint8_t *aside;
static bool is_out;

uint8_t *__not_in_flash_func(ecat_mem_row)(int y)
{
    int i = 0;
    while (y >= reg[i].rows && i < 2) y -= reg[i++].rows;
    return reg[i].p + y * ROW;
}

static bool plan(void)
{
    if (reg[0].p) return true;
    int left = ROWS;
    reg[0].p = ecat_surface;
    reg[0].rows = (int)(ecat_surface_bytes() / ROW);
    if (reg[0].rows > left) reg[0].rows = left;
    left -= reg[0].rows;
    reg[1].p = __ram_hot_start__;
    reg[1].rows = (int)((__ram_hot_end__ - __ram_hot_start__) / ROW);
    if (reg[1].rows > left) reg[1].rows = left;
    left -= reg[1].rows;
    reg[2].p = (uint8_t *)((uintptr_t)(__HeapLimit - left * ROW) & ~(uintptr_t)3);
    reg[2].rows = left;
    if (left && reg[2].p < end + KEEP) {
        printf("menus: %d rows of the screen short of SRAM\n", (int)((end + KEEP - reg[2].p) / ROW) + 1);
        reg[0].p = NULL;
        return false;
    }
    printf("menus: the screen in %d rows of the picture, %d of code, %d of the heap\n", reg[0].rows, reg[1].rows, reg[2].rows);
    return true;
}

bool ecat_mem_out(void)
{
    if (is_out) return true;
    if (!plan()) return false;
    if (!aside) aside = frank_psram_malloc(ROWS * ROW);
    if (!aside) {
        printf("menus: no PSRAM to put the machine aside\n");
        return false;
    }
    uint8_t *a = aside;
    for (int i = 0; i < 3; i++) {
        memcpy(a, reg[i].p, (size_t)reg[i].rows * ROW);
        a += reg[i].rows * ROW;
    }
    is_out = true;
    return true;
}

void ecat_mem_in(void)
{
    if (!is_out) return;
    const uint8_t *a = aside;
    for (int i = 0; i < 3; i++) {
        memcpy(reg[i].p, a, (size_t)reg[i].rows * ROW);
        a += reg[i].rows * ROW;
    }
    __dsb();
    __isb();
    is_out = false;
    free(aside);
    aside = NULL;
}

const void *ecat_mem_aside(const void *p)
{
    const uint8_t *b = p, *a = aside;
    if (!is_out) return p;
    for (int i = 0; i < 3; a += reg[i++].rows * ROW)
        if (b >= reg[i].p && b < reg[i].p + reg[i].rows * ROW) return a + (b - reg[i].p);
    return p;
}
