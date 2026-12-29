/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x peripheral clock setup. The bootloader owns DDR, PLL and bus clock
 * programming except for the optional display and audio PLLs.
 *
 * The CMU register layout and gate/reset sequence are adapted from the
 * ArtInChip Luban-Lite CMU HAL (Apache-2.0).
 */

#include <rtthread.h>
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

/* D21x User Manual 7.1.5.3. PLL_FRA0 also drives DDR. Read the loader's
 * factors without retuning the PLL, including the OSC24M bypass case. */
static rt_uint64_t aic_pll_fra0_rate(void)
{
    rt_uint32_t pll = aic_read32(AIC_CMU_BASE + AIC_CMU_PLL_FRA0_GEN);
    rt_uint32_t frac = aic_read32(AIC_CMU_BASE + AIC_CMU_PLL_FRA0_CFG);
    rt_uint32_t div = (pll & 1U) + 1;
    rt_uint64_t rate = 24000000ULL;

    if (!(pll & AIC_CMU_PLL_OUT))
    {
        return rate;
    }
    if (pll & AIC_CMU_PLL_USE_M)
    {
        div *= ((pll >> 4) & 3U) + 1;
    }
    rate *= ((pll >> 8) & 0xffU) + 1;
    if (frac & AIC_CMU_FRAC_EN)
    {
        rate += 24000000ULL * (frac & AIC_CMU_FRAC_MASK) / AIC_CMU_FRAC_MASK;
    }
    return (rate + div - 1) / div;
}

/* QSPI and SDMC have a five-bit linear divider. Round up so the device
 * clock never exceeds the requested limit. Return zero if unreachable. */
rt_uint32_t aic_storage_clock_enable(rt_uint32_t reg, rt_uint32_t max_hz)
{
    rt_ubase_t addr = AIC_CMU_BASE + reg;
    rt_uint64_t rate = aic_pll_fra0_rate();
    rt_uint64_t div;

    if (!max_hz)
    {
        return 0;
    }
    div = (rate + max_hz - 1) / max_hz;
    if (div > 32)
    {
        return 0;
    }
    aic_write32(addr, (aic_read32(addr) & ~0x1fU) | (div - 1));
    aic_cmu_enable(addr, AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE);
    return (rate + div - 1) / div;
}

#ifdef BSP_USING_GE
void aic_ge_reset(void)
{
    rt_ubase_t reg = AIC_CMU_BASE + AIC_CMU_GE_REG;
    rt_uint32_t gates = AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE;

    /* Assert reset before releasing GE at PLL_INT1 / 6 (200 MHz). */
    aic_write32(reg, gates | 5U);
    aic_cmu_enable(reg, gates);
}
#endif

#if defined(BSP_USING_AUDIO) || defined(BSP_USING_LVDS1)
/* D21x User Manual 7.1, PLL configuration sequence. Keep the output
 * on OSC24M until the analog circuit has had 200 us to settle. D21x
 * Luban-Lite and Linux both use this delay for the v1.0 CMU. */
static rt_err_t aic_pll_start(rt_ubase_t pll, rt_uint32_t factors, rt_uint32_t frac, rt_uint32_t sdm)
{
    rt_uint32_t value = aic_read32(pll) & ~AIC_CMU_PLL_OUT;
    rt_uint32_t actual;

    aic_write32(pll, value);
    aic_write32(pll, value & ~(AIC_CMU_PLL_ENABLE | AIC_CMU_PLL_SYS_OUT));
    aic_write32(pll, factors);
    aic_write32(pll + AIC_CMU_PLL_CFG_OFFSET, frac);
    aic_write32(pll + AIC_CMU_PLL_SDM_OFFSET, sdm);
    value = factors | AIC_CMU_PLL_ENABLE;
    aic_write32(pll, value);
    rt_hw_us_delay(200);
    value |= AIC_CMU_PLL_SYS_OUT;
    aic_write32(pll, value);
    value |= AIC_CMU_PLL_OUT;
    aic_write32(pll, value);
    actual = aic_read32(pll);
    if ((actual & ~AIC_CMU_PLL_LOCK) != value)
    {
        rt_kprintf("CMU PLL 0x%x: wrote %08x, read %08x\n",
                   (unsigned int)(pll - AIC_CMU_BASE), value, actual);
        aic_write32(pll, factors);
        return -RT_EIO;
    }
    return RT_EOK;
}
#endif

