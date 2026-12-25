/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_video.h"

#undef USB_DBG_TAG
#define USB_DBG_TAG "usbh_video"
#include "usb_log.h"

#define DEV_FORMAT "/dev/video%d"

/* general descriptor field offsets */
#define DESC_bLength              0 /** Length offset */
#define DESC_bDescriptorType      1 /** Descriptor type offset */
#define DESC_bDescriptorSubType   2 /** Descriptor subtype offset */
#define DESC_bNumFormats          3 /** Descriptor numformat offset */
#define DESC_bNumFrameDescriptors 4 /** Descriptor numframe offset */
#define DESC_bFormatIndex         3 /** Descriptor format index offset */
#define DESC_bFrameIndex          3 /** Descriptor frame index offset */

/* interface descriptor field offsets */
#define INTF_DESC_bInterfaceNumber  2 /** Interface number offset */
#define INTF_DESC_bAlternateSetting 3 /** Alternate setting offset */

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_video_buf[USB_ALIGN_UP(128, CONFIG_USB_ALIGN_SIZE)];

#define VIDEO_FOURCC_GUID(a, b, c, d)                                                      \
    {                                                                                      \
        a, b, c, d, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 \
    }

static const struct {
    const char *name;
    uint8_t guid[16];
} video_formats[] = {
    [USBH_VIDEO_FORMAT_YUY2] = { "YUY2", { VIDEO_GUID_YUY2 } },
    [USBH_VIDEO_FORMAT_MJPEG] = { "MJPEG", VIDEO_FOURCC_GUID('M', 'J', 'P', 'G') },
    [USBH_VIDEO_FORMAT_NV12] = { "NV12", { VIDEO_GUID_NV12 } },
    [USBH_VIDEO_FORMAT_NV21] = { "NV21", { VIDEO_GUID_NV21 } },
    [USBH_VIDEO_FORMAT_M420] = { "M420", { VIDEO_GUID_M420 } },
    [USBH_VIDEO_FORMAT_I420] = { "I420", { VIDEO_GUID_I420 } },
    [USBH_VIDEO_FORMAT_UYVY] = { "UYVY", VIDEO_FOURCC_GUID('U', 'Y', 'V', 'Y') },
    [USBH_VIDEO_FORMAT_H264] = { "H264", { VIDEO_GUID_H264 } },
    [USBH_VIDEO_FORMAT_H265] = { "H265", VIDEO_FOURCC_GUID('H', '2', '6', '5') },
    [USBH_VIDEO_FORMAT_VP8] = { "VP8", VIDEO_FOURCC_GUID('V', 'P', '8', '0') },
    [USBH_VIDEO_FORMAT_YV12] = { "YV12", VIDEO_FOURCC_GUID('Y', 'V', '1', '2') },
    [USBH_VIDEO_FORMAT_Y8] = { "Y8", VIDEO_FOURCC_GUID('Y', '8', '0', '0') },
    [USBH_VIDEO_FORMAT_Y16] = { "Y16", VIDEO_FOURCC_GUID('Y', '1', '6', ' ') },
    [USBH_VIDEO_FORMAT_RGB565] = { "RGB565", VIDEO_FOURCC_GUID('R', 'G', 'B', 'P') },
    [USBH_VIDEO_FORMAT_BGR24] = { "BGR24", { 0x7d, 0xeb, 0x36, 0xe4, 0x4f, 0x52, 0xce, 0x11, 0x9f, 0x53, 0x00, 0x20, 0xaf, 0x0b, 0xa7, 0x70 } },
    [USBH_VIDEO_FORMAT_BGR32] = { "BGR32", { 0x7e, 0xeb, 0x36, 0xe4, 0x4f, 0x52, 0xce, 0x11, 0x9f, 0x53, 0x00, 0x20, 0xaf, 0x0b, 0xa7, 0x70 } },
    [USBH_VIDEO_FORMAT_Z16] = { "Z16", VIDEO_FOURCC_GUID('Z', '1', '6', ' ') },
    [USBH_VIDEO_FORMAT_BGGR8] = { "BGGR8", VIDEO_FOURCC_GUID('B', 'Y', '8', ' ') },
    [USBH_VIDEO_FORMAT_GBRG8] = { "GBRG8", VIDEO_FOURCC_GUID('G', 'B', 'R', 'G') },
    [USBH_VIDEO_FORMAT_GRBG8] = { "GRBG8", VIDEO_FOURCC_GUID('G', 'R', 'B', 'G') },
    [USBH_VIDEO_FORMAT_RGGB8] = { "RGGB8", VIDEO_FOURCC_GUID('R', 'G', 'G', 'B') },
    [USBH_VIDEO_FORMAT_BGGR16] = { "BGGR16", VIDEO_FOURCC_GUID('B', 'G', '1', '6') },
    [USBH_VIDEO_FORMAT_GBRG16] = { "GBRG16", VIDEO_FOURCC_GUID('G', 'B', '1', '6') },
    [USBH_VIDEO_FORMAT_GRBG16] = { "GRBG16", VIDEO_FOURCC_GUID('G', 'R', '1', '6') },
    [USBH_VIDEO_FORMAT_RGGB16] = { "RGGB16", VIDEO_FOURCC_GUID('R', 'G', '1', '6') },
    [USBH_VIDEO_FORMAT_VP9] = { "VP9", VIDEO_FOURCC_GUID('V', 'P', '9', '0') },
};

