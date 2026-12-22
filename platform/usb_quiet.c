/*
 * frank-ecat — TinyUSB's host task only when it has something to do
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * tuh_task() looks into its event queues with the interrupts off, from flash:
 * a cache miss or two there, a thousand times a second, held the scan-out's
 * line interrupt up on a core that has both (the ИЕ15's machines), and now and
 * then the monitor lost the picture. tuh_task_event_ready() looks without; the
 * task itself still runs every 50 ms for its enumeration watchdog.
 */
#include <stdbool.h>
#include <stdint.h>

#include "hardware/timer.h"

bool tuh_task_event_ready(void);
void __real_tuh_task_ext(uint32_t timeout_ms, bool in_isr);
void __wrap_tuh_task_ext(uint32_t timeout_ms, bool in_isr)
{
    static uint32_t last;
    const uint32_t now = timer_hw->timerawl;
    if (!tuh_task_event_ready() && now - last < 50000) return;
    last = now;
    __real_tuh_task_ext(timeout_ms, in_isr);
}
