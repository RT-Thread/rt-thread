/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x board-independent pin multiplexing helpers.
 */

#include "aic_soc.h"

void aic_pinmux_uart0(void)
{
    aic_write32(AIC_GPIO_FUNC0, AIC_UART0_PINMUX_FUNC0);
    aic_write32(AIC_GPIO_FUNC1, AIC_UART0_PINMUX_FUNC1);
}
