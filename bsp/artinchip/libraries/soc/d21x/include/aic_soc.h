/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x SoC memory map, interrupt resources and MMIO accessors.
 * Addresses and interrupt IDs are derived from Luban-Lite
 * bsp/artinchip/sys/d21x.
 */

#ifndef __AIC_SOC_H__
#define __AIC_SOC_H__

#include <rthw.h>
#include <cpuport.h>

#define AIC_CMU_BASE            0x18020000UL
#define AIC_GPIO_BASE           0x18700000UL
#define AIC_GPIO_GROUP_COUNT    7U
#define AIC_GPIO_PINS_PER_GROUP 32U
#define AIC_UART_BASE(n)        (0x18710000UL + (n) * 0x1000UL)

#define AIC_I2C_BASE(n) (0x19220000UL + (n) * 0x1000UL)

#define AIC_CAN_BASE(n) (0x19230000UL + (n) * 0x1000UL)

#define AIC_PLIC_BASE  0x20000000UL
#define AIC_CLINT_BASE 0x24000000UL

/* D21x interrupt table lists GPIO groups A through F. */
#define AIC_GPIO_IRQ_GROUPS 6U
#define AIC_GPIO_IRQ(n)     (68 + (n))
#define AIC_UART_IRQ(n) (76 + (n))

struct aic_device_resource
{
    rt_ubase_t base;
    int irq;
};

#define AIC_UART_RESOURCE(n) { AIC_UART_BASE(n), AIC_UART_IRQ(n) }

void aic_soc_init(void);
void aic_clock_init(void);
void aic_ge_reset(void);
rt_err_t aic_audio_clock_enable(void);
rt_err_t aic_lvds_clock_enable(void);
rt_uint32_t aic_storage_clock_enable(rt_uint32_t reg, rt_uint32_t max_hz);
void aic_interrupt_init(void);

/* Order device accesses. The loader must leave MMIO non-cacheable. */
rt_inline rt_uint32_t aic_read32(rt_ubase_t address)
{
    rt_uint32_t value;

    rt_hw_barrier();
    value = HWREG32(address);
    rt_hw_barrier();
    return value;
}

rt_inline void aic_write32(rt_ubase_t address, rt_uint32_t value)
{
    rt_hw_barrier();
    HWREG32(address) = value;
    rt_hw_barrier();
}

#endif /* __AIC_SOC_H__ */
