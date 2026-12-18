/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>

#include "clint.h"
#include "plic.h"
#include "rt_hw_stack_frame.h"

#define MCAUSE_INT  (1UL << 31)
#define IRQ_M_SOFT  3
#define IRQ_M_TIMER 7
#define IRQ_M_EXT   11

extern int rt_hw_tick_isr(void);

void handle_trap(rt_ubase_t mcause, rt_ubase_t mepc, rt_ubase_t *sp)
{
    if ((mcause & MCAUSE_INT) == 0)
    {
        const rt_hw_stack_frame_t *frame = (const rt_hw_stack_frame_t *)sp;
        rt_ubase_t mtval;

        __asm__ volatile("csrr %0, mtval" : "=r"(mtval));
        rt_hw_local_irq_disable();

        rt_kprintf("\nUnhandled exception:\n");
        rt_kprintf("mcause: 0x%08x mepc: 0x%08x mtval: 0x%08x\n", mcause, mepc, mtval);
        rt_kprintf("mstatus: 0x%08x ra: 0x%08x sp: 0x%08x\n",
                   frame->mstatus, frame->ra, (rt_ubase_t)(frame + 1));
        rt_kprintf("tp: 0x%08x t0: 0x%08x t1: 0x%08x t2: 0x%08x\n",
                   frame->tp, frame->t0, frame->t1, frame->t2);
        rt_kprintf("s0: 0x%08x s1: 0x%08x s2: 0x%08x s3: 0x%08x\n",
                   frame->s0_fp, frame->s1, frame->s2, frame->s3);
        rt_kprintf("s4: 0x%08x s5: 0x%08x s6: 0x%08x s7: 0x%08x\n",
                   frame->s4, frame->s5, frame->s6, frame->s7);
        rt_kprintf("s8: 0x%08x s9: 0x%08x s10: 0x%08x s11: 0x%08x\n",
                   frame->s8, frame->s9, frame->s10, frame->s11);
        rt_kprintf("a0: 0x%08x a1: 0x%08x a2: 0x%08x a3: 0x%08x\n",
                   frame->a0, frame->a1, frame->a2, frame->a3);
        rt_kprintf("a4: 0x%08x a5: 0x%08x a6: 0x%08x a7: 0x%08x\n",
                   frame->a4, frame->a5, frame->a6, frame->a7);
        rt_kprintf("t3: 0x%08x t4: 0x%08x t5: 0x%08x t6: 0x%08x\n",
                   frame->t3, frame->t4, frame->t5, frame->t6);

        while (1)
        {
            __asm__ volatile("nop");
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
