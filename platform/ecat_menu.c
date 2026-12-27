/*
 * frank-ecat — the 640x480 menus in the firmware's flow (see ecat_menu.h), and
 * the settings they show
 *
 * While the menus are shown their screen is the emulator's SRAM (ecat_mem.c):
 * nothing of the emulator may run. So the settings are changed in a copy (V),
 * and a file chosen, a disk taken out, a reset are written down and done after
 * the machine is back. When one of them fails the menu comes up again and
 * says so.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ecat_menu.h"

#include <stdio.h>
#include <string.h>

#include "browser.h"
#include "ecat_machine.h"
#include "ecat_main.h"
#include "ecat_mem.h"
#include "ecat_settings.h"
#include "ecat_video.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "frank_vfs.h"
#include "hardware/structs/qmi.h"
#include "ingame.h"
#include "settings_ui.h"
#include "ui_core.h"
#include "ui_hal.h"
#include "welcome.h"

#define BOARD ECAT_BOARD_ID
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define MAX_MODELS 16

static bool is_open;
static char dir[192] UI_PSRAM_BSS;      /* the browser's folder */

/* ---- the settings while the menus are shown ---- */

static ecat_settings_t V;
static ecat_clocks_t V_clk;
static int V_model;
static struct {
    bool eject[BV_TAPE];
    const char *tape;
} todo;

/* ---- texts ---- */

static const char *clocks_text(void)
{
    static char buf[48];
    const unsigned sys = (unsigned)settings_running_mhz();
    const unsigned m1 = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned m0 = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    snprintf(buf, sizeof(buf), "%u / %u / %u MHz", sys, m1 ? sys / m1 : 0, m0 ? sys / m0 : 0);
    return buf;
}

static const char *version_text(void) { return "v" ECAT_VERSION "  \xC2\xB7  " BOARD "  \xC2\xB7  " ECAT_FAMILY; }

static const char *output_text(void)
{
    static char buf[48];
    const frank_timing_t *t = ecat_video_machine_timing();
    const unsigned hz = frank_timing_refresh_mhz(t);
    snprintf(buf, sizeof(buf), "%ux%u, %u.%02u Hz, %s", t->h_active, t->v_active, hz / 1000, hz % 1000 / 10,
             frank_video_output() == FRANK_VIDEO_OUTPUT_VGA ? "VGA" : "HDMI");
    return buf;
}

static const char *drive_text(int d)
{
    if (!machine_in[d]) return "empty";
    return todo.eject[d] ? "comes out" : machine_in[d];
}
#define DRIVE(n) \
    static const char *drive_text_##n(void) { return drive_text(n); } \
    static bool drive_there_##n(void) { return machine_place[n] != NULL; } \
    static bool drive_in_##n(void) { return machine_place[n] && machine_in[n] && !todo.eject[n]; } \
    static void drive_eject_##n(void) { todo.eject[n] = true; }
DRIVE(0) DRIVE(1) DRIVE(2) DRIVE(3)

static bool has_drives(void) { return machine_place[0] != NULL; }
static bool has_tape(void) { return machine_place[BV_TAPE] != NULL; }
static bool tape_in(void) { return machine_in[BV_TAPE] != NULL; }
static const char *tape_text(void)
{
    return !todo.tape ? machine_tape_text() : !strcmp(todo.tape, "play") ? "plays" : !strcmp(todo.tape, "stop") ? "stops" : "rewinds";
}
static void tape_play(void) { todo.tape = "play"; }
static void tape_stop(void) { todo.tape = "stop"; }
static void tape_rewind(void) { todo.tape = "rewind"; }

/* ---- the items ---- */

static const char *models[MAX_MODELS];
static bool model_ok(int v) { return v < (int)machine_count(); }

static const char *const audio_opts[] = {"Auto", "I2S DAC", "PWM", "HDMI"};
static bool audio_ok(int v) { return settings_output_available(v); }

