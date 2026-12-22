/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x peripheral clock setup. The bootloader owns DDR, PLL and bus clock
 * programming. This file only enables gates and releases resets for the
 * peripherals selected by the BSP.
 *
 * The CMU register layout and gate/reset sequence are adapted from the
 * ArtInChip Luban-Lite CMU HAL (Apache-2.0).
 */

#include <rthw.h>

#include "aic_soc.h"
#include "aic_cmu_reg.h"

#define AIC_CMU_DELAY_US 30

static void aic_cmu_enable(rt_ubase_t address, rt_uint32_t gates)
{
    rt_uint32_t value;
    rt_base_t level;

    level = rt_hw_interrupt_disable();
    value = aic_read32(address) | gates;
    aic_write32(address, value);
    rt_hw_interrupt_enable(level);

    rt_hw_us_delay(AIC_CMU_DELAY_US);

    level = rt_hw_interrupt_disable();
    value = aic_read32(address) | AIC_CMU_RESET_N;
    aic_write32(address, value);
    rt_hw_interrupt_enable(level);

    rt_hw_us_delay(AIC_CMU_DELAY_US);
}

/*
 * The bootloader configures the UART0 function-clock divider for the
 * console but leaves UART1..7 with a zero divider, which stops their
 * module clock. Copy UART0's divider before enabling the other UARTs;
 * all instances share the same parent and target rate
 * (BSP_UART_CLK_FREQ).
 */
#if defined(BSP_USING_UART0) || defined(BSP_USING_UART1) || \
    defined(BSP_USING_UART2) || defined(BSP_USING_UART3) || \
    defined(BSP_USING_UART4) || defined(BSP_USING_UART5) || \
    defined(BSP_USING_UART6) || defined(BSP_USING_UART7)
static void aic_uart_clock_enable(rt_uint32_t index)
{
    rt_ubase_t address = AIC_CMU_BASE + AIC_CMU_UART_REG(index);
    rt_uint32_t value;
    rt_base_t level;

    if (index != 0)
    {
        level = rt_hw_interrupt_disable();
        value = aic_read32(address) & ~AIC_CMU_UART_DIV_MASK;
        value |= aic_read32(AIC_CMU_BASE + AIC_CMU_UART_REG(0)) &
                 AIC_CMU_UART_DIV_MASK;
        aic_write32(address, value);
        rt_hw_interrupt_enable(level);
    }

    aic_cmu_enable(address, AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE);
}
#endif

void aic_clock_init(void)
{
#ifdef BSP_USING_UART0
    aic_uart_clock_enable(0);
#endif
#ifdef BSP_USING_UART1
    aic_uart_clock_enable(1);
#endif
#ifdef BSP_USING_UART2
    aic_uart_clock_enable(2);
#endif
#ifdef BSP_USING_UART3
    aic_uart_clock_enable(3);
#endif
#ifdef BSP_USING_UART4
    aic_uart_clock_enable(4);
#endif
#ifdef BSP_USING_UART5
    aic_uart_clock_enable(5);
#endif
#ifdef BSP_USING_UART6
    aic_uart_clock_enable(6);
#endif
#ifdef BSP_USING_UART7
    aic_uart_clock_enable(7);
#endif

    /* GPIO gates the pin controller used by the pin device and pinmux. */
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_GPIO_REG, AIC_CMU_BUS_GATE);
}
