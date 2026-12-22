/*
 * frank-ecat — the settings kept in /ecat/frank.ini, and the CPU clock taken
 * from there at power-on (see ecat_settings.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ecat_settings.h"
#include "frank/audio.h"
#include "frank/video.h"
#include "frank/clocks.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/xip_cache.h"
#include "ff.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG "/ecat/frank.ini"

/* The sound on Auto by default: I2S or PWM where the board has them, so the
 * picture is plain DVI (frank_audio: HDMI only while the sound is on HDMI)
 * until HDMI sound is chosen; HDMI on a board with no other output (FN) */
#define DEFAULTS {.output = FRANK_AUDIO_AUTO, .volume = 8, .crt = 0, .crt_strength = 5, .welcome = 1}
const ecat_settings_t settings_defaults = DEFAULTS;
ecat_settings_t g_settings = DEFAULTS;
static ecat_clocks_t cfg;    /* the saved clocks in MHz, 0: the image's own */
static bool clock_try;       /* they are being tried this boot */
static bool clock_failed;    /* they did not start, reverted this boot */

/* frank-sdk offers HDMI sound only where the picture is HDMI */
bool settings_output_available(int out)
{
    return frank_audio_available((frank_audio_out_t)out);
}

/* The clocks this build can run: the picture's pixel clock (PIO HDMI: a
 * multiple of 252), PIO-USB a multiple of 12 (378 is not one), and the
 * memories' tops the board's */
bool settings_cpu_fits(int mhz)
{
    if (mhz != 252 && mhz != 378 && mhz != 504) return false;   /* 1024x768, and 32000 Hz sound, at these */
#if FRANK_VIDEO_OUT_VGA || ECAT_VIDEO_PIO || FRANK_USB_HOST == 2
    if (mhz == 378) return false;
#endif
    return true;
}
#ifndef FRANK_BOARD_PSRAM_MHZ
#define FRANK_BOARD_PSRAM_MHZ 133
#endif
bool settings_psram_fits(int mhz) { return mhz >= 66 && mhz <= FRANK_BOARD_PSRAM_MHZ; }
bool settings_flash_fits(int mhz) { return mhz >= 66 && mhz <= FRANK_BOARD_FLASH_MHZ; }

ecat_clocks_t settings_clocks_default(void)
{
    return (ecat_clocks_t){FRANK_CPU_MHZ, FRANK_BOARD_PSRAM_MHZ, FRANK_BOARD_FLASH_MHZ};
}
ecat_clocks_t settings_clocks(void)
{
    const ecat_clocks_t d = settings_clocks_default();
    return (ecat_clocks_t){cfg.cpu ? cfg.cpu : d.cpu, cfg.psram ? cfg.psram : d.psram, cfg.flash ? cfg.flash : d.flash};
}

int settings_running_mhz(void) { return (int)(clock_get_hz(clk_sys) / 1000000); }
bool settings_clock_failed(void) { return clock_failed; }

static FRESULT write_settings(bool trying);

/* DEL held while the board starts: for a monitor that shows nothing of the
 * HDMI picture, a clock that does not suit, or to start over. frank-sdk has the
 * picture on plain DVI and the sound off HDMI by then; saved, the next boots
 * start so too. */
void settings_reset(void)
{
    frank_video_force_dvi();
    g_settings = settings_defaults;
    cfg = (ecat_clocks_t){0, 0, 0};
    write_settings(false);
    printf("settings: DEL: the defaults, saved: DVI, the sound on the board, %d MHz from the next start\n", FRANK_CPU_MHZ);
}

void settings_init(void)
{
    FIL file;
    if (f_open(&file, CONFIG, FA_READ) != FR_OK)
        return;
    char line[64];
    while (f_gets(line, sizeof(line), &file)) {
        int value;
        if (sscanf(line, "output=%d", &value) == 1 && value >= 0 && value <= 3)
            g_settings.output = value;
        else if (sscanf(line, "loudness=%d", &value) == 1 && value >= 0 && value <= 16)
            g_settings.volume = value;
        else if (sscanf(line, "crt=%d", &value) == 1 && value >= 0 && value <= 2)
            g_settings.crt = value;
        else if (sscanf(line, "crt_strength=%d", &value) == 1 && value >= 0 && value <= 10)
            g_settings.crt_strength = value;
        else if (sscanf(line, "welcome=%d", &value) == 1)
            g_settings.welcome = value != 0;
        else if (sscanf(line, "cpu=%d", &value) == 1)
            cfg.cpu = settings_cpu_fits(value) ? value : 0;
        else if (sscanf(line, "psram=%d", &value) == 1)
            cfg.psram = settings_psram_fits(value) ? value : 0;
        else if (sscanf(line, "flash=%d", &value) == 1)
            cfg.flash = settings_flash_fits(value) ? value : 0;
        else if (sscanf(line, "clock_try=%d", &value) == 1)
            clock_try = value != 0;
    }
    if (f_close(&file) != FR_OK)
        printf("settings: error closing config file\n");
    if (!settings_output_available(g_settings.output)) {
        printf("settings: saved audio output unavailable, using auto\n");
        g_settings.output = FRANK_AUDIO_AUTO;
    }
}