static const int cpu_mhz[] = {378, 504};
static const char *const cpu_opts[] = {"378 MHz", "504 MHz"};
static bool cpu_ok(int v) { return settings_cpu_fits(cpu_mhz[v]); }
static int get_cpu(void) { return V_clk.cpu >= 500 ? 2 : V_clk.cpu >= 378 ? 1 : 0; }
static void set_cpu(int v) { V_clk.cpu = cpu_mhz[v]; }
static const int mem_mhz[] = {66, 84, 100, 126, 133, 168};
static const char *const mem_opts[] = {"66 MHz", "84 MHz", "100 MHz", "126 MHz", "133 MHz", "168 MHz"};
static int mem_index(int mhz)
{
    int i = COUNT(mem_mhz) - 1;
    while (i > 0 && mem_mhz[i] > mhz) i--;
    return i;
}
static bool psram_ok(int v) { return settings_psram_fits(mem_mhz[v]); }
static int get_psram(void) { return mem_index(V_clk.psram); }
static void set_psram(int v) { V_clk.psram = mem_mhz[v]; }
static bool flash_ok(int v) { return settings_flash_fits(mem_mhz[v]); }
static int get_flash(void) { return mem_index(V_clk.flash); }
static void set_flash(int v) { V_clk.flash = mem_mhz[v]; }
static void defaults(void)
{
    V = settings_defaults;
    V_clk = settings_clocks_default();
}

static const char *const crt_opts[] = {"Off", "Scanlines", "Aperture grille"};
static bool crt_on(void) { return V.crt != 0; }

static const si_item_t machine_items[] = {
    {"Model", SI_RADIO, 0, MAX_MODELS - 1, models, NULL, model_ok, .var = &V_model,
     .help = "Another one of this family starts when you leave the settings."},
    {"Processor speed", SI_INFO, .text = machine_speed_text, .help = "As it runs now."},
    {"Screen", SI_INFO, .text = machine_screen_text, .help = "The machine's own picture."},
};

