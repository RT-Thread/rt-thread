/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version, ARM generic timer tick
 */

#include <rthw.h>
#include <rtthread.h>

#include "board.h"

#define T113_TIMER_FREQ_DEFAULT 24000000U

static rt_uint32_t g_timer_freq;
#define TICK_PERIOD (g_timer_freq / RT_TICK_PER_SECOND)

static inline void timer_isb(void)
{
    __asm__ __volatile__("isb" : : : "memory");
}

static inline rt_uint32_t read_cntfrq(void)
{
    rt_uint32_t val;
    __asm__ __volatile__("mrc p15, 0, %0, c14, c0, 0" : "=r"(val));
    return val;
}

static inline void write_cntp_ctl(rt_uint32_t val)
{
    __asm__ __volatile__("mcr p15, 0, %0, c14, c2, 1" : : "r"(val));
    timer_isb();
}

static inline void write_cntp_tval(rt_uint32_t val)
{
    __asm__ __volatile__("mcr p15, 0, %0, c14, c2, 0" : : "r"(val));
    timer_isb();
}

static void rt_hw_timer_isr(int vector, void *param)
{
    write_cntp_ctl(0);
    write_cntp_tval(TICK_PERIOD);
    write_cntp_ctl(1);

    rt_tick_increase();
}

int rt_hw_timer_init(void)
{
    g_timer_freq = read_cntfrq();
    if (g_timer_freq == 0)
    {
        g_timer_freq = T113_TIMER_FREQ_DEFAULT;
    }

    write_cntp_ctl(0);
    write_cntp_tval(TICK_PERIOD);
    write_cntp_ctl(1);

    /* secure or non-secure PPI, depending on the boot loader; only one fires */
    rt_hw_interrupt_install(T113_IRQ_PHY_TIMER_SEC, rt_hw_timer_isr, RT_NULL, "tick_s");
    rt_hw_interrupt_umask(T113_IRQ_PHY_TIMER_SEC);
    rt_hw_interrupt_install(T113_IRQ_PHY_TIMER_NS, rt_hw_timer_isr, RT_NULL, "tick_ns");
    rt_hw_interrupt_umask(T113_IRQ_PHY_TIMER_NS);

    return 0;
}
INIT_BOARD_EXPORT(rt_hw_timer_init);
