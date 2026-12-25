/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef __USB_XHCI_PRIV_H__
#define __USB_XHCI_PRIV_H__

#include "usbh_core.h"
#include "usbh_hub.h"
#include "usb_xhci_reg.h"

/* hcor_offset is CAPLENGTH in bytes, cached per controller by the HCD. */
#define XHCI_HCCR     ((struct xhci_hccr *)(uintptr_t)(bus->hcd.reg_base + CONFIG_USB_XHCI_HCCR_OFFSET))
#define XHCI_HCOR     ((struct xhci_hcor *)(uintptr_t)(bus->hcd.reg_base + CONFIG_USB_XHCI_HCCR_OFFSET + g_xhci_hcd[bus->hcd.hcd_id].hcor_offset))
#define XHCI_RUNTIME  ((struct xhci_runtime_regs *)((uintptr_t)XHCI_HCCR + g_xhci_hcd[bus->hcd.hcd_id].rtsoff))
#define XHCI_DOORBELL ((struct xhci_doorbell_regs *)((uintptr_t)XHCI_HCCR + g_xhci_hcd[bus->hcd.hcd_id].dboff))
#define XHCI_VTIO     ((struct xhci_vtio_regs *)((uintptr_t)XHCI_HCCR + (XHCI_HCCR->vtiosoff & XHCI_VTIOSOFF_MASK)))

#endif
