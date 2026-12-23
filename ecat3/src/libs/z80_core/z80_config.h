/*
 * frank-ecat: z80-core's options (Z80_CONFIG_H; the assembler reads it too)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef ECAT_Z80_CONFIG_H
#define ECAT_Z80_CONFIG_H

/* The mapper's 512-byte pages (MemoryMapper::MM_PAGE_SHIFT). Those that are not
 * plain RAM or ROM take a call. */
#define Z80_PAGE_SHIFT  9
#define Z80_PAGE_HOLES  1
#define Z80_PAGE_TABLE  ecat_z80_rpage
#define Z80_READ_TABLE  ecat_z80_rpage
#define Z80_WRITE_TABLE ecat_z80_wpage
#define Z80_LIVE        1
#define Z80_READ        ecat_z80_read
#define Z80_FETCH       ecat_z80_read
#define Z80_OPERAND     ecat_z80_read
#define Z80_WRITE       ecat_z80_write
#define Z80_IN          ecat_z80_in
#define Z80_OUT         ecat_z80_out
#define Z80_IFF         ecat_z80_iff
/* tools/hot_sections.py moves it to SRAM where platform/hot_functions.txt asks */
#define Z80_ASM_SECTION .text.z80_core_run

#endif
