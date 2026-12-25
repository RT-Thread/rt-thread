/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBH_VHCI_H
#define USBH_VHCI_H

#include "usbh_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBH_VHCI_BUSID_SIZE 32

struct usbh_vhci_device {
    char busid[USBH_VHCI_BUSID_SIZE];
    uint32_t busnum;
    uint32_t devnum;
    uint32_t speed;
    uint16_t vid;
    uint16_t pid;
    uint16_t bcd_device;
    uint8_t device_class;
    uint8_t device_subclass;
    uint8_t device_protocol;
    uint8_t configuration_value;
    uint8_t num_configurations;
    uint8_t num_interfaces;
};

/* A nonzero callback result stops the query and is returned to the caller. */
typedef int (*usbh_vhci_device_callback_t)(const struct usbh_vhci_device *device, void *arg);

extern const struct usbh_hc_driver vhci_hc_driver;

/* tcp_port == 0 selects TCP port 3240. ipv4 is a dotted-decimal address. */
int usbh_vhci_list(const char *ipv4, uint16_t tcp_port, usbh_vhci_device_callback_t callback, void *arg);

/* port is a 1-based local root port. remote_busid is the server's device name. */
int usbh_vhci_attach(uint8_t busid, uint8_t port, const char *ipv4, uint16_t tcp_port, const char *remote_busid);

/* Queue removal of the imported device. CherryUSB reports disconnection asynchronously. */
int usbh_vhci_detach(uint8_t busid, uint8_t port);

int usbip(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* USBH_VHCI_H */
