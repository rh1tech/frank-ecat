/*
 * frank-ecat — the emulated machine as the menus see it (see ecat_machine.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ecat_machine.h"
#include "ecat_main.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <string>
#include <vector>

#include "ecat_emulator.h"
#include "ecat_video.h"
#include "emulator/devices/common/fdd.h"
#include "emulator/devices/common/tape.h"
#include "emulator/files.h"
#include "ff.h"
#include "frank/psram.h"
#include "frank_vfs.h"

unsigned machine_running;
bool machine_failed;

/* ---- the names ----
 *
 * The configurations name the machines in Russian (the system block's version,
 * or its name). The menus' lists have them in Latin letters too, the few with
 * an established spelling taken from a table. */

static std::string config_field(unsigned i, const char *key)
{
    const ecat_vfs_entry_t *v = ecat_vfs_find(ecat_machines[i]);
    if (!v) return std::string();
    const std::string t((const char *)v->data, v->size);
    const size_t sys = t.find("system");
    if (sys == std::string::npos) return std::string();
    const size_t end = t.find('}', sys);
    for (size_t k = t.find(key, sys); k != std::string::npos && k < end; k = t.find(key, k + 1)) {
        const size_t eq = t.find('=', k), nl = t.find('\n', k);
        if (eq == std::string::npos || eq > nl || (k && t[k - 1] != '\t' && t[k - 1] != ' ' && t[k - 1] != '\n'))
            continue;
        std::string name = t.substr(k, eq - k);
        while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
        if (name != key) continue;
        std::string val = t.substr(eq + 1, nl - eq - 1);
        while (!val.empty() && (val[0] == ' ' || val[0] == '\t')) val.erase(0, 1);
        while (!val.empty() && (val.back() == '\r' || val.back() == ' ')) val.pop_back();
        return val;
    }
    return std::string();
}

static std::string translit(const std::string &u)
{
    static const char *const lower[32] = {
        "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
        "r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya",
    };
    std::string o;
    for (size_t i = 0; i < u.size(); i++) {
        const unsigned char c = (unsigned char)u[i];
        if (c < 0x80) { o += (char)c; continue; }
        if ((c & 0xE0) != 0xC0 || i + 1 >= u.size()) {
            while (i + 1 < u.size() && ((unsigned char)u[i + 1] & 0xC0) == 0x80) i++;
            continue;
        }
        const unsigned cp = ((c & 0x1F) << 6) | ((unsigned char)u[++i] & 0x3F);
        if (cp == 0x401 || cp == 0x451) { o += cp == 0x401 ? "Yo" : "yo"; continue; }
        if (cp < 0x410 || cp > 0x44F) continue;
        const bool upper = cp < 0x430;
        std::string s = lower[(cp - 0x410) & 31];
        if (upper && !s.empty()) {
            /* a capital in a run of capitals stays all capitals (РК -> RK) */
            const bool run = (i + 2 < u.size() && (unsigned char)u[i + 1] == 0xD0
                              && (unsigned char)u[i + 2] >= 0x90 && (unsigned char)u[i + 2] <= 0xAF)
                          || (!o.empty() && isupper((unsigned char)o.back()));
            for (size_t k = 0; k < s.size(); k++) if (run || k == 0) s[k] = (char)toupper((unsigned char)s[k]);
        }
        o += s;
    }
    return o;
}

static const struct { const char *ru, *en; } kNames[] = {
    { "Апогей БК-01Ц", "Apogey BK-01C" },
    { "Апогей-БК01Ц", "Apogey BK-01C" },
    { "Орион-128", "Orion-128" },
    { "Ириша", "Irisha" },
    { "Агат", "Agat" },
    { "Правец", "Pravetz" },
};

static std::string english(std::string s)
{
    for (const auto &n : kNames) {
        const size_t at = s.find(n.ru);
        if (at != std::string::npos) s.replace(at, strlen(n.ru), n.en);
    }
    return translit(s);
}

static std::vector<std::string> names, names_en;

static void names_build(void)
{
    if (!names.empty()) return;
    for (unsigned i = 0; i < ecat_machine_count; i++) {
        const std::string name = config_field(i, "name");
        std::string t = config_field(i, "version");
        if (t.empty()) t = name;
        if (t.empty()) t = ecat_machines[i];
        /* a version that says the monitor or the card only ("Z80 Card II") */
        if (strcmp(ECAT_FAMILY, "orion") == 0 && t.find("Орион") == std::string::npos) t = name + ", " + t;
        names.push_back(t);
        names_en.push_back(english(t));
    }
}

