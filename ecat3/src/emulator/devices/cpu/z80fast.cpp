/*
 * frank-ecat: z80-core as eCat3's Z80 (see z80fast.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <cstring>

#include "z80.h"

#ifdef ECAT_Z80_CORE

enum { PAGES = 0x10000 >> Z80_PAGE_SHIFT, PAGE = 1 << Z80_PAGE_SHIFT };

//One set for the processor that runs: a page is put in at its first access
extern "C" {
uint8_t * ecat_z80_rpage[PAGES];
uint8_t * ecat_z80_wpage[PAGES];
}
static z80fast * s_run;             //whose pages they are
static uint64_t s_tag;              //and of which map

extern "C" {
uint8_t ecat_z80_read(uint16_t a) { return s_run->bus_read(a); }
void ecat_z80_write(uint16_t a, uint8_t v) { s_run->bus_write(a, v); }
uint8_t ecat_z80_in(uint16_t a) { return s_run->bus_in(a); }
void ecat_z80_out(uint16_t a, uint8_t v) { s_run->bus_out(a, v); }
void ecat_z80_iff(z80_t *) {}
}

static void drop_pages(uint64_t tag)
{
    memset(ecat_z80_rpage, 0, sizeof(ecat_z80_rpage));
    memset(ecat_z80_wpage, 0, sizeof(ecat_z80_wpage));
    s_tag = tag;
}

z80fast::z80fast(z80 * device):
    dev(device)
{
    memset(&m_z, 0, sizeof(m_z));
    memset(&m_ctx, 0, sizeof(m_ctx));
    s_run = nullptr;      //a new machine: its memory is elsewhere
}

//The other registers stay, as on the chip
void z80fast::reset()
{
    if (m_ctx_out) load_context();
    m_z.pc.w = 0;
    m_z.r = 0;
    m_z.im = 0;
    m_z.state = 0;
    m_nmi_pending = false;
}

unsigned int z80fast::run(unsigned int limit, bool batched)
{
    MemoryMapper * const mm = dev->mm;
    if (m_ctx_out) load_context();
    const uint64_t tag = mm->current_tag();
    if (s_run != this || s_tag != tag) {
        s_run = this;
        drop_pages(tag);
    }
    m_budget = limit > 0x10000000u ? 0x10000000 : (limit == 0 ? 1 : (int)limit);
    m_z.irq = int_line();
    if (m_nmi_pending) {
        //By itself: the INT line is looked at again after it
        m_nmi_pending = false;
        m_z.irq = Z80_IRQ_NMI;
        m_budget = 1;
    }
    m_taken = 0;
    m_given = 0;
    m_batched = batched;
    m_running = true;
    const int left = z80_core_run(&m_z, m_budget);
    m_running = false;
    if (m_z.irq & Z80_IRQ_NMI) m_nmi_pending = true;    //the instruction after EI
    const unsigned int spent = (unsigned int)(m_budget - m_taken - left);
    if (batched && spent > m_given) dev->im->dm->add_pending(dev->m_domain, spent - m_given);
    return spent;
}

//Before a device sees the access: the clocks up to the instruction's start
inline void z80fast::begin()
{
    if (!m_batched) return;
    const unsigned int now = (unsigned int)(m_budget - m_taken - m_z.left - m_z.hold);
    if (now > m_given) {
        dev->im->dm->add_pending(dev->m_domain, now - m_given);
        m_given = now;
    }
}

//After it: the map may be another, and the batch may have to end here
inline void z80fast::end()
{
    const uint64_t tag = dev->mm->current_tag();
    if (tag != s_tag) drop_pages(tag);
    if ((m_batched && dev->im->dm->m_batch_cut) || m_nmi_pending || dev->m_hold_cycles != 0) {
        m_taken += m_z.left + m_z.hold;
        m_z.left = m_z.hold = 0;
    }
}

uint8_t z80fast::bus_read(uint16_t a)
{
    MapperPage * e = dev->mm->direct_page(a);
    if (e != nullptr && e->direct_r != nullptr) {
        const unsigned int first = (a & ~(PAGE - 1u)) + e->offset;
        if (first < e->direct_r_size && first + PAGE <= e->direct_r_size) {
            ecat_z80_rpage[a >> Z80_PAGE_SHIFT] = e->direct_r + first;
            return e->direct_r[first + (a & (PAGE - 1))];
        }
    }
    begin();
    const uint8_t v = (uint8_t)dev->read_mem(a);
    end();
    return v;
}

void z80fast::bus_write(uint16_t a, uint8_t v)
{
    MapperPage * e = dev->mm->direct_page(a);
    if (e != nullptr && e->direct_w != nullptr) {
        const unsigned int first = (a & ~(PAGE - 1u)) + e->offset_w;
        if (first < e->direct_w_size && first + PAGE <= e->direct_w_size) {
            ecat_z80_wpage[a >> Z80_PAGE_SHIFT] = e->direct_w + first;
            e->direct_w[first + (a & (PAGE - 1))] = v;
            return;
        }
    }
    begin();
    dev->write_mem(a, v);
    end();
}

uint8_t z80fast::bus_in(uint16_t a)
{
    begin();
    const uint8_t v = (uint8_t)dev->read_port(a);
    end();
    return v;
}

void z80fast::bus_out(uint16_t a, uint8_t v)
{
    begin();
    dev->write_port(a, v);
    end();
}

z80context * z80fast::get_context()
{
    if (m_ctx_out) return &m_ctx;
    auto &r = m_ctx.registers;
    r.reg_pairs.BC = m_z.bc.w;
    r.reg_pairs.DE = m_z.de.w;
    r.reg_pairs.HL = m_z.hl.w;
    r.reg_pairs.AF = m_z.af.w;
    r.reg_pairs.IX = m_z.ix.w;
    r.reg_pairs.IY = m_z.iy.w;
    r.regs.I = m_z.i;
    r.regs.R = m_z.r;
    r.regs.SP = m_z.sp.w;
    r.regs.PC = m_z.pc.w;
    r.regs.AF_ = m_z.af_alt.w;
    r.regs.BC_ = m_z.bc_alt.w;
    r.regs.DE_ = m_z.de_alt.w;
    r.regs.HL_ = m_z.hl_alt.w;
    m_ctx.IFF1 = (m_z.state & Z80_IFF1) ? 1 : 0;
    m_ctx.IFF2 = (m_z.state & Z80_IFF2) ? 1 : 0;
    m_ctx.IM = m_z.im;
    m_ctx.halted = (m_z.state & Z80_HALTED) != 0;
    m_ctx.NMI = m_nmi;
    m_ctx.INT = m_int;
    m_ctx.memptr = m_z.wz.w;
    //Inside a run they are those of its start, and cannot be changed
    m_ctx_out = !m_running;
    return &m_ctx;
}

void z80fast::load_context()
{
    const auto &r = m_ctx.registers;
    m_z.bc.w = r.reg_pairs.BC;
    m_z.de.w = r.reg_pairs.DE;
    m_z.hl.w = r.reg_pairs.HL;
    m_z.af.w = r.reg_pairs.AF;
    m_z.ix.w = r.reg_pairs.IX;
    m_z.iy.w = r.reg_pairs.IY;
    m_z.i = r.regs.I;
    m_z.r = r.regs.R;
    m_z.sp.w = r.regs.SP;
    m_z.pc.w = r.regs.PC;
    m_z.af_alt.w = r.regs.AF_;
    m_z.bc_alt.w = r.regs.BC_;
    m_z.de_alt.w = r.regs.DE_;
    m_z.hl_alt.w = r.regs.HL_;
    m_z.state = (m_z.state & Z80_SHIELD) | (m_ctx.IFF1 ? Z80_IFF1 : 0) | (m_ctx.IFF2 ? Z80_IFF2 : 0)
              | (m_ctx.halted ? Z80_HALTED : 0);
    m_z.im = (uint8_t)m_ctx.IM;
    m_z.wz.w = m_ctx.memptr;
    m_nmi = m_ctx.NMI;
    m_int = m_ctx.INT;
    m_ctx_out = false;
}

void z80fast::set_pending(bool process, bool nmi)
{
    m_z.state = process ? (m_z.state & ~Z80_SHIELD) : (m_z.state | Z80_SHIELD);
    m_nmi_pending = nmi;
}

//The falling edge is kept until it is served, however short the pulse was
void z80fast::set_nmi(unsigned int nmi_val)
{
    if (m_nmi != 0 && nmi_val == 0) m_nmi_pending = true;
    m_nmi = nmi_val;
    if (m_ctx_out) m_ctx.NMI = nmi_val;
}

void z80fast::set_int(unsigned int int_val)
{
    m_int = int_val;
    if (m_ctx_out) m_ctx.INT = int_val;
    if (!(m_z.irq & Z80_IRQ_NMI)) m_z.irq = int_line();     //the core looks before each instruction
}

#endif
