/*
 * Copyright (c) 2006-2023, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2021-06-01     KyleChan     first version
 */

#ifndef __DRV_USART_V2_H__
#define __DRV_USART_V2_H__

#include <rtthread.h>
#include <rtdevice.h>
#include <rthw.h>
#include <drv_common.h>
#include <drv_dma.h>
#include <drv_config.h>

int rt_hw_usart_init(void);

#if defined(SOC_SERIES_STM32L4) || defined(SOC_SERIES_STM32WL) || defined(SOC_SERIES_STM32F7) || defined(SOC_SERIES_STM32F0) || defined(SOC_SERIES_STM32L0) || defined(SOC_SERIES_STM32G0) || defined(SOC_SERIES_STM32H7) || defined(SOC_SERIES_STM32L5) || defined(SOC_SERIES_STM32G4) || defined(SOC_SERIES_STM32MP1) || defined(SOC_SERIES_STM32WB) || defined(SOC_SERIES_STM32F3) || defined(SOC_SERIES_STM32U5) || defined(SOC_SERIES_STM32H5) || defined(SOC_SERIES_STM32H7RS) || defined(SOC_SERIES_STM32N6)
#define UART_SET_TDR(__HANDLE__, __DATA__) ((__HANDLE__)->Instance->TDR = (__DATA__))
#define UART_GET_RDR(__HANDLE__, MASK)     ((__HANDLE__)->Instance->RDR & MASK)

#else
#define UART_SET_TDR(__HANDLE__, __DATA__) ((__HANDLE__)->Instance->DR = (__DATA__))
#define UART_GET_RDR(__HANDLE__, MASK)     ((__HANDLE__)->Instance->DR & MASK)
#endif


#if defined(SOC_SERIES_STM32F1) || defined(SOC_SERIES_STM32L4) || defined(SOC_SERIES_STM32L5) || defined(SOC_SERIES_STM32WL) || defined(SOC_SERIES_STM32F2) || defined(SOC_SERIES_STM32F4) || defined(SOC_SERIES_STM32L0) || defined(SOC_SERIES_STM32G0) || defined(SOC_SERIES_STM32G4) || defined(SOC_SERIES_STM32WB) || defined(SOC_SERIES_STM32F3) || defined(SOC_SERIES_STM32U5) || defined(SOC_SERIES_STM32H5) || defined(SOC_SERIES_STM32H7RS) || defined(SOC_SERIES_STM32N6)
#define UART_INSTANCE_CLEAR_FUNCTION __HAL_UART_CLEAR_FLAG
#elif defined(SOC_SERIES_STM32F7) || defined(SOC_SERIES_STM32F0) || defined(SOC_SERIES_STM32H7) || defined(SOC_SERIES_STM32MP1)
#define UART_INSTANCE_CLEAR_FUNCTION __HAL_UART_CLEAR_IT
#endif

#define UART_RX_DMA_IT_IDLE_FLAG 0x00
#define UART_RX_DMA_IT_HT_FLAG   0x01
#define UART_RX_DMA_IT_TC_FLAG   0x02

#define UART_CTRL_SET_ERROR_CALLBACK 0x100

#ifdef SOC_SERIES_STM32C5
#include <stm32_hal.h>
#endif

#if defined(RT_SERIAL_USING_DMA) && !defined(STM32_UART_NO_DMA)
#define STM32_UART_V2_USING_DMA
#endif

/* stm32 config class */
struct stm32_uart_config
{
    const char *name;
    USART_TypeDef *Instance;
    IRQn_Type irq_type;

#ifdef STM32_UART_V2_USING_DMA
    const struct stm32_dma_config *dma_rx;
    const struct stm32_dma_config *dma_tx;
#endif
};

/* stm32 uart dirver class */
struct stm32_uart
{
#ifdef SOC_SERIES_STM32C5
    hal_uart_handle_t handle;
#else
    UART_HandleTypeDef handle;
#endif
    struct stm32_uart_config *config;
    /* device call back */
    rt_err_t (*error_indicate)(rt_device_t dev, rt_uint32_t error_code);
#ifdef STM32_UART_V2_USING_DMA
    struct
    {
        DMA_HandleTypeDef handle;
        rt_size_t remaining_cnt;
    } dma_rx;
    struct
    {
        DMA_HandleTypeDef handle;
    } dma_tx;
#endif
    rt_uint16_t uart_dma_flag;
    struct rt_serial_device serial;
};

