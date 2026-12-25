/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbd_core.h"
#ifdef CONFIG_USBDEV_EP0_THREAD
#include "usb_osal.h"

#define USB_EP0_STATE_SETUP 0
#define USB_EP0_STATE_IN    1
#define USB_EP0_STATE_OUT   2
#endif

#undef USB_DBG_TAG
#define USB_DBG_TAG "usbd_core"
#include "usb_log.h"

/* general descriptor field offsets */
#define DESC_bLength         0 /** Length offset */
#define DESC_bDescriptorType 1 /** Descriptor type offset */

/* config descriptor field offsets */
#define CONF_DESC_wTotalLength        2 /** Total length offset */
#define CONF_DESC_bConfigurationValue 5 /** Configuration value offset */
#define CONF_DESC_bmAttributes        7 /** configuration characteristics */

/* interface descriptor field offsets */
#define INTF_DESC_bInterfaceNumber  2 /** Interface number offset */
#define INTF_DESC_bAlternateSetting 3 /** Alternate setting offset */

#ifndef CONFIG_USBDEV_MAX_INTERFACES
#define CONFIG_USBDEV_MAX_INTERFACES 16
#endif

struct usbd_tx_rx_msg {
    uint8_t ep;
    uint8_t ep_type;
    uint8_t ep_mult;
    uint16_t ep_mps;
    uint8_t ep_interval;
    uint8_t ep_maxburst;
    uint8_t ep_maxstream;
    uint16_t ep_bytes_per_interval;
    uint32_t nbytes;
    usbd_endpoint_callback cb;
};

USB_NOCACHE_RAM_SECTION struct usbd_core_priv {
    /* Buffer used for storing standard, class and vendor request data */
    USB_MEM_ALIGNX uint8_t req_data[USB_ALIGN_UP(CONFIG_USBDEV_REQUEST_BUFFER_LEN, CONFIG_USB_ALIGN_SIZE)];
    struct usb_setup_packet setup; /** Setup packet */
    uint8_t *ep0_data_buf;         /** Pointer to data buffer */
    uint32_t ep0_data_buf_residue; /** Remaining bytes in buffer */
    uint32_t ep0_data_buf_len;     /** Total length of control transfer */
    bool zlp_flag;                 /** Zero length packet flag of control transfer */

    const struct usb_descriptor *descriptors; /** Pointer to registered descriptors */

    uint8_t configuration; /** Currently selected configuration */
    uint8_t device_address;
    uint8_t ep0_next_state;
    bool self_powered;
    bool remote_wakeup_support;
    bool remote_wakeup_enabled;
    bool u1_enable;
    bool u2_enable;
    bool is_suspend;
    uint8_t speed;
#ifdef CONFIG_USBDEV_TEST_MODE
    bool test_req;
#endif
#ifdef CONFIG_USBDEV_EP0_THREAD
    usb_osal_mq_t usbd_ep0_mq;
    usb_osal_thread_t usbd_ep0_thread;
#endif
    struct usbd_interface *intf[CONFIG_USBDEV_MAX_INTERFACES];
    uint8_t intf_altsetting[CONFIG_USBDEV_MAX_INTERFACES];
    uint8_t intf_offset;

    struct usbd_tx_rx_msg tx_msg[16];
    struct usbd_tx_rx_msg rx_msg[16];

    void (*event_handler)(uint8_t busid, uint8_t event);
} g_usbd_core[CONFIG_USBDEV_MAX_BUS];

struct usbd_bus g_usbdev_bus[CONFIG_USBDEV_MAX_BUS];

static void usbd_class_event_notify_handler(uint8_t busid, uint8_t event, void *arg);

static void usbd_print_setup(struct usb_setup_packet *setup)
{
    USB_LOG_ERR("Setup: "
                "bmRequestType 0x%02x, bRequest 0x%02x, wValue 0x%04x, wIndex 0x%04x, wLength 0x%04x\r\n",
                setup->bmRequestType,
                setup->bRequest,
                setup->wValue,
                setup->wIndex,
                setup->wLength);
}

#if (CONFIG_USB_DBG_LEVEL >= USB_DBG_LOG)
static const char *usb_ep0_state_string[] = {
    "setup",
    "indata",
    "outdata",
    "instatus",
    "outstatus"
};
#endif

static bool is_device_configured(uint8_t busid)
{
    return (g_usbd_core[busid].configuration != 0);
}

/**
 * @brief configure and enable endpoint
 *
 * This function sets endpoint configuration according to one specified in USB
 * endpoint descriptor and then enables it for data transfers.
 *
 * @param [in]  busid busid
 * @param [in]  ep Endpoint descriptor byte array
 *
 * @return true if successfully configured and enabled
 */
static bool usbd_set_endpoint(uint8_t busid, const struct usb_endpoint_descriptor *ep)
{
    USB_LOG_DBG("Open ep:0x%02x type:%u mps:%u\r\n",
                ep->bEndpointAddress,
                USB_GET_ENDPOINT_TYPE(ep->bmAttributes),
                USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize));

    if (ep->bEndpointAddress & 0x80) {
        g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_mps = USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize);
        g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_mult = USB_GET_MULT(ep->wMaxPacketSize);
        g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_type = USB_GET_ENDPOINT_TYPE(ep->bmAttributes);
        g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_interval = ep->bInterval;
    } else {
        g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_mps = USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize);
        g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_mult = USB_GET_MULT(ep->wMaxPacketSize);
        g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_type = USB_GET_ENDPOINT_TYPE(ep->bmAttributes);
        g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_interval = ep->bInterval;
    }

    return usbd_ep_open(busid, ep) == 0 ? true : false;
}
/**
 * @brief Disable endpoint for transferring data
 *
 * This function cancels transfers that are associated with endpoint and
 * disabled endpoint itself.
 *
 * @param [in]  busid busid
 * @param [in]  ep Endpoint descriptor byte array
 *
 * @return true if successfully deconfigured and disabled
 */
static bool usbd_reset_endpoint(uint8_t busid, const struct usb_endpoint_descriptor *ep)
{
    USB_LOG_DBG("Close ep:0x%02x type:%u\r\n",
                ep->bEndpointAddress,
                USB_GET_ENDPOINT_TYPE(ep->bmAttributes));

    return usbd_ep_close(busid, ep->bEndpointAddress) == 0 ? true : false;
}

/**
 * @brief Set endpoint companion descriptor for the specified endpoint
 */
static bool usbd_set_endpoint_extra(uint8_t busid, const struct usb_endpoint_descriptor *ep, const struct usb_endpoint_companion_descriptor *ep_comp)
{
    USB_LOG_DBG("Set ep maxburst:%u bmAttributes:%u wBytesPerInterval:%u\r\n",
                ep_comp->bMaxBurst,
                ep_comp->bmAttributes,
                ep_comp->wBytesPerInterval);

    if (ep->bEndpointAddress & 0x80) {
        g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_maxburst = ep_comp->bMaxBurst + 1;
        g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_bytes_per_interval = 0;

        switch (USB_GET_ENDPOINT_TYPE(ep->bmAttributes)) {
            case USB_ENDPOINT_TYPE_BULK:
                g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_maxstream = 1 << (ep_comp->bmAttributes & 0x1f);
                break;
            case USB_ENDPOINT_TYPE_INTERRUPT:
                g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_maxstream = 0;
                g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_bytes_per_interval = ep_comp->wBytesPerInterval;
                break;

            case USB_ENDPOINT_TYPE_ISOCHRONOUS:
                g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_maxstream = 0;
                g_usbd_core[busid].tx_msg[ep->bEndpointAddress & 0x7f].ep_bytes_per_interval = ep_comp->wBytesPerInterval;
                break;

            default:
                break;
        }
    } else {
        g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_maxburst = ep_comp->bMaxBurst + 1;
        g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_bytes_per_interval = 0;

        switch (USB_GET_ENDPOINT_TYPE(ep->bmAttributes)) {
            case USB_ENDPOINT_TYPE_BULK:
                g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_maxstream = 2 << (ep_comp->bmAttributes & 0x1f);
                break;
            case USB_ENDPOINT_TYPE_INTERRUPT:
                g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_maxstream = 0;
                g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_bytes_per_interval = ep_comp->wBytesPerInterval;
                break;

            case USB_ENDPOINT_TYPE_ISOCHRONOUS:
                g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_maxstream = 0;
                g_usbd_core[busid].rx_msg[ep->bEndpointAddress & 0x7f].ep_bytes_per_interval = ep_comp->wBytesPerInterval;
                break;

            default:
                break;
        }
    }
    return usbd_ep_open_extra(busid, ep, ep_comp) == 0 ? true : false;
}
/**
 * @brief get specified USB descriptor
 *
 * This function parses the list of installed USB descriptors and attempts
 * to find the specified USB descriptor.
 *
 * @param [in]  busid busid
 * @param [in]  type_index Type and index of the descriptor
 * @param [out] data       Descriptor data
 * @param [out] len        Descriptor length
 *
 * @return true if the descriptor was found, false otherwise
 */
