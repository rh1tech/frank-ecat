/*
 * frank-ecat — what is in a file (see fileinfo.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fileinfo.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "ff.h"
#include "ui_hal.h"

static fileinfo_t *S;
static FIL F UI_PSRAM_BSS;
static uint32_t size;
static uint8_t buf[1024] UI_PSRAM_BSS;

static bool read_at(uint32_t off, unsigned n) {
    UINT got = 0;
    return off + n <= size && f_lseek(&F, off) == FR_OK && f_read(&F, buf, n, &got) == FR_OK && got == n;
}
static unsigned le16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

/* the next row to write, or NULL: the screen is full */
static char *row(void) { return S->rows < FI_ROWS ? S->scr[S->rows++] : NULL; }

/* ---- DOS 3.3: the VTOC at track 17, sector 0, the catalog's chain from there ---- */

static bool dos33(unsigned spt, unsigned tracks) {
#define AT(t, s) (((uint32_t)(t) * spt + (s)) * 256)
    if (!read_at(AT(17, 0), 256)) return false;
    unsigned t = buf[1], s = buf[2];
    const unsigned vol = buf[6];
    if (buf[3] < 2 || buf[3] > 4 || t >= tracks || s >= spt || buf[0x35] != spt) return false;
    unsigned freed = 0, files = 0;
    for (unsigned i = 0x38; i < 256; i++) freed += (unsigned)__builtin_popcount(buf[i]);
    char *r = row();
    snprintf(r, FI_COLS + 1, "DISK VOLUME %u", vol);
    row();
    for (int guard = 0; t && guard < 64; guard++) {
        if (t >= tracks || s >= spt || !read_at(AT(t, s), 256)) break;
        for (int e = 0; e < 7; e++) {
            const uint8_t *p = buf + 0x0B + e * 35;
            if (!p[0] || p[0] == 0xFF) continue;
            files++;
            if (!(r = row())) continue;
            char type = 'B';
            static const char types[] = "TIABSRKL";   /* 00, 01, 02, 04, 08, 10, 20, 40 */
            if (!(p[2] & 0x7F)) type = 'T';
            for (int b = 0; b < 7; b++)
                if (p[2] >> b & 1) type = types[b + 1];
            snprintf(r, FI_COLS + 1, "%c%c %03u ", p[2] & 0x80 ? '*' : ' ', type, le16(p + 33) % 1000);
            int n = (int)strlen(r);
            for (int i = 0; i < 30 && n < FI_COLS; i++) {
                const uint8_t c = p[3 + i] & 0x7F;
                r[n++] = (char)(c < 0x20 ? ' ' : c);
            }
            r[n] = 0;
        }
        t = buf[1], s = buf[2];
    }
    snprintf(S->what, sizeof S->what, "DOS 3.3 disk, volume %u", vol);
    snprintf(S->detail, sizeof S->detail, "%u files, %u KB free", files, freed / 4);
    return true;
#undef AT
}

/* ---- RT-11: the home block's name, the directory from block 6 ---- */