static uint8_t usbh_video_format_by_guid(const uint8_t *guid)
{
    static const uint8_t hevc[] = VIDEO_FOURCC_GUID('H', 'E', 'V', 'C');
    static const uint8_t y8[] = VIDEO_FOURCC_GUID('Y', '8', ' ', ' ');

    for (size_t i = 0; i < ARRAY_SIZE(video_formats); i++) {
        if (memcmp(guid, video_formats[i].guid, 16) == 0) {
            return i;
        }
    }
    if (memcmp(guid, hevc, 16) == 0) {
        return USBH_VIDEO_FORMAT_H265;
    }
    if (memcmp(guid, y8, 16) == 0) {
        return USBH_VIDEO_FORMAT_Y8;
    }
    return USBH_VIDEO_FORMAT_UNKNOWN;
}

static uint32_t usbh_video_fps_x10(uint32_t interval)
{
    return interval ? 100000000U / interval : 0;
}

static const char *usbh_video_format_name(uint8_t type)
{
    return type < ARRAY_SIZE(video_formats) ? video_formats[type].name : "UNKNOWN";
}

static struct usbh_video g_video_class[CONFIG_USBHOST_MAX_VIDEO_CLASS];
static uint32_t g_devinuse = 0;

static struct usbh_video *usbh_video_class_alloc(void)
{
    uint8_t devno;
    size_t flags = usb_osal_enter_critical_section();

    for (devno = 0; devno < CONFIG_USBHOST_MAX_VIDEO_CLASS; devno++) {
        if ((g_devinuse & (1U << devno)) == 0) {
            g_devinuse |= (1U << devno);
            usb_osal_leave_critical_section(flags);

            memset(&g_video_class[devno], 0, sizeof(struct usbh_video));
            g_video_class[devno].minor = devno;
            return &g_video_class[devno];
        }
    }
    usb_osal_leave_critical_section(flags);
    return NULL;
}

static void usbh_video_class_free(struct usbh_video *video_class)
{
    uint8_t devno = video_class->minor;
    size_t flags;

    memset(video_class, 0, sizeof(struct usbh_video));
    flags = usb_osal_enter_critical_section();
    if (devno < 32) {
        g_devinuse &= ~(1U << devno);
    }
    usb_osal_leave_critical_section(flags);
}

int usbh_video_get(struct usbh_video *video_class, uint8_t request, uint8_t intf, uint8_t entity_id, uint8_t cs, uint8_t *buf, uint16_t len)
{
    struct usb_setup_packet setup;
    int ret;
    uint8_t retry;

    if (!video_class || !video_class->hport) {
        return -USB_ERR_INVAL;
    }

    if (len > sizeof(g_video_buf)) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = request;
    setup.wValue = cs << 8;
    setup.wIndex = (entity_id << 8) | intf;
    setup.wLength = len;

    retry = 0;
    while (1) {
        ret = usbh_control_transfer(video_class->hport, &setup, g_video_buf);
        if (ret == len) {
            break;
        }
        retry++;

        if (retry == 3) {
            return -USB_ERR_IO;
        }
    }

    if (buf) {
        memcpy(buf, g_video_buf, len);
    }

    return ret;
}

