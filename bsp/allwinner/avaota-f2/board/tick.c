/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>

#include "clint.h"

#define MIE_MTIE (1U << 7)

#define CYCLES_PER_TICK (V861_CLINT_TIMEBASE_HZ / RT_TICK_PER_SECOND)
static const uint64_t tick_cycles = CYCLES_PER_TICK ? CYCLES_PER_TICK : 1;

static unsigned long csr_read_mie(void)
{
    unsigned long v;
    __asm__ volatile("csrr %0, mie" : "=r"(v));
    return v;
}

static void csr_write_mie(unsigned long v)
{
    __asm__ volatile("csrw mie, %0" ::"r"(v));
}

int rt_hw_tick_isr(void)
{
    int hart = rt_hw_cpu_id();

    v861_clint_set_mtimecmp((unsigned int)hart, v861_clint_mtime() + tick_cycles);
    rt_tick_increase();
    return 0;
}

int rt_hw_tick_init(void)
{
    int hart = rt_hw_cpu_id();

    csr_write_mie(csr_read_mie() & ~MIE_MTIE);
    v861_clint_set_mtimecmp((unsigned int)hart, v861_clint_mtime() + tick_cycles);
    csr_write_mie(csr_read_mie() | MIE_MTIE);
    return 0;
}
