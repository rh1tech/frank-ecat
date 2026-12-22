/*
 * frank-ecat — the emulator itself, for the firmware's own C++ (the menus take
 * ecat_machine.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include "emulator/emulator.h"

extern Emulator *emu;                /* NULL: not made yet */
extern uint32_t ecat_speed_khz;      /* the master processor's, over the last seconds */
unsigned ecat_palette_count(void);
