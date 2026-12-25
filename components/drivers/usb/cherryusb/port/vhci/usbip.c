/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbip.h"

#define USBIP_VERSION        0x0111U
#define USBIP_TCP_PORT       3240U
#define USBIP_OP_REQ_IMPORT  0x8003U
#define USBIP_OP_REP_IMPORT  0x0003U
#define USBIP_OP_REQ_DEVLIST 0x8005U
#define USBIP_OP_REP_DEVLIST 0x0005U
#define USBIP_PATH_SIZE      256
#define USBIP_DEVICE_SIZE    312
#define USBIP_INTERFACE_SIZE 4

static uint16_t usbip_get_be16(const uint8_t *buf)
{
    return (uint16_t)(((uint16_t)buf[0] << 8) | buf[1]);
}

int usbip_wait(int sock, bool write, uint32_t timeout)
{
    struct timeval tv;
    fd_set fds;
    int ret;

    tv.tv_sec = timeout / 1000U;
    tv.tv_usec = (timeout % 1000U) * 1000U;
    FD_ZERO(&fds);
    FD_SET(sock, &fds);
    ret = lwip_select(sock + 1, write ? NULL : &fds, write ? &fds : NULL, NULL, &tv);
    if (ret < 0) {
        return -USB_ERR_IO;
    }

    return ret;
}

void usbip_close(int sock)
{
    lwip_close(sock);
}

void usbip_thread_init(void)
{
    lwip_socket_thread_init();
}

void usbip_thread_cleanup(void)
{
    lwip_socket_thread_cleanup();
}

static int usbip_connect(const char *ipv4, uint16_t tcp_port)
{
    struct sockaddr_in addr = { 0 };
    int nonblocking = 1;
    int sock;
    int ret;

    addr.sin_family = AF_INET;
    addr.sin_port = lwip_htons(tcp_port ? tcp_port : USBIP_TCP_PORT);
    if (!ipv4 || lwip_inet_pton(AF_INET, ipv4, &addr.sin_addr) != 1) {
        return -USB_ERR_INVAL;
    }

    sock = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock < 0) {
        return -USB_ERR_IO;
    }

    if (lwip_ioctl(sock, FIONBIO, &nonblocking) < 0) {
        usbip_close(sock);
        return -USB_ERR_IO;
    }

    ret = lwip_connect(sock, (const struct sockaddr *)&addr, sizeof(addr));
    if (ret < 0) {
        int status;
        socklen_t len = sizeof(status);

        if (errno != EINPROGRESS) {
            usbip_close(sock);
            return -USB_ERR_NOTCONN;
        }

        ret = usbip_wait(sock, true, CONFIG_USBHOST_VHCI_IO_TIMEOUT);
        if (ret <= 0 || lwip_getsockopt(sock, SOL_SOCKET, SO_ERROR, &status, &len) < 0 || status != 0) {
            usbip_close(sock);
            return ret == 0 ? -USB_ERR_TIMEOUT : -USB_ERR_NOTCONN;
        }
    }

    return sock;
}

/* Return zero only for a nonblocking read that would wait. */
int usbip_recv(int sock, void *buf, size_t len)
{
    int ret = lwip_recv(sock, buf, len, 0);

    if (ret > 0) {
        return ret;
    }
    if (ret == 0) {
        return -USB_ERR_NOTCONN;
    }

    return (errno == EWOULDBLOCK || errno == EAGAIN) ? 0 : -USB_ERR_IO;
}

static int usbip_transfer(int sock, void *in, const void *out, size_t len)
{
    uint32_t start = sys_now();
    size_t offset = 0;

    while (offset < len) {
        uint32_t elapsed = sys_now() - start;
        int ret;

        if (elapsed >= CONFIG_USBHOST_VHCI_IO_TIMEOUT) {
            return -USB_ERR_TIMEOUT;
        }

        ret = usbip_wait(sock, out != NULL, CONFIG_USBHOST_VHCI_IO_TIMEOUT - elapsed);
        if (ret <= 0) {
            return ret == 0 ? -USB_ERR_TIMEOUT : ret;
        }

        if (out) {
            ret = lwip_send(sock, (const uint8_t *)out + offset, len - offset, 0);
            if (ret < 0) {
                if (errno == EWOULDBLOCK || errno == EAGAIN) {
                    continue;
                }
                return -USB_ERR_IO;
            }
        } else {
            ret = usbip_recv(sock, (uint8_t *)in + offset, len - offset);
            if (ret < 0) {
                return ret;
            }
        }

        offset += (size_t)ret;
    }

    return 0;
}

