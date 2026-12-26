/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "libusb_private.h"

#define LIBUSB_PORT_COUNT (CONFIG_USBHOST_MAX_BUS * (CONFIG_USBHOST_MAX_EXTHUBS + 1) * CONFIG_USBHOST_MAX_EHPORTS)

struct libusb_port {
    struct usbh_hubport *hport;
    libusb_device *device;
};

static struct libusb_context g_libusb;
static struct libusb_port g_libusb_ports[LIBUSB_PORT_COUNT];

static unsigned int libusb_port_index(uint8_t busid, uint8_t hub_index, uint8_t hub_port)
{
    return (busid * (CONFIG_USBHOST_MAX_EXTHUBS + 1) + hub_index - 1) * CONFIG_USBHOST_MAX_EHPORTS + hub_port - 1;
}

int libusb_init(libusb_context **ctx)
{
    if (g_libusb.mutex) {
        return LIBUSB_ERROR_BUSY;
    }

    g_libusb.mutex = usb_osal_mutex_create();
    if (!g_libusb.mutex) {
        return LIBUSB_ERROR_NO_MEM;
    }

    g_libusb.event_sem = usb_osal_sem_create(0);
    if (!g_libusb.event_sem) {
        goto delete_mutex;
    }

    g_libusb.exit_sem = usb_osal_sem_create(0);
    if (!g_libusb.exit_sem) {
        goto delete_event_sem;
    }

    usb_dlist_init(&g_libusb.requests);
    if (!usb_osal_thread_create("usb_libusb", CONFIG_USBHOST_LIBUSB_STACKSIZE, CONFIG_USBHOST_LIBUSB_PRIO,
                                libusb_event_thread, &g_libusb)) {
        goto delete_exit_sem;
    }

    if (ctx) {
        *ctx = &g_libusb;
    }
    return 0;

delete_exit_sem:
    usb_osal_sem_delete(g_libusb.exit_sem);
delete_event_sem:
    usb_osal_sem_delete(g_libusb.event_sem);
delete_mutex:
    usb_osal_mutex_delete(g_libusb.mutex);
    memset(&g_libusb, 0, sizeof(g_libusb));
    return LIBUSB_ERROR_NO_MEM;
}

void libusb_exit(libusb_context *ctx)
{
    if (!ctx) {
        ctx = &g_libusb;
    }

    /* Stop the host and close the handles before exiting. */
    usb_osal_mutex_take(ctx->mutex);
    ctx->stopping = true;
    usb_osal_mutex_give(ctx->mutex);
    usb_osal_sem_give(ctx->event_sem);
    usb_osal_sem_take(ctx->exit_sem, USB_OSAL_WAITING_FOREVER);
    usb_osal_sem_delete(ctx->exit_sem);
    usb_osal_sem_delete(ctx->event_sem);
    usb_osal_mutex_delete(ctx->mutex);
    memset(ctx, 0, sizeof(*ctx));
    memset(g_libusb_ports, 0, sizeof(g_libusb_ports));
}

static struct usbh_hub *libusb_find_hub(struct usbh_hub *hub, uint8_t hub_index)
{
    struct usbh_hub *child;

    if (hub->index == hub_index) {
        return hub;
    }

    for (uint8_t i = 0; i < hub->nports; i++) {
        if (hub->child[i].self) {
            child = libusb_find_hub(hub->child[i].self, hub_index);
            if (child) {
                return child;
            }
        }
    }
    return NULL;
}

static libusb_device *libusb_cache_device(struct usbh_hubport *hport)
{
    uint16_t length = hport->config.config_desc.wTotalLength;
    libusb_device *dev = usb_osal_malloc(sizeof(*dev) + length);

    if (dev) {
        dev->refcount = 1;
        dev->device_desc = hport->device_desc;
        dev->config_index = hport->config_index;
        dev->config_len = length;
        if (length) {
            memcpy(dev->config_desc, hport->raw_config_desc, length);
        }
    }
    return dev;
}

void usbh_libusb_event_handler(uint8_t busid, uint8_t hub_index, uint8_t hub_port, uint8_t intf, uint8_t event)
{
    struct libusb_port *port;
    struct usbh_hub *hub;

    (void)intf;

    switch (event) {
        case USBH_EVENT_DEVICE_CONFIGURED:
            hub = libusb_find_hub(&g_usbhost_bus[busid].hcd.roothub, hub_index);
            usb_osal_mutex_take(g_libusb.mutex);
            port = &g_libusb_ports[libusb_port_index(busid, hub_index, hub_port)];
            port->hport = &hub->child[hub_port - 1];
            port->device = libusb_cache_device(port->hport);
            usb_osal_mutex_give(g_libusb.mutex);
            break;
        case USBH_EVENT_DEVICE_DISCONNECTED:
            usb_osal_mutex_take(g_libusb.mutex);
            port = &g_libusb_ports[libusb_port_index(busid, hub_index, hub_port)];
            if (port->hport) {
                libusb_disconnect(&g_libusb, port->hport);
                libusb_unref_device(port->device);
                memset(port, 0, sizeof(*port));
            }
            usb_osal_mutex_give(g_libusb.mutex);
            break;
        default:
            break;
    }
}

libusb_device *libusb_ref_device(libusb_device *dev)
{
    size_t flags = usb_osal_enter_critical_section();

    dev->refcount++;
    usb_osal_leave_critical_section(flags);
    return dev;
}

void libusb_unref_device(libusb_device *dev)
{
    size_t flags;
    unsigned int refcount;

    if (dev) {
        flags = usb_osal_enter_critical_section();
        refcount = --dev->refcount;
        usb_osal_leave_critical_section(flags);
        if (refcount == 0) {
            usb_osal_free(dev);
        }
    }
}