static void rad50(unsigned w, char *o) {
    static const char set[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ$.%0123456789";
    o[0] = set[w / 1600 % 40], o[1] = set[w / 40 % 40], o[2] = set[w % 40];
}

static bool rt11(void) {
    if (!read_at(512, 512) || memcmp(buf + 0760, "DECRT11", 7)) return false;
    unsigned seg = 1, files = 0, freed = 0;
    char cell[24], *r = NULL;
    int col = 0;
    for (int guard = 0; seg && seg < 32 && guard < 32; guard++) {
        if (!read_at((6 + (seg - 1) * 2) * 512, 1024)) break;
        const unsigned next = le16(buf + 2), extra = le16(buf + 6);
        for (unsigned o = 10; o + 14 <= 1024; o += 14 + extra) {
            const uint8_t *p = buf + o;
            const unsigned st = le16(p), len = le16(p + 8);
            if (st & 04000) break;
            if (st & 01000) freed += len;
            if (!(st & 02000)) continue;
            files++;
            char n[11];
            rad50(le16(p + 2), n), rad50(le16(p + 4), n + 3), rad50(le16(p + 6), n + 7);
            n[6] = '.', n[10] = 0;
            if (col % 2 == 0) r = row();
            if (!r) continue;
            snprintf(cell, sizeof cell, "%s %5u", n, len);
            snprintf(r + strlen(r), FI_COLS + 1 - strlen(r), col % 2 ? "      %s" : "%s", cell);
            col++;
        }
        seg = next;
    }
    snprintf(S->what, sizeof S->what, "RT-11 disk");
    snprintf(S->detail, sizeof S->detail, "%u files, %u of %lu blocks free", files, freed, (unsigned long)(size / 512));
    return true;
}

/* ---- FAT12: MS-DOS's, and the БК's ANDOS ---- */

static bool fat12(void) {
    if (!read_at(0, 512)) return false;
    const unsigned bps = le16(buf + 11), spc = buf[13], res = le16(buf + 14), nf = buf[16], ents = le16(buf + 17), spf = le16(buf + 22);
    if (bps != 512 || !spc || spc & (spc - 1) || !res || res > 32 || !nf || nf > 2 || !ents || ents > 512 || !spf || spf > 16) return false;
    unsigned files = 0;
    char *r = NULL;
    int col = 0;
    const uint32_t root = (res + nf * spf) * 512u;
    for (unsigned i = 0; i < ents; i++) {
        if (i % 16 == 0 && !read_at(root + i / 16 * 512, 512)) break;
        const uint8_t *p = buf + i % 16 * 32;
        if (!p[0]) break;
        if (p[0] == 0xE5 || p[11] & 0x08) continue;
        files++;
        if (col % 2 == 0) r = row();
        if (!r) continue;
        char n[13];
        for (int k = 0, o = 0; k < 11; k++) {
            if (k == 8) n[o++] = ' ';
            n[o++] = (char)(p[k] >= 0x20 && p[k] < 0x7F ? (p[k] >= 'a' && p[k] <= 'z' ? p[k] - 32 : p[k]) : '-');
            n[o] = 0;
        }
        const unsigned long len = le16(p + 28) | (unsigned long)le16(p + 30) << 16;
        char num[12];
        if (p[11] & 0x10) snprintf(num, sizeof num, " <DIR>");
        else snprintf(num, sizeof num, "%6lu", len % 1000000);
        snprintf(r + strlen(r), FI_COLS + 1 - strlen(r), col % 2 ? "     %s %s" : "%s %s", n, num);
        col++;
    }
    snprintf(S->what, sizeof S->what, "FAT disk");
    snprintf(S->detail, sizeof S->detail, "%u files, %lu KB", files, (unsigned long)(size >> 10));
    return true;
}

/* ---- the first bytes, as a monitor's dump: addresses from `at` ---- */

static void dump(uint32_t off, unsigned at) {
    for (int l = 0; l < FI_ROWS; l++) {
        const uint32_t o = off + (uint32_t)l * 8;
        if (o >= size) break;
        const unsigned n = size - o < 8 ? (unsigned)(size - o) : 8;
        if (!read_at(o, n)) break;
        char *r = row();
        if (!r) break;
        int c = snprintf(r, FI_COLS + 1, "%04X ", (at + (unsigned)l * 8) & 0xFFFF);
        for (unsigned i = 0; i < 8; i++)
            c += i < n ? snprintf(r + c, (size_t)(FI_COLS + 1 - c), " %02X", buf[i]) : snprintf(r + c, (size_t)(FI_COLS + 1 - c), "   ");
        c += snprintf(r + c, (size_t)(FI_COLS + 1 - c), "  ");
        for (unsigned i = 0; i < n && c < FI_COLS; i++) r[c++] = (char)(buf[i] >= 0x20 && buf[i] < 0x7F ? buf[i] : '.');
        r[c] = 0;
    }
}

static bool ext_is(const char *name, const char *list) {
    const char *e = strrchr(name, '.');
    if (!e) return false;
    const size_t l = strlen(e);
    for (const char *p = list; *p; p += strcspn(p, " "), p += *p == ' ')
        if (strcspn(p, " ") == l && !strncasecmp(p, e, l)) return true;
    return false;
}

static void program(const char *name) {
    uint32_t off = 0;
    unsigned at = 0;
    if (read_at(0, 24)) {
        if (ext_is(name, ".rk .rkr .rkm .rka .gam")) {   /* the start and the end, high byte first; a sync byte may stand before */
            const int s = buf[0] == 0xE6;
            const unsigned a = (unsigned)buf[s] << 8 | buf[s + 1], b = (unsigned)buf[s + 2] << 8 | buf[s + 3];
            if (b >= a) at = a, off = 4 + (unsigned)s, snprintf(S->detail, sizeof S->detail, "Loads at %04X-%04X, starts with G%X", a, b, a);
        } else if (ext_is(name, ".ord .bru")) {           /* the name, the address, the length */
            const unsigned a = le16(buf + 8), n = le16(buf + 10);
            at = a, off = 16;
            snprintf(S->detail, sizeof S->detail, "Loads at %04X, %u bytes", a, n);
        } else if (ext_is(name, ".bin") && le16(buf + 2) + 4u <= size && le16(buf + 2) + 260u > size) {   /* the БК's */
            at = le16(buf), off = 4;
            snprintf(S->detail, sizeof S->detail, "Loads at %06o, %u bytes", le16(buf), le16(buf + 2));
        }
    }
    dump(off, at);
}

void fileinfo_read(const char *path, const char *name, file_kind_t kind, fileinfo_t *out) {
    S = out;
    memset(S, 0, sizeof *S);
    static const char *const names[] = {"", "Program", "Tape", "Disk"};
    snprintf(S->what, sizeof S->what, "%s", names[kind]);
    if (f_open(&F, path, FA_READ) != FR_OK) {
        snprintf(S->detail, sizeof S->detail, "It cannot be read");
        return;
    }
    size = (uint32_t)f_size(&F);
    bool known = false;
    if (kind == FK_DISK) {
        known = (size == 143360 && dos33(16, 35)) || (size == 860160 && dos33(21, 160)) || rt11() || fat12();
        if (!known) {
            memset(S->scr, 0, sizeof S->scr);
            S->rows = 0;
        }
    }
    if (!known) {
        if (kind == FK_DISK) dump(0, 0);
        else program(name);
    }
    if (!S->detail[0]) snprintf(S->detail, sizeof S->detail, "%lu bytes", (unsigned long)size);
    f_close(&F);
}
