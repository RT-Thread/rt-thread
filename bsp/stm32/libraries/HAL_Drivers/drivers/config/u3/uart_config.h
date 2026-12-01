/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __UART_CONFIG_H__
#define __UART_CONFIG_H__

#ifdef BSP_USING_UART1
#ifndef UART1_CONFIG
#define UART1_CONFIG                 \
    {                                \
        .name = "uart1",             \
        .Instance = USART1,          \
        .irq_type = USART1_IRQn,     \
    }
#endif
#endif

#endif
