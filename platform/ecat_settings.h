/*
 * frank-ecat — the settings, kept in /ecat/frank.ini for every family (the
 * machine is each family's own: /ecat/<family>.last)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int output;          /* FRANK_AUDIO_AUTO, I2S, PWM, HDMI */
    int volume;          /* 0..16 */
    int crt;             /* 0 off, 1 scanlines, 2 aperture grille */
    int crt_strength;    /* 0..10 */
    int welcome;         /* the welcome screen at power-on */
} ecat_settings_t;

extern ecat_settings_t g_settings;

void settings_init(void);
bool settings_save(void);

bool settings_output_available(int out);
extern const ecat_settings_t settings_defaults;
/* DEL held at power-on: DVI for this boot, and every setting back to its
 * default, the clocks from the next start; saved */
void settings_reset(void);

/* The clocks: at most so many MHz each. The saved ones are tried once at
 * power-on (true: they moved, mount the card again), the PSRAM tested at
 * them, and kept once the machine runs. */
typedef struct { int cpu, psram, flash; } ecat_clocks_t;
bool settings_boot_clock(void);
void settings_boot_ok(void);
int settings_running_mhz(void);
ecat_clocks_t settings_clocks(void);            /* as set */
ecat_clocks_t settings_clocks_default(void);    /* the image's own */
bool settings_cpu_fits(int mhz);
bool settings_psram_fits(int mhz);
bool settings_flash_fits(int mhz);
bool settings_clock_failed(void);               /* those set did not start this boot */
bool settings_save_clocks(ecat_clocks_t c);     /* from the next start */

#ifdef __cplusplus
}
#endif
