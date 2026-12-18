/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __UART_CONFIG_H__
#define __UART_CONFIG_H__

#ifdef BSP_USING_UART2
/* USART2 shares this vector with LPUART2. Only USART2 is enabled here. */
#ifndef USART2_IRQHandler
#define USART2_IRQHandler USART2_LPUART2_IRQHandler
#endif

#ifndef UART2_CONFIG
#define UART2_CONFIG                     \
    {                                    \
        .name = "uart2",                 \
        .Instance = USART2,              \
        .irq_type = USART2_LPUART2_IRQn, \
    }
#endif
#endif

#endif /* __UART_CONFIG_H__ */
