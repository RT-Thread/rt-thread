/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbip.h"
#include "usbh_hub.h"

#if defined(CONFIG_USBHOST_MULT_HC)
#define usb_hc_init           usbh_vhci_hc_init
#define usb_hc_deinit         usbh_vhci_hc_deinit
#define usbh_get_frame_number usbh_vhci_get_frame_number
#define usbh_roothub_control  usbh_vhci_roothub_control
#define usbh_submit_urb       usbh_vhci_submit_urb
#define usbh_kill_urb         usbh_vhci_kill_urb

int usbh_vhci_hc_deinit(struct usbh_bus *bus);
int usbh_vhci_kill_urb(struct usbh_urb *urb);
#endif

#if CONFIG_USBHOST_MAX_RHPORTS < 1 || CONFIG_USBHOST_MAX_RHPORTS > 15
#error "VHCI requires 1 to 15 root ports"
#endif

#ifndef CONFIG_USBHOST_VHCI_URBS
#define CONFIG_USBHOST_VHCI_URBS 8
#endif

#ifndef CONFIG_USBHOST_VHCI_STACKSIZE
#define CONFIG_USBHOST_VHCI_STACKSIZE 2048
#endif

#ifndef CONFIG_USBHOST_VHCI_PRIO
#define CONFIG_USBHOST_VHCI_PRIO (CONFIG_USBHOST_PSC_PRIO - 3)
#endif

#ifndef CONFIG_USBHOST_VHCI_POLL_MS
#define CONFIG_USBHOST_VHCI_POLL_MS 5U
#endif

struct vhci_request {
    usb_dlist_t node;
    struct usbh_urb *urb;
    usb_osal_sem_t sem;
    uint32_t seqnum;
    uint32_t unlink_seqnum;
    uint32_t length;
    uint8_t direction;
    bool sent;
    bool waiting;
};

struct vhci_port {
    struct usbh_bus *bus;
    uint8_t number;
    usb_osal_mutex_t lock;
    usb_osal_sem_t stopped;
    bool attaching;
    bool running;
    bool stop;
    int sock;
    uint32_t devid;
    uint32_t seqnum;
    uint16_t status;
    uint16_t change;
    usb_dlist_t requests;
    struct vhci_request slots[CONFIG_USBHOST_VHCI_URBS];
    struct usbh_urb *callback_urb;
};

struct vhci_bus {
    struct vhci_port ports[CONFIG_USBHOST_MAX_RHPORTS];
    uint16_t pending_changes;
    uint16_t notified_changes;
    bool ready;
};

struct vhci_reply {
    uint8_t header[USBIP_HEADER_SIZE];
    size_t header_size;
    struct vhci_request *request;
    uint32_t length;
    uint32_t received;
    int status;
};

static struct vhci_bus g_vhci_hcd[CONFIG_USBHOST_MAX_BUS];

static struct vhci_port *vhci_get_port(uint8_t busid, uint8_t port)
{
    if (busid >= CONFIG_USBHOST_MAX_BUS || port == 0 || port > CONFIG_USBHOST_MAX_RHPORTS || !g_vhci_hcd[busid].ready) {
        return NULL;
    }

    return &g_vhci_hcd[busid].ports[port - 1];
}

/* Report one port per message so a failed debounce cannot skip another port.
 * Keep the bitmap stable until the hub acknowledges the connection change.
 */
static void vhci_port_change(struct vhci_port *port, bool acknowledge)
{
    struct vhci_bus *vhci = &g_vhci_hcd[port->bus->busid];
    struct usbh_hub *hub = &port->bus->hcd.roothub;
    uint16_t bit = (uint16_t)(1U << port->number);
    size_t flags;
    bool wake = false;

    flags = usb_osal_enter_critical_section();
    if (acknowledge) {
        vhci->notified_changes &= ~bit;
        vhci->pending_changes &= ~bit;
    } else {
        vhci->pending_changes |= bit;
    }

    if (vhci->ready && !vhci->notified_changes && vhci->pending_changes) {
        vhci->notified_changes = vhci->pending_changes & (0U - vhci->pending_changes);
        vhci->pending_changes &= ~vhci->notified_changes;
        memcpy(hub->int_buffer, &vhci->notified_changes, sizeof(vhci->notified_changes));
        wake = true;
    }
    usb_osal_leave_critical_section(flags);

    if (wake) {
        usbh_hub_thread_wakeup(hub);
    }
}

