/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBIP_H
#define USBIP_H

#include "usbh_vhci.h"

#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "lwip/errno.h"

#ifndef CONFIG_USBHOST_VHCI_IO_TIMEOUT
#define CONFIG_USBHOST_VHCI_IO_TIMEOUT 2000U
#endif

#define USBIP_CMD_SUBMIT  0x00000001U
#define USBIP_CMD_UNLINK  0x00000002U
#define USBIP_RET_SUBMIT  0x00000003U
#define USBIP_RET_UNLINK  0x00000004U
#define USBIP_HEADER_SIZE 48
#define USBIP_DIR_OUT     0U
#define USBIP_DIR_IN      1U
#define USBIP_NON_ISO     UINT32_MAX

enum usbip_status {
    USBIP_STATUS_ENOENT = -2,
    USBIP_STATUS_ENODEV = -19,
    USBIP_STATUS_EPIPE = -32,
    USBIP_STATUS_EOVERFLOW = -75,
    USBIP_STATUS_ECONNRESET = -104,
    USBIP_STATUS_ESHUTDOWN = -108,
    USBIP_STATUS_ETIMEDOUT = -110,
};

static inline uint32_t usbip_get_be32(const uint8_t *buf)
{
    return ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
           ((uint32_t)buf[2] << 8) | buf[3];
}

static inline void usbip_put_be32(uint8_t *buf, uint32_t value)
{
    buf[0] = (uint8_t)(value >> 24);
    buf[1] = (uint8_t)(value >> 16);
    buf[2] = (uint8_t)(value >> 8);
    buf[3] = (uint8_t)value;
}

int usbip_import(const char *ipv4, uint16_t tcp_port, const char *busid, struct usbh_vhci_device *device);
void usbip_thread_init(void);
void usbip_thread_cleanup(void);
void usbip_close(int sock);
int usbip_wait(int sock, bool write, uint32_t timeout);
int usbip_recv(int sock, void *buf, size_t len);
int usbip_send(int sock, const void *buf, size_t len);

#endif /* USBIP_H */
