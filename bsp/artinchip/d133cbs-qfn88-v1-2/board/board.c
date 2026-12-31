/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtdevice.h>
#include "board.h"

extern char __heap_start[], __heap_end[];

void rt_hw_board_init(void)
{
#ifdef RT_USING_HEAP
    rt_system_heap_init(__heap_start, __heap_end);
#endif

    aic_e907_init();

#ifdef BSP_USING_UART0
    aic_uart_clock_init();
    aic_pinmux_uart();
    rt_hw_serial_init();
#endif

#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif

#if defined(RT_USING_CONSOLE) && defined(BSP_USING_UART0)
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif
}
