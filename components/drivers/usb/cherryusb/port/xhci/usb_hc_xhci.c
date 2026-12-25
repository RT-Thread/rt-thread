/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usb_hc_xhci.h"

#if defined(CONFIG_USBHOST_MULT_HC)
#define usb_hc_init           usbh_xhci_hc_init
#define usb_hc_deinit         usbh_xhci_hc_deinit
#define usbh_get_frame_number usbh_xhci_get_frame_number
#define usbh_roothub_control  usbh_xhci_roothub_control
#define usbh_submit_urb       usbh_xhci_submit_urb
#define usbh_kill_urb         usbh_xhci_kill_urb
#define USBH_IRQHandler       usbh_xhci_irq_handler

int usbh_xhci_kill_urb(struct usbh_urb *urb);
#endif

extern void usb_hc_low_level_init(struct usbh_bus *bus);
extern void usb_hc_low_level_deinit(struct usbh_bus *bus);

int usb_hc_init(struct usbh_bus *bus)
{
    usb_hc_low_level_init(bus);
    return 0;
}

int usb_hc_deinit(struct usbh_bus *bus)
{
    usb_hc_low_level_deinit(bus);
    return 0;
}

uint16_t usbh_get_frame_number(struct usbh_bus *bus)
{
    return 0;
}

int usbh_roothub_control(struct usbh_bus *bus, struct usb_setup_packet *setup, uint8_t *buf)
{
    return -USB_ERR_NOTSUPP;
}

int usbh_submit_urb(struct usbh_urb *urb)
{
    return -USB_ERR_NOTSUPP;
}

int usbh_kill_urb(struct usbh_urb *urb)
{
    return -USB_ERR_NOTSUPP;
}

void USBH_IRQHandler(uint8_t busid)
{
}

#if defined(CONFIG_USBHOST_MULT_HC)
struct usbh_hc_driver xhci_hc_driver = {
    .driver_name = "xhci_hcd",
    .driver_desc = "XHCI Host Controller",
    .init = usb_hc_init,
    .deinit = usb_hc_deinit,
    .get_frame_number = usbh_get_frame_number,
    .roothub_control = usbh_roothub_control,
    .submit_urb = usbh_submit_urb,
    .kill_urb = usbh_kill_urb,
    .irq_handler = USBH_IRQHandler,
};
#endif
