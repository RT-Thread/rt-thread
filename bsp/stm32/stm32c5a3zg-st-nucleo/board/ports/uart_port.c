/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "drv_usart_v2.h"
#include <stm32c5xx_ll_usart.h>

static rt_err_t uart2_msp_init(void)
{
    hal_gpio_config_t pins = {
        .mode = HAL_GPIO_MODE_ALTERNATE,
        .output_type = HAL_GPIO_OUTPUT_PUSHPULL,
        .pull = HAL_GPIO_PULL_NO,
        .speed = HAL_GPIO_SPEED_FREQ_LOW,
        .alternate = HAL_GPIO_AF_7,
    };

    HAL_RCC_GPIOA_EnableClock();
    if (HAL_GPIO_Init(HAL_GPIOA, HAL_GPIO_PIN_2 | HAL_GPIO_PIN_3, &pins) != HAL_OK)
    {
        return -RT_ERROR;
    }
    HAL_RCC_USART2_EnableClock();
    if (HAL_RCC_USART2_SetKernelClkSource(HAL_RCC_USART2_CLK_SRC_PCLK1) != HAL_OK)
    {
        HAL_RCC_USART2_DisableClock();
        return -RT_ERROR;
    }
    return RT_EOK;
}

rt_err_t stm32_board_uart_configure(USART_TypeDef *instance, hal_uart_handle_t *handle,
                                    const struct serial_configure *cfg)
{
    hal_uart_config_t config = {
        .baud_rate = cfg->baud_rate,
        .clock_prescaler = HAL_UART_PRESCALER_DIV1,
        .direction = HAL_UART_DIRECTION_TX_RX,
        .hw_flow_ctl = HAL_UART_HW_CONTROL_NONE,
        .oversampling = HAL_UART_OVERSAMPLING_16,
        .one_bit_sampling = HAL_UART_ONE_BIT_SAMPLE_DISABLE,
    };
    rt_err_t result;
    uint32_t clock;

    if (instance != USART2 || cfg->data_bits != DATA_BITS_8 || cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE ||
        cfg->bit_order != BIT_ORDER_LSB || cfg->invert != NRZ_NORMAL ||
        (cfg->stop_bits != STOP_BITS_1 && cfg->stop_bits != STOP_BITS_2))
    {
        return -RT_EINVAL;
    }
    switch (cfg->parity)
    {
    case PARITY_NONE:
        config.parity = HAL_UART_PARITY_NONE;
        break;
    case PARITY_ODD:
        config.parity = HAL_UART_PARITY_ODD;
        break;
    case PARITY_EVEN:
        config.parity = HAL_UART_PARITY_EVEN;
        break;
    default:
        return -RT_EINVAL;
    }
    config.word_length = (cfg->parity == PARITY_NONE) ? HAL_UART_WORD_LENGTH_8_BIT : HAL_UART_WORD_LENGTH_9_BIT;
    config.stop_bits = (cfg->stop_bits == STOP_BITS_1) ? HAL_UART_STOP_BIT_1 : HAL_UART_STOP_BIT_2;

    result = uart2_msp_init();
    if (result != RT_EOK)
    {
        return result;
    }
    clock = HAL_RCC_UART_GetKernelClkFreq(instance);
    if (clock == 0 || cfg->baud_rate < (clock + 65534U) / 65535U || cfg->baud_rate > clock / 16U)
    {
        return -RT_EINVAL;
    }
    if (HAL_UART_Init(handle, HAL_UART2) != HAL_OK ||
        HAL_UART_SetConfig(handle, &config) != HAL_OK)
    {
        return -RT_ERROR;
    }

    /* SetConfig preserves UE. Early console initialization runs with SysTick masked. */
    LL_USART_Enable(instance);
    for (uint32_t retries = SystemCoreClock / 1000U; retries > 0; retries--)
    {
        if (LL_USART_IsActiveFlag_TEACK(instance) && LL_USART_IsActiveFlag_REACK(instance))
        {
            return RT_EOK;
        }
    }
    LL_USART_Disable(instance);
    return -RT_ETIMEOUT;
}

void stm32_board_uart_deinit(USART_TypeDef *instance, hal_uart_handle_t *handle)
{
    if (instance == USART2)
    {
        HAL_UART_DeInit(handle);
        HAL_GPIO_DeInit(HAL_GPIOA, HAL_GPIO_PIN_2 | HAL_GPIO_PIN_3);
        HAL_RCC_USART2_DisableClock();
    }
}