static struct vhci_request *vhci_find_request(struct vhci_port *port, uint32_t seqnum, bool unlink)
{
    usb_dlist_t *node;

    usb_dlist_for_each(node, &port->requests)
    {
        struct vhci_request *request = usb_dlist_entry(node, struct vhci_request, node);

        if ((unlink ? request->unlink_seqnum : request->seqnum) == seqnum) {
            return request;
        }
    }

    return NULL;
}

static uint32_t vhci_next_seqnum(struct vhci_port *port)
{
    do {
        port->seqnum++;
    } while (!port->seqnum || vhci_find_request(port, port->seqnum, false) ||
             vhci_find_request(port, port->seqnum, true));

    return port->seqnum;
}

static void vhci_release_request(struct vhci_request *request)
{
    usb_dlist_remove(&request->node);
    request->seqnum = 0;
    request->unlink_seqnum = 0;
}

static void vhci_finish_request(struct vhci_port *port, struct vhci_request *request, int status, uint32_t length, bool cancel)
{
    struct usbh_urb *urb = request->urb;
    usbh_complete_callback_t complete;
    void *arg;

    request->urb = NULL;
    /* A canceled request keeps its wire metadata until the server replies. */
    if (!cancel || !request->sent) {
        vhci_release_request(request);
    }
    if (!urb) {
        return;
    }

    /* CherryUSB counts the setup packet in successful control transfers. */
    if (status == 0 && urb->setup) {
        length += sizeof(struct usb_setup_packet);
    }
    urb->actual_length = length;
    urb->errorcode = status;
    urb->hcpriv = NULL;
    if (request->waiting) {
        usb_osal_sem_give(request->sem);
        return;
    }

    complete = urb->complete;
    arg = urb->arg;
    if (complete) {
        if (!cancel) {
            port->callback_urb = urb;
        }
        usb_osal_mutex_give(port->lock);
        complete(arg, status < 0 ? status : (int)length);
        usb_osal_mutex_take(port->lock);
        if (!cancel) {
            port->callback_urb = NULL;
        }
    }
}

static int vhci_map_status(int status)
{
    switch (status) {
        case 0:
            return 0;
        case USBIP_STATUS_ENOENT:
        case USBIP_STATUS_ECONNRESET:
        case USBIP_STATUS_ESHUTDOWN:
            return -USB_ERR_SHUTDOWN;
        case USBIP_STATUS_ENODEV:
            return -USB_ERR_NODEV;
        case USBIP_STATUS_EPIPE:
            return -USB_ERR_STALL;
        case USBIP_STATUS_EOVERFLOW:
            return -USB_ERR_BABBLE;
        case USBIP_STATUS_ETIMEDOUT:
            return -USB_ERR_TIMEOUT;
        default:
            return -USB_ERR_IO;
    }
}

static int vhci_send_submit(struct vhci_port *port, struct vhci_request *request)
{
    struct usbh_urb *urb = request->urb;
    struct usb_endpoint_descriptor *ep = &urb->ep->ep_desc;
    uint8_t header[USBIP_HEADER_SIZE] = { 0 };
    uint8_t type = USB_GET_ENDPOINT_TYPE(ep->bmAttributes);
    uint32_t interval = 0;
    int ret;

    if (urb->setup && urb->setup->bmRequestType == 0 && urb->setup->bRequest == USB_REQUEST_SET_ADDRESS) {
        /* The physical device already has an address on the server. */
        vhci_finish_request(port, request, 0, 0, false);
        return 0;
    }

    if (type == USB_ENDPOINT_TYPE_INTERRUPT) {
        interval = ep->bInterval;
        if (urb->hport->speed >= USB_SPEED_HIGH) {
            interval = 1U << (interval - 1);
        }
    }

    usbip_put_be32(header, USBIP_CMD_SUBMIT);
    usbip_put_be32(header + 4, request->seqnum);
    usbip_put_be32(header + 8, port->devid);
    usbip_put_be32(header + 12, request->direction);
    usbip_put_be32(header + 16, ep->bEndpointAddress & 0x0f);
    usbip_put_be32(header + 24, request->length);
    usbip_put_be32(header + 32, USBIP_NON_ISO);
    usbip_put_be32(header + 36, interval);
    if (urb->setup) {
        const struct usb_setup_packet *setup = urb->setup;

        header[40] = setup->bmRequestType;
        header[41] = setup->bRequest;
        header[42] = (uint8_t)setup->wValue;
        header[43] = (uint8_t)(setup->wValue >> 8);
        header[44] = (uint8_t)setup->wIndex;
        header[45] = (uint8_t)(setup->wIndex >> 8);
        header[46] = (uint8_t)setup->wLength;
        header[47] = (uint8_t)(setup->wLength >> 8);
    }

    ret = usbip_send(port->sock, header, sizeof(header));
    if (ret == 0 && request->direction == USBIP_DIR_OUT && request->length) {
        ret = usbip_send(port->sock, urb->transfer_buffer, request->length);
    }
    request->sent = true;
    return ret;
}