int usbh_video_set(struct usbh_video *video_class, uint8_t request, uint8_t intf, uint8_t entity_id, uint8_t cs, uint8_t *buf, uint16_t len)
{
    struct usb_setup_packet setup;
    int ret;

    if (!video_class || !video_class->hport) {
        return -USB_ERR_INVAL;
    }

    if (len > sizeof(g_video_buf)) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = request;
    setup.wValue = cs << 8;
    setup.wIndex = (entity_id << 8) | intf;
    setup.wLength = len;

    memcpy(g_video_buf, buf, len);

    ret = usbh_control_transfer(video_class->hport, &setup, g_video_buf);
    usb_osal_msleep(50);
    return ret;
}

int usbh_videostreaming_get_cur_probe(struct usbh_video *video_class)
{
    return usbh_video_get(video_class, VIDEO_REQUEST_GET_CUR, video_class->data_intf, 0x00, VIDEO_VS_PROBE_CONTROL, video_class->probe_data, video_class->control_size);
}

int usbh_videostreaming_set_cur_probe(struct usbh_video *video_class, uint8_t formatindex, uint8_t frameindex, uint32_t dwFrameInterval)
{
    video_class->probe.bFormatIndex = formatindex;
    video_class->probe.bFrameIndex = frameindex;
    video_class->probe.dwMaxPayloadTransferSize = 0;
    video_class->probe.dwFrameInterval = dwFrameInterval;
    return usbh_video_set(video_class, VIDEO_REQUEST_SET_CUR, video_class->data_intf, 0x00, VIDEO_VS_PROBE_CONTROL, video_class->probe_data, video_class->control_size);
}

int usbh_videostreaming_set_cur_commit(struct usbh_video *video_class, uint8_t formatindex, uint8_t frameindex)
{
    memcpy(video_class->commit_data, video_class->probe_data, video_class->control_size);
    video_class->commit.bFormatIndex = formatindex;
    video_class->commit.bFrameIndex = frameindex;
    return usbh_video_set(video_class, VIDEO_REQUEST_SET_CUR, video_class->data_intf, 0x00, VIDEO_VS_COMMIT_CONTROL, video_class->commit_data, video_class->control_size);
}

