/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "libusb_private.h"

#define LIBUSB_STRING_DESC_LEN 255

int libusb_get_device_descriptor(libusb_device *dev, struct libusb_device_descriptor *desc)
{
    const struct usb_device_descriptor *device = &dev->device_desc;

    *desc = (struct libusb_device_descriptor){
        .bLength = device->bLength,
        .bDescriptorType = device->bDescriptorType,
        .bcdUSB = device->bcdUSB,
        .bDeviceClass = device->bDeviceClass,
        .bDeviceSubClass = device->bDeviceSubClass,
        .bDeviceProtocol = device->bDeviceProtocol,
        .bMaxPacketSize0 = device->bMaxPacketSize0,
        .idVendor = device->idVendor,
        .idProduct = device->idProduct,
        .bcdDevice = device->bcdDevice,
        .iManufacturer = device->iManufacturer,
        .iProduct = device->iProduct,
        .iSerialNumber = device->iSerialNumber,
        .bNumConfigurations = device->bNumConfigurations
    };
    return 0;
}

static uint16_t libusb_read_le16(const uint8_t *data)
{
    return data[0] | ((uint16_t)data[1] << 8);
}

static void libusb_copy_config(struct libusb_config_descriptor *config, struct libusb_interface *intf,
                               struct libusb_interface_descriptor *alt, struct libusb_endpoint_descriptor *ep,
                               const uint8_t *data)
{
    const uint8_t **extra = &config->extra;
    int *extra_length = &config->extra_length;

    config->bLength = data[0];
    config->bDescriptorType = data[1];
    config->wTotalLength = libusb_read_le16(data + 2);
    config->bNumInterfaces = data[4];
    config->bConfigurationValue = data[5];
    config->iConfiguration = data[6];
    config->bmAttributes = data[7];
    config->MaxPower = data[8];
    config->interface = intf;

    /* The host core validated this configuration during enumeration. */
    for (uint16_t offset = config->bLength; offset < config->wTotalLength; offset += data[offset]) {
        const uint8_t *desc = data + offset;

        switch (desc[1]) {
            case USB_DESCRIPTOR_TYPE_INTERFACE:
                alt->bLength = desc[0];
                alt->bDescriptorType = desc[1];
                alt->bInterfaceNumber = desc[2];
                alt->bAlternateSetting = desc[3];
                alt->bNumEndpoints = desc[4];
                alt->bInterfaceClass = desc[5];
                alt->bInterfaceSubClass = desc[6];
                alt->bInterfaceProtocol = desc[7];
                alt->iInterface = desc[8];
                alt->endpoint = alt->bNumEndpoints ? ep : NULL;
                if (alt->bAlternateSetting == 0) {
                    intf[alt->bInterfaceNumber].altsetting = alt;
                }
                intf[alt->bInterfaceNumber].num_altsetting++;
                extra = &alt->extra;
                extra_length = &alt->extra_length;
                alt++;
                break;
            case USB_DESCRIPTOR_TYPE_ENDPOINT:
                ep->bLength = desc[0];
                ep->bDescriptorType = desc[1];
                ep->bEndpointAddress = desc[2];
                ep->bmAttributes = desc[3];
                ep->wMaxPacketSize = libusb_read_le16(desc + 4);
                ep->bInterval = desc[6];
                if (ep->bLength >= 9) {
                    ep->bRefresh = desc[7];
                    ep->bSynchAddress = desc[8];
                }
                extra = &ep->extra;
                extra_length = &ep->extra_length;
                ep++;
                break;
            default:
                if (!*extra) {
                    *extra = desc;
                }
                *extra_length += desc[0];
                break;
        }
    }
}

