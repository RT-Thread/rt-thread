/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>

#include "clint.h"
#include "plic.h"

#define MCAUSE_INT  (1UL << 31)
#define IRQ_M_SOFT  3
#define IRQ_M_TIMER 7
#define IRQ_M_EXT   11

extern int rt_hw_tick_isr(void);

void handle_trap(rt_ubase_t mcause, rt_ubase_t mepc, rt_ubase_t *sp)
{
    RT_UNUSED(sp);

    if ((mcause & MCAUSE_INT) == 0)
    {
        rt_ubase_t mtval;

        __asm__ volatile("csrr %0, mtval" : "=r"(mtval));
        __asm__ volatile("csrci mstatus, 0x8" ::: "memory");
        rt_kprintf("sync exception mcause=0x%x mepc=0x%x mtval=0x%x\n",
                   (unsigned int)mcause, (unsigned int)mepc, (unsigned int)mtval);
        while (1)
        {
            __asm__ volatile("wfi");
        }
    }

    switch (mcause & 0x7fffffffUL)
    {
    case IRQ_M_SOFT:
        v861_clint_ipi_clear((unsigned int)rt_hw_cpu_id());
#ifdef RT_USING_SMP
        rt_schedule();
#endif
        break;
    case IRQ_M_TIMER:
        rt_hw_tick_isr();
        break;
    case IRQ_M_EXT:
        v861_plic_handle_irq();
        break;
    default:
        break;
    }
}
