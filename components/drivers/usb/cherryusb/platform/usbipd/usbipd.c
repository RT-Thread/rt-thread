/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbipd.h"

#include "lwip/errno.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"

#ifndef CONFIG_USBHOST_USBIPD_URBS
#define CONFIG_USBHOST_USBIPD_URBS 32
#endif

#ifndef CONFIG_USBHOST_USBIPD_MAX_TRANSFER
#define CONFIG_USBHOST_USBIPD_MAX_TRANSFER (4 * 1024)
#endif

#ifndef CONFIG_USBHOST_USBIPD_PRIO
#define CONFIG_USBHOST_USBIPD_PRIO (CONFIG_USBHOST_PSC_PRIO - 2)
#endif

#ifndef CONFIG_USBHOST_USBIPD_STACKSIZE
#define CONFIG_USBHOST_USBIPD_STACKSIZE 4096
#endif

#define USBIPD_TCP_PORT    3240
#define USBIPD_VERSION     0x0111U
#define USBIPD_REQ_IMPORT  0x8003U
#define USBIPD_REP_IMPORT  0x0003U
#define USBIPD_REQ_DEVLIST 0x8005U
#define USBIPD_REP_DEVLIST 0x0005U
#define USBIPD_CMD_SUBMIT  1U
#define USBIPD_CMD_UNLINK  2U
#define USBIPD_RET_SUBMIT  3U
#define USBIPD_RET_UNLINK  4U
#define USBIPD_HEADER_SIZE 48
#define USBIPD_DEVICE_SIZE 312
#define USBIPD_PATH_SIZE   256
#define USBIPD_TIMEOUT_MS  2000U
#define USBIPD_POLL_US     5000U
#define USBIPD_DIR_IN      1U
/* Reserve a slot for an unplugged device until its client session closes. */
#define USBIPD_MAX_DEVICES (1 + CONFIG_USBHOST_MAX_RHPORTS + CONFIG_USBHOST_MAX_EXTHUBS * CONFIG_USBHOST_MAX_EHPORTS)

enum usbipd_status {
    USBIPD_EIO = -5,
    USBIPD_ENOMEM = -12,
    USBIPD_EBUSY = -16,
    USBIPD_ENODEV = -19,
    USBIPD_EINVAL = -22,
    USBIPD_EPIPE = -32,
    USBIPD_EOVERFLOW = -75,
    USBIPD_ECONNRESET = -104,
    USBIPD_ESHUTDOWN = -108,
    USBIPD_ETIMEDOUT = -110,
};

struct usbipd_buffer {
    USB_MEM_ALIGNX struct usb_setup_packet setup;
    USB_MEM_ALIGNX uint8_t data[USB_ALIGN_UP(CONFIG_USBHOST_USBIPD_MAX_TRANSFER, CONFIG_USB_ALIGN_SIZE)];
};

struct usbipd_request {
    usb_dlist_t node;
    struct usbh_urb urb;
    struct usbipd_buffer *buffer;
    uint32_t seqnum;
    uint32_t length;
    uint8_t address;
    bool used;
    bool submitted;
    volatile bool done;
    int status;
};

static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX struct usbipd_buffer g_buffers[CONFIG_USBHOST_USBIPD_URBS];

struct usbipd_device {
    struct usbh_hubport *hport;
    uint8_t hub_index;
    uint8_t port;
    char name[USBIPD_BUSID_SIZE];
    bool bound;
    uint8_t alt[CONFIG_USBHOST_MAX_INTERFACES];
};

struct usbipd_device_info {
    uint8_t device[USBIPD_DEVICE_SIZE];
    uint8_t interfaces[CONFIG_USBHOST_MAX_INTERFACES][4];
};

static struct {
    usb_osal_mutex_t lock;
    struct usbipd_device *active;
    uint8_t busid;
    uint16_t tcp_port;
    int listener;
    int peer;
    uint32_t devid;
    bool ready;
    bool detached;
    struct usbipd_device devices[USBIPD_MAX_DEVICES];
    struct usbipd_device_info device_list[USBIPD_MAX_DEVICES];
    usb_dlist_t requests;
    struct usbipd_request slots[CONFIG_USBHOST_USBIPD_URBS];
} g_usbipd;

static uint16_t usbipd_get_le16(const uint8_t *buf)
{
    return (uint16_t)(buf[0] | ((uint16_t)buf[1] << 8));
}

static uint32_t usbipd_get_be32(const uint8_t *buf)
{
    return ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
           ((uint32_t)buf[2] << 8) | buf[3];
}

static void usbipd_put_be16(uint8_t *buf, uint16_t value)
{
    buf[0] = (uint8_t)(value >> 8);
    buf[1] = (uint8_t)value;
}

static void usbipd_put_be32(uint8_t *buf, uint32_t value)
{
    usbipd_put_be16(buf, (uint16_t)(value >> 16));
    usbipd_put_be16(buf + 2, (uint16_t)value);
}

