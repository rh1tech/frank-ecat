/*
 * frank-ecat — eCat3 on RP2350 (the FRANK boards)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The atomic operations of the eCat3 core (built with -fno-inline-atomics).
 * Its objects may be allocated in PSRAM, behind the XIP interface, where the
 * exclusive accesses (LDREX/STREX) that GCC inlines for std::atomic never
 * succeed: a fetch_add there spun forever (hw 2026-11-08, frame_complete()).
 * The emulator runs on core 0 alone, so an operation with the interrupts off
 * is atomic enough; loads and stores of a naturally aligned word are atomic
 * as they are.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "hardware/sync.h"

/* Both cores run the emulator (the second processor of a machine on core 1):
 * a read-modify-write is a hardware spinlock's, not merely a moment with the
 * interrupts off, which kept only the other code of the same core out */
#define ATOMIC_LOCK spin_lock_instance(PICO_SPINLOCK_ID_OS2)

/* In SRAM, and with the scan-out's interrupt (priority 0) let through: it has
 * some 5 us, and where core 0 scans out (the ИЕ15's machines) a lock waited for
 * or a cache miss with every interrupt off made it late, now and then for good
 * enough that the monitor lost the picture. It uses none of these. */
#define HOT __attribute__((noinline, section(".time_critical.ecat_atomic")))
static inline uint32_t lock(void)
{
    uint32_t old;
    const uint32_t mask = 0x20;
    __asm volatile("mrs %0, basepri\n msr basepri_max, %1\n isb" : "=&r"(old) : "r"(mask) : "memory");
    spin_lock_unsafe_blocking(ATOMIC_LOCK);
    return old;
}
static inline void unlock(uint32_t old)
{
    spin_unlock_unsafe(ATOMIC_LOCK);
    __asm volatile("msr basepri, %0" ::"r"(old) : "memory");
}

#define ATOMIC_OPS(N, T)                                                                     \
    T HOT __atomic_load_##N(const volatile void *p, int m) {                                     \
        (void)m;                                                                             \
        __dmb();                                                                             \
        T v = *(const volatile T *)p;                                                        \
        __dmb();                                                                             \
        return v;                                                                            \
    }                                                                                        \
    void HOT __atomic_store_##N(volatile void *p, T v, int m) {                                  \
        (void)m;                                                                             \
        __dmb();                                                                             \
        *(volatile T *)p = v;                                                                \
        __dmb();                                                                             \
    }                                                                                        \
    T HOT __atomic_exchange_##N(volatile void *p, T v, int m) {                                  \
        (void)m;                                                                             \
        uint32_t s = lock();                                          \
        T old = *(volatile T *)p;                                                            \
        *(volatile T *)p = v;                                                                \
        unlock(s);                                                               \
        return old;                                                                          \
    }                                                                                        \
    bool HOT __atomic_compare_exchange_##N(volatile void *p, void *expected, T desired, bool weak, \
                                       int ms, int mf) {                                     \
        (void)weak; (void)ms; (void)mf;                                                      \
        uint32_t s = lock();                                          \
        T cur = *(volatile T *)p;                                                            \
        bool ok = cur == *(T *)expected;                                                     \
        if (ok) *(volatile T *)p = desired;                                                  \
        else *(T *)expected = cur;                                                           \
        unlock(s);                                                               \
        return ok;                                                                           \
    }                                                                                        \
    ATOMIC_RMW(N, T, fetch_add, add_fetch, +)                                                \
    ATOMIC_RMW(N, T, fetch_sub, sub_fetch, -)                                                \
    ATOMIC_RMW(N, T, fetch_and, and_fetch, &)                                                \
    ATOMIC_RMW(N, T, fetch_or, or_fetch, |)                                                  \
    ATOMIC_RMW(N, T, fetch_xor, xor_fetch, ^)

#define ATOMIC_RMW(N, T, FETCH_OP, OP_FETCH, OP)                                             \
    T HOT __atomic_##FETCH_OP##_##N(volatile void *p, T v, int m) {                              \
        (void)m;                                                                             \
        uint32_t s = lock();                                          \
        T old = *(volatile T *)p;                                                            \
        *(volatile T *)p = (T)(old OP v);                                                    \
        unlock(s);                                                               \
        return old;                                                                          \
    }                                                                                        \
    T HOT __atomic_##OP_FETCH##_##N(volatile void *p, T v, int m) {                              \
        (void)m;                                                                             \
        uint32_t s = lock();                                          \
        T now = (T)(*(volatile T *)p OP v);                                                  \
        *(volatile T *)p = now;                                                              \
        unlock(s);                                                               \
        return now;                                                                          \
    }

ATOMIC_OPS(1, uint8_t)
ATOMIC_OPS(2, uint16_t)
ATOMIC_OPS(4, uint32_t)

/* 8 bytes: pico_atomic's, with every interrupt off, are wrapped (CMakeLists.txt);
 * the script engine asks its clock with these every slice */
uint64_t HOT __wrap___atomic_load_8(const volatile void *p, int m)
{
    (void)m;
    const uint32_t s = lock();
    const uint64_t v = *(const volatile uint64_t *)p;
    unlock(s);
    return v;
}
void HOT __wrap___atomic_store_8(volatile void *p, uint64_t v, int m)
{
    (void)m;
    const uint32_t s = lock();
    *(volatile uint64_t *)p = v;
    unlock(s);
}
