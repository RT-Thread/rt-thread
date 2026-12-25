/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "libusb_private.h"

enum libusb_request_state {
    LIBUSB_REQUEST_IDLE,
    LIBUSB_REQUEST_QUEUED,
    LIBUSB_REQUEST_ACTIVE,
    LIBUSB_REQUEST_READY
};

struct libusb_request {
    usb_dlist_t node;
    struct usbh_urb urb;
    struct libusb_transfer transfer;
    usb_osal_sem_t waitsem;
    struct libusb_endpoint endpoint;
    uint8_t *data;
    uint32_t length;
    uint32_t timeout;
    int result;
    enum libusb_request_state state;
    volatile bool completed;
};

static int libusb_transfer_error(int ret)
{
    switch (ret) {
        case 0:
            return 0;
        case -USB_ERR_INVAL:
        case -USB_ERR_RANGE:
            return LIBUSB_ERROR_INVALID_PARAM;
        case -USB_ERR_NODEV:
        case -USB_ERR_NOTCONN:
        case -USB_ERR_SHUTDOWN:
            return LIBUSB_ERROR_NO_DEVICE;
        case -USB_ERR_NOMEM:
            return LIBUSB_ERROR_NO_MEM;
        case -USB_ERR_BUSY:
            return LIBUSB_ERROR_BUSY;
        case -USB_ERR_NOTSUPP:
            return LIBUSB_ERROR_NOT_SUPPORTED;
        case -USB_ERR_STALL:
            return LIBUSB_ERROR_PIPE;
        case -USB_ERR_BABBLE:
            return LIBUSB_ERROR_OVERFLOW;
        case -USB_ERR_TIMEOUT:
            return LIBUSB_ERROR_TIMEOUT;
        default:
            return LIBUSB_ERROR_IO;
    }
}

static enum libusb_transfer_status libusb_transfer_status(int result)
{
    switch (result) {
        case 0:
            return LIBUSB_TRANSFER_COMPLETED;
        case LIBUSB_ERROR_TIMEOUT:
            return LIBUSB_TRANSFER_TIMED_OUT;
        case LIBUSB_ERROR_PIPE:
            return LIBUSB_TRANSFER_STALL;
        case LIBUSB_ERROR_NO_DEVICE:
            return LIBUSB_TRANSFER_NO_DEVICE;
        case LIBUSB_ERROR_OVERFLOW:
            return LIBUSB_TRANSFER_OVERFLOW;
        default:
            return LIBUSB_TRANSFER_ERROR;
    }
}

static void libusb_request_wake(struct libusb_request *request)
{
    usb_osal_sem_give(request->timeout ? request->waitsem : request->transfer.dev_handle->ctx->event_sem);
}

static void libusb_urb_callback(void *arg, int nbytes)
{
    struct libusb_request *request = arg;

    (void)nbytes;
    request->completed = true;
    libusb_request_wake(request);
}

static int libusb_request_start(struct libusb_request *request)
{
    struct libusb_transfer *transfer = &request->transfer;
    struct usbh_hubport *hport = transfer->dev_handle->hport;
    struct usbh_endpoint *ep = request->endpoint.ep;

    request->state = LIBUSB_REQUEST_ACTIVE;
    switch (transfer->type) {
        case LIBUSB_TRANSFER_TYPE_BULK:
            usbh_bulk_urb_fill(&request->urb, hport, ep, request->data, request->length, 0, libusb_urb_callback, request);
            break;
        case LIBUSB_TRANSFER_TYPE_INTERRUPT:
            usbh_int_urb_fill(&request->urb, hport, ep, request->data, request->length, 0, libusb_urb_callback, request);
            break;
        default:
            return LIBUSB_ERROR_NOT_SUPPORTED;
    }
    return libusb_transfer_error(usbh_submit_urb(&request->urb));
}

static void libusb_request_finish(struct libusb_request *request, int result, enum libusb_transfer_status status)
{
    int length;

    /* EHCI can retain its QH after giving the completion callback. */
    if (request->state == LIBUSB_REQUEST_ACTIVE && request->urb.hcpriv) {
        usbh_kill_urb(&request->urb);
    }

    if (request->completed &&
        (status == LIBUSB_TRANSFER_COMPLETED || request->urb.errorcode != -USB_ERR_SHUTDOWN)) {
        result = libusb_transfer_error(request->urb.errorcode);
        status = libusb_transfer_status(result);
    }

    length = request->urb.actual_length;
    if (status == LIBUSB_TRANSFER_COMPLETED &&
        (request->transfer.flags & LIBUSB_TRANSFER_SHORT_NOT_OK) && (uint32_t)length < request->length) {
        result = LIBUSB_ERROR_IO;
        status = LIBUSB_TRANSFER_ERROR;
    }

    request->transfer.actual_length = length;
    request->transfer.status = status;
    request->result = result;
    request->state = LIBUSB_REQUEST_READY;
    libusb_request_wake(request);
}

