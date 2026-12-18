/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version
 */

#ifndef __T113_H__
#define __T113_H__

#include <rtthread.h>

#define __REG32(x) (*((volatile unsigned int *)(x)))

#define T113_DRAM_BASE 0x40000000UL
#define T113_DRAM_SIZE (128UL * 1024 * 1024)

#define T113_GIC_DIST_BASE 0x03021000UL
#define T113_GIC_CPU_BASE  0x03022000UL

#define T113_UART0_BASE 0x02500000UL
#define T113_UART3_BASE 0x02500C00UL

/* GIC interrupt ids: SPI n -> 32 + n, PPI n -> 16 + n */
#define T113_SPI(n)    (32 + (n))
#define T113_IRQ_UART0 T113_SPI(2)
#define T113_IRQ_UART3 T113_SPI(5)

#define T113_IRQ_PHY_TIMER_SEC 29
#define T113_IRQ_PHY_TIMER_NS  30

#define MAX_HANDLERS 256

#define GIC_IRQ_START 0

#define ARM_GIC_MAX_NR  1
#define ARM_GIC_NR_IRQS MAX_HANDLERS

rt_inline rt_uint32_t platform_get_gic_dist_base(void)
{
    return T113_GIC_DIST_BASE;
}

rt_inline rt_uint32_t platform_get_gic_cpu_base(void)
{
    return T113_GIC_CPU_BASE;
}

#endif /* __T113_H__ */
