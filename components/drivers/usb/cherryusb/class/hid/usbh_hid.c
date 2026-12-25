/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_hid.h"

#undef USB_DBG_TAG
#define USB_DBG_TAG "usbh_hid"
#include "usb_log.h"

#define DEV_FORMAT "/dev/input%d"

/* general descriptor field offsets */
#define DESC_bLength         0 /** Length offset */
#define DESC_bDescriptorType 1 /** Descriptor type offset */

/* interface descriptor field offsets */
#define INTF_DESC_bInterfaceNumber  2 /** Interface number offset */
#define INTF_DESC_bAlternateSetting 3 /** Alternate setting offset */

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_hid_buf[CONFIG_USBHOST_MAX_HID_CLASS][USB_ALIGN_UP(32, CONFIG_USB_ALIGN_SIZE)];

static struct usbh_hid g_hid_class[CONFIG_USBHOST_MAX_HID_CLASS];
static uint32_t g_devinuse = 0;

static struct usbh_hid *usbh_hid_class_alloc(void)
{
    uint8_t devno;
    size_t flags = usb_osal_enter_critical_section();

    for (devno = 0; devno < CONFIG_USBHOST_MAX_HID_CLASS; devno++) {
        if ((g_devinuse & (1U << devno)) == 0) {
            g_devinuse |= (1U << devno);
            usb_osal_leave_critical_section(flags);

            memset(&g_hid_class[devno], 0, sizeof(struct usbh_hid));
            g_hid_class[devno].minor = devno;
            return &g_hid_class[devno];
        }
    }
    usb_osal_leave_critical_section(flags);
    return NULL;
}

static void usbh_hid_class_free(struct usbh_hid *hid_class)
{
    uint8_t devno = hid_class->minor;
    size_t flags;

    memset(hid_class, 0, sizeof(struct usbh_hid));
    flags = usb_osal_enter_critical_section();
    if (devno < 32) {
        g_devinuse &= ~(1U << devno);
    }
    usb_osal_leave_critical_section(flags);
}

int usbh_hid_get_report_descriptor(struct usbh_hid *hid_class, uint8_t *buffer, uint32_t buflen)
{
    struct usb_setup_packet setup;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_STANDARD | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = USB_REQUEST_GET_DESCRIPTOR;
    setup.wValue = HID_DESCRIPTOR_TYPE_HID_REPORT << 8;
    setup.wIndex = hid_class->intf;
    setup.wLength = buflen;

    return usbh_control_transfer(hid_class->hport, &setup, buffer);
}

int usbh_hid_set_idle(struct usbh_hid *hid_class, uint8_t report_id, uint8_t duration)
{
    struct usb_setup_packet setup;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = HID_REQUEST_SET_IDLE;
    setup.wValue = (duration << 8) | report_id;
    setup.wIndex = hid_class->intf;
    setup.wLength = 0;

    return usbh_control_transfer(hid_class->hport, &setup, NULL);
}

int usbh_hid_get_idle(struct usbh_hid *hid_class, uint8_t *buffer)
{
    struct usb_setup_packet setup;
    int ret;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = HID_REQUEST_GET_IDLE;
    setup.wValue = 0;
    setup.wIndex = hid_class->intf;
    setup.wLength = 1;

    ret = usbh_control_transfer(hid_class->hport, &setup, g_hid_buf[hid_class->minor]);
    if (ret < 1) {
        return ret;
    }
    *buffer = g_hid_buf[hid_class->minor][0];
    return ret;
}

int usbh_hid_set_protocol(struct usbh_hid *hid_class, uint8_t protocol)
{
    struct usb_setup_packet setup;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = HID_REQUEST_SET_PROTOCOL;
    setup.wValue = protocol;
    setup.wIndex = hid_class->intf;
    setup.wLength = 0;

    return usbh_control_transfer(hid_class->hport, &setup, NULL);
}

int usbh_hid_get_protocol(struct usbh_hid *hid_class, uint8_t *protocol)
{
    struct usb_setup_packet setup;
    int ret;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = HID_REQUEST_GET_PROTOCOL;
    setup.wValue = 0;
    setup.wIndex = hid_class->intf;
    setup.wLength = 1;

    ret = usbh_control_transfer(hid_class->hport, &setup, g_hid_buf[hid_class->minor]);
    if (ret < 1) {
        return ret;
    }
    *protocol = g_hid_buf[hid_class->minor][0];
    return ret;
}

