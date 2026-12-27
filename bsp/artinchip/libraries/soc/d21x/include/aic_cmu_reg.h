/*
 * Copyright (c) 2022, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x CMU peripheral clock gate and reset register layout.
 *
 * Register offsets and fields are derived from the ArtInChip Luban-Lite
 * CMU definitions (bsp/artinchip/include/hal/aic_clk_id.h, Apache-2.0).
 */

#ifndef __AIC_CMU_REG_H__
#define __AIC_CMU_REG_H__

/* Peripheral clock/reset control register offsets from AIC_CMU_BASE. */
#define AIC_CMU_GPIO_REG    0x083CUL
#define AIC_CMU_UART_REG(n) (0x0840UL + (n) * 4UL)

#define AIC_CMU_WDT_REG 0x020CUL

#define AIC_CMU_RTC_REG 0x0908UL

#define AIC_CMU_I2C_REG(n) (0x960U + (n) * 4U)

#define AIC_CMU_ADCIM_REG 0x9a0U
#define AIC_CMU_GPAI_REG  0x9a4U

#define AIC_CMU_PWM_REG      0x990U
#define AIC_CMU_PWM_DIV_MASK 0x1fU

#define AIC_CMU_CAN_REG(n) (0x980U + (n) * 4U)

#define AIC_CMU_PLL_FRA0_GEN 0x020U
#define AIC_CMU_PLL_FRA0_CFG 0x060U
#define AIC_CMU_PLL_OUT      (1U << 20)
#define AIC_CMU_PLL_USE_M    (1U << 19)
#define AIC_CMU_FRAC_EN      (1U << 20)
#define AIC_CMU_FRAC_MASK    0x1ffffU

#define AIC_CMU_AUDIO_REG      0x830U
#define AIC_CMU_PLL_FRA1_GEN   0x024U
#define AIC_CMU_PLL_FRA2_GEN   0x028U
#define AIC_CMU_PLL_CFG_OFFSET 0x040U
#define AIC_CMU_PLL_SDM_OFFSET 0x060U
#define AIC_CMU_PLL_REG_GATE   (1U << 31)
#define AIC_CMU_PLL_SYS_OUT    (1U << 18)
#define AIC_CMU_PLL_LOCK       (1U << 17)
#define AIC_CMU_PLL_ENABLE     (1U << 16)
#define AIC_CMU_DISP_REG       0x220U
#define AIC_CMU_LVDS_REG       0x884U
#define AIC_CMU_GE_REG         0x8c4U
#define AIC_CMU_DE_REG         0x8c0U

#define AIC_CMU_QSPI_REG(n) (0x460U + (n) * 4U)

#define AIC_CMU_SDMC1_REG 0x474U

#define AIC_CMU_USBH1_REG   0x424U
#define AIC_CMU_USBPHY1_REG 0x434U

#define AIC_CMU_DMA_REG 0x410U

#define AIC_CMU_GMAC0_REG  0x440U
#define AIC_CMU_SYSCFG_REG 0x800U
#define AIC_CMU_CLK_OUT2   0x0e8U

/* Common gate and reset bits in peripheral control registers. */
#define AIC_CMU_BUS_GATE    (1U << 12)
#define AIC_CMU_MODULE_GATE (1U << 8)
#define AIC_CMU_RESET_N     (1U << 13)

/* UART function clock divider field, bits [4:0]. */
#define AIC_CMU_UART_DIV_MASK 0x1FU

#endif /* __AIC_CMU_REG_H__ */