static bool usbd_get_descriptor(uint8_t busid, uint16_t type_index, uint8_t **data, uint32_t *len)
{
    uint8_t type = 0U;
    uint8_t index = 0U;
    bool found = true;
    uint32_t desc_len = 0;
    const char *string = NULL;
    const uint8_t *desc = NULL;

    type = HI_BYTE(type_index);
    index = LO_BYTE(type_index);

    switch (type) {
        case USB_DESCRIPTOR_TYPE_DEVICE:
            g_usbd_core[busid].speed = usbd_get_port_speed(busid); /* before we get device descriptor, we have known steady port speed */

            if (g_usbd_core[busid].descriptors->device_descriptor_callback == NULL) {
                found = false;
                break;
            }
            desc = g_usbd_core[busid].descriptors->device_descriptor_callback(g_usbd_core[busid].speed);
            if (desc == NULL) {
                found = false;
                break;
            }
            desc_len = desc[0];
            break;
        case USB_DESCRIPTOR_TYPE_CONFIGURATION:
            if (g_usbd_core[busid].descriptors->config_descriptor_callback == NULL) {
                found = false;
                break;
            }
            desc = g_usbd_core[busid].descriptors->config_descriptor_callback(g_usbd_core[busid].speed);
            if (desc == NULL) {
                found = false;
                break;
            }
            desc_len = ((desc[CONF_DESC_wTotalLength]) | (desc[CONF_DESC_wTotalLength + 1] << 8));

            g_usbd_core[busid].self_powered = (desc[7] & USB_CONFIG_POWERED_MASK) ? true : false;
            g_usbd_core[busid].remote_wakeup_support = (desc[7] & USB_CONFIG_REMOTE_WAKEUP) ? true : false;
            break;
        case USB_DESCRIPTOR_TYPE_STRING:
            if (index == USB_OSDESC_STRING_DESC_INDEX) {
                if (!g_usbd_core[busid].descriptors->msosv1_descriptor) {
                    found = false;
                    break;
                }

                desc = (uint8_t *)g_usbd_core[busid].descriptors->msosv1_descriptor->string;
                desc_len = g_usbd_core[busid].descriptors->msosv1_descriptor->string[0];
            } else {
                if (g_usbd_core[busid].descriptors->string_descriptor_callback == NULL) {
                    found = false;
                    break;
                }
                string = g_usbd_core[busid].descriptors->string_descriptor_callback(g_usbd_core[busid].speed, index);
                if (string == NULL) {
                    found = false;
                    break;
                }

                if (index == USB_STRING_LANGID_INDEX) {
                    (*data)[0] = 4;
                    (*data)[1] = USB_DESCRIPTOR_TYPE_STRING;
                    (*data)[2] = string[0];
                    (*data)[3] = string[1];

                    *len = 4;
                    return true;
                }

                size_t str_size;
                uint16_t total_size;

                str_size = strlen(string);
                if (str_size > ((UINT8_MAX - 2) / 2)) {
                    return false;
                }

                total_size = 2 * str_size + 2;
                if (total_size > CONFIG_USBDEV_REQUEST_BUFFER_LEN) {
                    USB_LOG_ERR("string size overflow\r\n");
                    return false;
                }

                (*data)[0] = total_size;
                (*data)[1] = USB_DESCRIPTOR_TYPE_STRING;

                for (uint16_t i = 0; i < str_size; i++) {
                    (*data)[2 * i + 2] = string[i];
                    (*data)[2 * i + 3] = 0x00;
                }

                *len = total_size;
                return true;
            }
            break;
        case USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER:
#ifndef CONFIG_USB_HS
            return false;
#else
            if (g_usbd_core[busid].descriptors->device_quality_descriptor_callback == NULL) {
                found = false;
                break;
            }
            desc = g_usbd_core[busid].descriptors->device_quality_descriptor_callback(g_usbd_core[busid].speed);
            if (desc == NULL) {
                found = false;
                break;
            }
            desc_len = desc[0];
            break;
#endif
        case USB_DESCRIPTOR_TYPE_OTHER_SPEED:
            if (g_usbd_core[busid].descriptors->other_speed_descriptor_callback == NULL) {
                found = false;
                break;
            }
            desc = g_usbd_core[busid].descriptors->other_speed_descriptor_callback(g_usbd_core[busid].speed);
            if (desc == NULL) {
                found = false;
                break;
            }
            desc_len = ((desc[CONF_DESC_wTotalLength]) | (desc[CONF_DESC_wTotalLength + 1] << 8));
            break;

        case USB_DESCRIPTOR_TYPE_BINARY_OBJECT_STORE:
            if (!g_usbd_core[busid].descriptors->bos_descriptor) {
                found = false;
                break;
            }

            desc = (uint8_t *)g_usbd_core[busid].descriptors->bos_descriptor->string;
            desc_len = g_usbd_core[busid].descriptors->bos_descriptor->string_len;
            break;

        default:
            found = false;
            break;
    }

    if (found == false) {
        /* nothing found */
        USB_LOG_ERR("descriptor <type:%x,index:%x> not found!\r\n", type, index);
    } else {
        *data = (uint8_t *)desc;
        //memcpy(*data, desc, desc_len);
        *len = desc_len;
    }
    return found;
}

/**
 * @brief set USB configuration
 *
 * This function configures the device according to the specified configuration
 * index and alternate setting by parsing the installed USB descriptor list.
 * A configuration index of 0 unconfigures the device.
 *
 * @param [in] busid busid
 * @param [in] config_index Configuration index
 * @param [in] alt_setting  Alternate setting number
 *
 * @return true if successfully configured false if error or unconfigured
 */
