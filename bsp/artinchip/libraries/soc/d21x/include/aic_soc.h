/*
 * Copyright (c) 2026, RT-Thread Development Team
 * SPDX-License-Identifier: Apache-2.0
 * D21x addresses and raw interrupt IDs from Luban-Lite sys/d21x.
 */
#ifndef __AIC_SOC_H__
#define __AIC_SOC_H__

#include <stdint.h>

#define AIC_DRAM_BASE 0x40000000UL

#define AIC_CMU_BASE            0x18020000UL
#define AIC_CMU_UART(n)         (AIC_CMU_BASE + 0x0840UL + (n) * 4UL)
#define AIC_CMU_UART0           AIC_CMU_UART(0)
#define AIC_GPIO_BASE           0x18700000UL
#define AIC_GPIO_GROUP_COUNT    7U
#define AIC_GPIO_PINS_PER_GROUP 32U
#define AIC_GPIO_FUNC0          (AIC_GPIO_BASE + 0x80UL)
#define AIC_GPIO_FUNC1          (AIC_GPIO_BASE + 0x84UL)
#define AIC_UART0_PINMUX_FUNC0  0x35U
#define AIC_UART0_PINMUX_FUNC1  0x335U
#define AIC_QSPI0_BASE          0x10400000UL

#define AIC_UART_BASE(n) (0x18710000UL + (n) * 0x1000UL)
#define AIC_UART0_BASE   AIC_UART_BASE(0)

#define AIC_PLIC_BASE  0x20000000UL
#define AIC_CLINT_BASE 0x24000000UL

#define AIC_UART_IRQ(n) (76 + (n))
#define AIC_UART0_IRQ   AIC_UART_IRQ(0)
#define AIC_QSPI0_IRQ   44

struct aic_device_resource
{
    uintptr_t base;
    uintptr_t clock;
    uintptr_t reset;
    int irq;
};

#define AIC_UART_RESOURCE(n) \
    { AIC_UART_BASE(n), AIC_CMU_UART(n), AIC_CMU_UART(n), AIC_UART_IRQ(n) }
#define AIC_UART0_RESOURCE AIC_UART_RESOURCE(0)

void aic_soc_init(void);
void aic_clock_init(void);
void aic_interrupt_init(void);
void aic_pinmux_uart0(void);

static inline uint32_t aic_read32(uintptr_t address)
{
    return *(volatile uint32_t *)address;
}

static inline void aic_write32(uintptr_t address, uint32_t value)
{
    *(volatile uint32_t *)address = value;
}

#endif /* __AIC_SOC_H__ */