static int vhci_send_unlink(struct vhci_port *port, struct vhci_request *request)
{
    uint8_t header[USBIP_HEADER_SIZE] = { 0 };

    request->unlink_seqnum = vhci_next_seqnum(port);
    usbip_put_be32(header, USBIP_CMD_UNLINK);
    usbip_put_be32(header + 4, request->unlink_seqnum);
    usbip_put_be32(header + 8, port->devid);
    usbip_put_be32(header + 20, request->seqnum);
    return usbip_send(port->sock, header, sizeof(header));
}

/* Return 1 if a request was sent or completed locally. */
static int vhci_send_next(struct vhci_port *port)
{
    usb_dlist_t *node;
    int ret;

    usb_dlist_for_each(node, &port->requests)
    {
        struct vhci_request *request = usb_dlist_entry(node, struct vhci_request, node);

        if (!request->sent) {
            ret = vhci_send_submit(port, request);
            return ret < 0 ? ret : 1;
        }
        if (!request->urb && !request->unlink_seqnum) {
            ret = vhci_send_unlink(port, request);
            return ret < 0 ? ret : 1;
        }
    }

    return 0;
}

static int vhci_recv_header(struct vhci_port *port, struct vhci_reply *reply)
{
    struct vhci_request *request;
    uint32_t command;
    uint32_t seqnum;
    uint32_t num_packets;
    int ret;

    ret = usbip_recv(port->sock, reply->header + reply->header_size, sizeof(reply->header) - reply->header_size);
    if (ret <= 0) {
        return ret;
    }

    reply->header_size += (size_t)ret;
    if (reply->header_size != sizeof(reply->header)) {
        return 0;
    }

    reply->header_size = 0;
    command = usbip_get_be32(reply->header);
    seqnum = usbip_get_be32(reply->header + 4);
    if (seqnum == 0) {
        return -USB_ERR_IO;
    }
    if (command == USBIP_RET_UNLINK) {
        request = vhci_find_request(port, seqnum, true);
        if (request) {
            vhci_release_request(request);
        }
        return 0;
    }
    if (command != USBIP_RET_SUBMIT) {
        return -USB_ERR_IO;
    }

    request = vhci_find_request(port, seqnum, false);
    if (!request || !request->sent) {
        return -USB_ERR_IO;
    }

    reply->status = vhci_map_status((int32_t)usbip_get_be32(reply->header + 20));
    reply->length = usbip_get_be32(reply->header + 24);
    num_packets = usbip_get_be32(reply->header + 32);
    if (reply->length > request->length || (num_packets != USBIP_NON_ISO && num_packets != 0)) {
        return -USB_ERR_IO;
    }

    reply->received = 0;
    reply->request = request;
    return 1;
}

static int vhci_recv_reply(struct vhci_port *port, struct vhci_reply *reply)
{
    struct vhci_request *request;
    uint8_t discard[128];
    int ret;

    if (!reply->request) {
        ret = vhci_recv_header(port, reply);
        if (ret <= 0) {
            return ret;
        }
        if (reply->request->direction == USBIP_DIR_IN && reply->length) {
            return 0;
        }
    }

    request = reply->request;
    if (request->direction == USBIP_DIR_IN && reply->received < reply->length) {
        uint32_t remaining = reply->length - reply->received;
        uint8_t *buf = discard;

        if (request->urb) {
            buf = request->urb->transfer_buffer + reply->received;
        } else if (remaining > sizeof(discard)) {
            remaining = sizeof(discard);
        }

        ret = usbip_recv(port->sock, buf, remaining);
        if (ret <= 0) {
            return ret;
        }
        reply->received += (uint32_t)ret;
        if (reply->received != reply->length) {
            return 0;
        }
    }

    reply->request = NULL;
    vhci_finish_request(port, request, reply->status, reply->length, false);
    return 0;
}