/* The sockets are nonblocking. With both buffers NULL, discard incoming bytes. */
static int usbipd_io(int sock, void *in, const void *out, size_t length)
{
    uint8_t discard[256];
    uint32_t start = sys_now();
    size_t offset = 0;

    while (offset < length) {
        uint32_t elapsed = sys_now() - start;
        struct timeval tv;
        fd_set fds;
        int ret;

        if (elapsed >= USBIPD_TIMEOUT_MS) {
            return -USB_ERR_TIMEOUT;
        }

        uint32_t remaining = USBIPD_TIMEOUT_MS - elapsed;
        tv.tv_sec = remaining / 1000;
        tv.tv_usec = (remaining % 1000) * 1000;
        FD_ZERO(&fds);
        FD_SET(sock, &fds);
        ret = lwip_select(sock + 1, out ? NULL : &fds, out ? &fds : NULL, NULL, &tv);
        if (ret <= 0) {
            return ret == 0 ? -USB_ERR_TIMEOUT : -USB_ERR_IO;
        }

        if (out) {
            ret = lwip_send(sock, (const uint8_t *)out + offset, length - offset, 0);
        } else if (in) {
            ret = lwip_recv(sock, (uint8_t *)in + offset, length - offset, 0);
        } else {
            ret = lwip_recv(sock, discard, MIN(length - offset, sizeof(discard)), 0);
        }
        if (ret < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            continue;
        }
        if (ret <= 0) {
            return -USB_ERR_NOTCONN;
        }

        offset += (size_t)ret;
    }

    return 0;
}

static int usbipd_status(int status)
{
    switch (status) {
        case 0:
            return 0;
        case -USB_ERR_NOMEM:
            return USBIPD_ENOMEM;
        case -USB_ERR_INVAL:
            return USBIPD_EINVAL;
        case -USB_ERR_NODEV:
        case -USB_ERR_NOTCONN:
            return USBIPD_ENODEV;
        case -USB_ERR_BUSY:
            return USBIPD_EBUSY;
        case -USB_ERR_STALL:
            return USBIPD_EPIPE;
        case -USB_ERR_BABBLE:
            return USBIPD_EOVERFLOW;
        case -USB_ERR_SHUTDOWN:
            return USBIPD_ESHUTDOWN;
        case -USB_ERR_TIMEOUT:
            return USBIPD_ETIMEDOUT;
        default:
            return USBIPD_EIO;
    }
}

static int usbipd_reply(uint32_t command, uint32_t seqnum, int status, uint32_t length, const uint8_t *data)
{
    uint8_t header[USBIPD_HEADER_SIZE] = { 0 };
    int ret;

    usbipd_put_be32(header, command);
    usbipd_put_be32(header + 4, seqnum);
    usbipd_put_be32(header + 20, (uint32_t)status);
    if (command == USBIPD_RET_SUBMIT) {
        usbipd_put_be32(header + 24, length);
        usbipd_put_be32(header + 32, UINT32_MAX);
    }

    ret = usbipd_io(g_usbipd.peer, NULL, header, sizeof(header));
    if (ret == 0 && data && length) {
        ret = usbipd_io(g_usbipd.peer, NULL, data, length);
    }
    return ret;
}

static void usbipd_complete(void *arg, int nbytes)
{
    struct usbipd_request *request = arg;

    request->status = nbytes < 0 ? usbipd_status(nbytes) : 0;
    request->done = true;
}

static void usbipd_release(struct usbipd_request *request)
{
    usb_dlist_remove(&request->node);
    request->used = false;
}

static int usbipd_cancel(struct usbipd_request *request)
{
    /* Some HCDs retain resources after completion until the URB is killed. */
    if (request->urb.hcpriv || (request->submitted && !request->done)) {
        int ret;

        if (!g_usbipd.active || !g_usbipd.active->hport) {
            return -USB_ERR_NOTCONN;
        }
        ret = usbh_kill_urb(&request->urb);

        if (ret < 0 && (request->urb.hcpriv || !request->done)) {
            return ret;
        }
    }
    return 0;
}

static void usbipd_reset_toggle(struct usbh_hubport *hport, uint8_t first_intf, uint8_t end_intf, int address)
{
    for (uint8_t i = first_intf; i < end_intf; i++) {
        struct usbh_interface_altsetting *alt = &hport->config.intf[i].altsetting[g_usbipd.active->alt[i]];

        for (uint8_t j = 0; j < alt->intf_desc.bNumEndpoints; j++) {
            if (address < 0 || alt->ep[j].ep_desc.bEndpointAddress == address) {
                alt->ep[j].data_toggle = 0;
            }
        }
    }
}

static struct usbh_endpoint *usbipd_find_ep(struct usbh_hubport *hport, uint8_t address, uint8_t *intf)
{
    for (uint8_t i = 0; i < hport->config.config_desc.bNumInterfaces; i++) {
        struct usbh_interface_altsetting *alt = &hport->config.intf[i].altsetting[g_usbipd.active->alt[i]];

        for (uint8_t j = 0; j < alt->intf_desc.bNumEndpoints; j++) {
            if (alt->ep[j].ep_desc.bEndpointAddress == address) {
                *intf = i;
                return &alt->ep[j];
            }
        }
    }
    return NULL;
}