unsigned machine_count(void) { return ecat_machine_count; }
const char *machine_name(unsigned i) { names_build(); return i < names.size() ? names[i].c_str() : "?"; }
const char *machine_name_en(unsigned i) { names_build(); return i < names_en.size() ? names_en[i].c_str() : "?"; }

bool machine_needs_core1(unsigned i)
{
    const ecat_vfs_entry_t *v = ecat_vfs_find(ecat_machines[i]);
    return v && std::string((const char *)v->data, v->size).find("ie15-cpu") != std::string::npos;
}

/* ---- the running one ---- */

const char *machine_place[BV_PLACES], *machine_in[BV_PLACES];
static FDD *drive[BV_TAPE];
static TapeRecorder *recorder;
static char in_name[BV_PLACES][128] FRANK_PSRAM_BSS;
static char filter[BV_PLACES][512] FRANK_PSRAM_BSS;    /* "*.dsk *.img" */
static char programs[256] FRANK_PSRAM_BSS;
static char tape_text[96] FRANK_PSRAM_BSS, screen_text[48];

static void put(char *out, size_t n, const std::string &s) { snprintf(out, n, "%s", s.c_str()); }

static bool is_quickload(const std::string &ext)
{
    static const char *const known[] = { ".hex", ".rk", ".rkr", ".rkm", ".rka", ".gam", ".rko", ".ord", ".bru", ".cim", ".bin" };
    for (const char *k : known) if (ext == k) return true;
    return false;
}


/* of a Qt filter list ("Disks (*.dsk *.img);;All (*.*)") the patterns */
static std::string patterns(const std::string &f)
{
    std::string o;
    for (size_t at = f.find("*."); at != std::string::npos; at = f.find("*.", at + 1)) {
        const std::string p = f.substr(at, f.find_first_of(" );|", at) - at);
        if (p.size() > 2 && p != "*.*") o += p + " ";
    }
    return o;
}

/* name against "*.uknc.tap *.dsk " */
static bool matches(const char *f, const char *name)
{
    const size_t l = strlen(name);
    while ((f = strchr(f, '*')) != nullptr) {
        const size_t n = strcspn(++f, " ");
        if (l > n && strncasecmp(name + l - n, f, n) == 0) return true;
    }
    return false;
}

static std::string base_name(const std::string &p)
{
    const size_t at = p.find_last_of("/\\");
    return at == std::string::npos ? p : p.substr(at + 1);
}

void machine_gather(void)
{
    static const char *const labels[BV_PLACES] = {"drive 1", "drive 2", "drive 3", "drive 4", "the tape recorder"};
    for (int p = 0; p < BV_PLACES; p++) machine_place[p] = machine_in[p] = nullptr;
    recorder = nullptr;
    snprintf(screen_text, sizeof(screen_text), "%dx%d, %u colours", ecat_video_w(), ecat_video_h(), ecat_palette_count());
    if (!emu || !emu->dm) return;
    int n = 0;
    for (unsigned i = 0; i < emu->dm->device_count; i++) {
        ComputerDevice *dev = emu->dm->get_device(i)->get();
        if (FDD *d = dynamic_cast<FDD *>(dev)) {
            if (n >= BV_TAPE) continue;
            drive[n] = d;
            machine_place[n] = labels[n];
            put(filter[n], sizeof(filter[n]), patterns(d->files));
            if (d->get_loaded()) {
                put(in_name[n], sizeof(in_name[n]), base_name(d->file_name));
                machine_in[n] = in_name[n];
            }
            n++;
        } else if (TapeRecorder *t = dynamic_cast<TapeRecorder *>(dev)) {
            if (recorder) continue;
            recorder = t;
            machine_place[BV_TAPE] = labels[BV_TAPE];
            std::string f = patterns(t->files);
            static const char *const exts[] = {"rko", "rk", "rkr", "rka", "rkm", "gam", "bin", "cod", "foc", "asc", "cas",
                                               "ptp", "wav", "bt", "tap", "tzx"};
            for (const char *e : exts)
                if (!t->format_for_extension(e).empty()) f += std::string("*.") + e + " ";
            put(filter[BV_TAPE], sizeof(filter[BV_TAPE]), f);
            const std::string &name = t->get_loaded_name();
            if (name.empty()) {
                snprintf(tape_text, sizeof(tape_text), "empty");
                continue;
            }
            put(in_name[BV_TAPE], sizeof(in_name[BV_TAPE]), base_name(name));
            machine_in[BV_TAPE] = in_name[BV_TAPE];
            const int total = t->get_total(), pos = t->get_position();
            if (total > 0) snprintf(tape_text, sizeof(tape_text), "at %d%%: %s", (int)((int64_t)pos * 100 / total), in_name[BV_TAPE]);
            else put(tape_text, sizeof(tape_text), in_name[BV_TAPE]);
        }
    }
    /* what goes straight into memory: only the formats that loader knows */
    std::string p;
    const std::string all = patterns(emu->get_system_data()->allowed_files);
    for (size_t at = 0; at < all.size();) {
        const size_t e = all.find(' ', at);
        std::string one = all.substr(at, e - at);
        for (char &c : one) c = (char)tolower((unsigned char)c);
        if (is_quickload(one.substr(1))) p += one + " ";
        at = e + 1;
    }
    put(programs, sizeof(programs), p);
}

