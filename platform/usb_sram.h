/*
 * frank-ecat — for TinyUSB's usbh.c and tusb_fifo.c and the Pico SDK's time.c
 * (included ahead of them, CMakeLists.txt): what the host task runs with the interrupts off is in SRAM
 * where core 0 scans the picture out too (usb_quiet.c)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifdef ECAT_FAMILY_dvk
#ifdef ECAT_FOR_TIME_C
#include "pico/time.h"
alarm_id_t alarm_pool_add_alarm_at(alarm_pool_t *pool, absolute_time_t time, alarm_callback_t callback, void *user_data,
                                   bool fire_if_past) __attribute__((section(".time_critical.alarm_add")));
alarm_id_t alarm_pool_add_alarm_at_force_in_context(alarm_pool_t *pool, absolute_time_t time, alarm_callback_t callback,
                                                    void *user_data)
    __attribute__((section(".time_critical.alarm_add_force")));
#else
#include "tusb.h"
void tuh_task_ext(uint32_t timeout_ms, bool in_isr) __attribute__((section(".time_critical.tuh_task_ext")));
uint16_t tu_fifo_read_n_access_mode(tu_fifo_t *f, void *buffer, uint16_t n, const tu_hwfifo_access_t *access_mode)
    __attribute__((section(".time_critical.tu_fifo_read")));
#endif
#endif