static int usbipd_validate_control(struct usbh_hubport *hport, const struct usb_setup_packet *setup)
{
    if (setup->bmRequestType == USB_REQUEST_RECIPIENT_DEVICE) {
        if (setup->bRequest == USB_REQUEST_SET_ADDRESS) {
            return USBIPD_EPIPE;
        }
        if (setup->bRequest == USB_REQUEST_SET_CONFIGURATION &&
            (setup->wValue != hport->config.config_desc.bConfigurationValue || setup->wIndex || setup->wLength)) {
            return USBIPD_EPIPE;
        }
    } else if (setup->bmRequestType == USB_REQUEST_RECIPIENT_INTERFACE && setup->bRequest == USB_REQUEST_SET_INTERFACE) {
        if (setup->wIndex >= hport->config.config_desc.bNumInterfaces ||
            setup->wValue >= CONFIG_USBHOST_MAX_INTF_ALTSETTINGS ||
            !hport->config.intf[setup->wIndex].altsetting[setup->wValue].intf_desc.bLength || setup->wLength) {
            return USBIPD_EPIPE;
        }
    }

    return 0;
}

/* Endpoint state changes must wait for older physical transfers to finish. */
static bool usbipd_control_affects(struct usbh_hubport *hport, const struct usb_setup_packet *setup, uint8_t address)
{
    if (setup->bmRequestType == USB_REQUEST_RECIPIENT_DEVICE && setup->bRequest == USB_REQUEST_SET_CONFIGURATION) {
        return true;
    }

    if (setup->bmRequestType == USB_REQUEST_RECIPIENT_ENDPOINT &&
        setup->bRequest == USB_REQUEST_CLEAR_FEATURE && setup->wValue == USB_FEATURE_ENDPOINT_HALT) {
        return setup->wIndex == address;
    }

    if (setup->bmRequestType == USB_REQUEST_RECIPIENT_INTERFACE && setup->bRequest == USB_REQUEST_SET_INTERFACE) {
        uint8_t intf;

        return usbipd_find_ep(hport, address, &intf) && intf == setup->wIndex;
    }

    return false;
}

static void usbipd_apply_control(struct usbh_hubport *hport, const struct usb_setup_packet *setup)
{
    uint8_t intf_count = hport->config.config_desc.bNumInterfaces;

    if (setup->bmRequestType == USB_REQUEST_RECIPIENT_DEVICE && setup->bRequest == USB_REQUEST_SET_CONFIGURATION) {
        memset(g_usbipd.active->alt, 0, sizeof(g_usbipd.active->alt));
        usbipd_reset_toggle(hport, 0, intf_count, -1);
    } else if (setup->bmRequestType == USB_REQUEST_RECIPIENT_INTERFACE && setup->bRequest == USB_REQUEST_SET_INTERFACE) {
        g_usbipd.active->alt[setup->wIndex] = (uint8_t)setup->wValue;
        usbipd_reset_toggle(hport, (uint8_t)setup->wIndex, (uint8_t)(setup->wIndex + 1), -1);
    } else if (setup->bmRequestType == USB_REQUEST_RECIPIENT_ENDPOINT &&
               setup->bRequest == USB_REQUEST_CLEAR_FEATURE && setup->wValue == USB_FEATURE_ENDPOINT_HALT) {
        usbipd_reset_toggle(hport, 0, intf_count, setup->wIndex);
    }
}

static void usbipd_complete_control(const struct usbipd_request *request)
{
    struct usbh_hubport *hport = g_usbipd.active ? g_usbipd.active->hport : NULL;

    if (hport && hport->connected && request->done && request->status == 0 &&
        (request->address & 0x0f) == 0) {
        usbipd_apply_control(hport, &request->buffer->setup);
    }
}

static bool usbipd_cancel_requests(void)
{
    usb_dlist_t *node;
    usb_dlist_t *next;

    usb_dlist_for_each_safe(node, next, &g_usbipd.requests)
    {
        struct usbipd_request *request = usb_dlist_entry(node, struct usbipd_request, node);

        if (usbipd_cancel(request) == 0) {
            usbipd_complete_control(request);
            usbipd_release(request);
        }
    }

    return usb_dlist_isempty(&g_usbipd.requests);
}

static bool usbipd_can_submit(struct usbh_hubport *hport, struct usbipd_request *request)
{
    usb_dlist_t *node;

    usb_dlist_for_each(node, &g_usbipd.requests)
    {
        struct usbipd_request *other = usb_dlist_entry(node, struct usbipd_request, node);

        if (other == request) {
            break;
        }
        if ((other->address & 0x0f) == 0) {
            if ((request->address & 0x0f) == 0 ||
                usbipd_control_affects(hport, &other->buffer->setup, request->address)) {
                return false;
            }
        } else if (other->address == request->address ||
                   ((request->address & 0x0f) == 0 &&
                    usbipd_control_affects(hport, &request->buffer->setup, other->address))) {
            return false;
        }
    }

    return true;
}