int libusb_get_config_descriptor(libusb_device *dev, uint8_t config_index, struct libusb_config_descriptor **config)
{
    const uint8_t *data = dev->config_desc;
    size_t alt_count = 0;
    size_t ep_count = 0;
    struct libusb_interface *intf;
    struct libusb_interface_descriptor *alt;
    struct libusb_endpoint_descriptor *ep;
    struct libusb_config_descriptor *desc;
    uint8_t *raw;
    size_t size;

    *config = NULL;
    if (config_index != dev->config_index || !dev->config_len) {
        return LIBUSB_ERROR_NOT_FOUND;
    }

    for (uint16_t offset = data[0]; offset < dev->config_len; offset += data[offset]) {
        switch (data[offset + 1]) {
            case USB_DESCRIPTOR_TYPE_INTERFACE:
                alt_count++;
                break;
            case USB_DESCRIPTOR_TYPE_ENDPOINT:
                ep_count++;
                break;
            default:
                break;
        }
    }

    size = sizeof(*desc) + data[4] * sizeof(*intf) + alt_count * sizeof(*alt) + ep_count * sizeof(*ep);
    desc = usb_osal_malloc(size + dev->config_len);
    if (!desc) {
        return LIBUSB_ERROR_NO_MEM;
    }

    memset(desc, 0, size);
    intf = (struct libusb_interface *)(desc + 1);
    alt = (struct libusb_interface_descriptor *)(intf + data[4]);
    ep = (struct libusb_endpoint_descriptor *)(alt + alt_count);
    raw = (uint8_t *)(ep + ep_count);
    memcpy(raw, data, dev->config_len);
    libusb_copy_config(desc, intf, alt, ep, raw);
    *config = desc;
    return 0;
}

void libusb_free_config_descriptor(struct libusb_config_descriptor *config)
{
    if (config) {
        usb_osal_free(config);
    }
}

int libusb_get_configuration(libusb_device_handle *dev_handle, int *config)
{
    USB_MEM_ALIGNX uint8_t buffer[CONFIG_USB_ALIGN_SIZE];
    int ret;

    ret = libusb_control_transfer(dev_handle, USB_REQUEST_DIR_IN | USB_REQUEST_STANDARD | USB_REQUEST_RECIPIENT_DEVICE,
                                  USB_REQUEST_GET_CONFIGURATION, 0, 0, buffer, 1, 0);
    if (ret < 0) {
        return ret;
    }
    if (ret != 1) {
        return LIBUSB_ERROR_IO;
    }

    *config = buffer[0];
    return 0;
}

int libusb_get_string_descriptor_ascii(libusb_device_handle *dev_handle, uint8_t desc_index, unsigned char *data, int length)
{
    USB_MEM_ALIGNX uint8_t buffer[USB_ALIGN_UP(LIBUSB_STRING_DESC_LEN, CONFIG_USB_ALIGN_SIZE)];
    uint8_t request_type = USB_REQUEST_DIR_IN | USB_REQUEST_STANDARD | USB_REQUEST_RECIPIENT_DEVICE;
    uint16_t value = USB_DESCRIPTOR_TYPE_STRING << 8;
    uint16_t langid;
    int ret;
    int count = 0;

    if (desc_index == 0 || length < 1 || !data) {
        return LIBUSB_ERROR_INVALID_PARAM;
    }

    ret = libusb_control_transfer(dev_handle, request_type, USB_REQUEST_GET_DESCRIPTOR, value, 0,
                                  buffer, LIBUSB_STRING_DESC_LEN, 0);
    if (ret < 0) {
        return ret;
    }
    if (ret < 4) {
        return LIBUSB_ERROR_IO;
    }

    langid = libusb_read_le16(buffer + 2);
    ret = libusb_control_transfer(dev_handle, request_type, USB_REQUEST_GET_DESCRIPTOR, value | desc_index,
                                  langid, buffer, LIBUSB_STRING_DESC_LEN, 0);
    if (ret < 0) {
        return ret;
    }

    if (ret < 2) {
        return LIBUSB_ERROR_IO;
    }

    for (int i = 2; i + 1 < ret && count < length - 1; i += 2) {
        uint16_t ch = libusb_read_le16(buffer + i);

        data[count++] = ch < 0x80 ? (uint8_t)ch : '?';
    }
    data[count] = '\0';
    return count;
}
