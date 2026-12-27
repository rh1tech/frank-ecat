/*
 * frank-ecat — eCat3 on the FRANK boards (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The emulator firmware: one family of machines per UF2 (the flash VFS holds
 * their configurations and ROMs, tools/embed_vfs.py), eCat3's core driven
 * without threads (Emulator::run(), slice(), render_tick(), ECAT_SINGLE_THREAD):
 *   core 0: the emulation, sound, input, the menus;
 *   core 1: the scan-out, and a machine's second processor between its lines.
 * With an ИЕ15 terminal (ДВК-1, ДВК-2) core 1 has that alone and core 0 scans out.
 * The display draws palette indices straight into the scanned-out surface
 * (FrankRenderer, ecat_video.c); the sound is pulled from the core's mixers into
 * frank-sdk's ring (FrankAudioDriver).
 *
 * Keys: F11 the files, F12 the menu; a pad's Select + Start or Home the menu too.
 *
 * Console: a typed line goes to the machine (Emulator::paste_text, Enter ends
 * it); "~C m~" the menu, "~C files~", "~C m N~" the board restarts as machine N,
 * "~C k NAMES~" keys (to a menu while one is open), "~C s~" the status, the rest
 * frank-sdk's ("~C help~", "~BOOT~", "~RST~").
 */

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "ecat_emulator.h"
#include "ecat_machine.h"
#include "ecat_main.h"
#include "ecat_mem.h"
#include "ecat_menu.h"
#include "ecat_settings.h"
#include "ecat_video.h"
#include "emulator/audio/audio_driver.h"
#include "emulator/files.h"
#include "emulator/indexed_palette.h"
#include "ff.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "frank/video.h"
#include "frank_keys.h"
#include "frank_vfs.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

class FrankRenderer : public VideoRenderer
{
public:
    std::string get_name() override { return "FRANK"; }

    void init_screen(void *p, int sx, int sy, double ss, double ps) override
    {
        VideoRenderer::init_screen(p, sx, sy, ss, ps);
        apply(sx, sy);
    }
    void stop() override {}
    uint8_t *get_buffer() override { return ecat_surface; }
    int get_line_bytes() override { return screen_x; }
    void fill(uint32_t c) override { memset(ecat_surface, (int)(c & 0xFF), ecat_surface_bytes()); }
    void resize(int sx, int sy, double ss, double ps) override
    {
        screen_ss = ss;
        screen_ps = ps;
        apply(sx, sy);
    }
    void render() override {}       // the surface is the picture
    uint32_t MapRGB(uint8_t R, uint8_t G, uint8_t B) override
    {
        const uint32_t rgb = (uint32_t)R << 16 | (uint32_t)G << 8 | B;
        bool added = false;
        const uint8_t i = m_palette.map(rgb, &added);
        if (added) ecat_video_set_colour(i, rgb);
        return i;
    }
    std::vector<uint8_t> get_screenshot() override
    {
        std::vector<uint8_t> image((size_t)screen_x * screen_y * 4);
        for (size_t i = 0; i < (size_t)screen_x * screen_y; i++) {
            const uint32_t c = m_palette.rgb(ecat_surface[i]);
            image[i * 4 + 0] = (uint8_t)(c >> 16);
            image[i * 4 + 1] = (uint8_t)(c >> 8);
            image[i * 4 + 2] = (uint8_t)c;
            image[i * 4 + 3] = 0xFF;
        }
        return image;
    }

    unsigned palette_count() const { return m_palette.count(); }

private:
    IndexedPalette m_palette;

    void apply(int sx, int sy)
    {
        ecat_video_set_size(sx, sy);
        screen_x = ecat_video_w();
        screen_y = ecat_video_h();
    }
};

static FrankRenderer *renderer;
unsigned ecat_palette_count(void) { return renderer ? renderer->palette_count() : 0; }

/* ---- sound: the core's mixers pulled into the output ring ----
 *
 * Every sound device of the machine opens a driver of its own, as each opens
 * its own stream on the desktop (and the core deletes the driver it closes):
 * the pump mixes all of them, saturated, into the output's ring. */