#ifdef BSP_USING_AUDIO
rt_err_t aic_audio_clock_enable(void)
{
    rt_ubase_t pll = AIC_CMU_BASE + AIC_CMU_PLL_FRA1_GEN;
    rt_ubase_t audio = AIC_CMU_BASE + AIC_CMU_AUDIO_REG;
    rt_uint32_t frac = AIC_CMU_FRAC_EN | ((AIC_CMU_FRAC_MASK * 92U + 50U) / 100U);
    rt_uint32_t sdm = (1U << 31) | (2U << 29); /* Mode 2, zero spread step. */
    rt_uint32_t value;

    /* FRA1: 24 MHz / 2 * (81 + 0.92) / 2 = 491.52 MHz.
     * Hold the codec in reset until its 24.576 MHz input is stable. */
    aic_write32(audio, 19U);
    value = AIC_CMU_PLL_REG_GATE | (8U << 24) | AIC_CMU_PLL_USE_M |
            (80U << 8) | (1U << 4) | 1U;
    if (aic_pll_start(pll, value, frac, sdm) != RT_EOK)
    {
        return -RT_EIO;
    }
    aic_cmu_enable(audio, AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE);
    return RT_EOK;
}
#endif

#ifdef BSP_USING_LVDS1
rt_err_t aic_lvds_clock_enable(void)
{
    rt_ubase_t pll = AIC_CMU_BASE + AIC_CMU_PLL_FRA2_GEN;
    rt_uint32_t gates = AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE;
    rt_uint32_t value;

    /* Hold both consumers in reset while changing the display PLL. */
    aic_write32(AIC_CMU_BASE + AIC_CMU_LVDS_REG, gates);
    aic_write32(AIC_CMU_BASE + AIC_CMU_DE_REG, gates | 5U);
    /* D21x manual 7.1.5.5. Default ICP, P=1, N=90, M=2 give
     * 24 MHz / 2 * 91 = 1092 MHz VCO and 364 MHz LVDS serial clock. */
    value = AIC_CMU_PLL_REG_GATE | (8U << 24) | AIC_CMU_PLL_USE_M |
            (90U << 8) | (2U << 4) | 1U;
    if (aic_pll_start(pll, value, 0, 0) != RT_EOK)
    {
        return -RT_EIO;
    }
    /* SCLK / 7 = 52 MHz pixels, PLL_INT1 / 6 = 200 MHz DE. */
    aic_write32(AIC_CMU_BASE + AIC_CMU_DISP_REG, 6U << 4);
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_DE_REG, gates);
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_LVDS_REG, gates);
    return RT_EOK;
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

#ifdef BSP_USING_WDT
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_WDT_REG, AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE);
#endif

#if defined(BSP_USING_RTC) && !defined(RT_USING_SOFT_RTC)
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_RTC_REG, AIC_CMU_BUS_GATE);
#endif

#ifdef BSP_USING_I2C0
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_I2C_REG(0), AIC_CMU_BUS_GATE);
#endif
#ifdef BSP_USING_I2C3
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_I2C_REG(3), AIC_CMU_BUS_GATE);
#endif

#if defined(BSP_USING_GPAI) && defined(RT_USING_ADC_V1)
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_ADCIM_REG, AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE);
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_GPAI_REG, AIC_CMU_BUS_GATE);
#endif

#ifdef BSP_USING_PWM
    /* Divide the board's 1.2 GHz PLL_INT1 by 12 for a 100 MHz PWM clock. */
    rt_ubase_t pwm_clk = AIC_CMU_BASE + AIC_CMU_PWM_REG;

    aic_write32(pwm_clk, (aic_read32(pwm_clk) & ~AIC_CMU_PWM_DIV_MASK) | 11U);
    aic_cmu_enable(pwm_clk, AIC_CMU_BUS_GATE | AIC_CMU_MODULE_GATE);
#endif

#ifdef BSP_USING_CAN0
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_CAN_REG(0), AIC_CMU_BUS_GATE);
#endif
#ifdef BSP_USING_CAN1
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_CAN_REG(1), AIC_CMU_BUS_GATE);
#endif

#if defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA) || defined(BSP_USING_AUDIO)
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_DMA_REG, AIC_CMU_BUS_GATE);
#endif

#ifdef BSP_USING_GMAC0
    /* PLL_INT1 at 1.2 GHz: 25 MHz PHY crystal input and 50 MHz RMII. */
    aic_write32(AIC_CMU_BASE + AIC_CMU_CLK_OUT2, (1U << 16) | 47U);
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_SYSCFG_REG, AIC_CMU_BUS_GATE);
    aic_write32(AIC_CMU_BASE + AIC_CMU_GMAC0_REG, 23U);
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_GMAC0_REG, AIC_CMU_MODULE_GATE | AIC_CMU_BUS_GATE);
#endif

    /* GPIO gates the pin controller used by the pin device and pinmux. */
    aic_cmu_enable(AIC_CMU_BASE + AIC_CMU_GPIO_REG, AIC_CMU_BUS_GATE);
}
