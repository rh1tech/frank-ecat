/*
 * frank-ecat — the 640x480 menus in the firmware's flow
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void ecat_menu_init(void);
/* the turning computer; before the machine is made */
void ecat_menu_welcome(void);
/* over the paused machine, until it goes on: the menu, or the files */
void ecat_menu_run(bool files);
bool ecat_menu_is_open(void);
/* main loop, the first seconds: DEL forced DVI without the welcome screen */
void ecat_menu_dvi_check(void);

#ifdef __cplusplus
}
#endif