static bool libusb_endpoint_busy(libusb_context *ctx, struct usbh_endpoint *ep)
{
    struct libusb_request *request;
    usb_dlist_t *node;

    usb_dlist_for_each(node, &ctx->requests)
    {
        request = usb_dlist_entry(node, struct libusb_request, node);
        if (request->state == LIBUSB_REQUEST_ACTIVE && request->endpoint.ep == ep) {
            return true;
        }
    }
    return false;
}

bool libusb_interface_busy(libusb_device_handle *dev_handle, int intf)
{
    struct libusb_request *request;
    usb_dlist_t *node;

    usb_dlist_for_each(node, &dev_handle->ctx->requests)
    {
        request = usb_dlist_entry(node, struct libusb_request, node);
        if (request->transfer.dev_handle == dev_handle && request->endpoint.intf == intf &&
            request->state != LIBUSB_REQUEST_READY) {
            return true;
        }
    }
    return false;
}

static void libusb_start_queued(libusb_context *ctx)
{
    struct libusb_request *request;
    usb_dlist_t *node;
    struct usbh_hubport *hport;
    int ret;

    usb_dlist_for_each(node, &ctx->requests)
    {
        request = usb_dlist_entry(node, struct libusb_request, node);
        if (request->state != LIBUSB_REQUEST_QUEUED || libusb_endpoint_busy(ctx, request->endpoint.ep)) {
            continue;
        }

        hport = request->transfer.dev_handle->hport;
        if (!hport || !hport->connected) {
            libusb_request_finish(request, LIBUSB_ERROR_NO_DEVICE, LIBUSB_TRANSFER_NO_DEVICE);
            continue;
        }

        ret = libusb_request_start(request);
        if (ret < 0) {
            libusb_request_finish(request, ret, libusb_transfer_status(ret));
        }
    }
}

static void libusb_collect_completions(libusb_context *ctx)
{
    struct libusb_request *request;
    usb_dlist_t *node;

    usb_dlist_for_each(node, &ctx->requests)
    {
        request = usb_dlist_entry(node, struct libusb_request, node);
        if (request->state == LIBUSB_REQUEST_ACTIVE && request->completed) {
            libusb_request_finish(request, 0, LIBUSB_TRANSFER_COMPLETED);
        }
    }
    libusb_start_queued(ctx);
}

void libusb_disconnect(libusb_context *ctx, struct usbh_hubport *hport)
{
    struct libusb_request *request;
    libusb_device_handle *dev_handle;
    usb_dlist_t *node;
    usb_slist_t *handle_node;

    usb_dlist_for_each(node, &ctx->requests)
    {
        request = usb_dlist_entry(node, struct libusb_request, node);
        if (request->transfer.dev_handle->hport == hport && request->state != LIBUSB_REQUEST_READY) {
            libusb_request_finish(request, LIBUSB_ERROR_NO_DEVICE, LIBUSB_TRANSFER_NO_DEVICE);
        }
    }

    usb_slist_for_each(handle_node, &ctx->handles)
    {
        dev_handle = usb_slist_entry(handle_node, libusb_device_handle, node);
        if (dev_handle->hport == hport) {
            dev_handle->hport = NULL;
        }
    }
}

static int libusb_prepare_transfer(struct libusb_request *request)
{
    struct libusb_transfer *transfer = &request->transfer;

    if ((transfer->type != LIBUSB_TRANSFER_TYPE_BULK && transfer->type != LIBUSB_TRANSFER_TYPE_INTERRUPT) ||
        (transfer->flags & ~LIBUSB_TRANSFER_SHORT_NOT_OK)) {
        return LIBUSB_ERROR_NOT_SUPPORTED;
    }

    if (transfer->length < 0 || (transfer->length && !transfer->buffer)) {
        return LIBUSB_ERROR_INVALID_PARAM;
    }

    request->length = transfer->length;
    request->data = transfer->buffer;
    return 0;
}

