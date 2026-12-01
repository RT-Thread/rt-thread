/*
 * SPDX-License-Identifier: Apache-2.0
 */
#include "board.h"
#include <rthw.h>
#include <stm32_hal.h>

#if defined(BSP_USING_UART2) && defined(RT_USING_SERIAL_V2)
#include "drv_usart_v2.h"
#endif

void SysTick_Handler(void)
{
    rt_interrupt_enter();
    rt_tick_increase();
    rt_interrupt_leave();
}

uint32_t HAL_GetTick(void)
{
    return rt_tick_get_millisecond();
}

void rt_hw_board_init(void)
{
    /* Static RT-Thread process stacks can be below the exception stack. */
    __set_PSPLIM(0U);
    /* Keep the reset clock: HSI / 3 (48 MHz) for the CPU and APB1. */
    SystemCoreClockUpdate();
    SysTick_Config(SystemCoreClock / RT_TICK_PER_SECOND);

#ifdef RT_USING_HEAP
    extern char __heap_start__, __heap_end__;
    rt_system_heap_init(&__heap_start__, &__heap_end__);
#endif
#if defined(BSP_USING_UART2) && defined(RT_USING_SERIAL_V2)
    rt_hw_usart_init();
#endif
#if defined(RT_USING_DEVICE) && defined(RT_USING_CONSOLE)
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif
#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
}
