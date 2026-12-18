/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <stm32_hal.h>

/* LD1 is active-high on PA5 with the factory SB8 connection. */
#define LED1_PIN HAL_GPIO_PIN_5

int main(void)
{
    const hal_gpio_config_t config = {
        .mode = HAL_GPIO_MODE_OUTPUT,
        .output_type = HAL_GPIO_OUTPUT_PUSHPULL,
        .pull = HAL_GPIO_PULL_NO,
        .speed = HAL_GPIO_SPEED_FREQ_LOW,
    };

    HAL_RCC_GPIOA_EnableClock();
    HAL_GPIO_WritePin(HAL_GPIOA, LED1_PIN, HAL_GPIO_PIN_RESET);
    if (HAL_GPIO_Init(HAL_GPIOA, LED1_PIN, &config) != HAL_OK)
    {
        return -RT_ERROR;
    }

    while (1)
    {
        HAL_GPIO_TogglePin(HAL_GPIOA, LED1_PIN);
        rt_thread_mdelay(500);
    }
}