int usbh_video_open(struct usbh_video *video_class,
                    uint8_t format_type,
                    uint16_t wWidth,
                    uint16_t wHeight,
                    uint8_t altsetting)
{
    struct usb_setup_packet setup;
    struct usbh_endpoint *ep;
    int ret;
    bool found = false;
    uint8_t formatidx = 0;
    uint8_t frameidx = 0;
    uint32_t dwDefaultFrameInterval = 0;
    uint8_t step;

    if (!video_class || !video_class->hport) {
        return -USB_ERR_INVAL;
    }

    for (uint8_t i = 0; i < video_class->num_of_formats; i++) {
        const struct usbh_video_format *format = &video_class->format[i];
        if (format->format_type == USBH_VIDEO_FORMAT_UNKNOWN) {
            continue;
        }
        if (format_type == format->format_type ||
            (format_type == USBH_VIDEO_FORMAT_UNCOMPRESSED && format->format_subtype == VIDEO_VS_FORMAT_UNCOMPRESSED_DESCRIPTOR_SUBTYPE)) {
            formatidx = i + 1;
            for (uint8_t j = 0; j < format->num_of_frames; j++) {
                if ((wWidth == format->frame[j].wWidth) &&
                    (wHeight == format->frame[j].wHeight)) {
                    format_type = format->format_type;
                    frameidx = j + 1;
                    dwDefaultFrameInterval = format->frame[j].dwDefaultFrameInterval;
                    found = true;
                    goto dev_found;
                }
            }
        }
    }

dev_found:
    if (found == false) {
        return -USB_ERR_NODEV;
    }

    if (video_class->is_opened) {
        return video_class->commit.bFormatIndex == formatidx && video_class->commit.bFrameIndex == frameidx ? 0 : -USB_ERR_BUSY;
    }

    if (altsetting > (video_class->num_of_intf_altsettings - 1)) {
        return -USB_ERR_INVAL;
    }

    /* Open video step:
     * Get CUR request (probe)
     * Set CUR request (probe)
     * Get CUR request (probe)
     * Get MAX request (probe)
     * Get MIN request (probe)
     * Get CUR request (probe)
     * Set CUR request (commit)
     *
    */
    step = 0;
    video_class->control_size = video_class->bcdVDC >= 0x0150 ? 48 : (video_class->bcdVDC >= 0x0110 ? 34 : 26);
    ret = usbh_videostreaming_get_cur_probe(video_class);
    if (ret < 0 && video_class->control_size == 48) {
        video_class->control_size = 34;
        ret = usbh_videostreaming_get_cur_probe(video_class);
    }
    if (ret < 0 && video_class->control_size == 34) {
        /* Some cameras only implement the original 26-byte controls. */
        video_class->control_size = 26;
        ret = usbh_videostreaming_get_cur_probe(video_class);
    }
    if (ret < 0) {
        goto errout;
    }

    step = 1;
    ret = usbh_videostreaming_set_cur_probe(video_class, formatidx, frameidx, dwDefaultFrameInterval);
    if (ret < 0) {
        goto errout;
    }

    step = 2;
    ret = usbh_videostreaming_get_cur_probe(video_class);
    if (ret < 0) {
        goto errout;
    }

    step = 3;
    ret = usbh_video_get(video_class, VIDEO_REQUEST_GET_MAX, video_class->data_intf, 0x00, VIDEO_VS_PROBE_CONTROL, NULL, video_class->control_size);
    if (ret < 0) {
        goto errout;
    }

    step = 4;
    ret = usbh_video_get(video_class, VIDEO_REQUEST_GET_MIN, video_class->data_intf, 0x00, VIDEO_VS_PROBE_CONTROL, NULL, video_class->control_size);
    if (ret < 0) {
        goto errout;
    }

    step = 5;
    ret = usbh_videostreaming_set_cur_probe(video_class, formatidx, frameidx, dwDefaultFrameInterval);
    if (ret < 0) {
        goto errout;
    }

    step = 6;
    ret = usbh_videostreaming_get_cur_probe(video_class);
    if (ret < 0) {
        goto errout;
    }

    if (video_class->probe.bFormatIndex != formatidx || video_class->probe.bFrameIndex != frameidx) {
        return -USB_ERR_NOTSUPP;
    }

    step = 7;
    ret = usbh_videostreaming_set_cur_commit(video_class, formatidx, frameidx);
    if (ret < 0) {
        goto errout;
    }

    step = 8;
    if (!video_class->is_bulk) {
        setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_STANDARD | USB_REQUEST_RECIPIENT_INTERFACE;
        setup.bRequest = USB_REQUEST_SET_INTERFACE;
        setup.wValue = altsetting;
        setup.wIndex = video_class->data_intf;
        setup.wLength = 0;

        ret = usbh_control_transfer(video_class->hport, &setup, NULL);
        if (ret < 0) {
            goto errout;
        }

        ep = &video_class->hport->config.intf[video_class->data_intf].altsetting[altsetting].ep[0];
        if (ep->ep_desc.bEndpointAddress & 0x80) {
            video_class->isoin_mps = usbh_endpoint_max_periodic_payload(ep);
            USBH_EP_INIT(video_class->isoin, ep);
        } else {
            return -USB_ERR_NODEV;
        }
    } else {
        ep = &video_class->hport->config.intf[video_class->data_intf].altsetting[0].ep[0];
        USBH_EP_INIT(video_class->bulkin, ep);
    }

    uint32_t fps = usbh_video_fps_x10(video_class->commit.dwFrameInterval);
    USB_LOG_INFO("Open %s %ux%u (%u.%u fps), Altsetting %u\r\n",
                 usbh_video_format_name(format_type), wWidth, wHeight, fps / 10, fps % 10, altsetting);
    USB_LOG_INFO("dwMaxVideoFrameSize %u\r\n", video_class->commit.dwMaxVideoFrameSize);
    USB_LOG_INFO("dwMaxPayloadTransferSize %u\r\n", video_class->commit.dwMaxPayloadTransferSize);

    video_class->is_opened = true;
    video_class->current_format = format_type;
    return ret;

errout:
    USB_LOG_ERR("Fail to open video in step %u\r\n", step);
    return ret;
}

