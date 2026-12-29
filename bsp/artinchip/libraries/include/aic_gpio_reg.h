/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * ArtInChip GPIO register layout.
 *
 * Derived from the ArtInChip Luban-Lite HAL
 * (bsp/artinchip/hal/gpio/aic_hal_gpio.c, Apache-2.0).
 */

#ifndef __AIC_GPIO_REG_H__
#define __AIC_GPIO_REG_H__

#define AIC_GPIO_GROUP_STRIDE   0x100U
#define AIC_GPIO_PIN_CFG_OFFSET 0x80U
#define AIC_GPIO_IN_STAT_OFFSET 0x00U
#define AIC_GPIO_IRQ_EN_OFFSET  0x08U
#define AIC_GPIO_IRQ_STA_OFFSET 0x0CU
#define AIC_GPIO_OUT_CLR_OFFSET 0x10U
#define AIC_GPIO_OUT_SET_OFFSET 0x14U

#define AIC_GPIO_PIN_FUNC_MASK   0x0FU
#define AIC_GPIO_PIN_DRIVE_SHIFT 4
#define AIC_GPIO_PIN_DRIVE_MASK  (0x7U << AIC_GPIO_PIN_DRIVE_SHIFT)
#define AIC_GPIO_PIN_PULL_SHIFT  8
#define AIC_GPIO_PIN_PULL_MASK   (0x3U << AIC_GPIO_PIN_PULL_SHIFT)
#define AIC_GPIO_PIN_IRQ_SHIFT   12
#define AIC_GPIO_PIN_IRQ_MASK    (7U << AIC_GPIO_PIN_IRQ_SHIFT)
#define AIC_GPIO_PIN_DIR_SHIFT   16
#define AIC_GPIO_PIN_DIR_MASK    (0x3U << AIC_GPIO_PIN_DIR_SHIFT)

#define AIC_GPIO_PIN_PULL_NONE  0U
#define AIC_GPIO_PIN_PULL_UP    3U
#define AIC_GPIO_PIN_PULL_DOWN  2U
#define AIC_GPIO_PIN_DIR_INPUT  1U
#define AIC_GPIO_PIN_DIR_OUTPUT 2U

#endif /* __AIC_GPIO_REG_H__ */