static void vhci_worker(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    struct vhci_port *port = (struct vhci_port *)CONFIG_USB_OSAL_THREAD_GET_ARGV;
    struct vhci_reply reply = { 0 };
    struct vhci_request *request;
    int ret;

    usbip_thread_init();
    usb_osal_mutex_take(port->lock);
    while (!port->stop) {
        ret = vhci_send_next(port);
        if (ret < 0) {
            break;
        }

        usb_osal_mutex_give(port->lock);
        ret = usbip_wait(port->sock, false, ret > 0 ? 0 : CONFIG_USBHOST_VHCI_POLL_MS);
        usb_osal_mutex_take(port->lock);
        if (ret < 0 || port->stop) {
            break;
        }
        if (ret > 0 && vhci_recv_reply(port, &reply) < 0) {
            break;
        }
    }

    port->stop = true;
    usb_osal_mutex_give(port->lock);
    usbip_close(port->sock);
    usbip_thread_cleanup();
    usb_osal_mutex_take(port->lock);

    while ((request = usb_dlist_first_entry_or_null(&port->requests, struct vhci_request, node))) {
        vhci_finish_request(port, request, -USB_ERR_SHUTDOWN, 0, false);
    }

    port->status = (port->status & HUB_PORT_STATUS_POWER) ? HUB_PORT_STATUS_POWER : HUB_PORT_STATUS_POWER_SS;
    port->change = HUB_PORT_STATUS_C_CONNECTION;
    vhci_port_change(port, false);
    port->running = false;
    usb_osal_sem_give(port->stopped);
    usb_osal_mutex_give(port->lock);
    usb_osal_thread_delete(NULL);
}

int usbh_vhci_attach(uint8_t busid, uint8_t number, const char *ipv4, uint16_t tcp_port, const char *remote_busid)
{
    struct vhci_port *port = vhci_get_port(busid, number);
    struct usbh_vhci_device device;
    uint16_t status = HUB_PORT_STATUS_CONNECTION | HUB_PORT_STATUS_POWER;
    int sock;
    int ret = 0;

    if (!port) {
        if (busid < CONFIG_USBHOST_MAX_BUS && number && number <= CONFIG_USBHOST_MAX_RHPORTS) {
            return -USB_ERR_BUSY;
        }
        return -USB_ERR_INVAL;
    }

    usb_osal_mutex_take(port->lock);
    if (port->running || port->attaching || (port->change & HUB_PORT_STATUS_C_CONNECTION) ||
        port->bus->hcd.roothub.child[number - 1].connected) {
        usb_osal_mutex_give(port->lock);
        return -USB_ERR_BUSY;
    }
    port->attaching = true;
    usb_osal_mutex_give(port->lock);

    sock = usbip_import(ipv4, tcp_port, remote_busid, &device);
    if (sock < 0) {
        ret = sock;
    } else if (device.device_class == USB_DEVICE_CLASS_HUB ||
               device.busnum > UINT16_MAX || device.devnum > UINT16_MAX) {
        ret = -USB_ERR_NOTSUPP;
    } else {
        switch (device.speed) {
            case USB_SPEED_LOW:
                status |= HUB_PORT_STATUS_LOW_SPEED;
                break;
            case USB_SPEED_FULL:
                break;
            case USB_SPEED_HIGH:
                status |= HUB_PORT_STATUS_HIGH_SPEED;
                break;
            case USB_SPEED_SUPER:
            case USB_SPEED_SUPER_PLUS:
                status = HUB_PORT_STATUS_CONNECTION | HUB_PORT_STATUS_POWER_SS;
                break;
            default:
                ret = -USB_ERR_NOTSUPP;
                break;
        }
    }

    usb_osal_mutex_take(port->lock);
    if (ret == 0) {
        usb_osal_sem_reset(port->stopped);
        port->sock = sock;
        port->devid = (device.busnum << 16) | device.devnum;
        port->seqnum = 0;
        port->stop = false;
        if (!usb_osal_thread_create("usbip", CONFIG_USBHOST_VHCI_STACKSIZE, CONFIG_USBHOST_VHCI_PRIO, vhci_worker, port)) {
            ret = -USB_ERR_NOMEM;
        } else {
            port->running = true;
            port->status = status;
            port->change = HUB_PORT_STATUS_C_CONNECTION;
            vhci_port_change(port, false);
        }
    }
    port->attaching = false;
    usb_osal_mutex_give(port->lock);

    if (ret < 0 && sock >= 0) {
        usbip_close(sock);
    }

    return ret;
}