static int libusb_request_submit(struct libusb_request *request)
{
    struct libusb_transfer *transfer = &request->transfer;
    libusb_device_handle *dev_handle = transfer->dev_handle;
    libusb_context *ctx = dev_handle->ctx;
    int ret = 0;

    usb_osal_mutex_take(ctx->mutex);
    if (request->state != LIBUSB_REQUEST_IDLE) {
        ret = LIBUSB_ERROR_BUSY;
        goto out;
    }
    if (!dev_handle->hport || !dev_handle->hport->connected) {
        ret = LIBUSB_ERROR_NO_DEVICE;
        goto out;
    }

    if (!request->timeout) {
        ret = libusb_prepare_transfer(request);
        if (ret < 0) {
            goto out;
        }
    }

    request->endpoint = libusb_find_endpoint(dev_handle, transfer->endpoint, transfer->type);
    if (!request->endpoint.ep) {
        ret = LIBUSB_ERROR_NOT_FOUND;
        goto out;
    }

    memset(&request->urb, 0, sizeof(request->urb));
    request->completed = false;
    transfer->actual_length = 0;

    libusb_collect_completions(ctx);
    if (libusb_endpoint_busy(ctx, request->endpoint.ep)) {
        request->state = LIBUSB_REQUEST_QUEUED;
    } else {
        ret = libusb_request_start(request);
        if (ret < 0) {
            if (request->urb.hcpriv) {
                usbh_kill_urb(&request->urb);
            }
            request->state = LIBUSB_REQUEST_IDLE;
            goto out;
        }
    }
    usb_dlist_insert_before(&ctx->requests, &request->node);

out:
    usb_osal_mutex_give(ctx->mutex);
    return ret;
}

static struct libusb_request *libusb_request_alloc(uint32_t timeout)
{
    struct libusb_request *request;

    request = usb_osal_malloc(sizeof(*request));
    if (!request) {
        return NULL;
    }

    memset(request, 0, sizeof(*request));
    request->timeout = timeout;
    if (timeout) {
        request->waitsem = usb_osal_sem_create(0);
        if (!request->waitsem) {
            usb_osal_free(request);
            return NULL;
        }
    }

    return request;
}

static void libusb_request_free(struct libusb_request *request)
{
    if (request->timeout) {
        usb_osal_sem_delete(request->waitsem);
    }
    usb_osal_free(request);
}

struct libusb_transfer *libusb_alloc_transfer(int iso_packets)
{
    struct libusb_request *request;

    if (iso_packets != 0) {
        return NULL;
    }
    request = libusb_request_alloc(0);
    if (!request) {
        return NULL;
    }
    return &request->transfer;
}

void libusb_free_transfer(struct libusb_transfer *transfer)
{
    if (transfer) {
        libusb_request_free(usb_container_of(transfer, struct libusb_request, transfer));
    }
}

int libusb_submit_transfer(struct libusb_transfer *transfer)
{
    struct libusb_request *request = usb_container_of(transfer, struct libusb_request, transfer);

    return libusb_request_submit(request);
}

int libusb_cancel_transfer(struct libusb_transfer *transfer)
{
    struct libusb_request *request = usb_container_of(transfer, struct libusb_request, transfer);
    libusb_context *ctx = transfer->dev_handle->ctx;
    int ret = LIBUSB_ERROR_NOT_FOUND;

    usb_osal_mutex_take(ctx->mutex);
    if (request->state == LIBUSB_REQUEST_QUEUED ||
        (request->state == LIBUSB_REQUEST_ACTIVE && !request->completed)) {
        libusb_request_finish(request, 0, LIBUSB_TRANSFER_CANCELLED);
        libusb_start_queued(ctx);
        ret = 0;
    }
    usb_osal_mutex_give(ctx->mutex);
    return ret;
}

static struct libusb_request *libusb_take_event(libusb_context *ctx)
{
    struct libusb_request *request;
    usb_dlist_t *node;

    libusb_collect_completions(ctx);
    usb_dlist_for_each(node, &ctx->requests)
    {
        request = usb_dlist_entry(node, struct libusb_request, node);
        if (!request->timeout && request->state == LIBUSB_REQUEST_READY) {
            usb_dlist_remove(&request->node);
            request->state = LIBUSB_REQUEST_IDLE;
            return request;
        }
    }
    return NULL;
}

void libusb_event_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    libusb_context *ctx = (libusb_context *)CONFIG_USB_OSAL_THREAD_GET_ARGV;
    struct libusb_request *request;
    bool stopping;

    while (1) {
        usb_osal_mutex_take(ctx->mutex);
        request = libusb_take_event(ctx);
        stopping = ctx->stopping;
        usb_osal_mutex_give(ctx->mutex);

        if (request) {
            if (request->transfer.callback) {
                request->transfer.callback(&request->transfer);
            }
        } else if (stopping) {
            break;
        } else {
            usb_osal_sem_take(ctx->event_sem, USB_OSAL_WAITING_FOREVER);
        }
    }
    usb_osal_sem_give(ctx->exit_sem);
    usb_osal_thread_delete(NULL);
}