#define DRIVE_ITEMS(n, name) \
    {"Drive " name, SI_INFO, .visible = drive_there_##n, .text = drive_text_##n, .help = "F11 chooses a disk image from the card."}, \
    {"Take out disk " name, SI_ACTION, .visible = drive_in_##n, .run = drive_eject_##n, \
     .help = "What the machine wrote to it is not kept on the card."}
static const si_item_t disks[] = {
    DRIVE_ITEMS(0, "1"),
    DRIVE_ITEMS(1, "2"),
    DRIVE_ITEMS(2, "3"),
    DRIVE_ITEMS(3, "4"),
};

static const si_item_t tape[] = {
    {"Tape", SI_INFO, .text = tape_text, .help = "F11 chooses a tape from the card."},
    {"Play", SI_ACTION, .visible = tape_in, .run = tape_play, .help = "From where it stands."},
    {"Stop", SI_ACTION, .visible = tape_in, .run = tape_stop},
    {"Rewind", SI_ACTION, .visible = tape_in, .run = tape_rewind, .help = "To its beginning."},
};

static const si_item_t picture[] = {
    {"CRT effect", SI_RADIO, 0, 2, crt_opts, NULL, ecat_video_crt_available, .var = &V.crt,
     .help = "A tube's look on the machine's picture: dark lines between its lines, and with the grille its red, "
             "green and blue stripes."},
    {"Scanlines", SI_INT, 0, 10, .visible = crt_on, .var = &V.crt_strength,
     .help = "How dark the lines are."},
    {"Output", SI_INFO, .text = output_text, .help = "What the monitor gets with the machine on it; the menus are 640x480."},
};

static const si_item_t sound[] = {
    {"Output", SI_RADIO, 0, COUNT(audio_opts) - 1, audio_opts, NULL, audio_ok, .var = &V.output,
     .help = "HDMI: in the cable; the others: on the board, the picture plain DVI. DEL held at power-on: back to that."},
    {"Volume", SI_INT, 0, 16, .var = &V.volume, .help = "The machine's loudness, its tape recorder's too."},
};

#define CLOCK_HELP " The board restarts at it on leaving; if it fails to start, the default comes back."
static const si_item_t system_items[] = {
    {"CPU clock", SI_RADIO, 0, 2, cpu_opts, NULL, cpu_ok, .get = get_cpu, .set = set_cpu,
     .help = "The processor's; most machines need 504." CLOCK_HELP},
    {"PSRAM clock", SI_RADIO, 0, COUNT(mem_opts) - 1, mem_opts, NULL, psram_ok, .get = get_psram, .set = set_psram,
     .help = "At most: the machine's memory." CLOCK_HELP},
    {"Flash clock", SI_RADIO, 0, COUNT(mem_opts) - 1, mem_opts, NULL, flash_ok, .get = get_flash, .set = set_flash,
     .help = "At most: the firmware's memory." CLOCK_HELP},
    {"Welcome screen", SI_BOOL, .var = &V.welcome, .help = "The turning computer when the board starts."},
    {"Default settings", SI_ACTION, .run = defaults,
     .help = "The picture, the sound, the clocks and this page as they came. DEL held at power-on does it too."},
    {"Clocks now", SI_INFO, .text = clocks_text, .help = "CPU, PSRAM and flash, as they run."},
    {"Version", SI_INFO, .text = version_text, .help = "FRANK ECAT: computers of the Eastern bloc on the FRANK boards. rh1.tech"},
};

static const si_cat_t cats[] = {
    {"Machine", machine_items, COUNT(machine_items), NULL},
    {"Disks", disks, COUNT(disks), has_drives},
    {"Tape", tape, COUNT(tape), has_tape},
    {"Picture", picture, COUNT(picture), NULL},
    {"Sound", sound, COUNT(sound), NULL},
    {"System", system_items, COUNT(system_items), NULL},
};

static void run_settings(void)
{
    static const settings_ui_ctx_t ctx = {.board = BOARD, .version = ECAT_VERSION, .cats = cats, .ncats = COUNT(cats)};
    settings_ui_run(&ctx);
}

/* ---- the screen ---- */

void ecat_menu_init(void)
{
    for (unsigned i = 0; i < machine_count() && i < MAX_MODELS; i++) models[i] = machine_name_en(i);
}

bool ecat_menu_is_open(void) { return is_open; }

/* The layers and the machine's memory put aside, over a megabyte of PSRAM, are
 * taken for as long as a menu is up: some machines need nearly all of it while
 * they load (the ДВК-4). */
static uint8_t *shot;
static void memory_back(void)
{
    ui_free();
    browser_free();
    ui_hal_free(shot);
    shot = NULL;
}

static bool screen_on(void)
{
    ui_init();
    if (!ui_bg || !ui_back) {
        printf("menus: no PSRAM for their layers\n");
        memory_back();
        return false;
    }
    ecat_core1_hold(true);
    ui_hal_reset_keys();
    ecat_video_menus_begin();
    if (!ecat_mem_out()) {
        ecat_video_resume();
        ecat_core1_hold(false);
        memory_back();
        return false;
    }
    ecat_video_menus_show();
    return is_open = true;
}

static void screen_off(void)
{
    ecat_video_menus_end();
    ecat_mem_in();
    ecat_video_resume();
    ecat_core1_hold(false);
    is_open = false;
    memory_back();
}

/* DEL held while the board starts forces DVI (frank_input_poll does it): the
 * settings go back to their defaults with it */
static bool dvi_noticed(void)
{
    static bool done;
    if (!frank_video_dvi_forced()) return false;
    if (!done) {
        done = true;
        settings_reset();
        machine_volume(g_settings.volume);
        ecat_video_set_crt(g_settings.crt, g_settings.crt_strength);
    }
    return true;
}
void ecat_menu_dvi_check(void)
{
    if (ui_hal_ms() < 8000) dvi_noticed();
}

static const char *welcome_notice(void)
{
    if (dvi_noticed()) return "DEL: DVI, the default settings";
    return settings_clock_failed() ? "The clocks set did not start" : NULL;
}

void ecat_menu_welcome(void)
{
    if (!g_settings.welcome || !screen_on()) return;
    const welcome_ctx_t c = {.family = ECAT_FAMILY, .board = BOARD, .version = ECAT_VERSION, .clocks = clocks_text(),
                             .machine = machine_name(machine_running), .machine_en = machine_name_en(machine_running),
                             .sheet = (int)machine_running + 1, .sheets = (int)machine_count(), .notice = welcome_notice};
    welcome_run(&c);
    screen_off();
}

/* ---- over the machine ---- */

static const char *apply_settings(const ecat_settings_t *before)
{
    const char *bad = NULL;
    if (V.output != before->output && frank_audio_switch((frank_audio_out_t)V.output, ECAT_AUDIO_RATE) < 0) {
        V.output = before->output;
        frank_audio_switch((frank_audio_out_t)V.output, ECAT_AUDIO_RATE);
        bad = "This sound output does not start";
    }
    g_settings = V;
    if (V.volume != before->volume) machine_volume(V.volume);
    if (V.crt != before->crt || V.crt_strength != before->crt_strength) ecat_video_set_crt(V.crt, V.crt_strength);
    if (memcmp(&g_settings, before, sizeof(*before)) && !settings_save()) bad = "The settings cannot be saved";
    return bad;
}

/* the menu once, and what was chosen; a line for the next time when that
 * failed */
static const char *menu_once(bool files, const char *note)
{
    static browser_pick_t pick UI_PSRAM_BSS;
    static char sub[160] UI_PSRAM_BSS;
    machine_gather();
    if (!dir[0]) snprintf(dir, sizeof(dir), "%s", machine_software_dir());
    snprintf(sub, sizeof(sub), "No disk or tape in: F11 has the files");
    for (int p = BV_PLACES - 1; p >= 0; p--)
        if (machine_place[p] && machine_in[p]) snprintf(sub, sizeof(sub), "%s in %s", machine_in[p], machine_place[p]);
    if (machine_failed)
        snprintf(sub, sizeof(sub), ecat_file_missing[0] ? "Missing: %s (see README)" : "This machine does not start", ecat_file_missing);
    const ecat_settings_t before = g_settings;
    V = before;
    V_clk = settings_clocks();
    V_model = (int)machine_running;
    const ecat_clocks_t clk = V_clk;
    memset(&todo, 0, sizeof(todo));
    ingame_ctx_t ic = {.shot_w = ecat_video_w(), .shot_h = ecat_video_h(), .rgb = ecat_video_rgb(),
                       .title = machine_name(machine_running), .sub = sub, .note = note};
    ecat_video_shot_scale(&ic.xk, &ic.yk);
    if (!screen_on()) return NULL;
    /* the paused picture out of the way in one piece: it was put aside in up to three */
    shot = ui_hal_alloc(ecat_surface_bytes());
    ic.shot = shot ? shot : ui_bg;
    if (shot) memcpy(shot, ecat_mem_aside(ecat_surface), ecat_surface_bytes());

    bool picked = false, from_menu = false;
    ig_result_t action = IG_RESUME;
    for (;;) {
        if (files) {
            browser_ctx_t bc = {.board = BOARD, .version = ECAT_VERSION, .dir = dir, .dir_size = sizeof(dir),
                                .kind = machine_file_kind, .takes = machine_drive_takes};
            for (int p = 0; p < BV_PLACES; p++) {
                bc.place[p] = machine_place[p];
                bc.in[p] = p < BV_TAPE && todo.eject[p] ? NULL : machine_in[p];
            }
            const browser_result_t r = browser_run(&bc, &pick);
            picked = r == BROWSER_PICKED;
            if (picked || (r == BROWSER_BACK && !from_menu)) break;
            files = false;
            continue;
        }
        action = ingame_menu(&ic);
        ic.note = NULL;
        if (action == IG_SETTINGS) {
            run_settings();
        } else if (action == IG_FILES) {
            files = from_menu = true;
        } else {
            break;
        }
    }
    screen_off();

    /* the machine is back: what changed, to work */
    const char *bad = apply_settings(&before), *failed;
    for (int d = 0; d < BV_TAPE; d++)
        if (todo.eject[d] && (failed = machine_eject(d))) bad = failed;
    if (todo.tape && (failed = machine_tape(todo.tape))) bad = failed;
    const bool clocks = memcmp(&V_clk, &clk, sizeof(clk)) != 0;
    if (clocks && !settings_save_clocks(V_clk)) bad = "The clocks cannot be saved";
    else if (clocks || V_model != (int)machine_running) ecat_restart_as((unsigned)V_model);   /* no return */

    if (picked) {
        failed = pick.eject ? machine_eject(pick.place) : machine_load(pick.path, pick.file, pick.place);
        if (failed) bad = failed;
        else if (pick.restart) machine_reset();
    } else if (action == IG_RESET) {
        machine_reset();
    }
    return bad;
}

void ecat_menu_run(bool files)
{
    const char *note = menu_once(files, NULL);
    while (note) note = menu_once(false, note);
}
