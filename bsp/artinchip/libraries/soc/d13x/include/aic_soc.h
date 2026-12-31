/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AIC_D13X_SOC_H
#define AIC_D13X_SOC_H

#include "aic_io.h"

/* D13x E907 peripheral aperture and interrupt table. */
#define MAX_HANDLERS      128
#define INTC_TYPE         INTC_TYPE_CLIC
#define AIC_CLINT_BASE    0x20000000UL
#define AIC_CLIC_BASE     0x20800000UL
#define AIC_CLINT_FREQ    4000000U
#define AIC_IRQ_VECTOR(n) IRQ_CLIC(n)
#define AIC_WDOG_BASE     0x19000000UL
#define AIC_CMU_BASE      0x18020000UL
#define AIC_GPIO_BASE     0x18700000UL
#define AIC_UART_BASE(n)  (0x18710000UL + (n) * 0x1000UL)
#define AIC_UART_IRQ(n)   (76 + (n))
#define AIC_UART_FREQ     48000000U

void aic_e907_init(void);
void aic_gtc_init(void);
void aic_uart_clock_init(void);

#endif /* AIC_D13X_SOC_H */
