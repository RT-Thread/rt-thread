/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "fparameters.h"
#include "fcache.h"
#include "fcpu_info.h"
#include "finterrupt.h"

#define PHYTIUM_XHCI_IRQ_PRIO 13U

#if PHYTIUM_XHCI_IRQ_PRIO < CONFIG_FREERTOS_MAX_API_CALL_INTERRUPT_PRIORITIES
#error "xHCI IRQ priority must allow FreeRTOS FromISR calls"
#endif

#ifndef CONFIG_USB_DCACHE_ENABLE
#error "USB DCACHE must be enabled on Phytium"
#endif

uintptr_t usb_get_xhci_regbase(uint8_t id)
{
    switch (id) {
        case FUSB3_ID_0:
            return FUSB3_0_BASE_ADDR + FUSB3_XHCI_OFFSET;
        case FUSB3_ID_1:
            return FUSB3_1_BASE_ADDR + FUSB3_XHCI_OFFSET;
        default:
            return 0;
    }
}

static uint32_t phytium_xhci_irq(struct usbh_bus *bus)
{
    switch (bus->hcd.reg_base + CONFIG_USB_XHCI_HCCR_OFFSET) {
        case FUSB3_0_BASE_ADDR + FUSB3_XHCI_OFFSET:
            return FUSB3_0_IRQ_NUM;
        case FUSB3_1_BASE_ADDR + FUSB3_XHCI_OFFSET:
            return FUSB3_1_IRQ_NUM;
        default:
            return 0;
    }
}

static void phytium_xhci_irq_handler(s32 vector, void *param)
{
    struct usbh_bus *bus = param;

    (void)vector;
    USBH_IRQHandler(bus->busid);
}

void usb_hc_low_level_init(struct usbh_bus *bus)
{
    uint32_t irq = phytium_xhci_irq(bus);
    uint32_t cpu;

    if (!irq) {
        return;
    }

    InterruptMask(irq);
    GetCpuId(&cpu);
    InterruptSetTargetCpus(irq, cpu);
    InterruptSetPriority(irq, PHYTIUM_XHCI_IRQ_PRIO);
    InterruptInstall(irq, phytium_xhci_irq_handler, bus, "xhci");
    InterruptUmask(irq);
}

void usb_hc_low_level_deinit(struct usbh_bus *bus)
{
    InterruptMask(phytium_xhci_irq(bus));
}

#ifdef CONFIG_USB_DCACHE_ENABLE
void usb_dcache_clean(uintptr_t addr, size_t size)
{
    FCacheDCacheFlushRange(addr, size);
}

void usb_dcache_invalidate(uintptr_t addr, size_t size)
{
    FCacheDCacheInvalidateRange(addr, size);
}

void usb_dcache_flush(uintptr_t addr, size_t size)
{
    FCacheDCacheFlushRange(addr, size);
}
#endif
