/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x pin multiplexing for the D213ECV-DEMO-V4-0 board.
 */

#include "board.h"
#include "aic_gpio_reg.h"

static inline void mux_pin(rt_uint32_t group, rt_uint32_t pin, rt_uint32_t func, rt_uint32_t pull)
{
    rt_ubase_t base = AIC_GPIO_BASE + group * AIC_GPIO_GROUP_STRIDE;

    aic_write32(base + AIC_GPIO_PIN_CFG_OFFSET + pin * sizeof(rt_uint32_t),
                func | (3U << AIC_GPIO_PIN_DRIVE_SHIFT) | (pull << AIC_GPIO_PIN_PULL_SHIFT));
}

#define AIC_PINMUX_UART_PIN(group, pin, pull) mux_pin(group, pin, 5U, pull)

void aic_pinmux_init(void)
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
#ifdef BSP_USING_LVDS1
    for (rt_uint32_t pin = 8; pin <= 17; pin++)
    {
        mux_pin(3, pin, 3, AIC_GPIO_PIN_PULL_NONE);
    }
#endif
#ifdef BSP_USING_USBH1
    /* PU.2/PU.3 use GPIO bank O (14) in the D21x pin controller. */
    mux_pin(14, 2, 2, AIC_GPIO_PIN_PULL_NONE);
    mux_pin(14, 3, 2, AIC_GPIO_PIN_PULL_NONE);
#endif
#ifdef BSP_USING_GMAC0
    /* RMII, MDC/MDIO and CLK_OUT2. PE.6 is the active-low PHY reset. */
    for (int pin = 0; pin <= 10; pin++)
    {
        if (pin != 6)
        {
            mux_pin(4, pin, 6, AIC_GPIO_PIN_PULL_NONE);
        }
    }
#endif
#ifdef BSP_USING_SDMC1
    /* TF card CLK, CMD and DAT[3:0]. Probe once at boot. */
    for (int pin = 0; pin <= 5; pin++)
    {
        mux_pin(2, pin, 2, AIC_GPIO_PIN_PULL_UP);
    }
#endif
#ifdef BSP_USING_SPI0
    for (int pin = 0; pin <= 5; pin++)
    {
        mux_pin(1, pin, 3, AIC_GPIO_PIN_PULL_UP);
    }
#endif
#ifdef BSP_USING_SPI1
    for (int pin = 8; pin <= 11; pin++)
    {
        mux_pin(1, pin, 3, AIC_GPIO_PIN_PULL_UP);
    }
#endif
#ifdef BSP_USING_CAN0
    mux_pin(4, 16, 4, AIC_GPIO_PIN_PULL_NONE);
    mux_pin(4, 17, 4, AIC_GPIO_PIN_PULL_NONE);
#endif
#ifdef BSP_USING_CAN1
    mux_pin(4, 18, 4, AIC_GPIO_PIN_PULL_NONE);
    mux_pin(4, 19, 4, AIC_GPIO_PIN_PULL_NONE);
#endif
#ifdef BSP_USING_AUDIO
    mux_pin(4, 11, 4, AIC_GPIO_PIN_PULL_NONE);
#endif
#ifdef BSP_USING_PWM
    mux_pin(2, 7, 7, AIC_GPIO_PIN_PULL_NONE);
#endif
#if defined(BSP_USING_GPAI) && defined(RT_USING_ADC_V1)
    mux_pin(0, BSP_GPAI_CHANNEL, 2, AIC_GPIO_PIN_PULL_NONE);
#endif
#ifdef BSP_USING_I2C0
    mux_pin(3, 6, 4, AIC_GPIO_PIN_PULL_NONE);
    mux_pin(3, 7, 4, AIC_GPIO_PIN_PULL_NONE);
#endif
#ifdef BSP_USING_I2C3
    mux_pin(0, 10, 4, AIC_GPIO_PIN_PULL_NONE);
    mux_pin(0, 11, 4, AIC_GPIO_PIN_PULL_NONE);
#endif
}