/* Writes the settings; FR_OK when every byte reached the card. */
static FRESULT write_settings(bool trying)
{
    FIL file;
    f_mkdir("/ecat");
    FRESULT result = f_open(&file, CONFIG, FA_CREATE_ALWAYS | FA_WRITE);
    if (result != FR_OK)
        return result;
    char data[160];
    int len = snprintf(data, sizeof(data),
                       "output=%d\nloudness=%d\ncrt=%d\ncrt_strength=%d\nwelcome=%d\n"
                       "cpu=%d\npsram=%d\nflash=%d\nclock_try=%d\n",
                       g_settings.output, g_settings.volume, g_settings.crt, g_settings.crt_strength,
                       g_settings.welcome, cfg.cpu, cfg.psram, cfg.flash, trying ? 1 : 0);
    UINT written = 0;
    result = f_write(&file, data, len, &written);
    FRESULT closed = f_close(&file);
    if (result != FR_OK) return result;
    if (closed != FR_OK) return closed;
    return written == (UINT)len ? FR_OK : FR_DENIED;
}

bool settings_save(void) { return write_settings(false) == FR_OK; }

/* False when they could not be saved. The image's own clocks are stored as
 * "none", so a 504 MHz image flashed later runs at 504, not at a 252 saved
 * here. */
bool settings_save_clocks(ecat_clocks_t c)
{
    const ecat_clocks_t old = cfg, d = settings_clocks_default();
    cfg.cpu = c.cpu == d.cpu ? 0 : c.cpu;
    cfg.psram = c.psram == d.psram ? 0 : c.psram;
    cfg.flash = c.flash == d.flash ? 0 : c.flash;
    if (write_settings(false) == FR_OK) return true;
    cfg = old;
    return false;
}

static void set_clocks(ecat_clocks_t c)
{
    const unsigned vreg = c.cpu >= 504 ? VREG_VOLTAGE_1_65 : c.cpu >= 378 ? VREG_VOLTAGE_1_50 : VREG_VOLTAGE_1_10;
    const bool tuned = c.cpu == FRANK_BOARD_CPU_MHZ;
    int rx = -1;
#ifdef FRANK_BOARD_FLASH_RXDELAY
    if (tuned && c.flash >= FRANK_BOARD_FLASH_MHZ) rx = FRANK_BOARD_FLASH_RXDELAY;
#endif
    /* the memories' tops were found at the board's own clock: at another one
     * no more than any of these chips takes */
    const int psram = tuned || c.psram < 133 ? c.psram : 133, flash = tuned || cfg.flash || c.flash < 66 ? c.flash : 66;
    xip_cache_clean_all();
    if (!frank_clocks_apply((unsigned)c.cpu, vreg, (unsigned)flash, rx)) printf("settings: %d MHz cannot be made\n", c.cpu);
    frank_psram_retime((unsigned)psram);
    printf("settings: clk_sys %d MHz, PSRAM %d, flash %d at most\n", settings_running_mhz(), psram, flash);
}

/* a pattern and its inverse over 256 KB of the PSRAM, past the cache */
static bool psram_test(void)
{
    enum { WORDS = 64 * 1024 };
    if (!frank_psram_size()) return true;
    uint32_t *const buf = (uint32_t *)malloc(WORDS * 4);
    if (!buf) return true;
    if ((uintptr_t)buf < FRANK_PSRAM_BASE || (uintptr_t)buf >= FRANK_PSRAM_BASE + frank_psram_size()) {
        free(buf);
        return true;
    }
    volatile uint32_t *const u = (volatile uint32_t *)((uintptr_t)buf - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE);
    bool ok = true;
    for (uint32_t inv = 0; inv < 2 && ok; inv++) {
        for (unsigned i = 0; i < WORDS; i++) u[i] = (i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv;
        for (unsigned i = 0; i < WORDS && ok; i++) ok = u[i] == ((i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv);
    }
    xip_cache_invalidate_range((uintptr_t)buf - XIP_BASE, WORDS * 4);
    free(buf);
    return ok;
}

/* At boot, before the picture starts: the saved clocks, tried once. The file
 * says clock_try=1 while a boot at them is under way; a boot that never
 * reached the machine (a hang, the watchdog) leaves it there, and the next
 * boot goes back to the image's. Returns true when a clock moved (the SD card
 * is mounted again by the caller). */
bool settings_boot_clock(void)
{
    if (!cfg.cpu && !cfg.psram && !cfg.flash) return false;
    const ecat_clocks_t c = settings_clocks();
    if (clock_try) {
        printf("settings: the last boot at %d / %d / %d MHz failed, back to the image's\n", c.cpu, c.psram, c.flash);
        clock_failed = true;
        clock_try = false;
        cfg = (ecat_clocks_t){0, 0, 0};
        write_settings(false);
        return false;
    }
    if (write_settings(true) != FR_OK)
        return false;   /* no way to undo a bad clock: stay */
    clock_try = true;
    set_clocks(c);
    if (!psram_test()) {
        printf("settings: the PSRAM failed its test, back to the image's clocks\n");
        clock_failed = true;
        clock_try = false;
        cfg = (ecat_clocks_t){0, 0, 0};
        set_clocks(settings_clocks_default());
        frank_sd_mount();
        write_settings(false);
    }
    return true;
}

/* The machine is running: the tried clocks are good. */
void settings_boot_ok(void)
{
    if (!clock_try) return;
    clock_try = false;
    write_settings(false);
}