int usbh_vhci_detach(uint8_t busid, uint8_t number)
{
    struct vhci_port *port = vhci_get_port(busid, number);

    if (!port) {
        return -USB_ERR_INVAL;
    }

    usb_osal_mutex_take(port->lock);
    if (port->attaching) {
        usb_osal_mutex_give(port->lock);
        return -USB_ERR_BUSY;
    }

    port->stop = true;
    usb_osal_mutex_give(port->lock);
    return 0;
}

int usb_hc_init(struct usbh_bus *bus)
{
    struct vhci_bus *vhci = &g_vhci_hcd[bus->busid];
    size_t flags;

    memset(vhci, 0, sizeof(*vhci));
    for (uint8_t i = 0; i < CONFIG_USBHOST_MAX_RHPORTS; i++) {
        struct vhci_port *port = &vhci->ports[i];

        port->bus = bus;
        port->number = i + 1;
        port->status = HUB_PORT_STATUS_POWER;
        usb_dlist_init(&port->requests);
        port->lock = usb_osal_mutex_create();
        if (port->lock) {
            port->stopped = usb_osal_sem_create(0);
        }
        if (!port->lock || !port->stopped) {
            usb_hc_deinit(bus);
            return -USB_ERR_NOMEM;
        }
    }

    flags = usb_osal_enter_critical_section();
    vhci->ready = true;
    usb_osal_leave_critical_section(flags);
    return 0;
}

int usb_hc_deinit(struct usbh_bus *bus)
{
    struct vhci_bus *vhci = &g_vhci_hcd[bus->busid];
    size_t flags;

    flags = usb_osal_enter_critical_section();
    vhci->ready = false;
    usb_osal_leave_critical_section(flags);

    for (uint8_t i = 0; i < CONFIG_USBHOST_MAX_RHPORTS; i++) {
        struct vhci_port *port = &vhci->ports[i];
        bool running;

        if (!port->lock) {
            continue;
        }

        usb_osal_mutex_take(port->lock);
        port->stop = true;
        running = port->running;
        usb_osal_mutex_give(port->lock);

        if (running) {
            usb_osal_sem_take(port->stopped, USB_OSAL_WAITING_FOREVER);
            usb_osal_mutex_take(port->lock);
            usb_osal_mutex_give(port->lock);
        }

        for (size_t j = 0; j < CONFIG_USBHOST_VHCI_URBS; j++) {
            if (port->slots[j].sem) {
                usb_osal_sem_delete(port->slots[j].sem);
            }
        }
        if (port->stopped) {
            usb_osal_sem_delete(port->stopped);
        }
        usb_osal_mutex_delete(port->lock);
        port->lock = NULL;
    }

    return 0;
}

uint16_t usbh_vhci_get_frame_number(struct usbh_bus *bus)
{
    (void)bus;
    return 0;
}

int usbh_roothub_control(struct usbh_bus *bus, struct usb_setup_packet *setup, uint8_t *buf)
{
    struct vhci_port *port;
    int ret = 0;

    if ((setup->bmRequestType & USB_REQUEST_RECIPIENT_MASK) != USB_REQUEST_RECIPIENT_OTHER ||
        setup->wIndex == 0 || setup->wIndex > CONFIG_USBHOST_MAX_RHPORTS) {
        return -USB_ERR_INVAL;
    }

    port = &g_vhci_hcd[bus->busid].ports[setup->wIndex - 1];
    if (!port->lock) {
        return -USB_ERR_NOTCONN;
    }

    usb_osal_mutex_take(port->lock);
    switch (setup->bRequest) {
        case HUB_REQUEST_GET_STATUS:
            if (!buf || setup->wLength != 4) {
                ret = -USB_ERR_INVAL;
                break;
            }
            buf[0] = (uint8_t)port->status;
            buf[1] = (uint8_t)(port->status >> 8);
            buf[2] = (uint8_t)port->change;
            buf[3] = (uint8_t)(port->change >> 8);
            break;
        case HUB_REQUEST_SET_FEATURE:
            if (setup->wValue == HUB_PORT_FEATURE_RESET && port->running && !port->stop) {
                port->status |= HUB_PORT_STATUS_ENABLE;
                port->change |= HUB_PORT_STATUS_C_RESET;
            } else if (setup->wValue != HUB_PORT_FEATURE_POWER) {
                ret = -USB_ERR_NOTSUPP;
            }
            break;
        case HUB_REQUEST_CLEAR_FEATURE:
            if (setup->wValue == HUB_PORT_FEATURE_C_CONNECTION) {
                port->change &= ~HUB_PORT_STATUS_C_CONNECTION;
                vhci_port_change(port, true);
            } else if (setup->wValue == HUB_PORT_FEATURE_C_RESET) {
                port->change &= ~HUB_PORT_STATUS_C_RESET;
            } else if (setup->wValue == HUB_PORT_FEATURE_ENABLE) {
                port->status &= ~HUB_PORT_STATUS_ENABLE;
            } else {
                ret = -USB_ERR_NOTSUPP;
            }
            break;
        default:
            ret = -USB_ERR_NOTSUPP;
            break;
    }

    usb_osal_mutex_give(port->lock);
    return ret;
}