file_kind_t machine_file_kind(const char *name)
{
    if (matches(programs, name)) return FK_PROGRAM;
    if (machine_place[BV_TAPE] && matches(filter[BV_TAPE], name)) return FK_TAPE;
    for (int d = 0; d < BV_TAPE; d++)
        if (machine_drive_takes(d, name)) return FK_DISK;
    return FK_OTHER;
}
bool machine_drive_takes(int d, const char *name) { return d < BV_TAPE && machine_place[d] && matches(filter[d], name); }

const char *machine_tape_text(void) { return tape_text; }
const char *machine_screen_text(void) { return screen_text; }
const char *machine_speed_text(void)
{
    static char buf[24];
    if (!ecat_speed_khz) return "measuring";
    snprintf(buf, sizeof(buf), "%lu.%02lu MHz", (unsigned long)(ecat_speed_khz / 1000), (unsigned long)(ecat_speed_khz % 1000 / 10));
    return buf;
}

/* the machine's own folder (its system type, as the desktop's library names
 * them), else the library */
const char *machine_software_dir(void)
{
    static char d[96];
    FILINFO fi;
    if (emu) {
        snprintf(d, sizeof(d), "/ecat/software/%s", emu->get_system_data()->system_type.c_str());
        if (f_stat(d, &fi) == FR_OK) return d;
    }
    return f_stat("/ecat/software", &fi) == FR_OK ? "/ecat/software" : "/";
}

/* ---- to it ---- */

/* the core's messages are "{Context|text} more": the text and the rest */
static const char *said(const emulator::Result &r)
{
    static char buf[96] FRANK_PSRAM_BSS;
    if (r) return nullptr;
    std::string m = r.message;
    const size_t bar = m.find('|'), close = m.find('}');
    if (bar != std::string::npos && close != std::string::npos && close > bar)
        m = m.substr(bar + 1, close - bar - 1) + m.substr(close + 1);
    put(buf, sizeof(buf), m.empty() ? "It did not work" : m);
    printf("menu: %s\n", buf);
    return buf;
}

const char *machine_load(const char *path, file_kind_t kind, int place)
{
    printf("menu: load %s, kind %d\n", path, (int)kind);
    if (!emu) return "No machine is running";
    if (kind == FK_PROGRAM) return said(HandleExternalFile(emu, path));
    if (kind == FK_TAPE && recorder) {
        emulator::Result r = recorder->send_command("load", path);
        if (r) r = recorder->send_command("play", "");
        return said(r);
    }
    if (kind == FK_DISK && place < BV_TAPE && machine_place[place]) return said(drive[place]->send_command("load", path));
    return "This machine cannot take it";
}
const char *machine_eject(int d) { return d < BV_TAPE && machine_place[d] ? said(drive[d]->send_command("eject", "")) : nullptr; }
const char *machine_tape(const char *command) { return recorder ? said(recorder->send_command(command, "")) : nullptr; }
void machine_reset(void) { if (emu) emu->reset(true); }
void machine_volume(int v) { ecat_audio_volume(v); }
