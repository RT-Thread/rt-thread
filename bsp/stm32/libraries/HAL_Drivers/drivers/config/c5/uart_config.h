/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __UART_CONFIG_H__
#define __UART_CONFIG_H__

#include <stm32_hal.h>

#ifdef BSP_USING_UART2
#ifndef UART2_CONFIG
#define UART2_CONFIG                          \
    {                                         \
        .name = "uart2",                      \
        .Instance = HAL_UART2,                \
        .irq_type = USART2_IRQn,              \
        .msp_init = stm32_uart2_msp_init,     \
        .msp_deinit = stm32_uart2_msp_deinit, \
    }
#endif
#endif

#endif /* __UART_CONFIG_H__ */