int usbh_hid_set_report(struct usbh_hid *hid_class, uint8_t report_type, uint8_t report_id, uint8_t *buffer, uint32_t buflen)
{
    struct usb_setup_packet setup;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = HID_REQUEST_SET_REPORT;
    setup.wValue = (uint16_t)(((uint32_t)report_type << 8U) | (uint32_t)report_id);
    setup.wIndex = hid_class->intf;
    setup.wLength = buflen;

    return usbh_control_transfer(hid_class->hport, &setup, buffer);
}

int usbh_hid_get_report(struct usbh_hid *hid_class, uint8_t report_type, uint8_t report_id, uint8_t *buffer, uint32_t buflen)
{
    struct usb_setup_packet setup;

    if (!hid_class || !hid_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = HID_REQUEST_GET_REPORT;
    setup.wValue = (uint16_t)(((uint32_t)report_type << 8U) | (uint32_t)report_id);
    setup.wIndex = hid_class->intf;
    setup.wLength = buflen;

    return usbh_control_transfer(hid_class->hport, &setup, buffer);
}

int usbh_hid_connect(struct usbh_hubport *hport, uint8_t intf)
{
    struct usbh_endpoint *ep;
    int ret;
    uint8_t cur_iface = 0xff;
    uint8_t *p;
    uint32_t desc_len = 0;

    struct usbh_hid *hid_class = usbh_hid_class_alloc();
    if (hid_class == NULL) {
        USB_LOG_ERR("Fail to alloc hid_class\r\n");
        return -USB_ERR_NOMEM;
    }

    hid_class->hport = hport;
    hid_class->intf = intf;

    usbh_set_intf_data(hport, intf, hid_class);

    p = hport->raw_config_desc;
    while (desc_len < hport->config.config_desc.wTotalLength) {
        switch (p[DESC_bDescriptorType]) {
            case USB_DESCRIPTOR_TYPE_INTERFACE:
                cur_iface = p[INTF_DESC_bInterfaceNumber];
                hid_class->protocol = p[7];
                break;
            case HID_DESCRIPTOR_TYPE_HID:
                if ((cur_iface == intf) && (p[DESC_bLength] >= sizeof(struct usb_hid_descriptor))) {
                    struct usb_hid_descriptor *desc = (struct usb_hid_descriptor *)p;

                    if (desc->subdesc[0].bDescriptorType != HID_DESCRIPTOR_TYPE_HID_REPORT) {
                        USB_LOG_ERR("invalid bDescriptorType\r\n");
                        ret = -USB_ERR_INVAL;
                        goto errout;
                    }

                    hid_class->report_size = desc->subdesc[0].wDescriptorLength;
                    goto found;
                }
                break;
            default:
                break;
        }
        /* skip to next descriptor */
        desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
    }

    USB_LOG_ERR("HID report descriptor not found\r\n");
    ret = -USB_ERR_INVAL;
    goto errout;
found:
    for (uint8_t i = 0; i < hport->config.intf[intf].altsetting[0].intf_desc.bNumEndpoints; i++) {
        ep = &hport->config.intf[intf].altsetting[0].ep[i];

        if (USB_GET_ENDPOINT_TYPE(ep->ep_desc.bmAttributes) != USB_ENDPOINT_TYPE_INTERRUPT) {
            ret = -USB_ERR_INVAL;
            goto errout;
        }

        if (ep->ep_desc.bEndpointAddress & 0x80) {
            USBH_EP_INIT(hid_class->intin, ep);
        } else {
            USBH_EP_INIT(hid_class->intout, ep);
        }
    }

    snprintf(hport->config.intf[intf].devname, CONFIG_USBHOST_DEV_NAMELEN, DEV_FORMAT, hid_class->minor);

    USB_LOG_INFO("Register HID Class:%s\r\n", hport->config.intf[intf].devname);

    usbh_hid_run(hid_class);
    return 0;
errout:
    usbh_set_intf_data(hport, intf, NULL);
    usbh_hid_class_free(hid_class);
    return ret;
}

int usbh_hid_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret = 0;

    struct usbh_hid *hid_class = (struct usbh_hid *)usbh_get_intf_data(hport, intf);

    if (hid_class->intin) {
        usbh_kill_urb(&hid_class->intin_urb);
    }

    if (hid_class->intout) {
        usbh_kill_urb(&hid_class->intout_urb);
    }

    usb_osal_thread_schedule_other();
    USB_LOG_INFO("Unregister HID Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_hid_stop(hid_class);

    usbh_set_intf_data(hport, intf, NULL);
    usbh_hid_class_free(hid_class);
    return ret;
}

static uint32_t hid_get_itemval(const uint8_t *data, unsigned int idx, unsigned int size)
{
    uint32_t value = 0;

    for (unsigned int i = 1; i <= size; i++)
        value |= (uint32_t)data[idx + i] << (8 * (i - 1));

    return value;
}

#define HID_USAGE(page, id) (((uint32_t)(page) << 16) | (id))

static int32_t hid_signed_value(uint32_t value, uint32_t bits)
{
    if (bits != 0 && (value & (1U << (bits - 1)))) {
        return (int32_t)((int64_t)value - (1LL << bits));
    }

    return (int32_t)value;
}

static uint32_t hid_desc_item_length(const uint8_t *item, uint32_t remaining)
{
    uint32_t length;

    if (item[0] == 0xfe) {
        if (remaining < 3) {
            return 0;
        }
        length = 3U + item[1];
    } else {
        uint32_t size = item[0] & HID_SIZE_MASK;

        length = (size == 3 ? 4 : size) + 1;
    }

    return length <= remaining ? length : 0;
}

static int hid_count_report_descriptor(const uint8_t *report_data, uint32_t report_size,
                                       uint32_t *item_capacity, uint32_t *usage_capacity)
{
    uint32_t stored_usages = 0;
    uint32_t local_usages = 0;

    for (uint32_t i = 0; i < report_size;) {
        uint8_t prefix = report_data[i];
        uint32_t length = hid_desc_item_length(report_data + i, report_size - i);
        uint8_t type = prefix & HID_TYPE_MASK;
        uint8_t tag = prefix & HID_TAG_MASK;

        if (!length) {
            return -1;
        }
        i += length;

        if (type == HID_ITEMTYPE_LOCAL &&
            (tag == HID_LOCALITEM_TAG_USAGE || tag == HID_LOCALITEM_TAG_USAGE_MIN)) {
            local_usages++;
            *usage_capacity = MAX(*usage_capacity, stored_usages + local_usages);
        } else if (type == HID_ITEMTYPE_MAIN) {
            if (tag == HID_MAINITEM_TAG_INPUT || tag == HID_MAINITEM_TAG_OUTPUT ||
                tag == HID_MAINITEM_TAG_FEATURE) {
                (*item_capacity)++;
                stored_usages += local_usages;
            }
            local_usages = 0;
        }
    }

    return 0;
}

void usbh_hid_free_report(struct usbh_hid_report_info *report_info)
{
    if (!report_info) {
        return;
    }

    if (report_info->report_items) {
        usb_osal_free(report_info->report_items);
    }

    if (report_info->usages) {
        usb_osal_free(report_info->usages);
    }

    usb_osal_free(report_info);
}

int usbh_hid_parse_report_descriptor(const uint8_t *report_data, uint32_t report_size, struct usbh_hid_report_info **report)
{
    struct usbh_hid_report_info *report_info;
    struct usbh_hid_report_item_attribute attr = { 0 };
    struct usbh_hid_report_item_attribute globals[4];
    uint32_t applications[8];
    uint32_t application = 0;
    uint32_t global_depth = 0;
    uint32_t collection_depth = 0;
    uint32_t usage_index = 0;
    uint32_t usage_count = 0;
    uint32_t range_index = UINT32_MAX;
    uint32_t item_capacity = 0;
    uint32_t usage_capacity = 0;
    bool unnumbered_report = false;

    if (!report) {
        return -1;
    }

    *report = NULL;
    if (!report_data ||
        hid_count_report_descriptor(report_data, report_size, &item_capacity, &usage_capacity) < 0) {
        return -1;
    }

    report_info = usb_osal_malloc(sizeof(*report_info));
    if (!report_info) {
        return -1;
    }

    memset(report_info, 0, sizeof(*report_info));
    if (item_capacity) {
        if (sizeof(*report_info->report_items) > SIZE_MAX / item_capacity) {
            goto errout;
        }
        report_info->report_items = usb_osal_malloc(item_capacity * sizeof(*report_info->report_items));
        if (!report_info->report_items) {
            goto errout;
        }
    }
    if (usage_capacity) {
        if (sizeof(*report_info->usages) > SIZE_MAX / usage_capacity) {
            goto errout;
        }
        report_info->usages = usb_osal_malloc(usage_capacity * sizeof(*report_info->usages));
        if (!report_info->usages) {
            goto errout;
        }
    }

    for (uint32_t i = 0; i < report_size;) {
        uint8_t prefix = report_data[i];
        uint32_t length = hid_desc_item_length(report_data + i, report_size - i);
        uint32_t itemsize;
        uint32_t itemtag = prefix & HID_TAG_MASK;
        uint32_t itemval;

        if (!length) {
            goto errout;
        }
        if (prefix == 0xfe) {
            i += length;
            continue;
        }
        itemsize = length - 1;
        itemval = hid_get_itemval(report_data, i, itemsize);
        i += length;

        USB_LOG_DBG("itemtype 0x%02x, itemtag 0x%02x, itemsize %u, itemval 0x%08x\r\n",
                    (unsigned int)(prefix & HID_TYPE_MASK), (unsigned int)itemtag,
                    (unsigned int)itemsize, (unsigned int)itemval);

        switch (prefix & HID_TYPE_MASK) {
            case HID_ITEMTYPE_MAIN:
                if (range_index != UINT32_MAX) {
                    goto errout;
                }
                switch (itemtag) {
                    case HID_MAINITEM_TAG_INPUT:
                    case HID_MAINITEM_TAG_OUTPUT:
                    case HID_MAINITEM_TAG_FEATURE: {
                        struct usbh_hid_report_item *item;
                        uint32_t offset = 0;

                        if (report_info->report_item_count >= item_capacity) {
                            goto errout;
                        }
                        item = &report_info->report_items[report_info->report_item_count];
                        item->report_type = itemtag == HID_MAINITEM_TAG_INPUT  ? HID_REPORT_INPUT :
                                            itemtag == HID_MAINITEM_TAG_OUTPUT ? HID_REPORT_OUTPUT :
                                                                                 HID_REPORT_FEATURE;
                        item->report_flags = (uint16_t)itemval;
                        item->application_usage = application;
                        item->usage_index = usage_index;
                        item->usage_count = usage_count;
                        item->attribute = attr;
                        item->attribute.usage_min = UINT16_MAX;
                        for (uint32_t j = 0; j < usage_count; j++) {
                            const struct usbh_hid_usage_range *usage = &report_info->usages[usage_index + j];

                            item->attribute.usage_min = MIN(item->attribute.usage_min, (uint16_t)usage->first);
                            item->attribute.usage_max = MAX(item->attribute.usage_max, (uint16_t)usage->last);
                        }

                        /* Each report type and ID has its own bit stream. */
                        for (uint32_t j = report_info->report_item_count; j > 0; j--) {
                            const struct usbh_hid_report_item *previous = &report_info->report_items[j - 1];

                            if (previous->report_type == item->report_type &&
                                previous->attribute.report_id == attr.report_id) {
                                offset = previous->report_bit_offset +
                                         previous->attribute.report_size * previous->attribute.report_count;
                                break;
                            }
                        }
                        if (attr.report_size && attr.report_count > (UINT32_MAX - offset) / attr.report_size) {
                            goto errout;
                        }
                        item->report_bit_offset = offset;
                        report_info->report_item_count++;
                        unnumbered_report |= attr.report_id == 0;
                        usage_index += usage_count;
                        break;
                    }
                    case HID_MAINITEM_TAG_COLLECTION:
                        if (collection_depth == sizeof(applications) / sizeof(applications[0])) {
                            goto errout;
                        }
                        applications[collection_depth++] = application;
                        if (itemval == HID_MAINITEM_COLLECTION_APPL) {
                            application = usage_count ? report_info->usages[usage_index].first : 0;
                        }
                        break;
                    case HID_MAINITEM_TAG_ENDCOLLECTION:
                        if (!collection_depth) {
                            goto errout;
                        }
                        application = applications[--collection_depth];
                        break;
                    default:
                        goto errout;
                }
                usage_count = 0;
                break;
            case HID_ITEMTYPE_GLOBAL:
                switch (itemtag) {
                    case HID_GLOBALITEM_TAG_USAGE_PAGE:
                        attr.usage_page = (uint16_t)itemval;
                        break;
                    case HID_GLOBALITEM_TAG_LOGICAL_MIN:
                        attr.logical_min = hid_signed_value(itemval, itemsize * 8);
                        break;
                    case HID_GLOBALITEM_TAG_LOGICAL_MAX:
                        attr.logical_max = attr.logical_min < 0 ? hid_signed_value(itemval, itemsize * 8) : (int32_t)itemval;
                        break;
                    case HID_GLOBALITEM_TAG_PHYSICAL_MIN:
                        attr.physical_min = itemval;
                        break;
                    case HID_GLOBALITEM_TAG_PHYSICAL_MAX:
                        attr.physical_max = itemval;
                        break;
                    case HID_GLOBALITEM_TAG_UNIT_EXP:
                        attr.unit_exponent = itemval;
                        break;
                    case HID_GLOBALITEM_TAG_UNIT:
                        attr.unit = itemval;
                        break;
                    case HID_GLOBALITEM_TAG_REPORT_SIZE:
                        if (itemval > UINT8_MAX) {
                            goto errout;
                        }
                        attr.report_size = (uint8_t)itemval;
                        break;
                    case HID_GLOBALITEM_TAG_REPORT_COUNT:
                        attr.report_count = itemval;
                        break;
                    case HID_GLOBALITEM_TAG_REPORT_ID:
                        if (!itemval || itemval > UINT8_MAX) {
                            goto errout;
                        }
                        attr.report_id = (uint8_t)itemval;
                        report_info->using_report_id = true;
                        break;
                    case HID_GLOBALITEM_TAG_PUSH:
                        if (global_depth == sizeof(globals) / sizeof(globals[0])) {
                            goto errout;
                        }
                        globals[global_depth++] = attr;
                        break;
                    case HID_GLOBALITEM_TAG_POP:
                        if (!global_depth) {
                            goto errout;
                        }
                        attr = globals[--global_depth];
                        break;
                    default:
                        goto errout;
                }
                break;
            case HID_ITEMTYPE_LOCAL: {
                uint32_t usage = itemsize == 4 ? itemval : HID_USAGE(attr.usage_page, itemval);

                switch (itemtag) {
                    case HID_LOCALITEM_TAG_USAGE:
                    case HID_LOCALITEM_TAG_USAGE_MIN: {
                        uint32_t index = usage_index + usage_count;

                        if (index >= usage_capacity ||
                            (itemtag == HID_LOCALITEM_TAG_USAGE_MIN && range_index != UINT32_MAX)) {
                            goto errout;
                        }
                        report_info->usages[index].first = usage;
                        report_info->usages[index].last = usage;
                        usage_count++;
                        if (itemtag == HID_LOCALITEM_TAG_USAGE_MIN) {
                            range_index = index;
                        }
                        break;
                    }
                    case HID_LOCALITEM_TAG_USAGE_MAX:
                        if (range_index == UINT32_MAX || usage < report_info->usages[range_index].first ||
                            (usage >> 16) != (report_info->usages[range_index].first >> 16)) {
                            goto errout;
                        }
                        report_info->usages[range_index].last = usage;
                        range_index = UINT32_MAX;
                        break;
                    case HID_LOCALITEM_TAG_DESIG_INDEX:
                    case HID_LOCALITEM_TAG_DESIG_MIN:
                    case HID_LOCALITEM_TAG_DESIG_MAX:
                    case HID_LOCALITEM_TAG_STRING_INDEX:
                    case HID_LOCALITEM_TAG_STRING_MIN:
                    case HID_LOCALITEM_TAG_STRING_MAX:
                        break;
                    default:
                        goto errout;
                }
                break;
            }
            default:
                goto errout;
        }
    }

    if (collection_depth || global_depth || range_index != UINT32_MAX ||
        (report_info->using_report_id && unnumbered_report)) {
        goto errout;
    }
    *report = report_info;
    return 0;
errout:
    usbh_hid_free_report(report_info);
    return -1;
}

static int usbh_hid_get_report_id(const struct usbh_hid_report_info *report_info, uint8_t report_type,
                                 const uint8_t *report_buf, uint16_t report_len)
{
    uint8_t report_id = 0;
    uint32_t available_bits;
    bool found = false;

    if (!report_info || !report_buf || !report_len) {
        return -USB_ERR_INVAL;
    }
    if (report_info->using_report_id) {
        report_id = report_buf[0];
        report_len--;
    }

    available_bits = (uint32_t)report_len * 8U;
    for (uint32_t i = 0; i < report_info->report_item_count; i++) {
        const struct usbh_hid_report_item *item = &report_info->report_items[i];

        if (item->report_type != report_type || item->attribute.report_id != report_id) {
            continue;
        }
        if (item->report_bit_offset > available_bits ||
            (item->attribute.report_size &&
             item->attribute.report_count > (available_bits - item->report_bit_offset) / item->attribute.report_size)) {
            return -USB_ERR_INVAL;
        }
        found = true;
    }

    return found ? report_id : -USB_ERR_NOTSUPP;
}

int usbh_hid_get_input_report_id(const struct usbh_hid_report_info *report_info,
                                 const uint8_t *report_buf, uint16_t report_len)
{
    return usbh_hid_get_report_id(report_info, HID_REPORT_INPUT, report_buf, report_len);
}

int usbh_hid_get_output_report_id(const struct usbh_hid_report_info *report_info,
                                  const uint8_t *report_buf, uint16_t report_len)
{
    return usbh_hid_get_report_id(report_info, HID_REPORT_OUTPUT, report_buf, report_len);
}

static bool hid_is_input_field(const struct usbh_hid_report_item *item, int report_id)
{
    return item->report_type == HID_REPORT_INPUT && item->attribute.report_id == report_id &&
           item->usage_count && item->attribute.report_size && item->attribute.report_size <= 32 &&
           !(item->report_flags & (HID_MAINITEM_CONSTANT | HID_MAINITEM_BUFFEREDBYTES));
}

static uint32_t hid_report_usage(const struct usbh_hid_report_info *report_info,
                                 const struct usbh_hid_report_item *item, uint32_t index)
{
    const struct usbh_hid_usage_range *usage = &report_info->usages[item->usage_index];

    for (uint32_t i = 0; i < item->usage_count; i++, usage++) {
        uint32_t count = usage->last - usage->first + 1;

        if (index < count) {
            return usage->first + index;
        }
        index -= count;
    }

    /* A Variable item repeats its last Usage when Report Count is larger. */
    return (item->report_flags & HID_MAINITEM_VARIABLE) ? usage[-1].last : 0;
}

static int64_t hid_report_value(const struct usbh_hid_report_item *item, const uint8_t *report_buf, uint32_t index)
{
    uint32_t bits = item->attribute.report_size;
    uint32_t offset = item->report_bit_offset + index * bits;
    uint32_t value = 0;

    for (uint32_t i = 0; i < bits; i++, offset++) {
        value |= (uint32_t)((report_buf[offset / 8] >> (offset % 8)) & 1U) << i;
    }

    return item->attribute.logical_min < 0 ? (int64_t)hid_signed_value(value, bits) : (int64_t)value;
}

int usbh_hid_get_mouse_data(const struct usbh_hid_report_info *report_info,
                            const uint8_t *report_buf, uint16_t report_len,
                            struct usbh_hid_mouse_data *mouse)
{
    struct usbh_hid_mouse_data data = { 0 };
    int report_id = usbh_hid_get_input_report_id(report_info, report_buf, report_len);

    if (!mouse) {
        return -USB_ERR_INVAL;
    }
    if (report_id < 0) {
        return report_id;
    }
    if (report_info->using_report_id) {
        report_buf++;
    }

    for (uint32_t i = 0; i < report_info->report_item_count; i++) {
        const struct usbh_hid_report_item *item = &report_info->report_items[i];

        if (!hid_is_input_field(item, report_id) ||
            item->application_usage != HID_USAGE(HID_USAGE_PAGE_GENERIC_DESKTOP_CONTROLS, HID_DESKTOP_USAGE_MOUSE) ||
            !(item->report_flags & HID_MAINITEM_VARIABLE)) {
            continue;
        }

        for (uint32_t j = 0; j < item->attribute.report_count; j++) {
            uint32_t usage = hid_report_usage(report_info, item, j);
            uint16_t button = (uint16_t)usage;
            uint8_t field;
            int32_t *axis;
            int64_t value;

            if ((usage >> 16) == HID_USAGE_PAGE_BUTTON && button >= 1 && button <= 32) {
                data.fields |= USBH_HID_MOUSE_BUTTONS;
                if (hid_report_value(item, report_buf, j)) {
                    data.buttons |= 1U << (button - 1);
                }
                continue;
            }

            switch (usage) {
                case HID_USAGE(HID_USAGE_PAGE_GENERIC_DESKTOP_CONTROLS, HID_DESKTOP_USAGE_X):
                    field = USBH_HID_MOUSE_X;
                    axis = &data.x;
                    break;
                case HID_USAGE(HID_USAGE_PAGE_GENERIC_DESKTOP_CONTROLS, HID_DESKTOP_USAGE_Y):
                    field = USBH_HID_MOUSE_Y;
                    axis = &data.y;
                    break;
                case HID_USAGE(HID_USAGE_PAGE_GENERIC_DESKTOP_CONTROLS, HID_DESKTOP_USAGE_WHEEL):
                    field = USBH_HID_MOUSE_WHEEL;
                    axis = &data.wheel;
                    break;
                case HID_USAGE(HID_USAGE_PAGE_CONSUMER, 0x0238): /* AC Pan */
                    field = USBH_HID_MOUSE_PAN;
                    axis = &data.pan;
                    break;
                default:
                    continue;
            }

            value = hid_report_value(item, report_buf, j);
            if (value > INT32_MAX) {
                return -USB_ERR_RANGE;
            }
            *axis = (int32_t)value;
            data.fields |= field;
            if (item->report_flags & HID_MAINITEM_RELATIVE) {
                data.relative |= field;
            }
        }
    }

    if (!data.fields) {
        return -USB_ERR_NOTSUPP;
    }
    *mouse = data;
    return 0;
}

int usbh_hid_get_keyboard_data(const struct usbh_hid_report_info *report_info,
                               const uint8_t *report_buf, uint16_t report_len,
                               struct usbh_hid_keyboard_data *keyboard)
{
    struct usbh_hid_keyboard_data data = { 0 };
    bool found = false;
    int report_id = usbh_hid_get_input_report_id(report_info, report_buf, report_len);

    if (!keyboard) {
        return -USB_ERR_INVAL;
    }
    if (report_id < 0) {
        return report_id;
    }
    if (report_info->using_report_id) {
        report_buf++;
    }

    for (uint32_t i = 0; i < report_info->report_item_count; i++) {
        const struct usbh_hid_report_item *item = &report_info->report_items[i];
        int64_t logical_min = item->attribute.logical_min;
        int64_t logical_max = logical_min < 0 ? (int64_t)item->attribute.logical_max : (uint32_t)item->attribute.logical_max;
        bool variable = (item->report_flags & HID_MAINITEM_VARIABLE) != 0;

        if (!hid_is_input_field(item, report_id) ||
            (item->application_usage != HID_USAGE(HID_USAGE_PAGE_GENERIC_DESKTOP_CONTROLS, HID_DESKTOP_USAGE_KEYBOARD) &&
             item->application_usage != HID_USAGE(HID_USAGE_PAGE_GENERIC_DESKTOP_CONTROLS, HID_DESKTOP_USAGE_KEYPAD))) {
            continue;
        }

        if (!variable) {
            for (uint32_t j = 0; j < item->usage_count; j++) {
                if ((report_info->usages[item->usage_index + j].first >> 16) == HID_USAGE_PAGE_KEYBOARD_KEYPAD) {
                    found = true;
                    break;
                }
            }
        }

        for (uint32_t j = 0; j < item->attribute.report_count; j++) {
            int64_t value = hid_report_value(item, report_buf, j);
            uint32_t usage;
            uint16_t key;

            if (variable) {
                usage = hid_report_usage(report_info, item, j);
            } else {
                if (value < logical_min || value > logical_max) {
                    continue;
                }
                usage = hid_report_usage(report_info, item, (uint32_t)(value - logical_min));
            }
            key = (uint16_t)usage;
            if ((usage >> 16) != HID_USAGE_PAGE_KEYBOARD_KEYPAD || key > UINT8_MAX) {
                continue;
            }
            found = true;
            if ((variable && !value) || !key) {
                continue;
            }

            if (key >= 0xe0 && key <= 0xe7) {
                data.modifiers |= 1U << (key - 0xe0);
            } else if (key <= 3) {
                data.rollover = true;
            } else {
                data.keys[key / 8] |= 1U << (key % 8);
            }
        }
    }

    if (!found) {
        return -USB_ERR_NOTSUPP;
    }
    *keyboard = data;
    return 0;
}

static void usbh_hid_item_info_print(struct usbh_hid_report_item *item)
{
    USB_LOG_RAW("Item Type: %s\r\n", (unsigned int)item->report_type == HID_REPORT_INPUT  ? "Input" :
                                     (unsigned int)item->report_type == HID_REPORT_OUTPUT ? "Output" :
                                                                                            "Feature");
    USB_LOG_RAW("Usage Page: 0x%04x\r\n", (unsigned int)item->attribute.usage_page);
    USB_LOG_RAW("Report ID: 0x%04x\r\n", (unsigned int)item->attribute.report_id);
    USB_LOG_RAW("Report Size: %ubit\r\n", (unsigned int)item->attribute.report_size);
    USB_LOG_RAW("Report Count: %u\r\n", (unsigned int)item->attribute.report_count);
    USB_LOG_RAW("Usages(0x%04x ~ 0x%04x)\r\n", (unsigned int)item->attribute.usage_min, (unsigned int)item->attribute.usage_max);
    USB_LOG_RAW("Logical Min: %d\r\n", item->attribute.logical_min);
    USB_LOG_RAW("Logical Max: %d\r\n", item->attribute.logical_max);
    USB_LOG_RAW("Properties: 0x%04x\r\n", (unsigned int)item->report_flags);
    USB_LOG_RAW("Bit Offset: 0x%04x\r\n", (unsigned int)item->report_bit_offset);
    USB_LOG_RAW("\r\n");
}

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_hid_report_desc_buf[2048];

int lshid(int argc, char **argv)
{
    struct usbh_hid *hid_class;
    int ret;
    struct usbh_hid_report_info *report_info;

    if (argc < 2) {
        USB_LOG_ERR("please input correct command: lshid path\r\n");
        return -1;
    }

    hid_class = usbh_find_class_instance(argv[1]);
    if (!hid_class) {
        USB_LOG_ERR("cannot find hid device\r\n");
        return -1;
    }

    if (hid_class->report_size > sizeof(g_hid_report_desc_buf)) {
        USB_LOG_ERR("hid report buffer is too small\r\n");
        return -1;
    }

    ret = usbh_hid_get_report_descriptor(hid_class, g_hid_report_desc_buf, hid_class->report_size);
    if (ret < 0) {
        USB_LOG_ERR("get hid report descriptor failed, errcode: %d\r\n", ret);
        return -1;
    }

    ret = usbh_hid_parse_report_descriptor(g_hid_report_desc_buf, hid_class->report_size, &report_info);
    if (ret < 0) {
        USB_LOG_ERR("parse hid report descriptor failed\r\n");
        return -1;
    }

    USB_LOG_INFO("HID report item count: %u\r\n", report_info->report_item_count);
    for (uint32_t i = 0; i < report_info->report_item_count; i++) {
        usbh_hid_item_info_print(&report_info->report_items[i]);
    }

    usbh_hid_free_report(report_info);
    return 0;
}

__WEAK void usbh_hid_run(struct usbh_hid *hid_class)
{
    (void)hid_class;
}

__WEAK void usbh_hid_stop(struct usbh_hid *hid_class)
{
    (void)hid_class;
}

const struct usbh_class_driver hid_class_driver = {
    .driver_name = "hid",
    .connect = usbh_hid_connect,
    .disconnect = usbh_hid_disconnect
};

CLASS_INFO_DEFINE const struct usbh_class_info hid_custom_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS,
    .bInterfaceClass = USB_DEVICE_CLASS_HID,
    .bInterfaceSubClass = 0x00,
    .bInterfaceProtocol = 0x00,
    .id_table = NULL,
    .class_driver = &hid_class_driver
};
