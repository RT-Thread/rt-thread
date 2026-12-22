/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x pin multiplexing for the D213ECV-DEMO-V4-0 board.
 */

#include "board.h"
#include "aic_gpio_reg.h"

#define AIC_UART_PIN_FUNC 5U
#define AIC_PINMUX_UART_PIN(group, pin, pull)                              \
    aic_write32(AIC_GPIO_BASE + (group) * AIC_GPIO_GROUP_STRIDE +          \
                    AIC_GPIO_PIN_CFG_OFFSET + (pin) * sizeof(rt_uint32_t), \
                AIC_UART_PIN_FUNC | (3U << AIC_GPIO_PIN_DRIVE_SHIFT) |     \
                    ((pull) << AIC_GPIO_PIN_PULL_SHIFT))

void aic_pinmux_uart(void)
{
#ifdef BSP_USING_UART0
    /* UART0: PA.0 TX / PA.1 RX, debug header J1. */
    AIC_PINMUX_UART_PIN(0, 0, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(0, 1, AIC_GPIO_PIN_PULL_UP);
#endif
#ifdef BSP_USING_UART1
    /* UART1: PA.4 TX / PA.5 RX, RS485 transceiver U19. */
    AIC_PINMUX_UART_PIN(0, 4, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(0, 5, AIC_GPIO_PIN_PULL_UP);
#endif
    /* UART2 is not routed on this board; PA.8/PA.9 are RTP/CTP. */
#ifdef BSP_USING_UART3
    /* UART3: PE.14 TX / PE.15 RX, RS485 transceiver U10. */
    AIC_PINMUX_UART_PIN(4, 14, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(4, 15, AIC_GPIO_PIN_PULL_UP);
#endif
#ifdef BSP_USING_UART4
    /* UART4: PB.6 TX / PB.7 RX, header J26. */
    AIC_PINMUX_UART_PIN(1, 6, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(1, 7, AIC_GPIO_PIN_PULL_UP);
#endif
#ifdef BSP_USING_UART5
    /* UART5: PB.8 TX / PB.9 RX, header J27. */
    AIC_PINMUX_UART_PIN(1, 8, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(1, 9, AIC_GPIO_PIN_PULL_UP);
#endif
#ifdef BSP_USING_UART6
    /* UART6: PB.10 TX / PB.11 RX, header J28. */
    AIC_PINMUX_UART_PIN(1, 10, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(1, 11, AIC_GPIO_PIN_PULL_UP);
#endif
#ifdef BSP_USING_UART7
    /* UART7: PF.6 TX / PF.7 RX / PF.8 RTS / PF.9 CTS, BT module. */
    AIC_PINMUX_UART_PIN(5, 6, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(5, 7, AIC_GPIO_PIN_PULL_UP);
    AIC_PINMUX_UART_PIN(5, 8, AIC_GPIO_PIN_PULL_NONE);
    AIC_PINMUX_UART_PIN(5, 9, AIC_GPIO_PIN_PULL_UP);
#endif
}