static int libusb_run_request(struct libusb_request *request)
{
    libusb_context *ctx = request->transfer.dev_handle->ctx;
    int ret;

    ret = libusb_request_submit(request);
    if (ret == 0) {
        usb_osal_sem_take(request->waitsem, request->timeout);
        usb_osal_mutex_take(ctx->mutex);
        if (request->state != LIBUSB_REQUEST_READY) {
            if (request->completed) {
                libusb_request_finish(request, 0, LIBUSB_TRANSFER_COMPLETED);
            } else {
                libusb_request_finish(request, LIBUSB_ERROR_TIMEOUT, LIBUSB_TRANSFER_TIMED_OUT);
            }
        }
        usb_dlist_remove(&request->node);
        libusb_collect_completions(ctx);
        usb_osal_mutex_give(ctx->mutex);
        ret = request->result;
    }

    return ret;
}

int libusb_control_transfer(libusb_device_handle *dev_handle, uint8_t bmRequestType, uint8_t bRequest,
                            uint16_t wValue, uint16_t wIndex, unsigned char *data, uint16_t wLength, unsigned int timeout)
{
    struct usb_setup_packet setup = {
        .bmRequestType = bmRequestType,
        .bRequest = bRequest,
        .wValue = wValue,
        .wIndex = wIndex,
        .wLength = wLength
    };
    libusb_context *ctx = dev_handle->ctx;
    struct usbh_hubport *hport;
    int ret;

    (void)timeout;

    if (wLength && !data) {
        return LIBUSB_ERROR_INVALID_PARAM;
    }

    usb_osal_mutex_take(ctx->mutex);
    hport = dev_handle->hport;
    usb_osal_mutex_give(ctx->mutex);
    if (!hport) {
        return LIBUSB_ERROR_NO_DEVICE;
    }

    ret = usbh_control_transfer(hport, &setup, data);
    return ret < 0 ? libusb_transfer_error(ret) : ret;
}

static int libusb_data_transfer(libusb_device_handle *dev_handle, unsigned char endpoint, uint8_t type, unsigned char *data,
                                int length, int *transferred, unsigned int timeout)
{
    struct libusb_request *request;
    int ret;

    if (length < 0 || (length && !data)) {
        return LIBUSB_ERROR_INVALID_PARAM;
    }

    request = libusb_request_alloc(timeout ? timeout : USB_OSAL_WAITING_FOREVER);
    if (!request) {
        if (transferred) {
            *transferred = 0;
        }
        return LIBUSB_ERROR_NO_MEM;
    }

    request->transfer.dev_handle = dev_handle;
    request->transfer.endpoint = endpoint;
    request->transfer.type = type;
    request->data = data;
    request->length = length;
    ret = libusb_run_request(request);
    if (transferred) {
        *transferred = request->transfer.actual_length;
    }
    libusb_request_free(request);
    return ret;
}

int libusb_bulk_transfer(libusb_device_handle *dev_handle, unsigned char endpoint, unsigned char *data,
                         int length, int *transferred, unsigned int timeout)
{
    return libusb_data_transfer(dev_handle, endpoint, LIBUSB_TRANSFER_TYPE_BULK, data, length, transferred, timeout);
}

int libusb_interrupt_transfer(libusb_device_handle *dev_handle, unsigned char endpoint, unsigned char *data,
                              int length, int *transferred, unsigned int timeout)
{
    return libusb_data_transfer(dev_handle, endpoint, LIBUSB_TRANSFER_TYPE_INTERRUPT, data, length, transferred, timeout);
}

static void libusb_fill_transfer(struct libusb_transfer *transfer, libusb_device_handle *dev_handle, uint8_t type, unsigned char endpoint,
                                 unsigned char *buffer, int length, libusb_transfer_cb_fn callback, void *user_data, unsigned int timeout)
{
    transfer->dev_handle = dev_handle;
    transfer->type = type;
    transfer->endpoint = endpoint;
    transfer->buffer = buffer;
    transfer->length = length;
    transfer->callback = callback;
    transfer->user_data = user_data;
    transfer->timeout = timeout;
}

void libusb_fill_bulk_transfer(struct libusb_transfer *transfer, libusb_device_handle *dev_handle, unsigned char endpoint,
                               unsigned char *buffer, int length, libusb_transfer_cb_fn callback, void *user_data, unsigned int timeout)
{
    libusb_fill_transfer(transfer, dev_handle, LIBUSB_TRANSFER_TYPE_BULK, endpoint, buffer, length, callback, user_data, timeout);
}

void libusb_fill_interrupt_transfer(struct libusb_transfer *transfer, libusb_device_handle *dev_handle, unsigned char endpoint,
                                    unsigned char *buffer, int length, libusb_transfer_cb_fn callback, void *user_data, unsigned int timeout)
{
    libusb_fill_transfer(transfer, dev_handle, LIBUSB_TRANSFER_TYPE_INTERRUPT, endpoint, buffer, length, callback, user_data, timeout);
}
