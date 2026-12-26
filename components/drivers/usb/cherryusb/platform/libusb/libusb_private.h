/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef CHERRYUSB_LIBUSB_PRIVATE_H
#define CHERRYUSB_LIBUSB_PRIVATE_H

#include "libusb.h"
#include "usbh_core.h"

struct libusb_context {
    usb_osal_mutex_t mutex;
    usb_osal_sem_t event_sem;
    usb_osal_sem_t exit_sem;
    usb_slist_t handles;
    usb_dlist_t requests;
    bool stopping;
};

struct libusb_device {
    unsigned int refcount;
    struct usb_device_descriptor device_desc;
    uint8_t config_index;
    uint16_t config_len;
    uint8_t config_desc[];
};

struct libusb_device_handle {
    usb_slist_t node;
    libusb_context *ctx;
    struct usbh_hubport *hport;
    bool claimed[CONFIG_USBHOST_MAX_INTERFACES];
};

struct libusb_endpoint {
    struct usbh_endpoint *ep;
    int intf;
};

struct libusb_endpoint libusb_find_endpoint(libusb_device_handle *dev_handle, uint8_t endpoint, uint8_t type);
void libusb_event_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV);
void libusb_disconnect(libusb_context *ctx, struct usbh_hubport *hport);
bool libusb_interface_busy(libusb_device_handle *dev_handle, int intf);

#endif
