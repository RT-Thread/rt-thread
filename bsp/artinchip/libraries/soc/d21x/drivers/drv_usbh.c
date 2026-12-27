/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * PHY and FIFO setup adapted from CherryUSB port/ehci/usb_glue_aic.c
 * (Copyright (c) 2022, Artinchip Technology Co., Ltd, Apache-2.0).
 */

#include <interrupt.h>
#include <usbh_core.h>
#include "aic_soc.h"
#include "aic_cmu_reg.h"
#include "aic_dma_cache.h"

#define USBH1_BASE    0x10220000UL
#define USBH1_IRQ     IRQ_PLIC(37)
#define USB_PHY_MODE  0x800U
#define USB_PHY_UTMI  (1U << 0)
#define USB_THRESHOLD 0x094U

static void ehci_isr(int vector, void *param)
{
    USBH_IRQHandler(0);
}

void usb_hc_low_level_init(struct usbh_bus *bus)
{
    rt_ubase_t phy = AIC_CMU_BASE + AIC_CMU_USBPHY1_REG;
    rt_ubase_t host = AIC_CMU_BASE + AIC_CMU_USBH1_REG;
    rt_ubase_t base = bus->hcd.reg_base;

    /* Reset both blocks even when tinySPL has already used the port. */
    aic_write32(phy, AIC_CMU_MODULE_GATE);
    aic_write32(host, AIC_CMU_BUS_GATE);
    rt_hw_us_delay(300);
    aic_write32(phy, AIC_CMU_MODULE_GATE | AIC_CMU_RESET_N);
    aic_write32(host, AIC_CMU_BUS_GATE | AIC_CMU_RESET_N);
    rt_hw_us_delay(300);
    aic_write32(base + USB_PHY_MODE, aic_read32(base + USB_PHY_MODE) | USB_PHY_UTMI);
    /* D21x AHB2STBUS_INSREG01 thresholds in words. The high OUT
     * threshold prevents underruns, as in CherryUSB usb_glue_aic.c. */
    aic_write32(base + USB_THRESHOLD, (127U << 16) | 32U);
    rt_hw_interrupt_install(USBH1_IRQ, ehci_isr, RT_NULL, "ehci1");
    rt_hw_interrupt_umask(USBH1_IRQ);
}

void usb_hc_low_level_deinit(struct usbh_bus *bus)
{
    rt_hw_interrupt_mask(USBH1_IRQ);
    aic_write32(AIC_CMU_BASE + AIC_CMU_USBH1_REG, 0);
    aic_write32(AIC_CMU_BASE + AIC_CMU_USBPHY1_REG, 0);
}

/* Only the high-speed controller owns ports enabled by EHCI. */
uint8_t usbh_get_port_speed(struct usbh_bus *bus, const uint8_t port)
{
    return USB_SPEED_HIGH;
}

void usb_dcache_clean(uintptr_t addr, size_t size)
{
    aic_dma_clean((void *)addr, size);
}

void usb_dcache_flush(uintptr_t addr, size_t size)
{
    aic_dma_prepare((void *)addr, size);
}

void usb_dcache_invalidate(uintptr_t addr, size_t size)
{
    aic_dma_complete((void *)addr, size);
}

static int aic_usbh_init(void)
{
    return usbh_initialize(0, USBH1_BASE, RT_NULL);
}
INIT_COMPONENT_EXPORT(aic_usbh_init);