int usbh_video_close(struct usbh_video *video_class)
{
    struct usb_setup_packet setup;
    int ret = 0;

    if (!video_class || !video_class->hport) {
        return -USB_ERR_INVAL;
    }

    USB_LOG_INFO("Close video device\r\n");

    video_class->is_opened = false;

    if (video_class->is_bulk) {
        setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_STANDARD | USB_REQUEST_RECIPIENT_ENDPOINT;
        setup.bRequest = USB_REQUEST_CLEAR_FEATURE;
        setup.wValue = USB_FEATURE_ENDPOINT_HALT;
        setup.wIndex = video_class->bulkin->ep_desc.bEndpointAddress;
        setup.wLength = 0;
    } else {
        setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_STANDARD | USB_REQUEST_RECIPIENT_INTERFACE;
        setup.bRequest = USB_REQUEST_SET_INTERFACE;
        setup.wValue = 0;
        setup.wIndex = video_class->data_intf;
        setup.wLength = 0;
    }

    ret = usbh_control_transfer(video_class->hport, &setup, NULL);
    if (ret < 0) {
        return ret;
    }

    return ret;
}

void usbh_video_list_info(struct usbh_video *video_class)
{
    video_class->is_bulk = video_class->num_of_intf_altsettings == 1;

    struct usbh_hubport *hport = video_class->hport;
    const char *product = hport->iProduct;
    uint8_t name[128];

    if (!product && hport->device_desc.iProduct &&
        usbh_get_string_desc(hport, hport->device_desc.iProduct, name, sizeof(name)) == 0) {
        product = (const char *)name;
    }

    USB_LOG_INFO("Found UVC %x.%02x device: %s (%04x:%04x)\r\n",
                 video_class->bcdVDC >> 8, video_class->bcdVDC & 0xff, product ? product : "<unnamed>",
                 hport->device_desc.idVendor, hport->device_desc.idProduct);
    USB_LOG_INFO("Streaming interface %u, %s, %u altsetting%s\r\n", video_class->data_intf,
                 video_class->is_bulk ? "Bulk" : "ISO", video_class->num_of_intf_altsettings, video_class->is_bulk ? "" : "s");

    for (uint8_t i = video_class->is_bulk ? 0 : 1; i < video_class->num_of_intf_altsettings; i++) {
        const struct usbh_endpoint *ep = &hport->config.intf[video_class->data_intf].altsetting[i].ep[0];
        USB_LOG_INFO("Altsetting %u, EP 0x%02x, MPS %u, Mult %u, Interval %u\r\n",
                     i, ep->ep_desc.bEndpointAddress, usbh_endpoint_max_packet(ep),
                     (unsigned int)USB_GET_MULT(ep->ep_desc.wMaxPacketSize), ep->ep_desc.bInterval);
    }

    for (uint8_t i = 0; i < video_class->num_of_formats; i++) {
        const struct usbh_video_format *format = &video_class->format[i];
        if (format->format_type == USBH_VIDEO_FORMAT_UNKNOWN) {
            continue;
        }
        USB_LOG_INFO("Found format %s\r\n", usbh_video_format_name(format->format_type));
        for (uint8_t j = 0; j < format->num_of_frames; j++) {
            const struct usbh_video_resolution *frame = &format->frame[j];
            uint32_t fps = usbh_video_fps_x10(frame->dwDefaultFrameInterval);
            USB_LOG_INFO("  - %ux%u (%u.%u fps)\r\n", frame->wWidth, frame->wHeight, fps / 10, fps % 10);
        }
    }
}

/* Offsets differ between the UVC frame descriptor layouts. */
struct video_vs_layout {
    uint8_t format_subtype;
    uint8_t frame_subtype;
    uint8_t type;
    uint8_t format_size;
    uint8_t interval_offset;
};

static const struct video_vs_layout video_layouts[] = {
    { VIDEO_VS_FORMAT_UNCOMPRESSED_DESCRIPTOR_SUBTYPE, VIDEO_VS_FRAME_UNCOMPRESSED_DESCRIPTOR_SUBTYPE, USBH_VIDEO_FORMAT_UNKNOWN, 27, 21 },
    { VIDEO_VS_FORMAT_MJPEG_DESCRIPTOR_SUBTYPE, VIDEO_VS_FRAME_MJPEG_DESCRIPTOR_SUBTYPE, USBH_VIDEO_FORMAT_MJPEG, 11, 21 },
    { VIDEO_VS_FORMAT_FRAME_BASED_DESCRIPTOR_SUBTYPE, VIDEO_VS_FRAME_FRAME_BASED_DESCRIPTOR_SUBTYPE, USBH_VIDEO_FORMAT_UNKNOWN, 28, 17 },
};

