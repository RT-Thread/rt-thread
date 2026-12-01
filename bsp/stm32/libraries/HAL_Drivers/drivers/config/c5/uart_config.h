/*
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef STM32C5_UART_CONFIG_H
#define STM32C5_UART_CONFIG_H

#define STM32_UART_NO_DMA

#ifdef BSP_USING_UART2
#define UART2_CONFIG { .name = "uart2", .Instance = USART2, .irq_type = USART2_IRQn }
#endif

#endif