int usbh_submit_urb(struct usbh_urb *urb)
{
    struct vhci_port *port;
    struct vhci_request *request = NULL;
    struct usb_endpoint_descriptor *ep;
    uint8_t type;
    uint32_t timeout;
    int ret;

    if (!urb || !urb->hport || !urb->ep || urb->transfer_buffer_length > INT32_MAX ||
        (urb->transfer_buffer_length && !urb->transfer_buffer)) {
        return -USB_ERR_INVAL;
    }

    ep = &urb->ep->ep_desc;
    type = USB_GET_ENDPOINT_TYPE(ep->bmAttributes);
    if (type == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        return -USB_ERR_NOTSUPP;
    }
    if (type == USB_ENDPOINT_TYPE_CONTROL && (!urb->setup || urb->setup->wLength != urb->transfer_buffer_length)) {
        return -USB_ERR_INVAL;
    }
    if (type == USB_ENDPOINT_TYPE_INTERRUPT && (!ep->bInterval ||
                                                (urb->hport->speed >= USB_SPEED_HIGH && ep->bInterval > 16))) {
        return -USB_ERR_INVAL;
    }

    port = vhci_get_port(urb->hport->bus->busid, urb->hport->port);
    if (!port || !urb->hport->parent || !urb->hport->parent->is_roothub) {
        return -USB_ERR_NOTSUPP;
    }

    usb_osal_mutex_take(port->lock);
    if (!port->running || port->stop || !(port->status & HUB_PORT_STATUS_ENABLE) || !urb->hport->connected) {
        usb_osal_mutex_give(port->lock);
        return -USB_ERR_NOTCONN;
    }
    if (urb->hcpriv) {
        usb_osal_mutex_give(port->lock);
        return -USB_ERR_BUSY;
    }

    for (size_t i = 0; i < CONFIG_USBHOST_VHCI_URBS; i++) {
        if (!port->slots[i].seqnum && !port->slots[i].waiting) {
            request = &port->slots[i];
            break;
        }
    }
    if (!request) {
        usb_osal_mutex_give(port->lock);
        return -USB_ERR_NOMEM;
    }

    timeout = urb->timeout;
    if (timeout && !request->sem) {
        request->sem = usb_osal_sem_create(0);
        if (!request->sem) {
            usb_osal_mutex_give(port->lock);
            return -USB_ERR_NOMEM;
        }
    }

    request->seqnum = vhci_next_seqnum(port);
    request->urb = urb;
    request->length = urb->transfer_buffer_length;
    request->direction = ((type == USB_ENDPOINT_TYPE_CONTROL ? urb->setup->bmRequestType : ep->bEndpointAddress) & USB_REQUEST_DIR_IN) ?
                             USBIP_DIR_IN :
                             USBIP_DIR_OUT;
    request->sent = false;
    request->waiting = timeout != 0;
    urb->hcpriv = request;
    urb->actual_length = 0;
    urb->errorcode = -USB_ERR_BUSY;
    usb_dlist_insert_before(&port->requests, &request->node);
    usb_osal_mutex_give(port->lock);

    if (!timeout) {
        return 0;
    }

    ret = usb_osal_sem_take(request->sem, timeout);
    usb_osal_mutex_take(port->lock);
    if (ret < 0 && request->urb == urb) {
        vhci_finish_request(port, request, -USB_ERR_TIMEOUT, 0, true);
    }
    usb_osal_sem_reset(request->sem);
    request->waiting = false;
    ret = urb->errorcode;
    usb_osal_mutex_give(port->lock);
    return ret;
}

