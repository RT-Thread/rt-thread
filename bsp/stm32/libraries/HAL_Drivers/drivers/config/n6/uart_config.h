/*
 * Copyright (c) 2006-2023, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2018-10-30     SummerGift   first version
 * 2019-01-05     zylx         modify dma support
 * 2020-05-02     whj4674672   support stm32h7 uart dma
 */

#ifndef __UART_CONFIG_H__
#define __UART_CONFIG_H__

#include <rtthread.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef BSP_RS485_DE_ENABLE
#define STM32_UART_CFG_RS485(uart)          \
    .rs485_pin = BSP_##uart##_RS485_DE_PIN, \
    .rs485_tx_level = BSP_##uart##_RS485_TX_LEVEL,
#else
#define STM32_UART_CFG_RS485(uart)
#endif

#if defined(BSP_USING_UART1)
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
#endif /* UART1_CONFIG */
#endif /* BSP_USING_UART1 */

#if defined(BSP_UART1_RX_USING_DMA)
#ifndef UART1_DMA_RX_CONFIG
#define UART1_DMA_RX_CONFIG                \
    {                                      \
        .Instance = UART1_RX_DMA_INSTANCE, \
        .request = UART1_RX_DMA_REQUEST,   \
        .dma_rcc = UART1_RX_DMA_RCC,       \
        .dma_irq = UART1_RX_DMA_IRQ,       \
    }
#endif /* UART1_DMA_RX_CONFIG */
#endif /* BSP_UART1_RX_USING_DMA */

#if defined(BSP_USING_UART2)
#ifndef UART2_CONFIG
#ifdef BSP_RS485_DE_ENABLE
#ifndef BSP_UART2_RS485_DE_PIN
#define BSP_UART2_RS485_DE_PIN PIN_NONE
#endif
#ifndef BSP_UART2_RS485_TX_LEVEL
#define BSP_UART2_RS485_TX_LEVEL PIN_HIGH
#endif
#endif
#define UART2_CONFIG                \
    {                               \
        .name = "uart2",            \
        .Instance = USART2,         \
        .irq_type = USART2_IRQn,    \
        STM32_UART_CFG_RS485(UART2) \
    }
#endif /* UART2_CONFIG */
#endif /* BSP_USING_UART2 */

#if defined(BSP_UART2_RX_USING_DMA)
#ifndef UART2_DMA_RX_CONFIG
#define UART2_DMA_RX_CONFIG                \
    {                                      \
        .Instance = UART2_RX_DMA_INSTANCE, \
        .request = UART2_RX_DMA_REQUEST,   \
        .dma_rcc = UART2_RX_DMA_RCC,       \
        .dma_irq = UART2_RX_DMA_IRQ,       \
    }
#endif /* UART2_DMA_RX_CONFIG */
#endif /* BSP_UART2_RX_USING_DMA */
#if defined(BSP_UART2_TX_USING_DMA)
#ifndef UART2_DMA_TX_CONFIG
#define UART2_DMA_TX_CONFIG                \
    {                                      \
        .Instance = UART2_TX_DMA_INSTANCE, \
        .request = UART2_TX_DMA_REQUEST,   \
        .dma_rcc = UART2_TX_DMA_RCC,       \
        .dma_irq = UART2_TX_DMA_IRQ,       \
    }
#endif /* UART2_DMA_TX_CONFIG */
#endif /* BSP_UART2_TX_USING_DMA */

#if defined(BSP_USING_UART3)
#ifndef UART3_CONFIG
#ifdef BSP_RS485_DE_ENABLE
#ifndef BSP_UART3_RS485_DE_PIN
#define BSP_UART3_RS485_DE_PIN PIN_NONE
#endif
#ifndef BSP_UART3_RS485_TX_LEVEL
#define BSP_UART3_RS485_TX_LEVEL PIN_HIGH
#endif
#endif
#define UART3_CONFIG                \
    {                               \
        .name = "uart3",            \
        .Instance = USART3,         \
        .irq_type = USART3_IRQn,    \
        STM32_UART_CFG_RS485(UART3) \
    }
#endif /* UART3_CONFIG */
#endif /* BSP_USING_UART3 */