class FrankAudioDriver;
static std::vector<FrankAudioDriver *> audio_drivers;

class FrankAudioDriver : public AudioDriver
{
public:
    FrankAudioDriver() { audio_drivers.push_back(this); }
    ~FrankAudioDriver() override
    {
        for (size_t i = 0; i < audio_drivers.size(); i++)
            if (audio_drivers[i] == this) { audio_drivers.erase(audio_drivers.begin() + i); break; }
    }
    bool open(int sampleRate, int channels, int bufferSamples, AudioCallback callback, void *userdata) override
    {
        (void)sampleRate;
        (void)bufferSamples;
        m_channels = channels;
        m_callback = callback;
        m_userdata = userdata;
        return true;
    }
    int getObtainedSampleRate() const override { return ECAT_AUDIO_RATE; }
    int getObtainedBufferSamples() const override { return CHUNK; }
    void start() override { m_running = true; }
    void stop() override { m_running = false; }
    void close() override { m_callback = nullptr; }

    enum { CHUNK = 256 };

    /* adds CHUNK stereo frames of this device to mix[] */
    void pull(int32_t *mix)
    {
        if (!m_running || !m_callback) return;
        int16_t in[CHUNK * 2];
        m_callback(m_userdata, reinterpret_cast<uint8_t *>(in), CHUNK * m_channels * 2);
        if (m_channels == 1)
            for (int i = 0; i < CHUNK; i++) { mix[2 * i] += in[i]; mix[2 * i + 1] += in[i]; }
        else
            for (int i = 0; i < CHUNK * 2; i++) mix[i] += in[i];
    }

    int channels() const { return m_channels; }
    void *owner() const { return m_userdata; }
    bool live() const { return m_running && m_callback; }

private:
    int m_channels = 1;
    AudioCallback m_callback = nullptr;
    void *m_userdata = nullptr;
    bool m_running = false;
};

static uint32_t audio_chunks;
static int audio_peak;
/* the loudness, 0..16, put to the mix: the core's own (Emulator::set_volume)
 * does not reach the speaker inside a tape recorder */
static int audio_gain = 8;
void ecat_audio_volume(int v) { audio_gain = v < 0 ? 0 : v > 16 ? 16 : v; }

/* main loop: as many chunks as the ring has room for */
static void audio_pump(void)
{
    if (audio_drivers.empty()) return;
    while (frank_audio_free() >= (unsigned)FrankAudioDriver::CHUNK) {
        int32_t mix[FrankAudioDriver::CHUNK * 2] = {0};
        for (FrankAudioDriver *d : audio_drivers) d->pull(mix);
        uint32_t out[FrankAudioDriver::CHUNK];
        int16_t *o = reinterpret_cast<int16_t *>(out);
        for (int i = 0; i < FrankAudioDriver::CHUNK * 2; i++) {
            int32_t v = mix[i] * audio_gain / 16;
            if (v > 32767) v = 32767;
            else if (v < -32768) v = -32768;
            o[i] = (int16_t)v;
            const int a = v < 0 ? -v : v;
            if (a > audio_peak) audio_peak = a;
        }
        frank_audio_write(out, FrankAudioDriver::CHUNK);
        audio_chunks++;
    }
}

AudioDriver *ecat_create_audio_driver()
{
    return new FrankAudioDriver();
}

/* the desktop's cache of unpacked extension files (emulator/cache.cpp, not
 * built here: the firmware's extensions are flattened at build time) */
void cache_touch(const std::string &) {}
void cache_make_dirs(const std::string &) {}
bool cache_write(const std::string &, const uint8_t *, size_t) { return false; }

/* ---- core 1 ---- */

/* The emulator whose second-core processors this core runs (set_parallel()).
 * A display of the second core is drawn there too, between its quanta
 * (render_tick): core 0 then has only the processors it runs. */
static Emulator * volatile par_emu;
static volatile bool core1_renders, core1_up;
static volatile bool core1_stop, core1_stopped;
static bool core1_scans;

static unsigned int core_num(void) { return get_core_num(); }