int usbip_send(int sock, const void *buf, size_t len)
{
    return usbip_transfer(sock, NULL, buf, len);
}

static int usbip_recv_exact(int sock, void *buf, size_t len)
{
    return usbip_transfer(sock, buf, NULL, len);
}

static int usbip_operation(int sock, uint16_t request, uint16_t reply, const char *busid)
{
    uint8_t header[8 + USBH_VHCI_BUSID_SIZE] = { 0 };
    size_t len = 8;
    int ret;

    usbip_put_be32(header, (USBIP_VERSION << 16) | request);
    if (busid) {
        memcpy(header + 8, busid, strlen(busid));
        len += USBH_VHCI_BUSID_SIZE;
    }

    ret = usbip_send(sock, header, len);
    if (ret < 0) {
        return ret;
    }

    ret = usbip_recv_exact(sock, header, 8);
    if (ret < 0) {
        return ret;
    }

    if (usbip_get_be16(header) != USBIP_VERSION || usbip_get_be16(header + 2) != reply) {
        return -USB_ERR_IO;
    }

    return usbip_get_be32(header + 4) == 0 ? 0 : -USB_ERR_NODEV;
}

static int usbip_recv_device(int sock, struct usbh_vhci_device *device)
{
    uint8_t data[USBIP_DEVICE_SIZE];
    const uint8_t *desc = data + USBIP_PATH_SIZE + USBH_VHCI_BUSID_SIZE;
    int ret = usbip_recv_exact(sock, data, sizeof(data));

    if (ret < 0) {
        return ret;
    }
    if (!memchr(data + USBIP_PATH_SIZE, '\0', USBH_VHCI_BUSID_SIZE)) {
        return -USB_ERR_IO;
    }

    memcpy(device->busid, data + USBIP_PATH_SIZE, sizeof(device->busid));
    device->busnum = usbip_get_be32(desc);
    device->devnum = usbip_get_be32(desc + 4);
    device->speed = usbip_get_be32(desc + 8);
    device->vid = usbip_get_be16(desc + 12);
    device->pid = usbip_get_be16(desc + 14);
    device->bcd_device = usbip_get_be16(desc + 16);
    device->device_class = desc[18];
    device->device_subclass = desc[19];
    device->device_protocol = desc[20];
    device->configuration_value = desc[21];
    device->num_configurations = desc[22];
    device->num_interfaces = desc[23];
    return 0;
}

int usbip_import(const char *ipv4, uint16_t tcp_port, const char *busid, struct usbh_vhci_device *device)
{
    int sock;
    int ret;

    if (!busid || !busid[0] || strlen(busid) >= USBH_VHCI_BUSID_SIZE) {
        return -USB_ERR_INVAL;
    }

    sock = usbip_connect(ipv4, tcp_port);
    if (sock < 0) {
        return sock;
    }

    ret = usbip_operation(sock, USBIP_OP_REQ_IMPORT, USBIP_OP_REP_IMPORT, busid);
    if (ret == 0) {
        ret = usbip_recv_device(sock, device);
    }
    if (ret == 0 && strcmp(busid, device->busid) != 0) {
        ret = -USB_ERR_IO;
    }
    if (ret < 0) {
        usbip_close(sock);
        return ret;
    }

    return sock;
}

int usbh_vhci_list(const char *ipv4, uint16_t tcp_port, usbh_vhci_device_callback_t callback, void *arg)
{
    struct usbh_vhci_device device;
    uint8_t data[USBIP_INTERFACE_SIZE];
    uint32_t count = 0;
    int sock;
    int ret;

    if (!callback) {
        return -USB_ERR_INVAL;
    }

    sock = usbip_connect(ipv4, tcp_port);
    if (sock < 0) {
        return sock;
    }

    ret = usbip_operation(sock, USBIP_OP_REQ_DEVLIST, USBIP_OP_REP_DEVLIST, NULL);
    if (ret == 0) {
        ret = usbip_recv_exact(sock, data, sizeof(data));
        if (ret == 0) {
            count = usbip_get_be32(data);
        }
    }

    for (uint32_t i = 0; i < count && ret == 0; i++) {
        ret = usbip_recv_device(sock, &device);
        if (ret < 0) {
            break;
        }

        for (uint16_t j = 0; j < device.num_interfaces && ret == 0; j++) {
            ret = usbip_recv_exact(sock, data, sizeof(data));
        }
        if (ret == 0) {
            ret = callback(&device, arg);
        }
    }

    usbip_close(sock);
    return ret;
}