#if defined(BSP_UART3_RX_USING_DMA)
#ifndef UART3_DMA_RX_CONFIG
#define UART3_DMA_RX_CONFIG                \
    {                                      \
        .Instance = UART3_RX_DMA_INSTANCE, \
        .request = UART3_RX_DMA_REQUEST,   \
        .dma_rcc = UART3_RX_DMA_RCC,       \
        .dma_irq = UART3_RX_DMA_IRQ,       \
    }
#endif /* UART3_DMA_RX_CONFIG */
#endif /* BSP_UART3_RX_USING_DMA */

#if defined(BSP_USING_UART4)
#ifndef UART4_CONFIG
#ifdef BSP_RS485_DE_ENABLE
#ifndef BSP_UART4_RS485_DE_PIN
#define BSP_UART4_RS485_DE_PIN PIN_NONE
#endif
#ifndef BSP_UART4_RS485_TX_LEVEL
#define BSP_UART4_RS485_TX_LEVEL PIN_HIGH
#endif
#endif
#define UART4_CONFIG                \
    {                               \
        .name = "uart4",            \
        .Instance = UART4,          \
        .irq_type = UART4_IRQn,     \
        STM32_UART_CFG_RS485(UART4) \
    }
#endif /* UART4_CONFIG */
#endif /* BSP_USING_UART4 */

#if defined(BSP_UART4_RX_USING_DMA)
#ifndef UART4_DMA_RX_CONFIG
#define UART4_DMA_RX_CONFIG                \
    {                                      \
        .Instance = UART4_RX_DMA_INSTANCE, \
        .request = UART4_RX_DMA_REQUEST,   \
        .dma_rcc = UART4_RX_DMA_RCC,       \
        .dma_irq = UART4_RX_DMA_IRQ,       \
    }
#endif /* UART4_DMA_RX_CONFIG */
#endif /* BSP_UART4_RX_USING_DMA */

#if defined(BSP_USING_UART5)
#ifndef UART5_CONFIG
#ifdef BSP_RS485_DE_ENABLE
#ifndef BSP_UART5_RS485_DE_PIN
#define BSP_UART5_RS485_DE_PIN PIN_NONE
#endif
#ifndef BSP_UART5_RS485_TX_LEVEL
#define BSP_UART5_RS485_TX_LEVEL PIN_HIGH
#endif
#endif
#define UART5_CONFIG                \
    {                               \
        .name = "uart5",            \
        .Instance = UART5,          \
        .irq_type = UART5_IRQn,     \
        STM32_UART_CFG_RS485(UART5) \
    }
#endif /* UART5_CONFIG */
#endif /* BSP_USING_UART5 */

#if defined(BSP_UART5_RX_USING_DMA)
#ifndef UART5_DMA_RX_CONFIG
#define UART5_DMA_RX_CONFIG                \
    {                                      \
        .Instance = UART5_RX_DMA_INSTANCE, \
        .request = UART5_RX_DMA_REQUEST,   \
        .dma_rcc = UART5_RX_DMA_RCC,       \
        .dma_irq = UART5_RX_DMA_IRQ,       \
    }
#endif /* UART5_DMA_RX_CONFIG */
#endif /* BSP_UART5_RX_USING_DMA */

#if defined(BSP_USING_LPUART1)
#ifndef LPUART1_CONFIG
#ifdef BSP_RS485_DE_ENABLE
#ifndef BSP_LPUART1_RS485_DE_PIN
#define BSP_LPUART1_RS485_DE_PIN PIN_NONE
#endif
#ifndef BSP_LPUART1_RS485_TX_LEVEL
#define BSP_LPUART1_RS485_TX_LEVEL PIN_HIGH
#endif
#endif
#define LPUART1_CONFIG                \
    {                                 \
        .name = "hlpuart1",           \
        .Instance = LPUART1,          \
        .irq_type = LPUART1_IRQn,     \
        STM32_UART_CFG_RS485(LPUART1) \
    }
#endif /* LPUART1_CONFIG */
#endif /* BSP_USING_LPUART1 */

#ifdef __cplusplus
}
#endif

#endif
