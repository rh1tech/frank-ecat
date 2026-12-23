/*
 * frank-ecat: z80-core (libs/z80_core), compiled with ECAT_EMBEDDED only
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#if defined(ECAT_EMBEDDED) && !defined(ECAT_Z80_OLD)
#define Z80_CONFIG_H "z80_config.h"
#include "libs/z80_core/z80_core.c"
#ifndef ECAT_SINGLE_THREAD      /* the firmware has z80_run_m33.S */
#include "libs/z80_core/z80_run.c"
#endif
#endif
