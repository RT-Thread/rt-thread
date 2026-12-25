/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBIPD_H
#define USBIPD_H

#include "usbh_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define USBIPD_BUSID_SIZE 32

struct usbipd_status_info {
    char busid[USBIPD_BUSID_SIZE];
    uint16_t tcp_port;
    bool export_enabled;
    bool imported;
};

/* Start the listener before usbh_initialize(). Pass usbipd_host_event to the
 * Host Core and bind a busid to export an enumerated device. Port 0 uses 3240.
 */
int usbipd_start(uint8_t busid, uint16_t tcp_port);
void usbipd_host_event(uint8_t busid, uint8_t hub_index, uint8_t port, uint8_t intf, uint8_t event);

/* Call from a thread. Unbind withdraws the export and requests client detach. */
int usbipd_bind(const char *busid);
int usbipd_unbind(const char *busid);
/* Read a connected device by zero-based index. Return 1 for an entry or 0 at
 * the end of the list. A successful call also reports the listener port.
 */
int usbipd_get_status(size_t index, struct usbipd_status_info *info);

int usbipd(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* USBIPD_H */
