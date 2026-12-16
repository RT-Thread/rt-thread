/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <rt_hw_stack_frame.h>
#include "esp_attr.h"
#include "riscv/encoding.h"

extern volatile rt_ubase_t rt_interrupt_from_thread;
extern volatile rt_ubase_t rt_interrupt_to_thread;

void IRAM_ATTR rt_trigger_software_interrupt(void)
{
    struct rt_hw_stack_frame *frame;

    /* A nested request can reselect the interrupted thread. Its sp is saved on ISR exit. */
    if (rt_interrupt_to_thread == rt_interrupt_from_thread)
    {
        return;
    }

    /* The IDF vector restores both fields. Legacy cooperative frames save only MPIE. */
    frame = *(void **)rt_interrupt_to_thread;
    frame->mstatus |= MSTATUS_MPP;
    __asm__ volatile("mv %0, gp" : "=r"(frame->gp));
}