static int usbh_video_parse_vs(struct usbh_video *video_class, const uint8_t *p, struct usbh_video_format **current)
{
    uint8_t subtype = p[DESC_bDescriptorSubType];
    struct usbh_video_format *format = *current;

    if (subtype == VIDEO_VS_INPUT_HEADER_DESCRIPTOR_SUBTYPE) {
        if (p[DESC_bLength] < 4 || !p[DESC_bNumFormats] || p[DESC_bNumFormats] > CONFIG_USBHOST_VIDEO_MAX_FORMATS) {
            return -USB_ERR_INVAL;
        }
        video_class->num_of_formats = p[DESC_bNumFormats];
        for (uint8_t i = 0; i < video_class->num_of_formats; i++) {
            video_class->format[i].format_type = USBH_VIDEO_FORMAT_UNKNOWN;
        }
        *current = NULL;
        return 0;
    }

    for (size_t i = 0; i < ARRAY_SIZE(video_layouts); i++) {
        const struct video_vs_layout *layout = &video_layouts[i];

        if (subtype == layout->format_subtype) {
            if (p[DESC_bLength] < layout->format_size || !p[DESC_bFormatIndex] ||
                p[DESC_bFormatIndex] > video_class->num_of_formats || !p[DESC_bNumFrameDescriptors] ||
                p[DESC_bNumFrameDescriptors] > CONFIG_USBHOST_VIDEO_MAX_FRAMES) {
                return -USB_ERR_INVAL;
            }

            format = &video_class->format[p[DESC_bFormatIndex] - 1];
            format->format_subtype = subtype;
            format->format_type = layout->type;
            format->num_of_frames = p[DESC_bNumFrameDescriptors];
            if (subtype == VIDEO_VS_FORMAT_UNCOMPRESSED_DESCRIPTOR_SUBTYPE ||
                subtype == VIDEO_VS_FORMAT_FRAME_BASED_DESCRIPTOR_SUBTYPE) {
                format->format_type = usbh_video_format_by_guid(p + 5);
                format->bits_per_pixel = p[21];
                format->variable_size = subtype == VIDEO_VS_FORMAT_FRAME_BASED_DESCRIPTOR_SUBTYPE && p[27];
                /* Some frame-based encoders leave bVariableSize cleared. */
                if (usbh_video_format_is_compressed(format->format_type)) {
                    format->variable_size = true;
                }
                if (format->format_type == USBH_VIDEO_FORMAT_UNKNOWN) {
                    USB_LOG_WRN("Unknown format, GUID prefix %02x%02x%02x%02x\r\n",
                                p[5], p[6], p[7], p[8]);
                }
            } else {
                format->variable_size = true;
            }
            *current = format;
            return 0;
        }

        if (format && format->format_subtype == layout->format_subtype && subtype == layout->frame_subtype) {
            if (p[DESC_bLength] < VIDEO_SIZEOF_VS_FRAME_UNCOMPRESSED_DESC(0) || !p[DESC_bFrameIndex] || p[DESC_bFrameIndex] > format->num_of_frames) {
                return -USB_ERR_INVAL;
            }
            struct usbh_video_resolution *frame = &format->frame[p[DESC_bFrameIndex] - 1];
            frame->wWidth = GET_LE16(p + 5);
            frame->wHeight = GET_LE16(p + 7);
            frame->dwDefaultFrameInterval = GET_LE32(p + layout->interval_offset);
            if (!frame->dwDefaultFrameInterval) {
                return -USB_ERR_INVAL;
            }
            return 0;
        }
    }
    return 0;
}

