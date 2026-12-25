/*
 * Copyright (c) 2024, Till Harbaum
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBH_XBOX_H
#define USBH_XBOX_H

struct usbh_xbox {
    struct usbh_hubport *hport;
    struct usbh_endpoint *intin;  /* INTR IN endpoint */
    struct usbh_endpoint *intout; /* INTR OUT endpoint */
    struct usbh_urb intin_urb;
    struct usbh_urb intout_urb;

    uint8_t intf; /* interface number */
    uint8_t minor;
};

#ifdef __cplusplus
extern "C" {
#endif

void usbh_xbox_run(struct usbh_xbox *xbox_class);
void usbh_xbox_stop(struct usbh_xbox *xbox_class);

#ifdef __cplusplus
}
#endif

#endif /* USBH_XBOX_H */