static bool usbd_set_configuration(uint8_t busid, uint8_t config_index, uint8_t alt_setting)
{
    uint8_t cur_alt_setting = 0xFF;
    uint8_t cur_config = 0xFF;
    bool found = false;
    const uint8_t *p;
    uint32_t desc_len = 0;
    uint32_t current_desc_len = 0;

    p = g_usbd_core[busid].descriptors->config_descriptor_callback(g_usbd_core[busid].speed);
    if (p == NULL) {
        return false;
    }

    /* configure endpoints for this configuration/altsetting */
    while (p[DESC_bLength] != 0U) {
        switch (p[DESC_bDescriptorType]) {
            case USB_DESCRIPTOR_TYPE_CONFIGURATION:
                /* remember current configuration index */
                cur_config = p[CONF_DESC_bConfigurationValue];

                if (cur_config == config_index) {
                    found = true;

                    current_desc_len = 0;
                    desc_len = (p[CONF_DESC_wTotalLength]) |
                               (p[CONF_DESC_wTotalLength + 1] << 8);
                }

                break;

            case USB_DESCRIPTOR_TYPE_INTERFACE:
                /* remember current alternate setting */
                cur_alt_setting =
                    p[INTF_DESC_bAlternateSetting];
                break;

            case USB_DESCRIPTOR_TYPE_ENDPOINT:
                if ((cur_config != config_index) ||
                    (cur_alt_setting != alt_setting)) {
                    break;
                }

                found = usbd_set_endpoint(busid, (struct usb_endpoint_descriptor *)p);

                if (g_usbd_core[busid].speed >= USB_SPEED_SUPER) {
                    const uint8_t *ep_comp_desc;

                    ep_comp_desc = p;
                    ep_comp_desc += p[DESC_bLength];

                    if (ep_comp_desc[DESC_bLength] == USB_SIZEOF_ENDPOINT_COMPANION_DESC &&
                        ep_comp_desc[DESC_bDescriptorType] == USB_DESCRIPTOR_TYPE_ENDPOINT_COMPANION) {
                        usbd_set_endpoint_extra(busid, (struct usb_endpoint_descriptor *)p, (struct usb_endpoint_companion_descriptor *)ep_comp_desc);
                    } else {
                        USB_ASSERT("Invalid endpoint companion descriptor");
                    }
                }
                break;
            default:
                break;
        }

        /* skip to next descriptor */
        current_desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
        if (current_desc_len >= desc_len && desc_len) {
            break;
        }
    }

    return found;
}

/**
 * @brief set USB interface
 *
 * @param [in] busid busid
 * @param [in] iface Interface index
 * @param [in] alt_setting  Alternate setting number
 *
 * @return true if successfully configured false if error or unconfigured
 */
static bool usbd_set_interface(uint8_t busid, uint8_t iface, uint8_t alt_setting)
{
    const uint8_t *if_desc = NULL;
    struct usb_endpoint_descriptor *ep_desc;
    uint8_t cur_alt_setting = 0xFF;
    uint8_t cur_iface = 0xFF;
    bool ret = false;
    const uint8_t *p;
    uint32_t desc_len = 0;
    uint32_t current_desc_len = 0;

    p = g_usbd_core[busid].descriptors->config_descriptor_callback(g_usbd_core[busid].speed);
    if (p == NULL) {
        return false;
    }

    USB_LOG_DBG("iface %u alt_setting %u\r\n", iface, alt_setting);

    while (p[DESC_bLength] != 0U) {
        switch (p[DESC_bDescriptorType]) {
            case USB_DESCRIPTOR_TYPE_CONFIGURATION:
                current_desc_len = 0;
                desc_len = (p[CONF_DESC_wTotalLength]) |
                           (p[CONF_DESC_wTotalLength + 1] << 8);

                break;

            case USB_DESCRIPTOR_TYPE_INTERFACE:
                /* remember current alternate setting */
                cur_alt_setting = p[INTF_DESC_bAlternateSetting];
                cur_iface = p[INTF_DESC_bInterfaceNumber];

                if (cur_iface == iface &&
                    cur_alt_setting == alt_setting) {
                    if_desc = (void *)p;
                }

                break;

            case USB_DESCRIPTOR_TYPE_ENDPOINT:
                if (cur_iface == iface && if_desc != NULL) {
                    ep_desc = (struct usb_endpoint_descriptor *)p;

                    if (alt_setting == 0 && (((struct usb_interface_descriptor *)if_desc)->bNumEndpoints == 0)) {
                        ret = usbd_reset_endpoint(busid, ep_desc);
                        if (ret == false) {
                            return ret;
                        }
                    } else if (cur_alt_setting == alt_setting) {
                        ret = usbd_set_endpoint(busid, ep_desc);
                        if (ret == false) {
                            return ret;
                        }

                        if (g_usbd_core[busid].speed >= USB_SPEED_SUPER) {
                            const uint8_t *ep_comp_desc;

                            ep_comp_desc = p;
                            ep_comp_desc += p[DESC_bLength];

                            if (ep_comp_desc[DESC_bLength] == USB_SIZEOF_ENDPOINT_COMPANION_DESC &&
                                ep_comp_desc[DESC_bDescriptorType] == USB_DESCRIPTOR_TYPE_ENDPOINT_COMPANION) {
                                usbd_set_endpoint_extra(busid, ep_desc, (struct usb_endpoint_companion_descriptor *)ep_comp_desc);
                            } else {
                                USB_ASSERT("Invalid endpoint companion descriptor");
                            }
                        }
                    } else {
                    }
                }

                break;
            default:
                break;
        }

        /* skip to next descriptor */
        current_desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
        if (current_desc_len >= desc_len && desc_len) {
            break;
        }
    }

    if (if_desc) {
        usbd_class_event_notify_handler(busid, USBD_EVENT_SET_INTERFACE, (void *)if_desc);
    }

    return ret;
}

/**
 * @brief handle a standard device request
 *
 * @param [in]     busid    busid
 * @param [in]     setup    The setup packet
 * @param [in,out] data     Data buffer
 * @param [in,out] len      Pointer to data length
 *
 * @return true if the request was handled successfully
 */
static bool usbd_std_device_req_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    uint16_t value = setup->wValue;
    bool ret = true;

    switch (setup->bRequest) {
        case USB_REQUEST_GET_STATUS:
            /* bit 0: self-powered */
            /* bit 1: remote wakeup */
            (*data)[0] = 0x00;
            if (g_usbd_core[busid].self_powered) {
                (*data)[0] |= USB_GETSTATUS_SELF_POWERED;
            }
            if (g_usbd_core[busid].remote_wakeup_enabled) {
                (*data)[0] |= USB_GETSTATUS_REMOTE_WAKEUP;
            }
            if (g_usbd_core[busid].u1_enable) {
                (*data)[0] |= USB_GETSTATUS_U1_ENABLE;
            }
            if (g_usbd_core[busid].u2_enable) {
                (*data)[0] |= USB_GETSTATUS_U2_ENABLE;
            }

            (*data)[1] = 0x00;
            *len = 2;
            break;

        case USB_REQUEST_CLEAR_FEATURE:
        case USB_REQUEST_SET_FEATURE:
            if (value == USB_FEATURE_REMOTE_WAKEUP) {
                if (setup->bRequest == USB_REQUEST_SET_FEATURE) {
                    g_usbd_core[busid].remote_wakeup_enabled = true;
                    g_usbd_core[busid].event_handler(busid, USBD_EVENT_SET_REMOTE_WAKEUP);
                } else {
                    g_usbd_core[busid].remote_wakeup_enabled = false;
                    g_usbd_core[busid].event_handler(busid, USBD_EVENT_CLR_REMOTE_WAKEUP);
                }
            } else if (value == USB_FEATURE_U1_ENABLE) {
                if (setup->bRequest == USB_REQUEST_SET_FEATURE) {
                    g_usbd_core[busid].u1_enable = true;
                    g_usbd_core[busid].event_handler(busid, USBD_EVENT_SET_U1_ENABLE);
                } else {
                    g_usbd_core[busid].u1_enable = false;
                    g_usbd_core[busid].event_handler(busid, USBD_EVENT_CLR_U1_ENABLE);
                }
            } else if (value == USB_FEATURE_U2_ENABLE) {
                if (setup->bRequest == USB_REQUEST_SET_FEATURE) {
                    g_usbd_core[busid].u2_enable = true;
                    g_usbd_core[busid].event_handler(busid, USBD_EVENT_SET_U2_ENABLE);
                } else {
                    g_usbd_core[busid].u2_enable = false;
                    g_usbd_core[busid].event_handler(busid, USBD_EVENT_CLR_U2_ENABLE);
                }
            } else if (value == USB_FEATURE_TEST_MODE) {
#ifdef CONFIG_USBDEV_TEST_MODE
                g_usbd_core[busid].test_req = true;
#endif
            }

            *len = 0;
            break;

        case USB_REQUEST_SET_ADDRESS:
            g_usbd_core[busid].device_address = value;
            usbd_set_address(busid, value);
            *len = 0;
            break;

        case USB_REQUEST_GET_DESCRIPTOR:
            ret = usbd_get_descriptor(busid, value, data, len);
            break;

        case USB_REQUEST_SET_DESCRIPTOR:
            ret = false;
            break;

        case USB_REQUEST_GET_CONFIGURATION:
            (*data)[0] = g_usbd_core[busid].configuration;
            *len = 1;
            break;

        case USB_REQUEST_SET_CONFIGURATION:
            value &= 0xFF;

            if (value == 0) {
                g_usbd_core[busid].configuration = 0;
            } else if (!usbd_set_configuration(busid, value, 0)) {
                ret = false;
            } else {
                g_usbd_core[busid].configuration = value;
                g_usbd_core[busid].is_suspend = false;
                usbd_class_event_notify_handler(busid, USBD_EVENT_CONFIGURED, NULL);
                g_usbd_core[busid].event_handler(busid, USBD_EVENT_CONFIGURED);
            }
            *len = 0;
            break;

        case USB_REQUEST_GET_INTERFACE:
        case USB_REQUEST_SET_INTERFACE:
            ret = false;
            break;
        case USB_REQUEST_SET_SEL:
            *len = 0;
            break;
        case USB_REQUEST_SET_ISOCH_DLY:
            *len = 0;
            break;

        default:
            ret = false;
            break;
    }

    return ret;
}