static int usbh_video_ctrl_connect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret;
    uint8_t cur_iface = 0xff;
    // uint8_t cur_alt_setting = 0xff;
    struct usbh_video_format *format = NULL;
    uint32_t desc_len = 0;
    uint8_t *p;

    struct usbh_video *video_class = usbh_video_class_alloc();
    if (video_class == NULL) {
        USB_LOG_ERR("Fail to alloc video_class\r\n");
        return -USB_ERR_NOMEM;
    }

    video_class->hport = hport;
    video_class->ctrl_intf = intf;
    video_class->data_intf = intf + 1;
    video_class->num_of_intf_altsettings = hport->config.intf[intf + 1].altsetting_num;

    usbh_set_intf_data(hport, intf, video_class);

    ret = usbh_video_close(video_class);
    if (ret < 0) {
        USB_LOG_ERR("Fail to close video device\r\n");
        goto errout;
    }

    p = hport->raw_config_desc;
    while (desc_len < hport->config.config_desc.wTotalLength) {
        switch (p[DESC_bDescriptorType]) {
            case USB_DESCRIPTOR_TYPE_INTERFACE:
                cur_iface = p[INTF_DESC_bInterfaceNumber];
                //cur_alt_setting = p[INTF_DESC_bAlternateSetting];
                break;
            case USB_DESCRIPTOR_TYPE_ENDPOINT:
                //ep_desc = (struct usb_endpoint_descriptor *)p;
                break;
            case VIDEO_CS_INTERFACE_DESCRIPTOR_TYPE:
                if (cur_iface == video_class->ctrl_intf) {
                    switch (p[DESC_bDescriptorSubType]) {
                        case VIDEO_VC_HEADER_DESCRIPTOR_SUBTYPE:
                            if (p[DESC_bLength] < 5) {
                                ret = -USB_ERR_INVAL;
                                goto errout;
                            }
                            video_class->bcdVDC = ((uint16_t)p[4] << 8) | (uint16_t)p[3];
                            break;
                        case VIDEO_VC_INPUT_TERMINAL_DESCRIPTOR_SUBTYPE:
                            break;
                        case VIDEO_VC_OUTPUT_TERMINAL_DESCRIPTOR_SUBTYPE:
                            break;
                        case VIDEO_VC_PROCESSING_UNIT_DESCRIPTOR_SUBTYPE:
                            break;

                        default:
                            break;
                    }
                } else if (cur_iface == video_class->data_intf) {
                    ret = usbh_video_parse_vs(video_class, p, &format);
                    if (ret < 0) {
                        goto errout;
                    }
                }

                break;

            default:
                break;
        }
        /* skip to next descriptor */
        desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
    }

    usbh_video_list_info(video_class);

    snprintf(hport->config.intf[intf].devname, CONFIG_USBHOST_DEV_NAMELEN, DEV_FORMAT, video_class->minor);

    USB_LOG_INFO("Register Video Class:%s\r\n", hport->config.intf[intf].devname);

    usbh_video_run(video_class);
    return ret;
errout:
    usbh_set_intf_data(hport, intf, NULL);
    usbh_video_class_free(video_class);
    return ret;
}

static int usbh_video_ctrl_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret = 0;

    struct usbh_video *video_class = (struct usbh_video *)usbh_get_intf_data(hport, intf);

    usb_osal_thread_schedule_other();
    USB_LOG_INFO("Unregister Video Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_video_stop(video_class);

    usbh_set_intf_data(hport, intf, NULL);
    usbh_video_class_free(video_class);
    return ret;
}

static int usbh_video_streaming_connect(struct usbh_hubport *hport, uint8_t intf)
{
    (void)hport;
    (void)intf;
    return 0;
}

static int usbh_video_streaming_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    usbh_set_intf_data(hport, intf, NULL);
    return 0;
}

__WEAK void usbh_video_run(struct usbh_video *video_class)
{
    (void)video_class;
}

__WEAK void usbh_video_stop(struct usbh_video *video_class)
{
    (void)video_class;
}

const struct usbh_class_driver video_ctrl_class_driver = {
    .driver_name = "video_ctrl",
    .connect = usbh_video_ctrl_connect,
    .disconnect = usbh_video_ctrl_disconnect
};

const struct usbh_class_driver video_streaming_class_driver = {
    .driver_name = "video_streaming",
    .connect = usbh_video_streaming_connect,
    .disconnect = usbh_video_streaming_disconnect
};

CLASS_INFO_DEFINE const struct usbh_class_info video_ctrl_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = USB_DEVICE_CLASS_VIDEO,
    .bInterfaceSubClass = VIDEO_SC_VIDEOCONTROL,
    .bInterfaceProtocol = VIDEO_PC_PROTOCOL_UNDEFINED,
    .id_table = NULL,
    .class_driver = &video_ctrl_class_driver
};

CLASS_INFO_DEFINE const struct usbh_class_info video_streaming_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = USB_DEVICE_CLASS_VIDEO,
    .bInterfaceSubClass = VIDEO_SC_VIDEOSTREAMING,
    .bInterfaceProtocol = VIDEO_PC_PROTOCOL_UNDEFINED,
    .id_table = NULL,
    .class_driver = &video_streaming_class_driver
};
