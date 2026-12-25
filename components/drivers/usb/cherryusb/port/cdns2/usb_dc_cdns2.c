/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbd_core.h"
#include "usb_cdns2_reg.h"

extern void usb_dc_low_level_init(uint8_t busid);
extern void usb_dc_low_level_deinit(uint8_t busid);

int usb_dc_init(uint8_t busid)
{
    usb_dc_low_level_init(busid);
    return 0;
}

int usb_dc_deinit(uint8_t busid)
{
    usb_dc_low_level_deinit(busid);

    return 0;
}

int usbd_set_address(uint8_t busid, const uint8_t addr)
{
    /* The controller handles SET_ADDRESS and its status handshake. */
    (void)busid;
    (void)addr;
    return 0;
}

int usbd_set_remote_wakeup(uint8_t busid)
{
    (void)busid;
    return -USB_ERR_NOTSUPP;
}

uint8_t usbd_get_port_speed(uint8_t busid)
{
    return 0;
}

int usbd_ep_open(uint8_t busid, const struct usb_endpoint_descriptor *ep)
{
    return 0;
}

int usbd_ep_close(uint8_t busid, const uint8_t ep)
{
    return 0;
}

int usbd_ep_set_stall(uint8_t busid, const uint8_t ep)
{
    return 0;
}

int usbd_ep_clear_stall(uint8_t busid, const uint8_t ep)
{
    return 0;
}

int usbd_ep_is_stalled(uint8_t busid, const uint8_t ep, uint8_t *stalled)
{
    return 0;
}

int usbd_ep_start_write(uint8_t busid, const uint8_t ep, const uint8_t *data, uint32_t data_len)
{
    return -1;
}

int usbd_ep_start_read(uint8_t busid, const uint8_t ep, uint8_t *data, uint32_t data_len)
{
    return -1;
}

void USBD_IRQHandler(uint8_t busid)
{
}
