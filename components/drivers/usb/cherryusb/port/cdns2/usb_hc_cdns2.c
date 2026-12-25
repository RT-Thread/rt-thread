/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_hub.h"
#include "usb_cdns2_reg.h"

#if defined(CONFIG_USBHOST_MULT_HC)
#define usb_hc_init           usbh_cdns2_hc_init
#define usb_hc_deinit         usbh_cdns2_hc_deinit
#define usbh_get_frame_number usbh_cdns2_get_frame_number
#define usbh_roothub_control  usbh_cdns2_roothub_control
#define usbh_submit_urb       usbh_cdns2_submit_urb
#define usbh_kill_urb         usbh_cdns2_kill_urb
#define USBH_IRQHandler       usbh_cdns2_irq_handler

int usbh_cdns2_kill_urb(struct usbh_urb *urb);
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
struct usbh_hc_driver cdns2_hc_driver = {
    .driver_name = "cdns2_hcd",
    .driver_desc = "CDNS2 Host Controller",
    .init = usb_hc_init,
    .deinit = usb_hc_deinit,
    .get_frame_number = usbh_get_frame_number,
    .roothub_control = usbh_roothub_control,
    .submit_urb = usbh_submit_urb,
    .kill_urb = usbh_kill_urb,
    .irq_handler = USBH_IRQHandler,
};
#endif
