/*
 * frank-ecat: z80-core as eCat3's Z80, with ECAT_EMBEDDED
 *
 * It runs a batch of instructions a call (Emulator::timer_proc()). An access to
 * anything but plain memory comes out of the core: the devices are owed the
 * clocks up to the instruction's start then, as when each instruction was a call.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#if defined(ECAT_EMBEDDED) && !defined(ECAT_Z80_OLD) && !defined(EXTERNAL_Z80)
#define ECAT_Z80_CORE

#include "emulator/devices/cpu/z80_context.h"
#define Z80_CONFIG_H "libs/z80_core/z80_config.h"
struct z80_core_state;
#define z80 z80_core_state          /* eCat3 has a class of that name */
#include "libs/z80_core/z80_core.h"
#undef z80

class z80;

class z80fast
{
private:
    z80 * dev;
    z80_t m_z;
    z80context m_ctx;               //the registers for the debugger and the snapshots
    bool m_ctx_out = false;         //m_ctx has them, and may have been changed
    unsigned int m_nmi = 1, m_int = 1;
    bool m_nmi_pending = false;

    bool m_running = false, m_batched = false;
    int m_budget = 0;
    int m_taken = 0;                //what stop() took off the run
    unsigned int m_given = 0;       //clocks of the run the devices already have

    void begin();
    void end();
    void load_context();
    uint16_t int_line() const { return m_int == 0 ? Z80_IRQ(0xFF) : Z80_IRQ_NONE; }

public:
    explicit z80fast(z80 * device);
    void reset();
    //At least limit cycles, or to the end of the instruction that ends a batch.
    //batched: the cycles are added to what the devices are owed here
    unsigned int run(unsigned int limit, bool batched);
    unsigned int execute() { return run(1, false); }

    z80context * get_context();
    bool halted() const { return m_ctx_out ? m_ctx.halted : (m_z.state & Z80_HALTED) != 0; }
    void get_pending(bool &process, bool &nmi) const { process = !(m_z.state & Z80_SHIELD); nmi = m_nmi_pending; }
    void set_pending(bool process, bool nmi);
    void set_nmi(unsigned int nmi_val);
    void set_int(unsigned int int_val);

    uint8_t bus_read(uint16_t a);
    void bus_write(uint16_t a, uint8_t v);
    uint8_t bus_in(uint16_t a);
    void bus_out(uint16_t a, uint8_t v);
};

#endif