int usbh_kill_urb(struct usbh_urb *urb)
{
    struct vhci_port *port;
    struct vhci_request *request;
    int ret = 0;

    if (!urb || !urb->hport) {
        return -USB_ERR_INVAL;
    }

    port = vhci_get_port(urb->hport->bus->busid, urb->hport->port);
    if (!port || !urb->hport->parent || !urb->hport->parent->is_roothub) {
        return -USB_ERR_NOTSUPP;
    }

    usb_osal_mutex_take(port->lock);
    request = urb->hcpriv;
    if (port->callback_urb == urb) {
        ret = -USB_ERR_BUSY;
    } else if (request) {
        vhci_finish_request(port, request, -USB_ERR_SHUTDOWN, 0, true);
    }

    usb_osal_mutex_give(port->lock);
    return ret;
}

#if defined(CONFIG_USBHOST_MULT_HC)
const struct usbh_hc_driver vhci_hc_driver = {
    .driver_name = "vhci_hcd",
    .driver_desc = "USB/IP virtual host controller",
    .init = usb_hc_init,
    .deinit = usb_hc_deinit,
    .get_frame_number = usbh_get_frame_number,
    .roothub_control = usbh_roothub_control,
    .submit_urb = usbh_submit_urb,
    .kill_urb = usbh_kill_urb,
};
#endif


static int usbip_get_number(const char *arg, unsigned long max, unsigned long *number)
{
    char *end;
    unsigned long value = strtoul(arg, &end, 10);

    if (arg[0] < '0' || arg[0] > '9' || *end || !value || value > max) {
        return -USB_ERR_INVAL;
    }

    *number = value;
    return 0;
}

static int usbip_print_device(const struct usbh_vhci_device *device, void *arg)
{
    unsigned int *count = arg;

    (*count)++;
    printf("%s  %04x:%04x  speed=%u  interfaces=%u\r\n",
           device->busid, device->vid, device->pid, (unsigned int)device->speed, device->num_interfaces);
    return 0;
}

int usbip(int argc, char **argv)
{
    unsigned long tcp_port = 0;
    unsigned long port;
    unsigned int count = 0;
    int ret;

    if ((argc == 3 || argc == 4) && strcmp(argv[1], "list") == 0) {
        if (argc == 4 && usbip_get_number(argv[3], UINT16_MAX, &tcp_port) < 0) {
            goto usage;
        }

        lwip_socket_thread_init();
        ret = usbh_vhci_list(argv[2], (uint16_t)tcp_port, usbip_print_device, &count);
        lwip_socket_thread_cleanup();
        if (ret == 0) {
            printf("%u exported device(s)\r\n", count);
        }
    } else if ((argc == 5 || argc == 6) && strcmp(argv[1], "attach") == 0) {
        if (usbip_get_number(argv[2], CONFIG_USBHOST_MAX_RHPORTS, &port) < 0 ||
            (argc == 6 && usbip_get_number(argv[5], UINT16_MAX, &tcp_port) < 0)) {
            goto usage;
        }

        lwip_socket_thread_init();
        ret = usbh_vhci_attach(0, (uint8_t)port, argv[3], (uint16_t)tcp_port, argv[4]);
        lwip_socket_thread_cleanup();
        if (ret == 0) {
            printf("Imported %s on port %lu\r\n", argv[4], port);
        }
    } else if (argc == 3 && strcmp(argv[1], "detach") == 0) {
        if (usbip_get_number(argv[2], CONFIG_USBHOST_MAX_RHPORTS, &port) < 0) {
            goto usage;
        }

        ret = usbh_vhci_detach(0, (uint8_t)port);
        if (ret == 0) {
            printf("Detach requested for port %lu\r\n", port);
        }
    } else {
        goto usage;
    }

    if (ret < 0) {
        printf("usbip %s failed (%d)\r\n", argv[1], ret);
    }

    return ret;

usage:
    printf("usbip list <server-ip> [tcp-port]\r\n"
           "usbip attach <local-port> <server-ip> <remote-busid> [tcp-port]\r\n"
           "usbip detach <local-port>\r\n");
    return argc == 1 ? 0 : -USB_ERR_INVAL;
}
