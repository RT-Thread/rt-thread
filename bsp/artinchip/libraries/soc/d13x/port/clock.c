/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <riscv_timer.h>
#include "aic_soc.h"

/* D13x CMU register map. The bootloader supplies PLL_INT1 at 1.2 GHz. */
#define CLK_WDOG   (AIC_CMU_BASE + 0x20c)
#define CLK_GPIO   (AIC_CMU_BASE + 0x83c)
#define CLK_UART0  (AIC_CMU_BASE + 0x840)
#define CLK_GTC    (AIC_CMU_BASE + 0x90c)
#define MOD_RSTN   (1U << 13)
#define MOD_BUS_EN (1U << 12)
#define MOD_CLK_EN (1U << 8)
#define UART_DIV   (1200000000U / AIC_UART_FREQ - 1U)
#define GTC_CNTCR  0x19050000UL

void aic_gtc_init(void)
{
    /* Enable the 4 MHz timebase without resetting a running counter. */
    aic_write32(CLK_GTC, MOD_RSTN | MOD_BUS_EN);
    aic_write32(GTC_CNTCR, 1);
}

void aic_uart_clock_init(void)
{
    aic_write32(CLK_GPIO, MOD_RSTN | MOD_BUS_EN);
    aic_write32(CLK_UART0, MOD_BUS_EN | MOD_CLK_EN | UART_DIV);
    riscv_timer_us_delay(30);
    aic_write32(CLK_UART0, MOD_RSTN | MOD_BUS_EN | MOD_CLK_EN | UART_DIV);
}

static void aic_wdog_clock_reset(void)
{
    aic_write32(CLK_WDOG, MOD_BUS_EN | MOD_CLK_EN);
    riscv_timer_us_delay(30);
    aic_write32(CLK_WDOG, MOD_RSTN | MOD_BUS_EN | MOD_CLK_EN);
}

/* D13x WDOG configuration 0, D13x User Manual 11.2. */
#define WDOG_CTL      (AIC_WDOG_BASE + 0x00)
#define WDOG_IRQ_THD0 (AIC_WDOG_BASE + 0x44)
#define WDOG_RST_THD0 (AIC_WDOG_BASE + 0x48)

void rt_hw_cpu_reset(void)
{
    rt_base_t level = rt_hw_interrupt_disable();

    /* CLK_WDOG_WR_DIS prevents the reset and clock sequence below. */
    if (aic_read32(CLK_WDOG) & (1U << 28))
    {
        rt_hw_interrupt_enable(level);
        rt_kprintf("Watchdog clock locked\n");
        return;
    }
    aic_wdog_clock_reset();
    /* XTAL / 750 = 32 kHz. Request a reset after 10 ms. */
    aic_write32(WDOG_IRQ_THD0, 159);
    aic_write32(WDOG_RST_THD0, 319);
    aic_write32(WDOG_CTL, 1);
    while (1)
    {
    }
}
#ifdef RT_USING_FINSH
MSH_CMD_EXPORT_ALIAS(rt_hw_cpu_reset, reboot, Reset the board);
#endif