/**
 * @brief handle a standard interface request
 *
 * @param [in]     busid    busid
 * @param [in]     setup    The setup packet
 * @param [in,out] data     Data buffer
 * @param [in,out] len      Pointer to data length
 *
 * @return true if the request was handled successfully
 */
static bool usbd_std_interface_req_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    uint8_t type = HI_BYTE(setup->wValue);
    uint8_t intf_num = LO_BYTE(setup->wIndex);
    bool ret = true;
    const uint8_t *p;
    uint32_t desc_len = 0;
    uint32_t current_desc_len = 0;
    uint8_t cur_iface = 0xFF;

    if (intf_num >= g_usbd_core[busid].intf_offset) {
        return false;
    }

    p = g_usbd_core[busid].descriptors->config_descriptor_callback(g_usbd_core[busid].speed);

    /* Only when device is configured, then interface requests can be valid. */
    if (!is_device_configured(busid)) {
        return false;
    }

    switch (setup->bRequest) {
        case USB_REQUEST_GET_STATUS:
            (*data)[0] = 0x00;
            (*data)[1] = 0x00;
            *len = 2;
            break;

        case USB_REQUEST_GET_DESCRIPTOR:
            if (type == 0x21) { /* HID_DESCRIPTOR_TYPE_HID */
                while (p[DESC_bLength] != 0U) {
                    switch (p[DESC_bDescriptorType]) {
                        case USB_DESCRIPTOR_TYPE_CONFIGURATION:
                            current_desc_len = 0;
                            desc_len = (p[CONF_DESC_wTotalLength]) |
                                       (p[CONF_DESC_wTotalLength + 1] << 8);

                            break;

                        case USB_DESCRIPTOR_TYPE_INTERFACE:
                            cur_iface = p[INTF_DESC_bInterfaceNumber];
                            break;
                        case 0x21:
                            if (cur_iface == intf_num) {
                                *data = (uint8_t *)p;
                                //memcpy(*data, p, p[DESC_bLength]);
                                *len = p[DESC_bLength];
                                return true;
                            }
                            break;
                        default:
                            break;
                    }

                    /* skip to next descriptor */
                    current_desc_len += p[DESC_bLength];
                    p += p[DESC_bLength];
                    if (current_desc_len >= desc_len && desc_len) {
                        break;
                    }
                }
            } else if (type == 0x22) { /* HID_DESCRIPTOR_TYPE_HID_REPORT */
                for (uint8_t i = 0; i < g_usbd_core[busid].intf_offset; i++) {
                    struct usbd_interface *intf = g_usbd_core[busid].intf[i];

                    if (intf && (intf->intf_num == intf_num)) {
                        *data = (uint8_t *)intf->hid_report_descriptor;
                        //memcpy(*data, intf->hid_report_descriptor, intf->hid_report_descriptor_len);
                        *len = intf->hid_report_descriptor_len;
                        return true;
                    }
                }
            }
            ret = false;
            break;
        case USB_REQUEST_CLEAR_FEATURE:
        case USB_REQUEST_SET_FEATURE:
            ret = false;
            break;
        case USB_REQUEST_GET_INTERFACE:
            (*data)[0] = g_usbd_core[busid].intf_altsetting[intf_num];
            *len = 1;
            break;

        case USB_REQUEST_SET_INTERFACE:
            ret = usbd_set_interface(busid, intf_num, setup->wValue);
            if (ret == false) {
                break;
            }
            g_usbd_core[busid].intf_altsetting[intf_num] = LO_BYTE(setup->wValue);

            *len = 0;
            break;

        default:
            ret = false;
            break;
    }

    return ret;
}

/**
 * @brief handle a standard endpoint request
 *
 * @param [in]     busid    busid
 * @param [in]     setup    The setup packet
 * @param [in,out] data     Data buffer
 * @param [in,out] len      Pointer to data length
 *
 * @return true if the request was handled successfully
 */
static bool usbd_std_endpoint_req_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    uint8_t ep = (uint8_t)setup->wIndex;
    bool ret = true;
    uint8_t stalled;

    /* Only when device is configured, then endpoint requests can be valid. */
    if (!is_device_configured(busid)) {
        return false;
    }

    if ((ep & 0x7f) >= 16) {
        return false;
    }

    switch (setup->bRequest) {
        case USB_REQUEST_GET_STATUS:
            usbd_ep_is_stalled(busid, ep, &stalled);
            if (stalled) {
                (*data)[0] = 0x01;
            } else {
                (*data)[0] = 0x00;
            }
            (*data)[1] = 0x00;
            *len = 2;
            break;
        case USB_REQUEST_CLEAR_FEATURE:
            if (setup->wValue == USB_FEATURE_ENDPOINT_HALT) {
                USB_LOG_ERR("ep:%02x clear halt\r\n", ep);

                usbd_ep_clear_stall(busid, ep);
                break;
            } else {
                ret = false;
            }
            *len = 0;
            break;
        case USB_REQUEST_SET_FEATURE:
            if (setup->wValue == USB_FEATURE_ENDPOINT_HALT) {
                USB_LOG_ERR("ep:%02x set halt\r\n", ep);

                usbd_ep_set_stall(busid, ep);
            } else {
                ret = false;
            }
            *len = 0;
            break;

        case USB_REQUEST_SYNCH_FRAME:
            ret = false;
            break;
        default:
            ret = false;
            break;
    }

    return ret;
}

/**
 * @brief handle standard requests (list in chapter 9)
 *
 * @param [in]     busid    busid
 * @param [in]     setup    The setup packet
 * @param [in,out] data     Data buffer
 * @param [in,out] len      Pointer to data length
 *
 * @return true if the request was handled successfully
 */
static int usbd_standard_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    int rc = 0;

    switch (setup->bmRequestType & USB_REQUEST_RECIPIENT_MASK) {
        case USB_REQUEST_RECIPIENT_DEVICE:
            if (usbd_std_device_req_handler(busid, setup, data, len) == false) {
                rc = -1;
            }

            break;

        case USB_REQUEST_RECIPIENT_INTERFACE:
            if (usbd_std_interface_req_handler(busid, setup, data, len) == false) {
                rc = -1;
            }

            break;

        case USB_REQUEST_RECIPIENT_ENDPOINT:
            if (usbd_std_endpoint_req_handler(busid, setup, data, len) == false) {
                rc = -1;
            }

            break;

        default:
            rc = -1;
            break;
    }

    return rc;
}