/* in SRAM of its own, not .ram_hot: it waits here while a menu has the
 * emulator's memory */
static void __not_in_flash_func(core1_loop)(void)
{
    while (1) {
        if (core1_stop) {
            core1_stopped = true;
            __dmb();
            while (core1_stop) tight_loop_contents();
            core1_stopped = false;
            __dsb();
            __isb();
        }
        Emulator *e = par_emu;
        if (e) {
            e->parallel_core1_step();
            if (core1_renders) e->render_tick();
        }
    }
}

static void core1_main(void)
{
    frank_prof_core1_init();
    if (core1_scans) ecat_video_start_here();
    core1_up = true;
    core1_loop();
}

void ecat_core1_hold(bool hold)
{
    __dmb();
    core1_stop = hold;
    while (core1_stopped != hold) tight_loop_contents();
}

/* ---- the board ---- */

/* the machine to boot, kept over a reboot */
static uint32_t __attribute__((section(".uninitialized_data"))) boot_machine[2];
#define BOOT_MAGIC 0xEC47B007u

Emulator *emu;
uint32_t ecat_speed_khz;
static bool speed_skip;                 /* a menu stopped the machine meanwhile */

/* "~C put PATH SIZE~", then SIZE raw bytes: a file to the SD card, made
 * with its directories (tools/upload.py) - software onto the card with nobody
 * at the board */
static void console_put(const char *path, unsigned size)
{
    char dir[200];
    strncpy(dir, path, sizeof(dir) - 1);
    dir[sizeof(dir) - 1] = 0;
    for (char *p = dir + 1; *p; p++)
        if (*p == '/') { *p = 0; f_mkdir(dir); *p = '/'; }
    FIL f;
    if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        printf("PUT FAIL open %s\n", path);
        return;
    }
    printf("PUT READY %u\n", size);
    static uint8_t buf[512];
    unsigned got = 0, n = 0;
    bool ok = true;
    while (got < size) {
        frank_watchdog_feed();
        int c = getchar_timeout_us(3000000);
        if (c < 0) { ok = false; break; }
        buf[n++] = (uint8_t)c;
        got++;
        if (n == sizeof(buf) || got == size) {
            UINT w;
            if (f_write(&f, buf, n, &w) != FR_OK || w != n) { ok = false; break; }
            n = 0;
        }
    }
    f_close(&f);
    printf(ok ? "PUT OK %u\n" : "PUT FAIL at %u\n", got);
}

/* Typed lines wait here, and go to the machine one at a time: a new
 * paste_text() replaces one still being typed */
static std::deque<std::string> console_queue;

static void console_line(const std::string &line)
{
    console_queue.push_back(line);
}

/* "~C k NAME~": keys typing cannot give (the cursor keys, Esc, F1.., a
 * character key with "shift+": Shift held around it), each change of a key
 * 80 ms after the last */
static std::deque<std::pair<int, bool>> console_keys;    /* key, pressed */
static uint64_t console_key_at;

static int console_key_code(const char *name)
{
    static const struct { const char *name; int key; } keys[] = {
        { "up", EMUKEY_UP }, { "down", EMUKEY_DOWN }, { "left", 0x01000012 }, { "right", 0x01000014 },
        { "esc", EMUKEY_ESCAPE }, { "ret", EMUKEY_RETURN }, { "tab", 0x01000001 }, { "bs", 0x01000003 },
        { "home", 0x01000010 }, { "del", 0x01000007 }, { "space", ' ' },
        { "f1", 0x01000030 }, { "f2", 0x01000031 }, { "f3", 0x01000032 }, { "f4", 0x01000033 },
        { "f5", 0x01000034 },
    };
    for (const auto &k : keys)
        if (strcmp(name, k.name) == 0) return k.key;
    if (name[0] > ' ' && name[1] == 0) return toupper((unsigned char)name[0]);   /* a character key */
    return 0;
}

