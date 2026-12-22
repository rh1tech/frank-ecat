/*
 * frank-ecat — what the menus need of the main loop
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the console, while a menu's loop is the main loop */
void ecat_console_poll(void);
/* a key of the console's, pressed and let go in the menus (ui_hal_pico.c) */
void ui_hal_tap(uint8_t hid);
/* core 1 out of the emulator, or let go again */
void ecat_core1_hold(bool hold);
/* the board restarts as this machine (saved); does not return */
void ecat_restart_as(unsigned machine);
void ecat_audio_volume(int v);          /* 0..16, all of the machine's sound */

#ifdef __cplusplus
}
#endif