/**
 * @brief handler for class requests
 *
 * @param [in]     busid    busid
 * @param [in]     setup    The setup packet
 * @param [in,out] data     Data buffer
 * @param [in,out] len      Pointer to data length
 *
 * @return true if the request was handled successfully
 */
static int usbd_class_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    if ((setup->bmRequestType & USB_REQUEST_RECIPIENT_MASK) == USB_REQUEST_RECIPIENT_INTERFACE) {
        for (uint8_t i = 0; i < g_usbd_core[busid].intf_offset; i++) {
            struct usbd_interface *intf = g_usbd_core[busid].intf[i];

            if (intf && intf->class_interface_handler && (intf->intf_num == (setup->wIndex & 0xFF))) {
                return intf->class_interface_handler(busid, setup, data, len);
            }
        }
    } else if ((setup->bmRequestType & USB_REQUEST_RECIPIENT_MASK) == USB_REQUEST_RECIPIENT_ENDPOINT) {
        for (uint8_t i = 0; i < g_usbd_core[busid].intf_offset; i++) {
            struct usbd_interface *intf = g_usbd_core[busid].intf[i];

            if (intf && intf->class_endpoint_handler) {
                return intf->class_endpoint_handler(busid, setup, data, len);
            }
        }
    }
    return -1;
}

/**
 * @brief handler for vendor requests
 *
 * @param [in]     busid    busid
 * @param [in]     setup    The setup packet
 * @param [in,out] data     Data buffer
 * @param [in,out] len      Pointer to data length
 *
 * @return true if the request was handled successfully
 */
static int usbd_vendor_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    uint32_t desclen;

    if (g_usbd_core[busid].descriptors->msosv1_descriptor) {
        if (setup->bRequest == g_usbd_core[busid].descriptors->msosv1_descriptor->vendor_code) {
            switch (setup->wIndex) {
                case 0x04:
                    desclen = GET_LE32(g_usbd_core[busid].descriptors->msosv1_descriptor->compat_id);
                    *data = (uint8_t *)g_usbd_core[busid].descriptors->msosv1_descriptor->compat_id;
                    //memcpy(*data, g_usbd_core[busid].descriptors->msosv1_descriptor->compat_id, desclen);
                    *len = desclen;
                    return 0;
                case 0x05:
                    if (g_usbd_core[busid].descriptors->msosv1_descriptor->comp_id_property == NULL ||
                        setup->wValue >= g_usbd_core[busid].descriptors->msosv1_descriptor->comp_id_property_count ||
                        g_usbd_core[busid].descriptors->msosv1_descriptor->comp_id_property[setup->wValue] == NULL) {
                        return -1;
                    }

                    desclen = GET_LE32(g_usbd_core[busid].descriptors->msosv1_descriptor->comp_id_property[setup->wValue]);
                    *data = (uint8_t *)g_usbd_core[busid].descriptors->msosv1_descriptor->comp_id_property[setup->wValue];
                    //memcpy(*data, g_usbd_core[busid].descriptors->msosv1_descriptor->comp_id_property[setup->wValue], desclen);
                    *len = desclen;
                    return 0;
                default:
                    return -1;
            }
        }
    } else if (g_usbd_core[busid].descriptors->msosv2_descriptor) {
        if (setup->bRequest == g_usbd_core[busid].descriptors->msosv2_descriptor->vendor_code) {
            switch (setup->wIndex) {
                case WINUSB_REQUEST_GET_DESCRIPTOR_SET:
                    desclen = g_usbd_core[busid].descriptors->msosv2_descriptor->compat_id_len;
                    *data = (uint8_t *)g_usbd_core[busid].descriptors->msosv2_descriptor->compat_id;
                    //memcpy(*data, g_usbd_core[busid].descriptors->msosv2_descriptor->compat_id, desclen);
                    *len = desclen;
                    return 0;
                default:
                    return -1;
            }
        }
    }

    if (g_usbd_core[busid].descriptors->webusb_url_descriptor) {
        if (setup->bRequest == g_usbd_core[busid].descriptors->webusb_url_descriptor->vendor_code) {
            switch (setup->wIndex) {
                case WEBUSB_REQUEST_GET_URL:
                    desclen = g_usbd_core[busid].descriptors->webusb_url_descriptor->string_len;
                    *data = (uint8_t *)g_usbd_core[busid].descriptors->webusb_url_descriptor->string;
                    //memcpy(*data, g_usbd_core[busid].descriptors->webusb_url_descriptor->string, desclen);
                    *len = desclen;
                    return 0;
                default:
                    return -1;
            }
        }
    }

    for (uint8_t i = 0; i < g_usbd_core[busid].intf_offset; i++) {
        struct usbd_interface *intf = g_usbd_core[busid].intf[i];

        if (intf && intf->vendor_handler && (intf->vendor_handler(busid, setup, data, len) == 0)) {
            return 0;
        }
    }

    return -1;
}

/**
 * @brief handle setup request( standard/class/vendor/other)
 *
 * @param [in]     busid busid
 * @param [in]     setup The setup packet
 * @param [in,out] data  Data buffer
 * @param [in,out] len   Pointer to data length
 *
 * @return true if the request was handles successfully
 */
static bool usbd_setup_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    switch (setup->bmRequestType & USB_REQUEST_TYPE_MASK) {
        case USB_REQUEST_STANDARD:
            if (usbd_standard_request_handler(busid, setup, data, len) < 0) {
                /* Ignore error log for getting Device Qualifier Descriptor request */
                if ((setup->bRequest == 0x06) && (setup->wValue == 0x0600)) {
                    //USB_LOG_DBG("Ignore DQD in fs\r\n");
                    return false;
                }
                USB_LOG_ERR("standard request error\r\n");
                usbd_print_setup(setup);
                return false;
            }
            break;
        case USB_REQUEST_CLASS:
            if (usbd_class_request_handler(busid, setup, data, len) < 0) {
                USB_LOG_ERR("class request error\r\n");
                usbd_print_setup(setup);
                return false;
            }
            break;
        case USB_REQUEST_VENDOR:
            if (usbd_vendor_request_handler(busid, setup, data, len) < 0) {
                USB_LOG_ERR("vendor request error\r\n");
                usbd_print_setup(setup);
                return false;
            }
            break;

        default:
            return false;
    }

    return true;
}

static void usbd_class_event_notify_handler(uint8_t busid, uint8_t event, void *arg)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    for (uint8_t i = 0; i < g_usbd_core[busid].intf_offset; i++) {
        struct usbd_interface *intf = g_usbd_core[busid].intf[i];

        if (arg) {
            struct usb_interface_descriptor *desc = (struct usb_interface_descriptor *)arg;
            if (intf && intf->notify_handler && (desc->bInterfaceNumber == (intf->intf_num))) {
                intf->notify_handler(busid, event, arg);
            }
        } else {
            if (intf && intf->notify_handler) {
                intf->notify_handler(busid, event, arg);
            }
        }
    }
}

void usbd_event_sof_handler(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    g_usbd_core[busid].event_handler(busid, USBD_EVENT_SOF);
}

void usbd_event_connect_handler(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    g_usbd_core[busid].event_handler(busid, USBD_EVENT_CONNECTED);
}

void usbd_event_disconnect_handler(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    g_usbd_core[busid].configuration = 0;
    g_usbd_core[busid].event_handler(busid, USBD_EVENT_DISCONNECTED);
}

void usbd_event_resume_handler(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    g_usbd_core[busid].is_suspend = false;
    g_usbd_core[busid].event_handler(busid, USBD_EVENT_RESUME);
}

