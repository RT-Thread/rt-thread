/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __UART_CONFIG_H__
#define __UART_CONFIG_H__

#ifdef BSP_RS485_DE_ENABLE
#define STM32_UART_CFG_RS485(uart)          \
    .rs485_pin = BSP_##uart##_RS485_DE_PIN, \
    .rs485_tx_level = BSP_##uart##_RS485_TX_LEVEL,
#else
#define STM32_UART_CFG_RS485(uart)
#endif

#ifdef BSP_USING_UART1
#ifndef UART1_CONFIG
#ifdef BSP_RS485_DE_ENABLE
#ifndef BSP_UART1_RS485_DE_PIN
#define BSP_UART1_RS485_DE_PIN PIN_NONE
#endif
#ifndef BSP_UART1_RS485_TX_LEVEL
#define BSP_UART1_RS485_TX_LEVEL PIN_HIGH
#endif
#endif
#define UART1_CONFIG                \
    {                               \
        .name = "uart1",            \
        .Instance = USART1,         \
        .irq_type = USART1_IRQn,    \
        STM32_UART_CFG_RS485(UART1) \
    }
#endif
#endif

#endif
