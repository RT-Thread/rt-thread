/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * RT_USING_CLOCK_TIME pulls in components/drivers/clock_time/arch/risc-v/
 * cputimer.c, which expects the unified RISC-V port's riscv_timer_* API.
 * This BSP still uses the legacy port (RT_USING_RISCV_NEW_COMMON is unset),
 * so the handful of helpers cputimer.c calls are provided here on top of the
 * ESP systimer-backed esp_timer_get_time().
 */
#include <rtthread.h>

#ifndef RT_USING_RISCV_NEW_COMMON

#include <riscv_timer.h>
#include "esp_timer.h"
#include "esp_rom_sys.h"

#define RT_RISCV_TIMER_FREQ 1000000UL /* esp_timer_get_time() is in us */

void riscv_timer_set_frequency(rt_uint32_t freq)
{
    RT_UNUSED(freq);
}

rt_uint32_t riscv_timer_get_frequency(void)
{
    return RT_RISCV_TIMER_FREQ;
}

rt_uint64_t riscv_timer_rdtime(void)
{
    return (rt_uint64_t)esp_timer_get_time();
}

void riscv_timer_set_compare(rt_uint64_t value)
{
    RT_UNUSED(value);
}

void riscv_timer_isr(void)
{
}

void riscv_timer_init(void)
{
}

void riscv_timer_probe(void *clint_timer_cmp, void *clint_timer_val)
{
    RT_UNUSED(clint_timer_cmp);
    RT_UNUSED(clint_timer_val);
}

void riscv_timer_us_delay(rt_uint32_t us)
{
    esp_rom_delay_us(us);
}

#endif /* RT_USING_RISCV_NEW_COMMON */