void usbd_event_suspend_handler(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    if (g_usbd_core[busid].device_address > 0) {
        g_usbd_core[busid].is_suspend = true;
        g_usbd_core[busid].event_handler(busid, USBD_EVENT_SUSPEND);
    }
}

void usbd_event_reset_handler(uint8_t busid)
{
    struct usb_endpoint_descriptor ep0;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    usbd_set_address(busid, 0);
    g_usbd_core[busid].device_address = 0;
    g_usbd_core[busid].configuration = 0;
    g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
    g_usbd_core[busid].speed = USB_SPEED_UNKNOWN;

    struct usb_device_descriptor *device_desc = (struct usb_device_descriptor *)g_usbd_core[busid].descriptors->device_descriptor_callback(g_usbd_core[busid].speed);
    ep0.wMaxPacketSize = device_desc->bMaxPacketSize0;

    ep0.bLength = 7;
    ep0.bDescriptorType = USB_DESCRIPTOR_TYPE_ENDPOINT;
    ep0.bmAttributes = USB_ENDPOINT_TYPE_CONTROL;
    ep0.bEndpointAddress = USB_CONTROL_IN_EP0;
    ep0.bInterval = 0;
    usbd_ep_open(busid, &ep0);

    ep0.bEndpointAddress = USB_CONTROL_OUT_EP0;
    usbd_ep_open(busid, &ep0);

    usbd_class_event_notify_handler(busid, USBD_EVENT_RESET, NULL);
    g_usbd_core[busid].event_handler(busid, USBD_EVENT_RESET);
}

static void __usbd_event_ep0_setup_complete_handler(uint8_t busid, struct usb_setup_packet *setup)
{
    uint8_t *buf;

    USB_LOG_DBG("[%s] 0x%02x 0x%02x 0x%04x 0x%04x 0x%04x\r\n",
                usb_ep0_state_string[usbd_get_ep0_next_state(busid)],
                setup->bmRequestType,
                setup->bRequest,
                setup->wValue,
                setup->wIndex,
                setup->wLength);

    if (setup->wLength > CONFIG_USBDEV_REQUEST_BUFFER_LEN) {
        if ((setup->bmRequestType & USB_REQUEST_DIR_MASK) == USB_REQUEST_DIR_OUT) {
            USB_LOG_ERR("Request buffer too small\r\n");
            usbd_ep_set_stall(busid, USB_CONTROL_IN_EP0);
            return;
        }
    }

    g_usbd_core[busid].ep0_data_buf = g_usbd_core[busid].req_data;
    g_usbd_core[busid].ep0_data_buf_residue = setup->wLength;
    g_usbd_core[busid].ep0_data_buf_len = setup->wLength;
    g_usbd_core[busid].zlp_flag = false;
    buf = g_usbd_core[busid].ep0_data_buf;

    /* handle class request when all the data is received */
    if (setup->wLength && ((setup->bmRequestType & USB_REQUEST_DIR_MASK) == USB_REQUEST_DIR_OUT)) {
        USB_LOG_DBG("Start reading %d bytes from ep0\r\n", setup->wLength);
        g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_OUT_DATA;
        usbd_ep_start_read(busid, USB_CONTROL_OUT_EP0, g_usbd_core[busid].ep0_data_buf, setup->wLength);
        return;
    }

    /* Ask installed handler to process request */
    if (!usbd_setup_request_handler(busid, setup, &buf, &g_usbd_core[busid].ep0_data_buf_len)) {
        g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
        usbd_ep_set_stall(busid, USB_CONTROL_IN_EP0);
        return;
    }

    /* Send smallest of requested and offered length */
    g_usbd_core[busid].ep0_data_buf_residue = MIN(g_usbd_core[busid].ep0_data_buf_len, setup->wLength);
    if (g_usbd_core[busid].ep0_data_buf_residue > CONFIG_USBDEV_REQUEST_BUFFER_LEN) {
        USB_LOG_ERR("Request buffer too small\r\n");
        g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
        usbd_ep_set_stall(busid, USB_CONTROL_IN_EP0);
        return;
    }

    /* use *data = xxx; g_usbd_core[busid].ep0_data_buf records real data address, we should copy data into ep0 buffer.
     * Why we should copy once? because some chips are not access to flash with dma if real data address is in flash address(such as ch32).
     */
    if (buf != g_usbd_core[busid].ep0_data_buf) {
#ifdef CONFIG_USBDEV_EP0_INDATA_NO_COPY
        g_usbd_core[busid].ep0_data_buf = buf;
#else
        usb_memcpy(g_usbd_core[busid].ep0_data_buf, buf, g_usbd_core[busid].ep0_data_buf_residue);
#endif
    } else {
        /* use memcpy(*data, xxx, len); has copied into ep0 buffer, we do nothing */
    }

    if (g_usbd_core[busid].ep0_data_buf_residue > 0) {
        g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_IN_DATA;
    } else {
        g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_IN_STATUS;
    }

    /* Send data or status to host */
    usbd_ep_start_write(busid, USB_CONTROL_IN_EP0, g_usbd_core[busid].ep0_data_buf, g_usbd_core[busid].ep0_data_buf_residue);
    /*
    * Set ZLP flag when host asks for a bigger length and the data size is
    * multiplier of USB_CTRL_EP_MPS, to indicate the transfer done after zlp
    * sent.
    */
    if ((setup->wLength > g_usbd_core[busid].ep0_data_buf_len) && (!(g_usbd_core[busid].ep0_data_buf_len % USB_CTRL_EP_MPS))) {
        g_usbd_core[busid].zlp_flag = true;
    }
}

void usbd_event_ep0_setup_complete_handler(uint8_t busid, uint8_t *psetup)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    struct usb_setup_packet *setup = &g_usbd_core[busid].setup;

    memcpy(setup, psetup, 8);

#ifdef CONFIG_USBDEV_EP0_THREAD
    usb_osal_mq_send(g_usbd_core[busid].usbd_ep0_mq, USB_EP0_STATE_SETUP);
#else
    __usbd_event_ep0_setup_complete_handler(busid, setup);
#endif
}

static void usbd_event_ep0_in_complete_handler(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    struct usb_setup_packet *setup = &g_usbd_core[busid].setup;

    (void)ep;

    g_usbd_core[busid].ep0_data_buf += nbytes;
    g_usbd_core[busid].ep0_data_buf_residue -= nbytes;

    USB_LOG_DBG("[%s] in %d bytes, %d remained\r\n",
                usb_ep0_state_string[usbd_get_ep0_next_state(busid)],
                (unsigned int)nbytes,
                (unsigned int)g_usbd_core[busid].ep0_data_buf_residue);

    if (g_usbd_core[busid].ep0_data_buf_residue != 0) {
        /* Start sending the remain data */
        usbd_ep_start_write(busid, USB_CONTROL_IN_EP0, g_usbd_core[busid].ep0_data_buf, g_usbd_core[busid].ep0_data_buf_residue);
    } else {
        if (g_usbd_core[busid].zlp_flag == true) {
            g_usbd_core[busid].zlp_flag = false;
            /* Send zlp to host */
            USB_LOG_DBG("EP0 Send zlp\r\n");
            usbd_ep_start_write(busid, USB_CONTROL_IN_EP0, NULL, 0);
        } else {
            /* Satisfying three conditions will jump here.
                * 1. send status completely
                * 2. send zlp completely
                * 3. send last data completely.
                */
            if (setup->wLength && ((setup->bmRequestType & USB_REQUEST_DIR_MASK) == USB_REQUEST_DIR_IN)) {
                /* if all data has sent completely, start reading out status */
                g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_OUT_STATUS;
                usbd_ep_start_read(busid, USB_CONTROL_OUT_EP0, NULL, 0);
                return;
            }

            if (g_usbd_core[busid].ep0_next_state == USBD_EP0_STATE_IN_STATUS) {
                g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
            }

#ifdef CONFIG_USBDEV_TEST_MODE
            if (g_usbd_core[busid].test_req) {
                usbd_execute_test_mode(busid, HI_BYTE(setup->wIndex));
                g_usbd_core[busid].test_req = false;
            }
#endif
        }
    }
}

