/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "board.h"
#include "aic_gpio_reg.h"

#define PA_CFG(pin) (AIC_GPIO_BASE + AIC_GPIO_PIN_CFG_OFFSET + 4U * (pin))
#define PA_UART0    (5U | (3U << AIC_GPIO_PIN_DRIVE_SHIFT))

void aic_pinmux_uart(void)
{
    /* Demo88 debug UART: PA0 TX, PA1 RX with pull-up. */
    aic_write32(PA_CFG(0), PA_UART0);
    aic_write32(PA_CFG(1), PA_UART0 | (AIC_GPIO_PIN_PULL_UP << AIC_GPIO_PIN_PULL_SHIFT));
}