static void usbipd_submit(struct usbh_hubport *hport, struct usbipd_request *request)
{
    uint8_t intf;
    int status = 0;

    if ((request->address & 0x0f) == 0) {
        status = usbipd_validate_control(hport, &request->buffer->setup);
        usbh_control_urb_fill(&request->urb, hport, &request->buffer->setup, request->length ? request->buffer->data : NULL,
                              request->length, 0, usbipd_complete, request);
    } else {
        struct usbh_endpoint *ep = usbipd_find_ep(hport, request->address, &intf);

        if (!ep) {
            status = USBIPD_EPIPE;
        } else if (USB_GET_ENDPOINT_TYPE(ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_BULK) {
            usbh_bulk_urb_fill(&request->urb, hport, ep, request->buffer->data, request->length,
                               0, usbipd_complete, request);
        } else if (USB_GET_ENDPOINT_TYPE(ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_INTERRUPT) {
            usbh_int_urb_fill(&request->urb, hport, ep, request->buffer->data, request->length,
                              0, usbipd_complete, request);
        } else {
            status = USBIPD_EPIPE;
        }
    }

    if (status == 0) {
        request->submitted = true;
        status = usbipd_status(usbh_submit_urb(&request->urb));
    }
    if (status < 0) {
        request->submitted = false;
        request->status = status;
        request->done = true;
    }
}

static int usbipd_process_requests(void)
{
    usb_dlist_t *node;

    usb_osal_mutex_take(g_usbipd.lock);
    if (g_usbipd.detached || !g_usbipd.active || !g_usbipd.active->hport || !g_usbipd.active->hport->connected) {
        usb_osal_mutex_give(g_usbipd.lock);
        return -USB_ERR_NOTCONN;
    }

    usb_dlist_for_each(node, &g_usbipd.requests)
    {
        struct usbipd_request *request = usb_dlist_entry(node, struct usbipd_request, node);

        if (request->done) {
            uint32_t length = request->urb.actual_length;
            const uint8_t *data = (request->address & USB_REQUEST_DIR_IN) ? request->buffer->data : NULL;
            int status = request->status;
            int ret;

            ret = usbipd_cancel(request);
            if (ret < 0) {
                usb_osal_mutex_give(g_usbipd.lock);
                return ret;
            }
            if ((request->address & 0x0f) == 0) {
                usbipd_complete_control(request);
                length = length >= sizeof(struct usb_setup_packet) ? length - sizeof(struct usb_setup_packet) : 0;
            }
            if (length > request->length) {
                status = USBIPD_EOVERFLOW;
                length = 0;
            }
            /* Only the socket worker frees entries, including during detach. */
            usb_osal_mutex_give(g_usbipd.lock);
            ret = usbipd_reply(USBIPD_RET_SUBMIT, request->seqnum, status, length, data);
            usb_osal_mutex_take(g_usbipd.lock);
            usbipd_release(request);
            usb_osal_mutex_give(g_usbipd.lock);
            return ret < 0 ? ret : 1;
        }
        if (!request->submitted && usbipd_can_submit(g_usbipd.active->hport, request)) {
            usbipd_submit(g_usbipd.active->hport, request);
        }
    }
    usb_osal_mutex_give(g_usbipd.lock);
    return 0;
}

static int usbipd_unlink(uint32_t seqnum, uint32_t target)
{
    usb_dlist_t *node;
    int status = 0;

    usb_osal_mutex_take(g_usbipd.lock);
    usb_dlist_for_each(node, &g_usbipd.requests)
    {
        struct usbipd_request *request = usb_dlist_entry(node, struct usbipd_request, node);

        if (request->seqnum == target) {
            int ret = usbipd_cancel(request);

            if (ret < 0) {
                usb_osal_mutex_give(g_usbipd.lock);
                return ret;
            }
            usbipd_complete_control(request);
            usbipd_release(request);
            status = USBIPD_ECONNRESET;
            break;
        }
    }
    usb_osal_mutex_give(g_usbipd.lock);
    return usbipd_reply(USBIPD_RET_UNLINK, seqnum, status, 0, NULL);
}

static int usbipd_recv_submit(const uint8_t *header, uint32_t seqnum)
{
    struct usbipd_request *request = NULL;
    uint32_t direction = usbipd_get_be32(header + 12);
    uint32_t endpoint = usbipd_get_be32(header + 16);
    uint32_t length = usbipd_get_be32(header + 24);
    uint32_t packets = usbipd_get_be32(header + 32);
    int status = 0;

    if (endpoint > 15 || direction > USBIPD_DIR_IN || length > INT32_MAX ||
        (packets != 0 && packets != UINT32_MAX)) {
        return -USB_ERR_INVAL;
    }

    for (size_t i = 0; i < CONFIG_USBHOST_USBIPD_URBS; i++) {
        if (g_usbipd.slots[i].used) {
            if (g_usbipd.slots[i].seqnum == seqnum) {
                return -USB_ERR_INVAL;
            }
        } else if (!request) {
            request = &g_usbipd.slots[i];
            request->buffer = &g_buffers[i];
        }
    }

    if (direction != USBIPD_DIR_IN && length) {
        uint8_t *data = request && length <= CONFIG_USBHOST_USBIPD_MAX_TRANSFER ? request->buffer->data : NULL;
        int ret = usbipd_io(g_usbipd.peer, data, NULL, length);

        if (ret < 0) {
            return ret;
        }
    }

    if (length > CONFIG_USBHOST_USBIPD_MAX_TRANSFER) {
        return usbipd_reply(USBIPD_RET_SUBMIT, seqnum, USBIPD_EOVERFLOW, 0, NULL);
    }

    if (!request) {
        return usbipd_reply(USBIPD_RET_SUBMIT, seqnum, USBIPD_ENOMEM, 0, NULL);
    }

    if (endpoint == 0) {
        struct usb_setup_packet *setup = &request->buffer->setup;

        setup->bmRequestType = header[40];
        setup->bRequest = header[41];
        setup->wValue = usbipd_get_le16(header + 42);
        setup->wIndex = usbipd_get_le16(header + 44);
        setup->wLength = usbipd_get_le16(header + 46);

        if (setup->wLength != length ||
            (length && !!(setup->bmRequestType & USB_REQUEST_DIR_IN) != (direction == USBIPD_DIR_IN))) {
            return usbipd_reply(USBIPD_RET_SUBMIT, seqnum, USBIPD_EINVAL, 0, NULL);
        }
    }

    usb_osal_mutex_take(g_usbipd.lock);
    if (g_usbipd.detached || !g_usbipd.active || !g_usbipd.active->hport || !g_usbipd.active->hport->connected) {
        status = -USB_ERR_NOTCONN;
    } else {
        memset(&request->urb, 0, sizeof(request->urb));
        request->address = (uint8_t)(endpoint | (direction == USBIPD_DIR_IN ? USB_REQUEST_DIR_IN : 0));
        request->length = length;
        request->seqnum = seqnum;
        request->status = 0;
        request->done = false;
        request->submitted = false;
        request->used = true;
        usb_dlist_insert_before(&g_usbipd.requests, &request->node);
    }
    usb_osal_mutex_give(g_usbipd.lock);
    return status;
}

static int usbipd_recv_command(void)
{
    uint8_t header[USBIPD_HEADER_SIZE];
    uint32_t seqnum;
    int ret = usbipd_io(g_usbipd.peer, header, NULL, sizeof(header));

    if (ret < 0) {
        return ret;
    }
    if (usbipd_get_be32(header + 8) != g_usbipd.devid) {
        return -USB_ERR_INVAL;
    }

    seqnum = usbipd_get_be32(header + 4);
    switch (usbipd_get_be32(header)) {
        case USBIPD_CMD_SUBMIT:
            return usbipd_recv_submit(header, seqnum);
        case USBIPD_CMD_UNLINK:
            return usbipd_unlink(seqnum, usbipd_get_be32(header + 20));
        default:
            return -USB_ERR_INVAL;
    }
}

static struct usbipd_device *usbipd_find_device(const char *busid)
{
    for (size_t i = 0; i < USBIPD_MAX_DEVICES; i++) {
        struct usbipd_device *device = &g_usbipd.devices[i];

        if (device->hport && device->hport->connected && strcmp(device->name, busid) == 0) {
            return device;
        }
    }

    return NULL;
}

static void usbipd_device_info(const struct usbipd_device *device, struct usbipd_device_info *info)
{
    const struct usbh_hubport *hport = device->hport;
    const struct usb_device_descriptor *desc = &hport->device_desc;
    const struct usb_configuration_descriptor *config = &hport->config.config_desc;
    uint8_t *fields = info->device + USBIPD_PATH_SIZE + USBIPD_BUSID_SIZE;

    memset(info, 0, sizeof(*info));
    snprintf((char *)info->device, USBIPD_PATH_SIZE, "/usbip/%s", device->name);
    memcpy(info->device + USBIPD_PATH_SIZE, device->name, sizeof(device->name));
    usbipd_put_be32(fields, hport->bus->busid + 1U);
    usbipd_put_be32(fields + 4, hport->dev_addr);
    usbipd_put_be32(fields + 8, hport->speed);
    usbipd_put_be16(fields + 12, desc->idVendor);
    usbipd_put_be16(fields + 14, desc->idProduct);
    usbipd_put_be16(fields + 16, desc->bcdDevice);
    fields[18] = desc->bDeviceClass;
    fields[19] = desc->bDeviceSubClass;
    fields[20] = desc->bDeviceProtocol;
    fields[21] = config->bConfigurationValue;
    fields[22] = desc->bNumConfigurations;
    fields[23] = config->bNumInterfaces;

    for (uint8_t i = 0; i < config->bNumInterfaces; i++) {
        const struct usb_interface_descriptor *intf = &hport->config.intf[i].altsetting[device->alt[i]].intf_desc;

        info->interfaces[i][0] = intf->bInterfaceClass;
        info->interfaces[i][1] = intf->bInterfaceSubClass;
        info->interfaces[i][2] = intf->bInterfaceProtocol;
    }
}

static bool usbipd_handshake(int sock)
{
    uint8_t header[12] = { 0 };
    char name[USBIPD_BUSID_SIZE];
    uint32_t count = 0;
    uint16_t command;
    int ret;

    ret = usbipd_io(sock, header, NULL, 8);
    if (ret < 0 || ((usbipd_get_be32(header) >> 16) != USBIPD_VERSION) || usbipd_get_be32(header + 4)) {
        return false;
    }

    command = (uint16_t)usbipd_get_be32(header);
    if (command == USBIPD_REQ_IMPORT) {
        if (usbipd_io(sock, name, NULL, sizeof(name)) < 0 || !memchr(name, '\0', sizeof(name))) {
            return false;
        }
    } else if (command != USBIPD_REQ_DEVLIST) {
        return false;
    }

    usb_osal_mutex_take(g_usbipd.lock);
    if (command == USBIPD_REQ_IMPORT) {
        struct usbipd_device *device = usbipd_find_device(name);

        if (device && device->bound && !g_usbipd.active) {
            g_usbipd.active = device;
            g_usbipd.devid = ((device->hport->bus->busid + 1U) << 16) | device->hport->dev_addr;
            g_usbipd.detached = false;
            usbipd_device_info(device, &g_usbipd.device_list[count++]);
        }
    } else {
        for (size_t i = 0; i < USBIPD_MAX_DEVICES; i++) {
            struct usbipd_device *device = &g_usbipd.devices[i];

            if (device->bound && device->hport && device->hport->connected) {
                usbipd_device_info(device, &g_usbipd.device_list[count++]);
            }
        }
    }
    usb_osal_mutex_give(g_usbipd.lock);

    usbipd_put_be32(header, (USBIPD_VERSION << 16) |
                                (command == USBIPD_REQ_IMPORT ? USBIPD_REP_IMPORT : USBIPD_REP_DEVLIST));
    usbipd_put_be32(header + 4, command == USBIPD_REQ_IMPORT && !count ? 1 : 0);
    usbipd_put_be32(header + 8, count);

    ret = usbipd_io(sock, NULL, header, command == USBIPD_REQ_IMPORT ? 8 : 12);
    for (uint32_t i = 0; i < count && ret == 0; i++) {
        const struct usbipd_device_info *info = &g_usbipd.device_list[i];

        ret = usbipd_io(sock, NULL, info->device, sizeof(info->device));
        if (ret == 0 && command == USBIPD_REQ_DEVLIST) {
            ret = usbipd_io(sock, NULL, info->interfaces, info->device[USBIPD_DEVICE_SIZE - 1] * 4U);
        }
    }
    if (command == USBIPD_REQ_IMPORT && count) {
        if (ret == 0) {
            return true;
        }

        usb_osal_mutex_take(g_usbipd.lock);
        g_usbipd.active = NULL;
        usb_osal_mutex_give(g_usbipd.lock);
    }

    return false;
}

static void usbipd_accept(void)
{
    int nonblocking = 1;
    int sock = lwip_accept(g_usbipd.listener, NULL, NULL);

    if (sock < 0) {
        return;
    }
    if (lwip_ioctl(sock, FIONBIO, &nonblocking) < 0 || !usbipd_handshake(sock)) {
        lwip_close(sock);
        return;
    }
    g_usbipd.peer = sock;
}

static void usbipd_close_peer(void)
{
    if (g_usbipd.peer >= 0) {
        lwip_close(g_usbipd.peer);
        g_usbipd.peer = -1;
    }

    usb_osal_mutex_take(g_usbipd.lock);
    if (usbipd_cancel_requests()) {
        g_usbipd.active = NULL;
    }
    usb_osal_mutex_give(g_usbipd.lock);
}

static void usbipd_worker(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    (void)CONFIG_USB_OSAL_THREAD_GET_ARGV;
    lwip_socket_thread_init();

    for (;;) {
        struct timeval tv = { .tv_usec = USBIPD_POLL_US };
        fd_set readfds;
        int maxfd = g_usbipd.listener;
        int ret;

        if (g_usbipd.peer >= 0) {
            ret = usbipd_process_requests();
            if (ret < 0) {
                usbipd_close_peer();
            } else if (ret > 0) {
                tv.tv_usec = 0;
            }
        }
        if (g_usbipd.peer < 0 && g_usbipd.active) {
            usbipd_close_peer();
        }

        FD_ZERO(&readfds);
        FD_SET(g_usbipd.listener, &readfds);
        if (g_usbipd.peer >= 0) {
            FD_SET(g_usbipd.peer, &readfds);
            maxfd = MAX(maxfd, g_usbipd.peer);
        }

        ret = lwip_select(maxfd + 1, &readfds, NULL, NULL, &tv);
        if (ret < 0) {
            usbipd_close_peer();
            usb_osal_msleep(USBIPD_POLL_US / 1000);
            continue;
        }
        if (ret == 0) {
            continue;
        }
        if (g_usbipd.peer >= 0 && FD_ISSET(g_usbipd.peer, &readfds) && usbipd_recv_command() < 0) {
            usbipd_close_peer();
        }
        if (FD_ISSET(g_usbipd.listener, &readfds)) {
            usbipd_accept();
        }
    }
}

static int usbipd_format_busid(struct usbh_hubport *hport, char *name, size_t size)
{
    uint8_t ports[HUB_MAX_DEPTH + 1];
    size_t depth = 0;
    size_t length;
    int ret;

    for (struct usbh_hubport *parent = hport; parent; parent = parent->parent->parent) {
        if (depth == sizeof(ports)) {
            return -USB_ERR_RANGE;
        }
        ports[depth++] = parent->port;
    }

    ret = snprintf(name, size, "%u-%u", hport->bus->busid + 1U, ports[--depth]);
    if (ret < 0 || (size_t)ret >= size) {
        return -USB_ERR_RANGE;
    }
    length = (size_t)ret;

    while (depth) {
        ret = snprintf(name + length, size - length, ".%u", ports[--depth]);
        if (ret < 0 || (size_t)ret >= size - length) {
            return -USB_ERR_RANGE;
        }
        length += (size_t)ret;
    }

    return 0;
}

static void usbipd_add_device(struct usbh_hubport *hport, uint8_t hub_index, uint8_t port)
{
    uint8_t intf_count = hport->config.config_desc.bNumInterfaces;

    if (hport->device_desc.bDeviceClass == USB_DEVICE_CLASS_HUB) {
        return;
    }
    for (uint8_t i = 0; i < intf_count; i++) {
        if (hport->config.intf[i].altsetting[0].intf_desc.bInterfaceClass == USB_DEVICE_CLASS_HUB) {
            return;
        }
    }

    for (size_t i = 0; i < USBIPD_MAX_DEVICES; i++) {
        struct usbipd_device *device = &g_usbipd.devices[i];

        if (device->hport || device == g_usbipd.active) {
            continue;
        }
        memset(device, 0, sizeof(*device));
        if (usbipd_format_busid(hport, device->name, sizeof(device->name)) < 0) {
            return;
        }

        for (uint8_t j = 0; j < intf_count; j++) {
            for (uint8_t k = 0; k < CONFIG_USBHOST_MAX_INTF_ALTSETTINGS; k++) {
                struct usbh_interface_altsetting *alt = &hport->config.intf[j].altsetting[k];

                for (uint8_t e = 0; e < alt->intf_desc.bNumEndpoints; e++) {
                    usb_dlist_init(&alt->ep[e].urb_list);
                }
            }
        }

        device->hub_index = hub_index;
        device->port = port;
        device->hport = hport;
        return;
    }
}

static void usbipd_remove_device(uint8_t hub_index, uint8_t port)
{
    for (size_t i = 0; i < USBIPD_MAX_DEVICES; i++) {
        struct usbipd_device *device = &g_usbipd.devices[i];

        if (!device->hport || device->hub_index != hub_index || device->port != port) {
            continue;
        }

        if (device == g_usbipd.active) {
            usb_dlist_t *node;

            g_usbipd.detached = true;
            /* The hub may reuse the hubport once this event returns. */
            usb_dlist_for_each(node, &g_usbipd.requests)
            {
                struct usbipd_request *request = usb_dlist_entry(node, struct usbipd_request, node);

                if (usbipd_cancel(request) == 0) {
                    request->submitted = false;
                    request->done = true;
                }
            }
        }

        device->bound = false;
        device->hport = NULL;
        return;
    }
}

void usbipd_host_event(uint8_t busid, uint8_t hub_index, uint8_t port, uint8_t intf, uint8_t event)
{
    (void)intf;

    if (!g_usbipd.ready || busid != g_usbipd.busid) {
        return;
    }

    if (event == USBH_EVENT_DEVICE_CONFIGURED) {
        struct usbh_hubport *hport = usbh_find_hubport(busid, hub_index, port);

        if (hport) {
            usb_osal_mutex_take(g_usbipd.lock);
            usbipd_add_device(hport, hub_index, port);
            usb_osal_mutex_give(g_usbipd.lock);
        }
    } else if (event == USBH_EVENT_DEVICE_DISCONNECTED) {
        usb_osal_mutex_take(g_usbipd.lock);
        usbipd_remove_device(hub_index, port);
        usb_osal_mutex_give(g_usbipd.lock);
    }
}

int usbipd_start(uint8_t busid, uint16_t tcp_port)
{
    struct sockaddr_in addr = { 0 };
    int nonblocking = 1;
    int sock;

    if (busid >= CONFIG_USBHOST_MAX_BUS) {
        return -USB_ERR_INVAL;
    }
    if (g_usbipd.lock) {
        return -USB_ERR_BUSY;
    }

    tcp_port = tcp_port ? tcp_port : USBIPD_TCP_PORT;
    addr.sin_family = AF_INET;
    addr.sin_port = lwip_htons(tcp_port);
    sock = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock < 0) {
        return -USB_ERR_IO;
    }
    if (lwip_ioctl(sock, FIONBIO, &nonblocking) < 0 ||
        lwip_bind(sock, (const struct sockaddr *)&addr, sizeof(addr)) < 0 || lwip_listen(sock, 2) < 0) {
        lwip_close(sock);
        return -USB_ERR_IO;
    }

    g_usbipd.lock = usb_osal_mutex_create();
    if (!g_usbipd.lock) {
        lwip_close(sock);
        return -USB_ERR_NOMEM;
    }

    g_usbipd.busid = busid;
    g_usbipd.tcp_port = tcp_port;
    g_usbipd.listener = sock;
    g_usbipd.peer = -1;
    usb_dlist_init(&g_usbipd.requests);

    if (!usb_osal_thread_create("usbipd", CONFIG_USBHOST_USBIPD_STACKSIZE, CONFIG_USBHOST_USBIPD_PRIO, usbipd_worker, NULL)) {
        usb_osal_mutex_delete(g_usbipd.lock);
        g_usbipd.lock = NULL;
        lwip_close(sock);
        return -USB_ERR_NOMEM;
    }
    g_usbipd.ready = true;
    return 0;
}

static int usbipd_set_export(const char *busid, bool enabled)
{
    struct usbipd_device *device;

    if (!g_usbipd.ready) {
        return -USB_ERR_NOTCONN;
    }
    if (!busid) {
        return -USB_ERR_INVAL;
    }

    usb_osal_mutex_take(g_usbipd.lock);
    device = usbipd_find_device(busid);
    if (!device) {
        usb_osal_mutex_give(g_usbipd.lock);
        return -USB_ERR_NODEV;
    }

    device->bound = enabled;
    if (!enabled && device == g_usbipd.active) {
        g_usbipd.detached = true;
    }
    usb_osal_mutex_give(g_usbipd.lock);
    return 0;
}

int usbipd_bind(const char *busid)
{
    return usbipd_set_export(busid, true);
}

int usbipd_unbind(const char *busid)
{
    return usbipd_set_export(busid, false);
}

int usbipd_get_status(size_t index, struct usbipd_status_info *info)
{
    int ret = 0;

    if (!info) {
        return -USB_ERR_INVAL;
    }
    if (!g_usbipd.ready) {
        return -USB_ERR_NOTCONN;
    }

    usb_osal_mutex_take(g_usbipd.lock);
    info->tcp_port = g_usbipd.tcp_port;
    for (size_t i = 0; i < USBIPD_MAX_DEVICES; i++) {
        struct usbipd_device *device = &g_usbipd.devices[i];

        if (!device->hport || !device->hport->connected) {
            continue;
        }
        if (index == 0) {
            memcpy(info->busid, device->name, sizeof(info->busid));
            info->export_enabled = device->bound;
            info->imported = device == g_usbipd.active;
            ret = 1;
            break;
        }
        index--;
    }
    usb_osal_mutex_give(g_usbipd.lock);
    return ret;
}

int usbipd(int argc, char **argv)
{
    struct usbipd_status_info info;
    int ret;

    if (argc == 2 && strcmp(argv[1], "status") == 0) {
        ret = usbipd_get_status(0, &info);
        if (ret >= 0) {
            printf("Listening on TCP %u\r\n", info.tcp_port);
            if (ret == 0) {
                printf("No USB devices\r\n");
            }
        }
        for (size_t i = 1; ret > 0; i++) {
            printf("%s  %s  client %s\r\n", info.busid, info.export_enabled ? "bound" : "unbound",
                   info.imported ? "attached" : "idle");
            ret = usbipd_get_status(i, &info);
        }
    } else if (argc == 3 && strcmp(argv[1], "bind") == 0) {
        ret = usbipd_bind(argv[2]);
        if (ret == 0) {
            printf("Export enabled for %s\r\n", argv[2]);
        }
    } else if (argc == 3 && strcmp(argv[1], "unbind") == 0) {
        ret = usbipd_unbind(argv[2]);
        if (ret == 0) {
            printf("Export disabled for %s\r\n", argv[2]);
        }
    } else {
        printf("usbipd status\r\n"
               "usbipd bind <busid>\r\n"
               "usbipd unbind <busid>\r\n");
        return argc == 1 ? 0 : -USB_ERR_INVAL;
    }

    if (ret < 0) {
        printf("usbipd %s failed (%d)\r\n", argv[1], ret);
    }
    return ret;
}
