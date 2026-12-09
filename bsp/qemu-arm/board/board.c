/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>
#include "board.h"
#include "drv_uart.h"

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
