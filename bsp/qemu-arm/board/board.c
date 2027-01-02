/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>
#include "board.h"
#include "drv_uart.h"

#if defined(ARCH_ARM_CORTEX_R52)
/*
 * Cortex-R52 (MPS3-AN536)
 */
#include "interrupt.h"

#if defined(RT_USING_HEAP)
#include "gicv3.h"
#endif

static rt_uint64_t g_timer_interval;

static rt_uint32_t gt_read_cntfrq(void)
{
    rt_uint32_t v = 0;
    __asm volatile("mrc p15, 0, %0, c14, c0, 0" : "=r"(v));
    return v;
}

static rt_uint64_t gt_read_cntpct(void)
{
    rt_uint32_t lo, hi;
    __asm volatile("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
    return ((rt_uint64_t)hi << 32) | lo;
}

static void gt_write_cval(rt_uint64_t v)
{
    __asm volatile("mcrr p15, 2, %0, %1, c14"
                   :
                   : "r"((rt_uint32_t)v), "r"((rt_uint32_t)(v >> 32)));
}

static void gt_write_ctl(rt_uint32_t v)
{
    __asm volatile("mcr p15, 0, %0, c14, c2, 1" : : "r"(v));
}

void SysTick_Handler(void)
{
    rt_interrupt_enter();
    gt_write_cval(gt_read_cntpct() + g_timer_interval);
    rt_tick_increase();
    rt_interrupt_leave();
}

static void rt_hw_systick_init(void)
{
    rt_uint32_t frq;
    rt_uint64_t now;

    frq = gt_read_cntfrq();
    if (frq == 0)
    {
        frq = QEMU_ARM_SYSCLK_HZ;
    }

    g_timer_interval = frq / RT_TICK_PER_SECOND;
    now = gt_read_cntpct();
    gt_write_cval(now + g_timer_interval);
    gt_write_ctl(1); /* ENABLE=1, IMASK=0 */
}

void rt_hw_board_init(void)
{
    /* Initialize the ARM GICv3 and the interrupt dispatch table.
     * The EL1 vector table (qemu_arm_vectors) is installed by the
     * startup code, so rt_hw_vector_init() is not used here.
     */
    arm_gic_redist_address_set(0, GICV3_REDIST_BASE, rt_hw_cpu_id());
    rt_hw_interrupt_init();

#ifdef RT_USING_HEAP
    rt_system_heap_init(HEAP_BEGIN, HEAP_END);
#endif

#ifdef BSP_USING_UART0
    rt_hw_uart_init();
    rt_hw_interrupt_install(QEMU_ARM_UART0_RX_IRQn,
                            (rt_isr_handler_t)uart0_rx_isr, RT_NULL, "uart0");
    rt_hw_interrupt_umask(QEMU_ARM_UART0_RX_IRQn);
    if (QEMU_ARM_UART0_RX_IRQn_ALT != QEMU_ARM_UART0_RX_IRQn)
    {
        rt_hw_interrupt_install(QEMU_ARM_UART0_RX_IRQn_ALT,
                                (rt_isr_handler_t)uart0_rx_isr, RT_NULL, "uart0_alt");
        rt_hw_interrupt_umask(QEMU_ARM_UART0_RX_IRQn_ALT);
    }
#endif

    rt_hw_interrupt_install(QEMU_ARM_TIMER_IRQ,
                            (rt_isr_handler_t)SysTick_Handler, RT_NULL, "gtimer");
    rt_hw_interrupt_umask(QEMU_ARM_TIMER_IRQ);

    rt_hw_systick_init();

#if defined(RT_USING_CONSOLE) && defined(RT_USING_DEVICE)
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif

#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
}

#else /* Cortex-M family: M3 / M4 / M7 / M33 / M55 / M85 */
#define SYSTICK_CSR (*(volatile rt_uint32_t *)0xE000E010UL)
#define SYSTICK_RVR (*(volatile rt_uint32_t *)0xE000E014UL)
#define SYSTICK_CVR (*(volatile rt_uint32_t *)0xE000E018UL)

#define SYSTICK_CSR_ENABLE    (1UL << 0)
#define SYSTICK_CSR_TICKINT   (1UL << 1)
#define SYSTICK_CSR_CLKSOURCE (1UL << 2)

static void rt_hw_systick_init(void)
{
    SYSTICK_CSR = 0;
    SYSTICK_RVR = (QEMU_ARM_SYSCLK_HZ / RT_TICK_PER_SECOND) - 1UL;
    SYSTICK_CVR = 0;
    SYSTICK_CSR = SYSTICK_CSR_CLKSOURCE | SYSTICK_CSR_TICKINT | SYSTICK_CSR_ENABLE;
}

void SysTick_Handler(void)
{
    rt_interrupt_enter();
    rt_tick_increase();
    rt_interrupt_leave();
}

void rt_hw_board_init(void)
{
#ifdef RT_USING_HEAP
    rt_system_heap_init(HEAP_BEGIN, HEAP_END);
#endif

    rt_hw_systick_init();

#ifdef BSP_USING_UART0
    rt_hw_uart_init();
#endif

#if defined(RT_USING_CONSOLE) && defined(RT_USING_DEVICE)
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif

#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
}

#endif /* ARCH_ARM_CORTEX_R52 */