static void usbd_event_ep0_out_complete_handler(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    struct usb_setup_packet *setup = &g_usbd_core[busid].setup;

    (void)ep;
    (void)setup;

    USB_LOG_DBG("[%s] out %d bytes, %d remained\r\n",
                usb_ep0_state_string[usbd_get_ep0_next_state(busid)],
                (unsigned int)nbytes,
                (unsigned int)g_usbd_core[busid].ep0_data_buf_residue);

    if (nbytes > 0) {
        g_usbd_core[busid].ep0_data_buf += nbytes;
        g_usbd_core[busid].ep0_data_buf_residue -= nbytes;

        if (g_usbd_core[busid].ep0_data_buf_residue == 0) {
#ifdef CONFIG_USBDEV_EP0_THREAD
            usb_osal_mq_send(g_usbd_core[busid].usbd_ep0_mq, USB_EP0_STATE_OUT);
#else
            /* Received all, send data to handler */
            g_usbd_core[busid].ep0_data_buf = g_usbd_core[busid].req_data;
            if (!usbd_setup_request_handler(busid, setup, &g_usbd_core[busid].ep0_data_buf, &g_usbd_core[busid].ep0_data_buf_len)) {
                g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
                usbd_ep_set_stall(busid, USB_CONTROL_IN_EP0);
                return;
            }

            g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_IN_STATUS;
            /*Send status to host*/
            usbd_ep_start_write(busid, USB_CONTROL_IN_EP0, NULL, 0);
#endif
        } else {
            /* Start reading the remain data */
            usbd_ep_start_read(busid, USB_CONTROL_OUT_EP0, g_usbd_core[busid].ep0_data_buf, g_usbd_core[busid].ep0_data_buf_residue);
        }
    } else {
        /* Read out status completely, do nothing */
        g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
    }
}

void usbd_event_ep_in_complete_handler(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    if (g_usbd_core[busid].tx_msg[ep & 0x7f].cb) {
        g_usbd_core[busid].tx_msg[ep & 0x7f].cb(busid, ep, nbytes);
    }
}

void usbd_event_ep_out_complete_handler(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    if (g_usbd_core[busid].rx_msg[ep & 0x7f].cb) {
        g_usbd_core[busid].rx_msg[ep & 0x7f].cb(busid, ep, nbytes);
    }
}

void usbd_desc_register(uint8_t busid, const struct usb_descriptor *desc)
{
    USB_ASSERT(busid < CONFIG_USBDEV_MAX_BUS);
    USB_ASSERT(desc != NULL &&
               desc->device_descriptor_callback != NULL &&
               desc->config_descriptor_callback != NULL);

    memset(&g_usbd_core[busid], 0, sizeof(struct usbd_core_priv));

    g_usbd_core[busid].descriptors = desc;
    g_usbd_core[busid].intf_offset = 0;

    g_usbd_core[busid].tx_msg[0].ep = 0x80;
    g_usbd_core[busid].tx_msg[0].cb = usbd_event_ep0_in_complete_handler;
    g_usbd_core[busid].rx_msg[0].ep = 0x00;
    g_usbd_core[busid].rx_msg[0].cb = usbd_event_ep0_out_complete_handler;
}

void usbd_add_interface(uint8_t busid, struct usbd_interface *intf)
{
    USB_ASSERT(busid < CONFIG_USBDEV_MAX_BUS);
    USB_ASSERT(intf != NULL);
    USB_ASSERT(g_usbd_core[busid].intf_offset < CONFIG_USBDEV_MAX_INTERFACES);

    intf->intf_num = g_usbd_core[busid].intf_offset;
    g_usbd_core[busid].intf[g_usbd_core[busid].intf_offset] = intf;
    g_usbd_core[busid].intf_offset++;
}

void usbd_add_endpoint(uint8_t busid, struct usbd_endpoint *ep)
{
    USB_ASSERT(busid < CONFIG_USBDEV_MAX_BUS);
    USB_ASSERT(ep != NULL && ep->ep_cb != NULL);

    if (ep->ep_addr & 0x80) {
        g_usbd_core[busid].tx_msg[ep->ep_addr & 0x7f].ep = ep->ep_addr;
        g_usbd_core[busid].tx_msg[ep->ep_addr & 0x7f].cb = ep->ep_cb;
    } else {
        g_usbd_core[busid].rx_msg[ep->ep_addr & 0x7f].ep = ep->ep_addr;
        g_usbd_core[busid].rx_msg[ep->ep_addr & 0x7f].cb = ep->ep_cb;
    }
}

uint8_t usbd_get_device_speed(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return 0;
    }

    return g_usbd_core[busid].speed;
}

uint16_t usbd_get_ep_mps(uint8_t busid, uint8_t ep)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return 0;
    }

    if (ep & 0x80) {
        return g_usbd_core[busid].tx_msg[ep & 0x7f].ep_mps;
    } else {
        return g_usbd_core[busid].rx_msg[ep & 0x7f].ep_mps;
    }
}

uint8_t usbd_get_ep_mult(uint8_t busid, uint8_t ep)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return 0;
    }

    if (ep & 0x80) {
        return g_usbd_core[busid].tx_msg[ep & 0x7f].ep_mult;
    } else {
        return g_usbd_core[busid].rx_msg[ep & 0x7f].ep_mult;
    }
}

int usbd_get_ep_info(uint8_t busid, uint8_t ep, struct usbd_endpoint_info *ep_info)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -1;
    }

    if (g_usbd_core[busid].configuration == 0)
        return -1;

    if (ep & 0x80) {
        ep_info->ep_type = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_type;
        ep_info->ep_mult = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_mult;
        ep_info->ep_mps = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_mps;
        ep_info->ep_interval = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_interval;
        ep_info->ep_maxburst = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_maxburst;
        ep_info->ep_maxstream = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_maxstream;
        ep_info->ep_bytes_per_interval = g_usbd_core[busid].tx_msg[ep & 0x7f].ep_bytes_per_interval;
    } else {
        ep_info->ep_type = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_type;
        ep_info->ep_mult = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_mult;
        ep_info->ep_mps = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_mps;
        ep_info->ep_interval = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_interval;
        ep_info->ep_maxburst = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_maxburst;
        ep_info->ep_maxstream = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_maxstream;
        ep_info->ep_bytes_per_interval = g_usbd_core[busid].rx_msg[ep & 0x7f].ep_bytes_per_interval;
    }
    return 0;
}

bool usb_device_is_configured(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return false;
    }

    return g_usbd_core[busid].configuration;
}

bool usb_device_is_suspend(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return false;
    }

    return g_usbd_core[busid].is_suspend;
}

int usbd_send_remote_wakeup(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -1;
    }

    if (g_usbd_core[busid].remote_wakeup_support && g_usbd_core[busid].remote_wakeup_enabled && g_usbd_core[busid].is_suspend) {
        return usbd_set_remote_wakeup(busid);
    } else {
        if (!g_usbd_core[busid].remote_wakeup_support) {
            USB_LOG_ERR("device does not support remote wakeup\r\n");
        }
        if (!g_usbd_core[busid].remote_wakeup_enabled) {
            USB_LOG_ERR("device remote wakeup is not enabled\r\n");
        }
        if (!g_usbd_core[busid].is_suspend) {
            USB_LOG_ERR("device is not in suspend state\r\n");
        }
        return -1;
    }
}

uint8_t usbd_get_ep0_next_state(uint8_t busid)
{
    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return 0;
    }

    return g_usbd_core[busid].ep0_next_state;
}

