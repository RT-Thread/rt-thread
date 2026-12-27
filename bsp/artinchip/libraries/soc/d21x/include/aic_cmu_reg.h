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

/* Common gate and reset bits in peripheral control registers. */
#define AIC_CMU_BUS_GATE    (1U << 12)
#define AIC_CMU_MODULE_GATE (1U << 8)
#define AIC_CMU_RESET_N     (1U << 13)

/* UART function clock divider field, bits [4:0]. */
#define AIC_CMU_UART_DIV_MASK 0x1FU

#endif /* __AIC_CMU_REG_H__ */
