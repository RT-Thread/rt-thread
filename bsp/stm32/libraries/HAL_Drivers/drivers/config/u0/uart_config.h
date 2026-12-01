/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __UART_CONFIG_H__
#define __UART_CONFIG_H__

#ifdef BSP_USING_UART2
#define USART2_IRQHandler USART2_LPUART2_IRQHandler
#define UART2_CONFIG                           \
    {                                          \
        .name = "uart2",                       \
        .Instance = USART2,                    \
        .irq_type = USART2_LPUART2_IRQn,       \
    }
#endif

#endif /* __UART_CONFIG_H__ */