static void console_pump(void)
{
    if (!console_keys.empty()) {
        const uint64_t now = time_us_64();
        if (now < console_key_at) return;
        emu->key_event(console_keys.front().first, 0, console_keys.front().second, true);
        console_keys.pop_front();
        console_key_at = now + 80000;
        return;
    }
    if (console_queue.empty() || emu->paste_active()) return;
    emu->paste_text(console_queue.front(), 60, 60);
    console_queue.pop_front();
}

/* ---- the last machine used, kept in /ecat/<family>.last ---- */

static bool last_machine_read(unsigned *m)
{
    FIL f;
    char buf[8] = {0};
    UINT n = 0;
    if (f_open(&f, "/ecat/" ECAT_FAMILY ".last", FA_READ) != FR_OK) return false;
    f_read(&f, buf, sizeof(buf) - 1, &n);
    f_close(&f);
    unsigned v = (unsigned)atoi(buf);
    if (v >= ecat_machine_count) return false;
    *m = v;
    return true;
}

static void last_machine_write(unsigned m)
{
    FIL f;
    f_mkdir("/ecat");
    if (f_open(&f, "/ecat/" ECAT_FAMILY ".last", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
    char buf[8];
    UINT n;
    snprintf(buf, sizeof(buf), "%u\n", m);
    f_write(&f, buf, strlen(buf), &n);
    f_close(&f);
}

void ecat_restart_as(unsigned m)
{
    printf("machine %u: %s, rebooting\n", m, ecat_machines[m]);
    last_machine_write(m);
    boot_machine[0] = BOOT_MAGIC;
    boot_machine[1] = m;
    sleep_ms(20);
    frank_reboot_clean(false);
}

static uint8_t menu_wanted;             /* 1 the menu, 2 the files: opened by the main loop */

/* ---- the console ---- */

static void status(void)
{
    frank_heap_report();
    unsigned live = 0;
    for (FrankAudioDriver *d : audio_drivers) live += d->live();
    printf("audio: %s, %u drivers (%u live), %lu chunks, peak %d, ring free %u\n", frank_audio_name(), (unsigned)audio_drivers.size(),
           live, (unsigned long)audio_chunks, audio_peak, frank_audio_free());
    audio_peak = 0;
#if !FRANK_VIDEO_OUT_VGA
    if (strcmp(frank_audio_name(), "hdmi") == 0) {
        static uint32_t taken, dry;
        static uint64_t since;
        const uint32_t n = frank_hdmi_audio_consumed(), d = frank_hdmi_audio_starved();
        const uint64_t t = time_us_64();
        printf("hdmi sound: %lu frames a second sent, %lu missing\n",
               (unsigned long)((uint64_t)(n - taken) * 1000000 / (t - since)), (unsigned long)(d - dry));
        taken = n, dry = d, since = t;
    }
#endif
    printf("video: %s %s, vsync %lu, late lines %lu, stalled %lu, core %d\n", frank_video_backend(), frank_mode_name(frank_video_mode()),
           (unsigned long)ecat_video_vsyncs(), (unsigned long)frank_video_late_lines(), (unsigned long)frank_video_stalled_lines(),
           core1_scans ? 1 : 0);
    static uint32_t last_us;
    static uint64_t last_t;
    const uint32_t us = frank_video_build_us();
    const uint64_t now = time_us_64();
    if (us && last_t) printf("video: %lu%% of its core builds lines\n", (unsigned long)((uint64_t)(us - last_us) * 100 / (now - last_t)));
    last_us = us, last_t = now;
    printf("core 1 stack: %u bytes used\n", frank_core1_stack_used());
}

/* the menus' keys by the names "~C k~" has */
static int hid_of(const char *n)
{
    static const struct { const char *name; uint8_t hid; } keys[] = {
        {"up", 0x52}, {"down", 0x51}, {"left", 0x50}, {"right", 0x4F}, {"ret", 0x28}, {"esc", 0x29}, {"tab", 0x2B}, {"bs", 0x2A},
        {"ins", 0x49}, {"pgup", 0x4B}, {"pgdn", 0x4E}, {"space", 0x2C}, {"f11", 0x44}, {"f12", 0x45},
    };
    for (const auto &k : keys) if (strcmp(n, k.name) == 0) return k.hid;
    if (n[0] >= 'a' && n[0] <= 'z' && !n[1]) return 0x04 + n[0] - 'a';
    if (n[0] >= '1' && n[0] <= '9' && !n[1]) return 0x1E + n[0] - '1';
    return n[0] == '0' && !n[1] ? 0x27 : 0;
}

/* while a menu is open the emulator is not there: its keys, and "s" */
static void on_menu_cmd(const char *line)
{
    char cmd[96];
    snprintf(cmd, sizeof(cmd), "%s", line);
    if (strncmp(cmd, "k ", 2) == 0) {
        char *p = cmd + 2, *tok;
        while ((tok = strtok_r(p, " ", &p)) != nullptr) {
            const int h = hid_of(tok);
            if (h) ui_hal_tap((uint8_t)h);
        }
    } else if (strcmp(cmd, "s") == 0) {
        printf("video: %s %s, vsync %lu, late lines %lu, stalled %lu\n", frank_video_backend(),
               frank_mode_name(frank_video_mode()), (unsigned long)ecat_video_vsyncs(),
               (unsigned long)frank_video_late_lines(), (unsigned long)frank_video_stalled_lines());
    } else if (strcmp(cmd, "del") == 0) {
        frank_video_force_dvi();        /* as frank_input does for DEL held at power-on */
    } else {
        printf("a menu is open: only k NAMES, s and del\n");
    }
}
void ecat_console_poll(void) { frank_console_poll(nullptr, on_menu_cmd); }

static void on_cmd(const char *line)
{
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "%s", line);
    unsigned n;
    if (strcmp(cmd, "m") == 0 || strcmp(cmd, "menu") == 0) {
        menu_wanted = 1;
    } else if (strcmp(cmd, "files") == 0) {
        menu_wanted = 2;
    } else if (strcmp(cmd, "del") == 0) {
        frank_video_force_dvi();
    } else if (sscanf(cmd, "m %u", &n) == 1 && n < ecat_machine_count) {
        ecat_restart_as(n);
    } else if (strcmp(cmd, "k f11") == 0 || strcmp(cmd, "k f12") == 0) {
        menu_wanted = cmd[4] == '2' ? 1 : 2;
    } else if (cmd[0] == 'k' && cmd[1] == ' ') {
        char *p = cmd + 2, *tok;
        while ((tok = strtok_r(p, " ", &p)) != nullptr) {
            const bool shift = strncmp(tok, "shift+", 6) == 0;
            const int k = console_key_code(tok + (shift ? 6 : 0));
            if (!k) { printf("no key %s\n", tok); continue; }
            if (shift) console_keys.push_back({EMUKEY_SHIFT, true});
            console_keys.push_back({k, true});
            console_keys.push_back({k, false});
            if (shift) console_keys.push_back({EMUKEY_SHIFT, false});
        }
    } else if (strcmp(cmd, "syncs") == 0) {
        /* which devices' accesses clock the batch out: the polled ones */
        for (unsigned i = 0; i < emu->dm->device_count; i++) {
            ComputerDevice *d = emu->dm->get_device(i)->get();
            if (d->m_syncs) printf("syncs %s: %lu\n", d->name.c_str(), (unsigned long)d->m_syncs);
            d->m_syncs = 0;
        }
    } else if (strcmp(cmd, "s") == 0) {
        status();
    } else if (strcmp(cmd, "d") == 0) {
        /* what the machine shows and runs: surface, palette, CPU */
        unsigned nz = 0;
        for (int i = 0; i < ecat_video_w() * ecat_video_h(); i++) nz += ecat_surface[i] != 0;
        printf("surface %dx%d, %u dots not 0, palette %u colours\n", ecat_video_w(), ecat_video_h(), nz,
               ecat_palette_count());
        CPU *c = dynamic_cast<CPU *>(emu->dm->get_device_by_name("cpu", false));
        if (c && c->mm) {
            printf("cpu pc %04x, F800:", c->get_pc());
            for (unsigned a = 0xF800; a < 0xF810; a++) printf(" %02x", c->mm->read(a) & 0xFF);
            printf(", 7600:");
            for (unsigned a = 0x7600; a < 0x7610; a++) printf(" %02x", c->mm->read(a) & 0xFF);
            printf("\n");
        }
    } else if (cmd[0] == 'c' && cmd[1] == ' ') {
        /* "c DEVICE COMMAND PARAMETERS": a device command, as the
         * scripts' COMMAND device.command(parameters) */
        char dev[32] = "", com[32] = "";
        int used = 0;
        if (sscanf(cmd + 2, "%31s %31s %n", dev, com, &used) >= 2) {
            ComputerDevice *d = emu->dm->get_device_by_name(dev, false);
            if (!d) printf("no device %s\n", dev);
            else {
                emulator::Result r = d->send_command(com, std::string(cmd + 2 + used));
                printf("%s.%s: %s\n", dev, com, r ? "ok" : r.message.c_str());
            }
        }
    } else if (cmd[0] == 'f' && cmd[1] == ' ') {
        /* "f DEVICE FIELD...": device fields, as the scripts' LOG */
        char dev[32] = "";
        int used = 0;
        if (sscanf(cmd + 2, "%31s %n", dev, &used) >= 1) {
            ComputerDevice *d = emu->dm->get_device_by_name(dev, false);
            if (!d) printf("no device %s\n", dev);
            char *p = cmd + 2 + used, *tok;
            while (d && (tok = strtok_r(p, " ", &p)) != nullptr) {
                DeviceFieldValue v;
                if (!d->get_field(tok, 0, 0, v)) { printf("%s.%s: ?\n", dev, tok); continue; }
                printf("%s.%s:", dev, tok);
                if (v.numeric) for (unsigned x : v.values) printf(" %u", x);
                else printf(" %s", v.text.c_str());
                printf("\n");
            }
        }
    } else if (strncmp(cmd, "prof1", 5) == 0 || strncmp(cmd, "profl", 5) == 0) {
        /* tools/prof.py: core 1, and with "l" pairs of PC and LR; "prof" is frank-sdk's */
        const char *us = strchr(cmd, ' ');
        const unsigned every = us && atoi(us) > 0 ? (unsigned)atoi(us) : 200;
        frank_prof_pairs(cmd[4] == 'l' || cmd[5] == 'l');
        if (cmd[4] == '1') frank_prof_start_core1(every);
        else frank_prof_start(every);
    } else if (strncmp(cmd, "put ", 4) == 0) {
        char path[200];
        unsigned size;
        if (sscanf(cmd + 4, "%199s %u", path, &size) == 2) console_put(path, size);
    } else if (strncmp(cmd, "load ", 5) == 0) {
        const std::string path(cmd + 5);
        emulator::Result r = HandleExternalFile(emu, path);
        printf("load %s: %s\n", path.c_str(), r ? "ok" : r.message.c_str());
    } else if (cmd[0]) {
        printf("no command %s\n", cmd);
    }
}

/* typing: a line for the machine; what stands between ~ and ~ is a command */
static std::string typed_line;
static void on_char(int c)
{
    static bool in_cmd;
    if (c == '~') {
        in_cmd = !in_cmd;
    } else if (in_cmd) {
    } else if (c == '\r' || c == '\n') {
        console_line(typed_line + "\n");
        typed_line.clear();
    } else if (c >= 32) {
        typed_line += (char)c;
    }
}

/* ---- the keyboard and the pads ---- */

static int key_mods;

static void machine_key(uint8_t hid, bool down)
{
    if (hid >= 0xE4 && hid <= 0xE6) hid = (uint8_t)(hid - 4);   /* the right Ctrl, Shift, Alt */
    const int key = frank_hid_to_emukey(hid);
    if (!key) return;
    const int bit = key == EMUKEY_SHIFT ? EMUMOD_SHIFT : key == EMUKEY_CONTROL ? EMUMOD_CONTROL : key == EMUKEY_ALT ? EMUMOD_ALT : 0;
    if (bit) key_mods = down ? (key_mods | bit) : (key_mods & ~bit);
    emu->key_event(key, key_mods, down, true);
}

/* a pad as the cursor keys, space and Enter */
static void pads(void)
{
    static const struct { uint32_t pad; uint8_t hid; } map[] = {
        {FRANK_PAD_UP, 0x52}, {FRANK_PAD_DOWN, 0x51}, {FRANK_PAD_LEFT, 0x50}, {FRANK_PAD_RIGHT, 0x4F},
        {FRANK_PAD_SOUTH, 0x2C}, {FRANK_PAD_EAST, 0x28}, {FRANK_PAD_START, 0x28},
    };
    static uint32_t was;
    const uint32_t now = frank_input_pad(0) | frank_input_pad(1);
    const uint32_t both = FRANK_PAD_SELECT | FRANK_PAD_START;
    if (((now & both) == both && (was & both) != both) || (now & ~was & FRANK_PAD_HOME)) menu_wanted = 1;
    for (const auto &m : map)
        if ((now ^ was) & m.pad) machine_key(m.hid, now & m.pad);
    was = now;
}

/* what the machine holds down is let go before a menu takes the keys */
static void open_menu(bool files)
{
    for (int h = 1; h < 0xE7; h++)
        if (frank_input_key_held((uint8_t)h)) machine_key((uint8_t)h, false);
    if (key_mods) {
        for (uint8_t h = 0xE0; h <= 0xE2; h++) machine_key(h, false);
        key_mods = 0;
    }
    printf("menu: %s\n", files ? "files" : "settings");
    ecat_menu_run(files);
    speed_skip = true;
    printf("menu closed\n");
}

/* ---- the machine ---- */

static bool machine_start(unsigned machine)
{
    emu = new Emulator("/ecat/computers/", "/ecat/data/", "/ecat/software/", "/ecat/ecat.ini", renderer);
    frank_crumb(5, machine);
    emulator::Result res = emu->load_config(ecat_machines[machine]);
    frank_watchdog_feed();
    if (!res) {
        printf("load_config %s: %s\n", ecat_machines[machine], res.message.c_str());
        return false;
    }
    frank_crumb(6, machine);
    machine_volume(g_settings.volume);
    emu->init_video(nullptr);       /* the display gets the renderer, as in the console build */
    emu->run();
    /* A terminal with a processor of its own (the ДВК), the УК-НЦ's PPU: on the second core */
    ecat_core_num = core_num;
    ecat_time_us = time_us_64;
    /* The КМД's ВМ1 goes with the terminal, except beside the КЦГД: its
     * ВМ2 at 7.7 MHz is the heavier half even with the table timing (with
     * the КМД as well the second core held the ДВК-4 at 3.9 MHz, without
     * it 4.6) */
    std::vector<std::string> second = {"ie15-cpu", "ksm-cpu", "kcgd-cpu", "ppu", "kngmd-cpu"};
    if (emu->dm->get_device_by_name("kcgd-cpu", false) == nullptr) second.push_back("kmd-cpu");
    if (emu->set_parallel(second)) {
        core1_renders = emu->display_on_core1();
        __dmb();
        par_emu = emu;
    }
    printf("running %s\n", ecat_machines[machine]);
    return true;
}

static void report(uint64_t now, uint64_t &last_status, uint64_t &busy_us)
{
    static uint64_t last_clock;
    const uint64_t clk = emu->clock_now();
    const uint64_t hz = (clk - last_clock) * 1000000 / (now - last_status);
    last_clock = clk;
    if (!speed_skip) ecat_speed_khz = (uint32_t)(hz / 1000);
    speed_skip = false;
    if (emu->parallel()) {
        printf("parallel: first core waited %lu us of %lu, %lu quanta\n", (unsigned long)emu->m_par_wait_us,
               (unsigned long)(now - last_status), (unsigned long)emu->m_par_quanta);
        emu->m_par_wait_us = emu->m_par_quanta = 0;
    }
    printf("speed %lu.%02lu MHz, busy %u%%, vsync %lu, ring free %u, late %lu\n",
           (unsigned long)(hz / 1000000), (unsigned long)(hz / 10000 % 100),
           (unsigned)(busy_us * 100 / (now - last_status)), (unsigned long)ecat_video_vsyncs(),
           frank_audio_free(), (unsigned long)frank_video_late_lines());
    last_status = now;
    busy_us = 0;
}

int main()
{
    frank_init("frank-ecat-" ECAT_FAMILY, ECAT_VERSION);
    frank_watchdog_start(8000);
    frank_crumb(1, 0);
    bool card = frank_sd_mount() == FR_OK;
    if (card) {
        settings_init();
        if (settings_boot_clock()) card = frank_sd_mount() == FR_OK;    /* the card's clock follows clk_sys */
    }
    frank_fs_set_sd(card);
    frank_watchdog_feed();

    /* the machine: the one asked for over the restart, else the last used */
    unsigned last_used = 0;
    const bool have_last = card && last_machine_read(&last_used);
    const bool asked = boot_machine[0] == BOOT_MAGIC && boot_machine[1] < ecat_machine_count;
    machine_running = asked ? boot_machine[1] : last_used;
    boot_machine[0] = 0;
    if (card && (!have_last || last_used != machine_running)) last_machine_write(machine_running);

    frank_crumb(2, 0);
    ecat_menu_init();
    ecat_video_init(!asked && g_settings.welcome);
    core1_scans = !machine_needs_core1(machine_running);
    frank_launch_core1(core1_main);
    while (!core1_up) tight_loop_contents();
    if (!core1_scans) ecat_video_start_here();
    ecat_video_set_crt(g_settings.crt, g_settings.crt_strength);
    frank_audio_init((frank_audio_out_t)g_settings.output, ECAT_AUDIO_RATE);
    frank_input_init();
    frank_watchdog_feed();
    printf("machines:\n");
    for (unsigned i = 0; i < ecat_machine_count; i++) printf("  %u%s %s\n", i, i == machine_running ? "*" : " ", ecat_machines[i]);

    frank_crumb(3, 0);
    renderer = new FrankRenderer();
    if (!asked) ecat_menu_welcome();
    frank_crumb(4, machine_running);
    const bool ok = machine_start(machine_running);
    frank_heap_report();
    frank_boot_ok();
    settings_boot_ok();
    machine_failed = !ok;
    if (!ok) menu_wanted = 1;

    uint64_t last = time_us_64(), last_status = last, busy_us = 0;
    while (true) {
        /* Slices of 1 ms at least, as the emulation loop of run() does:
         * slice_ticks() rounds each slice down to whole cycles, and many tiny
         * slices lost ~5% of the machine's time that way */
        while (time_us_64() - last < 1000) tight_loop_contents();
        const uint64_t now = time_us_64();
        frank_watchdog_feed();
        frank_crumb_tick();
        if (ok) {
            frank_crumb(10, (uint32_t)(now - last));
            /* At most 20 ms of machine time a slice: a machine slower than real time
             * runs in slow motion instead of asking for ever longer slices */
            emu->slice((now - last) > 20000 ? 20000 : (now - last));
            frank_crumb(11, 0);
            if (!core1_renders) emu->render_tick();
            frank_crumb(12, 0);
            audio_pump();
        }
        last = now;
        ecat_video_task();
        busy_us += time_us_64() - now;
        frank_crumb(13, 0);
        frank_input_poll();
        ecat_menu_dvi_check();
        frank_key_t ev;
        while (frank_input_key(&ev)) {
            if (ev.key == 0x44 || ev.key == 0x45) {     /* F11 the files, F12 the menu */
                if (ev.down) menu_wanted = ev.key == 0x45 ? 1 : 2;
            } else if (ok) {
                machine_key(ev.key, ev.down);
            }
        }
        if (ok) pads();
        frank_console_poll(on_char, on_cmd);
        if (menu_wanted) {
            const bool files = menu_wanted == 2;
            menu_wanted = 0;
            open_menu(files);
            last = time_us_64();
        }
        if (ok) console_pump();
        frank_prof_dump_if_done();
        if (ok && now - last_status >= 5000000) report(now, last_status, busy_us);
    }
}
