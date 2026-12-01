/*
 * SPDX-License-Identifier: Apache-2.0
 */
#include "board.h"
#include <rthw.h>
#include <stm32_hal.h>

#if defined(BSP_USING_UART2) && defined(RT_USING_SERIAL_V2)
#include "drv_usart_v2.h"

rt_err_t stm32_uart_msp_init(USART_TypeDef *instance)
{
    hal_gpio_config_t pins = {
        .mode = HAL_GPIO_MODE_ALTERNATE,
        .output_type = HAL_GPIO_OUTPUT_PUSHPULL,
        .pull = HAL_GPIO_PULL_NO,
        .speed = HAL_GPIO_SPEED_FREQ_LOW,
        .alternate = HAL_GPIO_AF_7,
    };

    if (instance != USART2)
    {
        return -RT_EINVAL;
    }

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

void stm32_uart_msp_deinit(USART_TypeDef *instance)
{
    if (instance == USART2)
    {
        HAL_GPIO_DeInit(HAL_GPIOA, HAL_GPIO_PIN_2 | HAL_GPIO_PIN_3);
        HAL_RCC_USART2_DisableClock();
    }
}
#endif

void SysTick_Handler(void)
{
    rt_interrupt_enter();
    rt_tick_increase();
    rt_interrupt_leave();
}

uint32_t HAL_GetTick(void)
{
    return rt_tick_get_millisecond();
}

void rt_hw_board_init(void)
{
    /* Static RT-Thread process stacks can be below the exception stack. */
    __set_PSPLIM(0U);
    /* Keep the reset clock: HSI / 3 (48 MHz) for the CPU and APB1. */
    SystemCoreClockUpdate();
    SysTick_Config(SystemCoreClock / RT_TICK_PER_SECOND);

#ifdef RT_USING_HEAP
    extern char __heap_start__, __heap_end__;
    rt_system_heap_init(&__heap_start__, &__heap_end__);
#endif
#if defined(BSP_USING_UART2) && defined(RT_USING_SERIAL_V2)
    rt_hw_usart_init();
#endif
#if defined(RT_USING_DEVICE) && defined(RT_USING_CONSOLE)
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif
#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
}