#ifdef SOC_SERIES_STM32C5
/* HAL2 board hooks used when the serial device is configured or closed. */
rt_err_t stm32_board_uart_configure(USART_TypeDef *instance, hal_uart_handle_t *handle,
                                    const struct serial_configure *cfg);
void stm32_board_uart_deinit(USART_TypeDef *instance, hal_uart_handle_t *handle);

#define STM32_UART_FLAG_RXNE            USART_ISR_RXNE
#define STM32_UART_FLAG_TXE             USART_ISR_TXE
#define STM32_UART_FLAG_TC              USART_ISR_TC
#define STM32_UART_FLAG_ORE             USART_ISR_ORE
#define STM32_UART_FLAG_NE              USART_ISR_NE
#define STM32_UART_FLAG_FE              USART_ISR_FE
#define STM32_UART_FLAG_PE              USART_ISR_PE
#define STM32_UART_FLAG_CTS             USART_ISR_CTSIF
#define STM32_UART_FLAG(u, flag)        ((u)->config->Instance->ISR & STM32_UART_FLAG_##flag)
#define STM32_UART_CLEAR(u, flag)       ((u)->config->Instance->ICR = USART_ICR_##flag##CF)
#define STM32_UART_CLEAR_ERROR(u, flag) STM32_UART_CLEAR(u, flag)
#define STM32_UART_IT_ENABLED(u, it)    ((u)->config->Instance->CR1 & USART_CR1_##it##IE)
#define STM32_UART_ENABLE_IT(u, it)     STM32_ATOMIC_SET_BIT_32((u)->config->Instance->CR1, USART_CR1_##it##IE)
#define STM32_UART_DISABLE_IT(u, it)    STM32_ATOMIC_CLEAR_BIT_32((u)->config->Instance->CR1, USART_CR1_##it##IE)
#define STM32_UART_WRITE(u, data)       ((u)->config->Instance->TDR = (data))
#define STM32_UART_READ(u, mask)        ((u)->config->Instance->RDR & (mask))

/* A polling writer or TXE ISR may have filled TDR since the first TXE check.
 * On success the caller owns the slot until it restores the saved IRQ state. */
rt_inline rt_bool_t stm32_uart_tx_try_lock(struct stm32_uart *uart, rt_base_t *level, rt_bool_t from_isr)
{
    *level = rt_hw_interrupt_disable();
    if (STM32_UART_FLAG(uart, TXE) && (!from_isr || STM32_UART_IT_ENABLED(uart, TXE)))
    {
        return RT_TRUE;
    }
    rt_hw_interrupt_enable(*level);
    return RT_FALSE;
}

#define STM32_UART_TX_ISR_ENTER(u, level) \
    (STM32_UART_FLAG(u, TXE) && STM32_UART_IT_ENABLED(u, TXE) && stm32_uart_tx_try_lock(u, &(level), RT_TRUE))
#define STM32_UART_TX_ISR_LEAVE(level) rt_hw_interrupt_enable(level)
#else
#define STM32_UART_FLAG(u, flag)        __HAL_UART_GET_FLAG(&(u)->handle, UART_FLAG_##flag)
#define STM32_UART_CLEAR(u, flag)       UART_INSTANCE_CLEAR_FUNCTION(&(u)->handle, UART_FLAG_##flag)
#define STM32_UART_CLEAR_ERROR(u, flag) __HAL_UART_CLEAR_##flag##FLAG(&(u)->handle)
#define STM32_UART_IT_ENABLED(u, it)    __HAL_UART_GET_IT_SOURCE(&(u)->handle, UART_IT_##it)
#define STM32_UART_ENABLE_IT(u, it)     __HAL_UART_ENABLE_IT(&(u)->handle, UART_IT_##it)
#define STM32_UART_DISABLE_IT(u, it)    __HAL_UART_DISABLE_IT(&(u)->handle, UART_IT_##it)
#define STM32_UART_WRITE(u, data)       UART_SET_TDR(&(u)->handle, data)
#define STM32_UART_READ(u, mask)        UART_GET_RDR(&(u)->handle, mask)

#define STM32_UART_TX_ISR_ENTER(u, level) (STM32_UART_FLAG(u, TXE) && STM32_UART_IT_ENABLED(u, TXE))
#define STM32_UART_TX_ISR_LEAVE(level)    ((void)sizeof(level))
#endif

#endif  /* __DRV_USART_H__ */