ssize_t libusb_get_device_list(libusb_context *ctx, libusb_device ***list)
{
    const struct libusb_port *port;
    libusb_device **devices;
    size_t count = 0;
    ssize_t ret = LIBUSB_ERROR_NO_MEM;

    if (!ctx) {
        ctx = &g_libusb;
    }
    *list = NULL;

    usb_osal_mutex_take(ctx->mutex);
    for (unsigned int i = 0; i < LIBUSB_PORT_COUNT; i++) {
        port = &g_libusb_ports[i];
        if (port->hport && port->hport->connected) {
            if (!port->device) {
                goto out;
            }
            count++;
        }
    }

    devices = usb_osal_malloc((count + 1) * sizeof(*devices));
    if (!devices) {
        goto out;
    }

    count = 0;
    for (unsigned int i = 0; i < LIBUSB_PORT_COUNT; i++) {
        port = &g_libusb_ports[i];
        if (port->hport && port->hport->connected) {
            devices[count++] = libusb_ref_device(port->device);
        }
    }
    devices[count] = NULL;
    *list = devices;
    ret = count;

out:
    usb_osal_mutex_give(ctx->mutex);
    return ret;
}

void libusb_free_device_list(libusb_device **list, int unref_devices)
{
    if (!list) {
        return;
    }

    if (unref_devices) {
        for (size_t i = 0; list[i]; i++) {
            libusb_unref_device(list[i]);
        }
    }
    usb_osal_free(list);
}

libusb_device_handle *libusb_open_device_with_vid_pid(libusb_context *ctx, uint16_t vid, uint16_t pid)
{
    libusb_device_handle *dev_handle = NULL;
    struct usbh_hubport *hport;

    if (!ctx) {
        ctx = &g_libusb;
    }

    usb_osal_mutex_take(ctx->mutex);
    for (unsigned int i = 0; i < LIBUSB_PORT_COUNT; i++) {
        hport = g_libusb_ports[i].hport;
        if (hport && hport->connected && hport->device_desc.idVendor == vid && hport->device_desc.idProduct == pid) {
            dev_handle = usb_osal_malloc(sizeof(*dev_handle));
            if (dev_handle) {
                memset(dev_handle, 0, sizeof(*dev_handle));
                dev_handle->ctx = ctx;
                dev_handle->hport = hport;
                usb_slist_add_tail(&ctx->handles, &dev_handle->node);
            }
            break;
        }
    }
    usb_osal_mutex_give(ctx->mutex);
    return dev_handle;
}

void libusb_close(libusb_device_handle *dev_handle)
{
    libusb_context *ctx = dev_handle->ctx;

    /* Drain the handle's transfers before closing it. */
    usb_osal_mutex_take(ctx->mutex);
    usb_slist_remove(&ctx->handles, &dev_handle->node);
    usb_osal_mutex_give(ctx->mutex);
    usb_osal_free(dev_handle);
}

int libusb_claim_interface(libusb_device_handle *dev_handle, int interface_number)
{
    libusb_context *ctx = dev_handle->ctx;
    struct usbh_hubport *hport;
    libusb_device_handle *other;
    usb_slist_t *node;
    int ret = LIBUSB_ERROR_NO_DEVICE;

    usb_osal_mutex_take(ctx->mutex);
    hport = dev_handle->hport;
    if (!hport || !hport->connected) {
        goto out;
    }

    ret = LIBUSB_ERROR_NOT_FOUND;
    if (interface_number < 0 || interface_number >= hport->config.config_desc.bNumInterfaces) {
        goto out;
    }

    usb_slist_for_each(node, &ctx->handles)
    {
        other = usb_slist_entry(node, libusb_device_handle, node);
        if (other != dev_handle && other->hport == hport && other->claimed[interface_number]) {
            ret = LIBUSB_ERROR_BUSY;
            goto out;
        }
    }

    dev_handle->claimed[interface_number] = true;
    ret = 0;

out:
    usb_osal_mutex_give(ctx->mutex);
    return ret;
}

int libusb_release_interface(libusb_device_handle *dev_handle, int interface_number)
{
    libusb_context *ctx = dev_handle->ctx;
    int ret = LIBUSB_ERROR_NOT_FOUND;

    usb_osal_mutex_take(ctx->mutex);
    if (interface_number >= 0 && interface_number < CONFIG_USBHOST_MAX_INTERFACES && dev_handle->claimed[interface_number]) {
        ret = LIBUSB_ERROR_BUSY;
        if (!libusb_interface_busy(dev_handle, interface_number)) {
            dev_handle->claimed[interface_number] = false;
            ret = 0;
        }
    }
    usb_osal_mutex_give(ctx->mutex);
    return ret;
}

struct libusb_endpoint libusb_find_endpoint(libusb_device_handle *dev_handle, uint8_t endpoint, uint8_t type)
{
    struct usbh_hubport *hport = dev_handle->hport;
    struct usbh_interface_altsetting *alt;
    struct usbh_endpoint *ep;

    for (uint8_t i = 0; i < hport->config.config_desc.bNumInterfaces; i++) {
        if (!dev_handle->claimed[i]) {
            continue;
        }

        alt = &hport->config.intf[i].altsetting[0];
        for (uint8_t j = 0; j < alt->intf_desc.bNumEndpoints; j++) {
            ep = &alt->ep[j];
            if (ep->ep_desc.bEndpointAddress == endpoint && USB_GET_ENDPOINT_TYPE(ep->ep_desc.bmAttributes) == type) {
                return (struct libusb_endpoint){ ep, i };
            }
        }
    }
    return (struct libusb_endpoint){ NULL, -1 };
}