#ifdef CONFIG_USBDEV_EP0_THREAD
static void usbdev_ep0_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    uintptr_t event;
    int ret;
    uint8_t busid = (uint8_t)CONFIG_USB_OSAL_THREAD_GET_ARGV;
    struct usb_setup_packet *setup = &g_usbd_core[busid].setup;

    while (1) {
        ret = usb_osal_mq_recv(g_usbd_core[busid].usbd_ep0_mq, (uintptr_t *)&event, USB_OSAL_WAITING_FOREVER);
        if (ret < 0) {
            continue;
        }
        USB_LOG_DBG("event:%d\r\n", (unsigned int)event);

        switch (event) {
            case USB_EP0_STATE_SETUP:
                __usbd_event_ep0_setup_complete_handler(busid, setup);
                break;
            case USB_EP0_STATE_IN:
                // do nothing
                break;
            case USB_EP0_STATE_OUT:
                /* Received all, send data to handler */
                g_usbd_core[busid].ep0_data_buf = g_usbd_core[busid].req_data;
                if (!usbd_setup_request_handler(busid, setup, &g_usbd_core[busid].ep0_data_buf, &g_usbd_core[busid].ep0_data_buf_len)) {
                    g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_SETUP;
                    usbd_ep_set_stall(busid, USB_CONTROL_IN_EP0);
                    continue;
                }

                g_usbd_core[busid].ep0_next_state = USBD_EP0_STATE_IN_STATUS;
                /*Send status to host*/
                usbd_ep_start_write(busid, USB_CONTROL_IN_EP0, NULL, 0);
                break;

            default:
                break;
        }
    }
}
#endif

int usbd_initialize(uint8_t busid, uintptr_t reg_base, void (*event_handler)(uint8_t busid, uint8_t event))
{
    int ret;
    struct usbd_bus *bus;

    USB_ASSERT(busid < CONFIG_USBDEV_MAX_BUS);
    USB_ASSERT(event_handler != NULL);

    bus = &g_usbdev_bus[busid];
    bus->busid = busid;
    bus->reg_base = reg_base;
#if defined(CONFIG_USBDEV_MULT_DC)
    USB_ASSERT(g_usbdev_bus[busid].driver != NULL);
#endif

#ifdef CONFIG_USBDEV_EP0_THREAD
    g_usbd_core[busid].usbd_ep0_mq = usb_osal_mq_create(1);
    USB_ASSERT(g_usbd_core[busid].usbd_ep0_mq);
    g_usbd_core[busid].usbd_ep0_thread = usb_osal_thread_create("usbd_ep0", CONFIG_USBDEV_EP0_STACKSIZE, CONFIG_USBDEV_EP0_PRIO, usbdev_ep0_thread, (void *)(uint32_t)busid);
    USB_ASSERT(g_usbd_core[busid].usbd_ep0_thread);
#endif

    g_usbd_core[busid].event_handler = event_handler;
    usbd_class_event_notify_handler(busid, USBD_EVENT_INIT, NULL);
    g_usbd_core[busid].event_handler(busid, USBD_EVENT_INIT);
    ret = usb_dc_init(busid);
    return ret;
}

int usbd_deinitialize(uint8_t busid)
{
    USB_ASSERT(busid < CONFIG_USBDEV_MAX_BUS);

#if defined(CONFIG_USBDEV_MULT_DC)
    USB_ASSERT(g_usbdev_bus[busid].driver != NULL);
#endif

    usb_dc_deinit(busid);
#ifdef CONFIG_USBDEV_EP0_THREAD
    if (g_usbd_core[busid].usbd_ep0_thread) {
        usb_osal_thread_delete(g_usbd_core[busid].usbd_ep0_thread);
    }
    if (g_usbd_core[busid].usbd_ep0_mq) {
        usb_osal_mq_delete(g_usbd_core[busid].usbd_ep0_mq);
    }
#endif
    g_usbd_core[busid].event_handler(busid, USBD_EVENT_DEINIT);
    usbd_class_event_notify_handler(busid, USBD_EVENT_DEINIT, NULL);
    return 0;
}

#if !defined(CONFIG_USBDEV_MULT_DC)
__WEAK int usbd_ep_open_extra(uint8_t busid, const struct usb_endpoint_descriptor *ep, const struct usb_endpoint_companion_descriptor *ep_comp)
{
    (void)busid;
    (void)ep;
    (void)ep_comp;

    return 0;
}
#endif

#if defined(CONFIG_USBDEV_MULT_DC)
void usbd_register_dc_driver(uint8_t busid, const struct usbd_dc_driver *driver)
{
    struct usbd_bus *bus;

    USB_ASSERT(busid < CONFIG_USBDEV_MAX_BUS);
    USB_ASSERT(driver != NULL);

    bus = &g_usbdev_bus[busid];

    memset(bus, 0, sizeof(struct usbd_bus));
    bus->busid = busid;
    bus->driver = driver;
}

int usb_dc_init(uint8_t busid)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->init) {
        return bus->driver->init(busid);
    }
    return -USB_ERR_INVAL;
}

int usb_dc_deinit(uint8_t busid)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->deinit) {
        return bus->driver->deinit(busid);
    }
    return -USB_ERR_INVAL;
}

int usbd_set_address(uint8_t busid, const uint8_t addr)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->set_address) {
        return bus->driver->set_address(busid, addr);
    }
    return -USB_ERR_INVAL;
}

int usbd_set_remote_wakeup(uint8_t busid)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->set_remote_wakeup) {
        return bus->driver->set_remote_wakeup(busid);
    }
    return -USB_ERR_INVAL;
}

uint8_t usbd_get_port_speed(uint8_t busid)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->get_port_speed) {
        return bus->driver->get_port_speed(busid);
    }
    return USB_SPEED_UNKNOWN;
}

int usbd_ep_open(uint8_t busid, const struct usb_endpoint_descriptor *ep)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_open) {
        return bus->driver->ep_open(busid, ep);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_open_extra(uint8_t busid, const struct usb_endpoint_descriptor *ep, const struct usb_endpoint_companion_descriptor *ep_comp)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_open_extra) {
        return bus->driver->ep_open_extra(busid, ep, ep_comp);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_close(uint8_t busid, const uint8_t ep)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_close) {
        return bus->driver->ep_close(busid, ep);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_set_stall(uint8_t busid, const uint8_t ep)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_set_stall) {
        return bus->driver->ep_set_stall(busid, ep);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_clear_stall(uint8_t busid, const uint8_t ep)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_clear_stall) {
        return bus->driver->ep_clear_stall(busid, ep);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_is_stalled(uint8_t busid, const uint8_t ep, uint8_t *stalled)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_is_stalled) {
        return bus->driver->ep_is_stalled(busid, ep, stalled);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_start_write(uint8_t busid, const uint8_t ep, const uint8_t *data, uint32_t data_len)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_start_write) {
        return bus->driver->ep_start_write(busid, ep, data, data_len);
    }
    return -USB_ERR_INVAL;
}

int usbd_ep_start_read(uint8_t busid, const uint8_t ep, uint8_t *data, uint32_t data_len)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return -USB_ERR_INVAL;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->ep_start_read) {
        return bus->driver->ep_start_read(busid, ep, data, data_len);
    }
    return -USB_ERR_INVAL;
}

void USBD_IRQHandler(uint8_t busid)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->irq_handler) {
        return bus->driver->irq_handler(busid);
    }
}

#ifdef CONFIG_USBDEV_TEST_MODE
void usbd_execute_test_mode(uint8_t busid, uint8_t test_mode)
{
    struct usbd_bus *bus;

    if (busid >= CONFIG_USBDEV_MAX_BUS) {
        return;
    }

    bus = &g_usbdev_bus[busid];
    if (bus->driver && bus->driver->execute_test_mode) {
        return bus->driver->execute_test_mode(busid, test_mode);
    }
}
#endif

#endif
