/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_audio.h"
#include <math.h>

#undef USB_DBG_TAG
#define USB_DBG_TAG "usbh_audio"
#include "usb_log.h"

#define DEV_FORMAT "/dev/audio%d"

/* general descriptor field offsets */
#define DESC_bLength            0 /** Length offset */
#define DESC_bDescriptorType    1 /** Descriptor type offset */
#define DESC_bDescriptorSubType 2 /** Descriptor subtype offset */

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_audio_buf[USB_ALIGN_UP(MAX(128, 2 + 12 * CONFIG_USBHOST_AUDIO_MAX_SAMPLE_FREQ_NUM), CONFIG_USB_ALIGN_SIZE)];

static struct usbh_audio g_audio_class[CONFIG_USBHOST_MAX_AUDIO_CLASS];
static uint32_t g_devinuse = 0;

static float volume_hex2float(int16_t volume_hex)
{
    return (float)volume_hex / 256.0f;
}

static int16_t volume_float2hex(float volume_db)
{
    return (int16_t)(volume_db * 256);
}

static float volume_roundf(float x)
{
    if (x >= 0.0f) {
        int intpart = (int)x;
        float frac = x - (float)intpart;

        if (frac >= 0.5f) {
            intpart++;
        }
        return (float)intpart;
    } else {
        int intpart = (int)x;
        float frac = x - (float)intpart;
        if (frac <= -0.5f) {
            intpart--;
        }
        return (float)intpart;
    }
}

static struct usbh_audio *usbh_audio_class_alloc(void)
{
    uint8_t devno;
    size_t flags = usb_osal_enter_critical_section();

    for (devno = 0; devno < CONFIG_USBHOST_MAX_AUDIO_CLASS; devno++) {
        if ((g_devinuse & (1U << devno)) == 0) {
            g_devinuse |= (1U << devno);
            usb_osal_leave_critical_section(flags);

            memset(&g_audio_class[devno], 0, sizeof(struct usbh_audio));
            g_audio_class[devno].minor = devno;
            return &g_audio_class[devno];
        }
    }
    usb_osal_leave_critical_section(flags);
    return NULL;
}

static void usbh_audio_class_free(struct usbh_audio *audio_class)
{
    uint8_t devno = audio_class->minor;
    size_t flags;

    memset(audio_class, 0, sizeof(struct usbh_audio));
    flags = usb_osal_enter_critical_section();
    if (devno < 32) {
        g_devinuse &= ~(1U << devno);
    }
    usb_osal_leave_critical_section(flags);
}

static int usbh_audio_check_ac_descriptors(const uint8_t *desc, uint32_t remaining_length, bool v2)
{
    uint16_t declared_length;
    uint32_t offset = 0;

    if (remaining_length < sizeof(struct audio_cs_if_ac_header_descriptor) ||
        desc[DESC_bLength] < sizeof(struct audio_cs_if_ac_header_descriptor) ||
        desc[DESC_bLength] > remaining_length ||
        desc[DESC_bDescriptorType] != AUDIO_INTERFACE_DESCRIPTOR_TYPE ||
        desc[DESC_bDescriptorSubType] != AUDIO_CONTROL_HEADER) {
        return -USB_ERR_INVAL;
    }

    const struct audio_cs_if_ac_header_descriptor *header = (const struct audio_cs_if_ac_header_descriptor *)desc;

    if (v2) {
        if (header->bLength < AUDIO_V2_SIZEOF_AC_HEADER_DESC) {
            return -USB_ERR_INVAL;
        }
        declared_length = ((const struct audio_v2_cs_if_ac_header_descriptor *)desc)->wTotalLength;
    } else {
        if (header->bLength < AUDIO_SIZEOF_AC_HEADER_DESC(header->bInCollection)) {
            return -USB_ERR_INVAL;
        }
        declared_length = header->wTotalLength;
    }

    /* Some devices omit units from wTotalLength. Walk the contiguous AC
     * descriptors within the configuration and stop at the next descriptor type. */
    while (offset < remaining_length) {
        const uint8_t *p = desc + offset;
        uint32_t length;

        if (remaining_length - offset < 2) {
            return -USB_ERR_INVAL;
        }
        if (p[DESC_bDescriptorType] != AUDIO_INTERFACE_DESCRIPTOR_TYPE) {
            break;
        }

        length = p[DESC_bLength];
        if (length < 3 || length > remaining_length - offset) {
            return -USB_ERR_INVAL;
        }

        switch (p[DESC_bDescriptorSubType]) {
            case AUDIO_CONTROL_INPUT_TERMINAL:
                if (length < (v2 ? AUDIO_V2_SIZEOF_AC_INPUT_TERMINAL_DESC : AUDIO_SIZEOF_AC_INPUT_TERMINAL_DESC)) {
                    return -USB_ERR_INVAL;
                }
                break;
            case AUDIO_CONTROL_OUTPUT_TERMINAL:
                if (length < (v2 ? AUDIO_V2_SIZEOF_AC_OUTPUT_TERMINAL_DESC : AUDIO_SIZEOF_AC_OUTPUT_TERMINAL_DESC)) {
                    return -USB_ERR_INVAL;
                }
                break;
            case AUDIO_CONTROL_FEATURE_UNIT:
                if (v2) {
                    if (length < AUDIO_V2_SIZEOF_AC_FEATURE_UNIT_DESC(0) || (length - 6) % 4) {
                        return -USB_ERR_INVAL;
                    }
                    break;
                }
                /* Six header bytes, at least the master control, then iFeature. */
                if (length < 7 || p[5] == 0 || length < 7U + p[5] ||
                    ((length - 7U) % p[5]) != 0) {
                    return -USB_ERR_INVAL;
                }
                break;
            case AUDIO_CONTROL_SELECTOR_UNIT:
                if (length < 5 || p[4] == 0 ||
                    length < (uint32_t)AUDIO_SIZEOF_AC_SELECTOR_UNIT_DESC(p[4])) {
                    return -USB_ERR_INVAL;
                }
                break;
            case AUDIO_CONTROL_MIXER_UNIT:
                /* Source IDs followed by the output cluster and iMixer.
                 * The variable mixer control bitmap is not read here. */
                if (length < 5 || p[4] == 0 || length < 10U + p[4]) {
                    return -USB_ERR_INVAL;
                }
                break;
            case AUDIO_CONTROL_CLOCK_SOURCE:
                if (v2 && length < AUDIO_V2_SIZEOF_AC_CLOCK_SOURCE_DESC) {
                    return -USB_ERR_INVAL;
                }
                break;
            case AUDIO_CONTROL_CLOCK_SELECTOR:
                if (v2 && (length < 5 || !p[4] || length < (uint32_t)AUDIO_SIZEOF_AC_CLOCK_SELECTOR_DESC(p[4]))) {
                    return -USB_ERR_INVAL;
                }
                break;
            default:
                break;
        }
        offset += length;
    }

    if (offset != declared_length) {
        USB_LOG_WRN("AudioControl wTotalLength %u, using %u bytes\r\n", declared_length, (unsigned int)offset);
    }
    return (int)offset;
}

/* AC descriptors and their total length have been checked before lookup. */
/* INPUT --> FEATURE UNIT --> OUTPUT */
static uint8_t usbh_audio_find_input_unit_id(const uint8_t *desc, uint32_t total_length, uint8_t unit_id, uint8_t **feat_desc)
{
    uint32_t desc_len = 0;
    const uint8_t *p;

    *feat_desc = NULL;

    if (!desc) {
        return 0;
    }

    p = desc;

    while (desc_len < total_length) {
        switch (p[DESC_bDescriptorSubType]) {
            case AUDIO_CONTROL_HEADER:
            case AUDIO_CONTROL_INPUT_TERMINAL:
                break;
            case AUDIO_CONTROL_OUTPUT_TERMINAL: {
                struct audio_cs_if_ac_output_terminal_descriptor *output_terminal_desc = (struct audio_cs_if_ac_output_terminal_descriptor *)p;
                if (output_terminal_desc->bSourceID == unit_id) {
                    return output_terminal_desc->bTerminalID;
                }
                break;
            }
            case AUDIO_CONTROL_FEATURE_UNIT: {
                struct audio_cs_if_ac_feature_unit_descriptor *feature_unit_desc = (struct audio_cs_if_ac_feature_unit_descriptor *)p;
                if (feature_unit_desc->bSourceID == unit_id) {
                    *feat_desc = (uint8_t *)feature_unit_desc;
                    return feature_unit_desc->bUnitID;
                }
                break;
            }
            case AUDIO_CONTROL_SELECTOR_UNIT: {
                struct audio_cs_if_ac_selector_unit_descriptor *selector_unit_desc = (struct audio_cs_if_ac_selector_unit_descriptor *)p;
                for (int i = 0; i < selector_unit_desc->bNrInPins; i++) {
                    if (p[5 + i] == unit_id) {
                        return selector_unit_desc->bUnitID;
                    }
                }
                break;
            }
            case AUDIO_CONTROL_MIXER_UNIT: {
                struct audio_cs_if_ac_mixer_unit_descriptor *mixer_unit_desc = (struct audio_cs_if_ac_mixer_unit_descriptor *)p;
                for (int i = 0; i < mixer_unit_desc->bNrInPins; i++) {
                    if (p[5 + i] == unit_id) {
                        return mixer_unit_desc->bUnitID;
                    }
                }
                break;
            }
            default:
                break;
        }
        /* skip to next descriptor */
        desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
    }
    return 0;
}

/* OUTPUT --> FEATURE UNIT --> INPUT */
static uint8_t usbh_audio_find_output_unit_id(const uint8_t *desc, uint32_t total_length, uint8_t unit_id, uint8_t **feat_desc)
{
    uint32_t desc_len = 0;
    const uint8_t *p;

    *feat_desc = NULL;

    if (!desc) {
        return 0;
    }

    p = desc;

    while (desc_len < total_length) {
        switch (p[DESC_bDescriptorSubType]) {
            case AUDIO_CONTROL_HEADER:
            case AUDIO_CONTROL_INPUT_TERMINAL:
                break;
            case AUDIO_CONTROL_OUTPUT_TERMINAL: {
                struct audio_cs_if_ac_output_terminal_descriptor *output_terminal_desc = (struct audio_cs_if_ac_output_terminal_descriptor *)p;
                if (output_terminal_desc->bTerminalID == unit_id) {
                    return output_terminal_desc->bSourceID;
                }
                break;
            }
            case AUDIO_CONTROL_FEATURE_UNIT: {
                struct audio_cs_if_ac_feature_unit_descriptor *feature_unit_desc = (struct audio_cs_if_ac_feature_unit_descriptor *)p;
                if (feature_unit_desc->bUnitID == unit_id) {
                    *feat_desc = (uint8_t *)feature_unit_desc;
                    return feature_unit_desc->bSourceID;
                }
                break;
            }
            case AUDIO_CONTROL_SELECTOR_UNIT: {
                struct audio_cs_if_ac_selector_unit_descriptor *selector_unit_desc = (struct audio_cs_if_ac_selector_unit_descriptor *)p;
                if (selector_unit_desc->bUnitID == unit_id) {
                    // for basic audio device, the first source should be microphone
                    return selector_unit_desc->baSourceID[0];
                }
                break;
            }
            case AUDIO_CONTROL_MIXER_UNIT: {
                struct audio_cs_if_ac_mixer_unit_descriptor *mixer_unit_desc = (struct audio_cs_if_ac_mixer_unit_descriptor *)p;
                if (mixer_unit_desc->bUnitID == unit_id) {
                    return mixer_unit_desc->baSourceID[0];
                }
                break;
            }
            default:
                break;
        }
        /* skip to next descriptor */
        desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
    }
    return 0;
}

static struct audio_cs_if_ac_feature_unit_descriptor *usbh_audio_find_feature_unit(const uint8_t *header_desc, uint32_t total_length, uint8_t terminal_id, bool is_tx)
{
    volatile uint8_t fail_count = 0;

    if (!header_desc) {
        return NULL;
    }

    uint8_t unit_id = terminal_id;
    struct audio_cs_if_ac_feature_unit_descriptor *feature_unit_desc = NULL;
    if (is_tx) {
        while (feature_unit_desc == NULL && unit_id != 0 && fail_count < 20) {
            fail_count++;
            unit_id = usbh_audio_find_input_unit_id(header_desc, total_length, unit_id, (uint8_t **)&feature_unit_desc);
        }
    } else {
        while (feature_unit_desc == NULL && unit_id != 0 && fail_count < 20) {
            fail_count++;
            unit_id = usbh_audio_find_output_unit_id(header_desc, total_length, unit_id, (uint8_t **)&feature_unit_desc);
        }
    }

    return feature_unit_desc;
}

static const uint8_t *usbh_audio_find_entity(const uint8_t *header, uint32_t length, uint8_t id)
{
    const uint8_t *p = header + header[DESC_bLength];

    while (p < header + length) {
        if (p[DESC_bLength] >= 4 && p[3] == id) {
            return p;
        }
        p += p[DESC_bLength];
    }
    return NULL;
}

static int usbh_audio_v2_find_clock(struct usbh_audio *audio_class, struct usbh_audio_as_msg *stream, const uint8_t *header, uint32_t length)
{
    const uint8_t *p = usbh_audio_find_entity(header, length, stream->bTerminalLink);
    uint8_t id;

    if (!p) {
        return -USB_ERR_NODEV;
    }

    if (stream->is_tx && p[DESC_bDescriptorSubType] == AUDIO_CONTROL_INPUT_TERMINAL) {
        id = ((const struct audio_v2_cs_if_ac_input_terminal_descriptor *)p)->bCSourceID;
    } else if (!stream->is_tx && p[DESC_bDescriptorSubType] == AUDIO_CONTROL_OUTPUT_TERMINAL) {
        id = ((const struct audio_v2_cs_if_ac_output_terminal_descriptor *)p)->bCSourceID;
    } else {
        return -USB_ERR_INVAL;
    }

    /* Follow the selected pin without changing the device's clock routing. */
    for (uint8_t i = 0; i < 20; i++) {
        p = usbh_audio_find_entity(header, length, id);
        if (!p) {
            return -USB_ERR_NODEV;
        }
        if (p[DESC_bDescriptorSubType] == AUDIO_CONTROL_CLOCK_SOURCE) {
            const struct audio_v2_cs_if_ac_clock_source_descriptor *clock = (const struct audio_v2_cs_if_ac_clock_source_descriptor *)p;

            stream->clock_id = id;
            stream->clock_controls = clock->bmControls;
            return 0;
        }
        if (p[DESC_bDescriptorSubType] != AUDIO_CONTROL_CLOCK_SELECTOR) {
            return -USB_ERR_NOTSUPP;
        }

        const struct audio_v2_cs_if_ac_clock_selector_descriptor *selector = (const struct audio_v2_cs_if_ac_clock_selector_descriptor *)p;
        uint8_t pin = 1;

        if (selector->bNrInPins > 1) {
            struct usb_setup_packet setup;
            int ret;

            setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
            setup.bRequest = AUDIO_REQUEST_CUR;
            setup.wValue = AUDIO_CX_CONTROL_CLOCKSEL << 8;
            setup.wIndex = (id << 8) | audio_class->ctrl_intf;
            setup.wLength = 1;
            ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
            if (ret != 1) {
                return ret < 0 ? ret : -USB_ERR_IO;
            }
            pin = g_audio_buf[0];
            if (pin == 0 || pin > selector->bNrInPins) {
                return -USB_ERR_INVAL;
            }
        }
        id = p[4 + pin];
    }
    return -USB_ERR_INVAL;
}

static int usbh_audio_v2_set_freq(struct usbh_audio *audio_class, const struct usbh_audio_as_msg *stream, uint32_t samp_freq)
{
    struct usb_setup_packet setup;
    const struct audio_v2_control_range3_param_block *range = (const struct audio_v2_control_range3_param_block *)g_audio_buf;
    int ret;

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.wValue = AUDIO_CS_CONTROL_SAM_FREQ << 8;
    setup.wIndex = (stream->clock_id << 8) | audio_class->ctrl_intf;

    if ((stream->clock_controls & 0x03) != 0x03) {
        if (!(stream->clock_controls & 0x01)) {
            return -USB_ERR_NOTSUPP;
        }
        setup.bRequest = AUDIO_REQUEST_CUR;
        setup.wLength = 4;
        ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
        if (ret != 4) {
            return ret < 0 ? ret : -USB_ERR_IO;
        }
        return GET_LE32(g_audio_buf) == samp_freq ? 0 : -USB_ERR_NODEV;
    }

    setup.bRequest = AUDIO_REQUEST_RANGE;
    setup.wLength = sizeof(g_audio_buf);
    ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
    if (ret < 2 || ret > setup.wLength || range->wNumSubRanges > (ret - 2) / 12) {
        return ret < 0 ? ret : -USB_ERR_IO;
    }

    for (uint16_t i = 0; i < range->wNumSubRanges; i++) {
        uint32_t min_freq = range->subrange[i].dMin;
        uint32_t max_freq = range->subrange[i].dMax;
        uint32_t res = range->subrange[i].dRes;

        if (samp_freq >= min_freq && samp_freq <= max_freq && (!res || (samp_freq - min_freq) % res == 0)) {
            setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
            setup.bRequest = AUDIO_REQUEST_CUR;
            setup.wLength = 4;
            SET_LE32(g_audio_buf, samp_freq);
            ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
            return ret == 4 ? 0 : (ret < 0 ? ret : -USB_ERR_IO);
        }
    }
    return -USB_ERR_NODEV;
}

static struct usbh_endpoint *usbh_audio_data_ep(struct usbh_interface_altsetting *altsetting)
{
    for (uint8_t i = 0; i < altsetting->intf_desc.bNumEndpoints; i++) {
        struct usbh_endpoint *ep = &altsetting->ep[i];

        if ((ep->ep_desc.bmAttributes & USB_ENDPOINT_USAGE_MASK) != USB_ENDPOINT_USAGE_FEEDBACK) {
            return ep;
        }
    }
    return NULL;
}

static uint32_t usbh_audio_v1_get_freq(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
}

int usbh_audio_open(struct usbh_audio *audio_class, uint32_t samp_freq, uint8_t bitresolution, uint8_t channels, bool is_tx)
{
    struct usb_setup_packet setup;
    struct usbh_endpoint *ep;
    struct usbh_audio_as_msg *stream = NULL;
    int ret;
    uint8_t intf = 0xff;
    uint8_t altsetting = 0xff;

    if (!audio_class || !audio_class->hport) {
        return -USB_ERR_INVAL;
    }

    if (audio_class->is_opened) {
        const struct audio_cs_if_as_format_type_descriptor *format = audio_class->active_format;

        if ((is_tx ? audio_class->isoout : audio_class->isoin) && audio_class->samp_freq == samp_freq &&
            format->bBitResolution == bitresolution && format->bNrChannels == channels) {
            return 0;
        }
        return -USB_ERR_BUSY;
    }

    for (uint8_t i = 0; i < audio_class->bInCollection; i++) {
        stream = &audio_class->as_msg_table[i];
        if (stream->is_tx != is_tx) {
            continue;
        }

        intf = stream->stream_intf;
        for (uint8_t j = 1; j < audio_class->hport->config.intf[intf].altsetting_num; j++) {
            const struct audio_cs_if_as_format_type_descriptor *format = &stream->as_format[j];

            if (!format->bBitResolution || format->bBitResolution != bitresolution || format->bNrChannels != channels) {
                continue;
            }
            ep = usbh_audio_data_ep(&audio_class->hport->config.intf[intf].altsetting[j]);
            if (!ep) {
                continue;
            }

            if (audio_class->protocol == AUDIO_PROTOCOLv20) {
                uint32_t interval = (1U << (ep->ep_desc.bInterval - 1)) * (audio_class->hport->speed < USB_SPEED_HIGH ? 1000U : 125U);
                uint32_t frames = usbh_endpoint_max_periodic_payload(ep) / (format->bNrChannels * format->bSubframeSize);

                if ((uint64_t)samp_freq * interval > (uint64_t)frames * 1000000) {
                    continue;
                }
                ret = usbh_audio_v2_set_freq(audio_class, stream, samp_freq);
                if (ret < 0) {
                    return ret;
                }
                altsetting = j;
                goto freq_found;
            }

            if (format->bSamFreqType == 0) {
                uint32_t min_freq = usbh_audio_v1_get_freq(&format->tSamFreq[0]);
                uint32_t max_freq = usbh_audio_v1_get_freq(&format->tSamFreq[3]);

                if (samp_freq >= min_freq && samp_freq <= max_freq) {
                    altsetting = j;
                    goto freq_found;
                }
                continue;
            }

            for (uint8_t k = 0; k < format->bSamFreqType; k++) {
                if (usbh_audio_v1_get_freq(&format->tSamFreq[3 * k]) == samp_freq) {
                    altsetting = j;
                    goto freq_found;
                }
            }
        }
    }

freq_found:
    if (altsetting == 0xff) {
        return -USB_ERR_NODEV;
    }

    ret = usbh_set_interface(audio_class->hport, intf, altsetting);
    if (ret < 0) {
        return ret;
    }

    if (stream->ep_attr[altsetting] & AUDIO_EP_CONTROL_SAMPLING_FEQ) {
        setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_ENDPOINT;
        setup.bRequest = AUDIO_REQUEST_SET_CUR;
        setup.wValue = (AUDIO_EP_CONTROL_SAMPLING_FEQ << 8) | 0x00;
        setup.wIndex = ep->ep_desc.bEndpointAddress;
        setup.wLength = 3;

        memcpy(g_audio_buf, &samp_freq, 3);
        ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
        if (ret < 0) {
            return ret;
        }
    }

    if (ep->ep_desc.bEndpointAddress & 0x80) {
        audio_class->isoin_mps = usbh_endpoint_max_periodic_payload(ep);
        USBH_EP_INIT(audio_class->isoin, ep);
    } else {
        audio_class->isoout_mps = usbh_endpoint_max_periodic_payload(ep);
        USBH_EP_INIT(audio_class->isoout, ep);
    }

    audio_class->active_format = &stream->as_format[altsetting];
    audio_class->samp_freq = samp_freq;
    USB_LOG_INFO("Open %s, %u Hz, %u channel%s, %u bits, Altsetting %u\r\n",
                 is_tx ? "Playback" : "Capture", (unsigned int)samp_freq, channels, channels == 1 ? "" : "s", bitresolution, altsetting);

    audio_class->is_opened = true;
    return ret;
}

int usbh_audio_close(struct usbh_audio *audio_class, bool is_tx)
{
    int ret;
    uint8_t intf = 0xff;

    if (!audio_class || !audio_class->hport) {
        return -USB_ERR_INVAL;
    }

    for (uint8_t i = 0; i < audio_class->bInCollection; i++) {
        if (audio_class->as_msg_table[i].is_tx == is_tx) {
            intf = audio_class->as_msg_table[i].stream_intf;
            goto intf_found;
        }
    }

intf_found:
    if (intf == 0xff) {
        return -USB_ERR_NODEV;
    }

    ret = usbh_set_interface(audio_class->hport, intf, 0);
    if (ret < 0) {
        return ret;
    }
    if (audio_class->is_opened) {
        USB_LOG_INFO("Close %s\r\n", is_tx ? "Playback" : "Capture");
    }
    if (is_tx) {
        audio_class->isoout = NULL;
    } else {
        audio_class->isoin = NULL;
    }
    audio_class->is_opened = audio_class->isoin || audio_class->isoout;
    if (!audio_class->is_opened) {
        audio_class->active_format = NULL;
        audio_class->samp_freq = 0;
    }

    return ret;
}

static int usbh_audio_get_volume_info(struct usbh_audio *audio_class, uint8_t feature_id, uint8_t ch,
                                      int16_t *volume_min, int16_t *volume_max, int16_t *volume_res)
{
    struct usb_setup_packet setup;
    int ret;

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.wValue = (AUDIO_FU_CONTROL_VOLUME << 8) | ch;
    setup.wIndex = (feature_id << 8) | audio_class->ctrl_intf;

    if (audio_class->protocol == AUDIO_PROTOCOLv20) {
        setup.bRequest = AUDIO_REQUEST_RANGE;
        setup.wLength = 8;
        ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
        if (ret != 8 || GET_LE16(g_audio_buf) != 1) {
            return ret < 0 ? ret : -USB_ERR_IO;
        }

        *volume_min = (int16_t)GET_LE16(g_audio_buf + 2);
        *volume_max = (int16_t)GET_LE16(g_audio_buf + 4);
        *volume_res = (int16_t)GET_LE16(g_audio_buf + 6);
        return 0;
    }

    const uint8_t requests[] = { AUDIO_REQUEST_GET_MIN, AUDIO_REQUEST_GET_MAX, AUDIO_REQUEST_GET_RES };
    int16_t *values[] = { volume_min, volume_max, volume_res };

    setup.wLength = 2;
    for (uint8_t i = 0; i < 3; i++) {
        setup.bRequest = requests[i];
        ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
        if (ret != 2) {
            return ret < 0 ? ret : -USB_ERR_IO;
        }
        *values[i] = (int16_t)GET_LE16(g_audio_buf);
    }
    return 0;
}

static int __usbh_audio_set_volume(struct usbh_audio *audio_class, const struct usbh_audio_as_msg *stream, uint8_t ch, uint8_t volume)
{
    struct usb_setup_packet setup;
    int ret;
    int16_t volume_hex = 0;
    int16_t volume_min = 0;
    int16_t volume_max = 0;
    int16_t volume_res = 0;
    float volume_db;

    ret = usbh_audio_get_volume_info(audio_class, stream->feature_unit_id, ch, &volume_min, &volume_max, &volume_res);
    if (ret < 0) {
        return ret;
    }

    if (volume_res <= 0 || volume_min > volume_max) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = audio_class->protocol == AUDIO_PROTOCOLv20 ? AUDIO_REQUEST_CUR : AUDIO_REQUEST_SET_CUR;
    setup.wValue = (AUDIO_FU_CONTROL_VOLUME << 8) | ch;
    setup.wIndex = (stream->feature_unit_id << 8) | audio_class->ctrl_intf;
    setup.wLength = 2;

    /* Calculate target volume in float to avoid int16_t calculation overflow. */
    volume_db = volume_hex2float(volume_min) + (volume_hex2float(volume_max) - volume_hex2float(volume_min)) * (float)volume / 100.0f;
    /* Resolution steps start at the minimum volume. */
    volume_db = volume_hex2float(volume_min) + volume_roundf((volume_db - volume_hex2float(volume_min)) / volume_hex2float(volume_res)) * volume_hex2float(volume_res);
    volume_db = MIN(volume_db, volume_hex2float(volume_max));
    volume_hex = volume_float2hex(volume_db);

    USB_LOG_INFO("ch %d volume info: (%.2f dB ~ %.2f dB, step: %.2f dB)\r\n",
                 ch,
                 volume_hex2float(volume_min),
                 volume_hex2float(volume_max),
                 volume_hex2float(volume_res));

    memcpy(g_audio_buf, &volume_hex, 2);
    ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
    if (ret < 0) {
        return ret;
    }
    USB_LOG_INFO("Set stream %s ch %d volume to %d%% (%.2f dB)\r\n", stream->is_tx ? "Playback" : "Capture", ch, volume, volume_db);
    return 0;
}

static int usbh_audio_set_feature(struct usbh_audio *audio_class, uint8_t selector, uint8_t value, bool is_tx)
{
    uint8_t mask;
    int ret;

    if (!audio_class || !audio_class->hport) {
        return -USB_ERR_INVAL;
    }

    if (audio_class->protocol == AUDIO_PROTOCOLv20) {
        /* Both bits must be set for a writable UAC2 control. */
        mask = selector == AUDIO_FU_CONTROL_VOLUME ? AUDIO_V2_CONTROL_VOLUME : AUDIO_V2_CONTROL_MUTE;
    } else {
        mask = selector;
    }

    for (uint8_t i = 0; i < audio_class->bInCollection; i++) {
        const struct usbh_audio_as_msg *stream = &audio_class->as_msg_table[i];
        bool found = false;

        if (stream->is_tx != is_tx) {
            continue;
        }

        for (uint8_t ch = 0; ch <= stream->bNrChannels; ch++) {
            if ((stream->bmaControls[ch * stream->bControlSize] & mask) != mask) {
                continue;
            }

            if (selector == AUDIO_FU_CONTROL_VOLUME) {
                ret = __usbh_audio_set_volume(audio_class, stream, ch, value);
            } else {
                struct usb_setup_packet setup;

                setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
                setup.bRequest = audio_class->protocol == AUDIO_PROTOCOLv20 ? AUDIO_REQUEST_CUR : AUDIO_REQUEST_SET_CUR;
                setup.wValue = (AUDIO_FU_CONTROL_MUTE << 8) | ch;
                setup.wIndex = (stream->feature_unit_id << 8) | audio_class->ctrl_intf;
                setup.wLength = 1;

                g_audio_buf[0] = value;
                ret = usbh_control_transfer(audio_class->hport, &setup, g_audio_buf);
            }
            if (ret < 0) {
                return ret;
            }
            found = true;
        }

        return (found || audio_class->protocol == AUDIO_PROTOCOL_UNDEFINED) ? 0 : -USB_ERR_NOTSUPP;
    }
    return -USB_ERR_NODEV;
}

int usbh_audio_set_volume(struct usbh_audio *audio_class, uint8_t volume, bool is_tx)
{
    if (volume > 100) {
        return -USB_ERR_INVAL;
    }

    return usbh_audio_set_feature(audio_class, AUDIO_FU_CONTROL_VOLUME, volume, is_tx);
}

int usbh_audio_set_mute(struct usbh_audio *audio_class, bool mute, bool is_tx)
{
    return usbh_audio_set_feature(audio_class, AUDIO_FU_CONTROL_MUTE, mute, is_tx);
}

void usbh_audio_list_info(struct usbh_audio *audio_class)
{
    struct usbh_hubport *hport = audio_class->hport;
    const char *product = hport->iProduct;
    uint8_t name[128];

    if (!product && hport->device_desc.iProduct &&
        usbh_get_string_desc(hport, hport->device_desc.iProduct, name, sizeof(name)) == 0) {
        product = (const char *)name;
    }

    USB_LOG_INFO("Found UAC %x.%02x device: %s (%04x:%04x)\r\n",
                 audio_class->bcdADC >> 8, audio_class->bcdADC & 0xff, product ? product : "<unnamed>",
                 hport->device_desc.idVendor, hport->device_desc.idProduct);

    for (uint8_t i = 0; i < audio_class->bInCollection; i++) {
        const struct usbh_audio_as_msg *stream = &audio_class->as_msg_table[i];
        struct usbh_interface *intf = &hport->config.intf[stream->stream_intf];

        USB_LOG_INFO("Streaming interface %u, %s, %u altsetting%s\r\n", stream->stream_intf,
                     stream->is_tx ? "Playback" : "Capture", intf->altsetting_num, intf->altsetting_num == 1 ? "" : "s");

        if (audio_class->protocol == AUDIO_PROTOCOLv20) {
            USB_LOG_INFO("Clock source %u, controls 0x%02x\r\n", stream->clock_id, stream->clock_controls);
        }

        for (uint8_t j = 1; j < intf->altsetting_num; j++) {
            const struct usbh_endpoint *ep = usbh_audio_data_ep(&intf->altsetting[j]);
            const struct audio_cs_if_as_format_type_descriptor *format = &stream->as_format[j];
            /* A 24-bit frequency takes at most 8 digits plus ", " and " Hz". */
            char rates[13 * CONFIG_USBHOST_AUDIO_MAX_SAMPLE_FREQ_NUM] = { 0 };
            size_t len = 0;

            if (!ep || !format->bBitResolution) {
                continue;
            }
            USB_LOG_INFO("Altsetting %u, EP 0x%02x, MPS %u, Interval %u\r\n",
                         j, ep->ep_desc.bEndpointAddress, usbh_endpoint_max_packet(ep), ep->ep_desc.bInterval);
            USB_LOG_INFO("  - %u channel%s, %u bits\r\n",
                         format->bNrChannels, format->bNrChannels == 1 ? "" : "s", format->bBitResolution);
            if (audio_class->protocol == AUDIO_PROTOCOLv20) {
                continue;
            }
            if (format->bSamFreqType == 0) {
                USB_LOG_INFO("  - %u to %u Hz\r\n", (unsigned int)usbh_audio_v1_get_freq(&format->tSamFreq[0]),
                             (unsigned int)usbh_audio_v1_get_freq(&format->tSamFreq[3]));
                continue;
            }
            for (uint8_t k = 0; k < format->bSamFreqType; k++) {
                uint32_t freq = usbh_audio_v1_get_freq(&format->tSamFreq[3 * k]);

                len += snprintf(rates + len, sizeof(rates) - len, "%s%u Hz", k ? ", " : "", (unsigned int)freq);
            }
            if (len) {
                USB_LOG_INFO("  - %s\r\n", rates);
            }
        }
    }
}

static int usbh_audio_v1_parse_stream_format(struct usbh_audio_as_msg *stream, uint8_t altsetting, const uint8_t *p)
{
    switch (p[DESC_bDescriptorSubType]) {
        case AUDIO_STREAMING_GENERAL: {
            const struct audio_cs_if_as_general_descriptor *desc = (const struct audio_cs_if_as_general_descriptor *)p;

            if (desc->bLength < sizeof(struct audio_cs_if_as_general_descriptor)) {
                return -USB_ERR_INVAL;
            }
            if (desc->wFormatTag != AUDIO_FORMAT_PCM) {
                USB_LOG_ERR("Unsupported UAC1 format tag 0x%04x on interface %u alt %u\r\n", desc->wFormatTag, stream->stream_intf, altsetting);
                return -USB_ERR_NOTSUPP;
            }

            stream->bTerminalLink = desc->bTerminalLink;
        } break;
        case AUDIO_STREAMING_FORMAT_TYPE: {
            const struct audio_cs_if_as_format_type_descriptor *desc = (const struct audio_cs_if_as_format_type_descriptor *)p;

            if (desc->bLength < AUDIO_SIZEOF_FORMAT_TYPE_DESC(0)) {
                return -USB_ERR_INVAL;
            }
            if (desc->bFormatType != AUDIO_FORMAT_TYPE_I) {
                USB_LOG_ERR("Unsupported UAC1 format type %u on interface %u alt %u\r\n", desc->bFormatType, stream->stream_intf, altsetting);
                return -USB_ERR_NOTSUPP;
            }
            if (desc->bSamFreqType > CONFIG_USBHOST_AUDIO_MAX_SAMPLE_FREQ_NUM ||
                desc->bNrChannels == 0 || desc->bNrChannels > CONFIG_USBHOST_AUDIO_MAX_CHANNELS ||
                altsetting >= CONFIG_USBHOST_MAX_INTF_ALTSETTINGS) {
                USB_LOG_ERR("Unsupported audio format on interface %u alt %u, channels %u, bSamFreqType %u\r\n",
                            stream->stream_intf, altsetting, desc->bNrChannels, desc->bSamFreqType);
                return -USB_ERR_INVAL;
            }
            /* bSamFreqType == 0 encodes the lower and upper limits. */
            uint8_t count = desc->bSamFreqType ? desc->bSamFreqType : 2;
            if (desc->bLength < AUDIO_SIZEOF_FORMAT_TYPE_DESC(count)) {
                return -USB_ERR_INVAL;
            }
            if (!desc->bSamFreqType && usbh_audio_v1_get_freq(&desc->tSamFreq[0]) > usbh_audio_v1_get_freq(&desc->tSamFreq[3])) {
                return -USB_ERR_INVAL;
            }

            stream->bNrChannels = desc->bNrChannels;
            memcpy(&stream->as_format[altsetting], desc, AUDIO_SIZEOF_FORMAT_TYPE_DESC(count));
        } break;
        default:
            break;
    }
    return 0;
}

static int usbh_audio_v2_parse_stream_format(struct usbh_audio_as_msg *stream, uint8_t altsetting, const uint8_t *p)
{
    struct audio_cs_if_as_format_type_descriptor *format = &stream->as_format[altsetting];

    switch (p[DESC_bDescriptorSubType]) {
        case AUDIO_STREAMING_GENERAL: {
            const struct audio_v2_cs_if_as_general_descriptor *desc = (const struct audio_v2_cs_if_as_general_descriptor *)p;

            if (desc->bLength < AUDIO_V2_SIZEOF_AS_GENERAL_DESC) {
                return -USB_ERR_INVAL;
            }
            if (desc->bFormatType != AUDIO_FORMAT_TYPE_I || !(desc->bmFormats & AUDIO_V2_FORMAT_PCM)) {
                USB_LOG_ERR("Unsupported UAC2 format 0x%08x on interface %u alt %u\r\n", (unsigned int)desc->bmFormats, stream->stream_intf, altsetting);
                return -USB_ERR_NOTSUPP;
            }
            if (!desc->bNrChannels || desc->bNrChannels > CONFIG_USBHOST_AUDIO_MAX_CHANNELS) {
                break;
            }

            stream->bTerminalLink = desc->bTerminalLink;
            stream->bNrChannels = MAX(stream->bNrChannels, desc->bNrChannels);
            format->bNrChannels = desc->bNrChannels;
        } break;
        case AUDIO_STREAMING_FORMAT_TYPE:
            if (!format->bNrChannels) {
                break;
            }
            if (p[DESC_bLength] < 6) {
                return -USB_ERR_INVAL;
            }
            if (p[3] != AUDIO_FORMAT_TYPE_I) {
                USB_LOG_ERR("Unsupported UAC2 format type %u on interface %u alt %u\r\n", p[3], stream->stream_intf, altsetting);
                return -USB_ERR_NOTSUPP;
            }
            if (!p[4] || !p[5] || p[5] > p[4] * 8) {
                return -USB_ERR_INVAL;
            }

            /* Type I carries the subslot size and resolution, but no sample rates. */
            format->bLength = p[DESC_bLength];
            format->bDescriptorType = AUDIO_INTERFACE_DESCRIPTOR_TYPE;
            format->bDescriptorSubtype = AUDIO_STREAMING_FORMAT_TYPE;
            format->bFormatType = AUDIO_FORMAT_TYPE_I;
            format->bSubframeSize = p[4];
            format->bBitResolution = p[5];
            break;
        default:
            break;
    }
    return 0;
}

static int usbh_audio_ctrl_connect(struct usbh_hubport *hport, uint8_t intf)
{
    struct audio_cs_if_ac_feature_unit_descriptor *feature_desc = NULL;
    int ret;
    uint8_t protocol = hport->config.intf[intf].altsetting[0].intf_desc.bInterfaceProtocol;
    uint8_t cur_iface = 0xff;
    struct usbh_audio_as_msg *stream = NULL;
    uint8_t cur_alt_setting = 0;
    const uint8_t *p;
    const uint8_t *p_ac_desc = NULL;
    uint32_t ac_desc_length = 0;
    uint32_t desc_len = 0;

    if (protocol != AUDIO_PROTOCOL_UNDEFINED && protocol != AUDIO_PROTOCOLv20) {
        return -USB_ERR_NOTSUPP;
    }

    struct usbh_audio *audio_class = usbh_audio_class_alloc();
    if (audio_class == NULL) {
        USB_LOG_ERR("Fail to alloc audio_class\r\n");
        return -USB_ERR_NOMEM;
    }

    audio_class->hport = hport;
    audio_class->ctrl_intf = intf;
    audio_class->protocol = protocol;
    usbh_set_intf_data(hport, intf, audio_class);

    p = hport->raw_config_desc;
    while (desc_len < hport->config.config_desc.wTotalLength) {
        switch (p[DESC_bDescriptorType]) {
            case USB_DESCRIPTOR_TYPE_INTERFACE: {
                const struct usb_interface_descriptor *desc = (const struct usb_interface_descriptor *)p;

                cur_iface = desc->bInterfaceNumber;
                cur_alt_setting = desc->bAlternateSetting;
                stream = NULL;

                if (protocol == AUDIO_PROTOCOLv20 && cur_alt_setting == 0 &&
                    cur_iface == intf + audio_class->bInCollection + 1 &&
                    desc->bInterfaceClass == USB_DEVICE_CLASS_AUDIO &&
                    desc->bInterfaceSubClass == AUDIO_SUBCLASS_AUDIOSTREAMING &&
                    desc->bInterfaceProtocol == protocol) {
                    if (audio_class->bInCollection >= CONFIG_USBHOST_AUDIO_MAX_STREAMS) {
                        ret = -USB_ERR_RANGE;
                        goto errout;
                    }
                    audio_class->bInCollection++;
                }

                if (cur_iface > intf && cur_iface <= intf + audio_class->bInCollection) {
                    stream = &audio_class->as_msg_table[cur_iface - intf - 1];
                    stream->stream_intf = cur_iface;
                }
            } break;
            case USB_DESCRIPTOR_TYPE_ENDPOINT: {
                const struct usb_endpoint_descriptor *ep = (const struct usb_endpoint_descriptor *)p;

                if (stream && (ep->bmAttributes & USB_ENDPOINT_USAGE_MASK) != USB_ENDPOINT_USAGE_FEEDBACK) {
                    stream->is_tx = !(ep->bEndpointAddress & 0x80);
                }
            } break;
            case AUDIO_INTERFACE_DESCRIPTOR_TYPE:
                if (cur_iface == audio_class->ctrl_intf) {
                    switch (p[DESC_bDescriptorSubType]) {
                        case AUDIO_CONTROL_HEADER: {
                            if (p[DESC_bLength] < sizeof(struct audio_cs_if_ac_header_descriptor)) {
                                ret = -USB_ERR_INVAL;
                                goto errout;
                            }

                            struct audio_cs_if_ac_header_descriptor *desc = (struct audio_cs_if_ac_header_descriptor *)p;

                            ret = usbh_audio_check_ac_descriptors(p, hport->config.config_desc.wTotalLength - desc_len, protocol == AUDIO_PROTOCOLv20);
                            if (ret < 0) {
                                goto errout;
                            }

                            audio_class->bcdADC = desc->bcdADC;
                            p_ac_desc = p;
                            ac_desc_length = ret;
                            if (protocol == AUDIO_PROTOCOL_UNDEFINED) {
                                if (!desc->bInCollection || desc->bInCollection > CONFIG_USBHOST_AUDIO_MAX_STREAMS) {
                                    ret = -USB_ERR_INVAL;
                                    goto errout;
                                }
                                audio_class->bInCollection = desc->bInCollection;
                            }
                        } break;
                        default:
                            break;
                    }
                } else if (stream) {
                    if (protocol == AUDIO_PROTOCOL_UNDEFINED) {
                        ret = usbh_audio_v1_parse_stream_format(stream, cur_alt_setting, p);
                    } else {
                        ret = usbh_audio_v2_parse_stream_format(stream, cur_alt_setting, p);
                    }
                    if (ret < 0) {
                        goto errout;
                    }
                }
                break;
            case AUDIO_ENDPOINT_DESCRIPTOR_TYPE:
                if (stream && audio_class->protocol == AUDIO_PROTOCOL_UNDEFINED) {
                    if (p[DESC_bDescriptorSubType] == AUDIO_ENDPOINT_GENERAL) {
                        if (p[DESC_bLength] < sizeof(struct audio_cs_ep_ep_general_descriptor)) {
                            ret = -USB_ERR_INVAL;
                            goto errout;
                        }

                        struct audio_cs_ep_ep_general_descriptor *desc = (struct audio_cs_ep_ep_general_descriptor *)p;

                        stream->ep_attr[cur_alt_setting] = desc->bmAttributes;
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

    if (!p_ac_desc || !audio_class->bInCollection) {
        USB_LOG_ERR("Fail to find audio control header descriptor\r\n");
        ret = -USB_ERR_INVAL;
        goto errout;
    }

    for (uint8_t i = 0; i < audio_class->bInCollection; i++) {
        stream = &audio_class->as_msg_table[i];
        if (!stream->bTerminalLink) {
            USB_LOG_ERR("Missing terminal link on audio interface %u\r\n", stream->stream_intf);
            ret = -USB_ERR_NOTSUPP;
            goto errout;
        }
        if (audio_class->protocol == AUDIO_PROTOCOLv20) {
            ret = usbh_audio_v2_find_clock(audio_class, stream, p_ac_desc, ac_desc_length);
            if (ret < 0) {
                goto errout;
            }
        }

        feature_desc = usbh_audio_find_feature_unit(p_ac_desc, ac_desc_length, stream->bTerminalLink, stream->is_tx);
        if (feature_desc) {
            stream->feature_unit_id = feature_desc->bUnitID;
            if (audio_class->protocol == AUDIO_PROTOCOLv20) {
                stream->bControlSize = 4;
                usb_memcpy(stream->bmaControls, (const uint8_t *)feature_desc + 5, MIN(sizeof(stream->bmaControls), feature_desc->bLength - 6U));
            } else {
                uint8_t control_size = feature_desc->bControlSize;
                uint8_t controls = (feature_desc->bLength - 7U) / control_size;

                /* Mute and volume are in the first byte of each UAC1 control bitmap. */
                stream->bControlSize = MIN(control_size, 4U);
                for (uint8_t ch = 0; ch < controls && ch <= CONFIG_USBHOST_AUDIO_MAX_CHANNELS; ch++) {
                    usb_memcpy(&stream->bmaControls[ch * stream->bControlSize], (const uint8_t *)feature_desc + 6 + ch * control_size, stream->bControlSize);
                }
            }
        }

        ret = usbh_set_interface(hport, stream->stream_intf, 0);
        if (ret < 0) {
            USB_LOG_ERR("Fail to close stream %s\r\n", audio_class->as_msg_table[i].is_tx ? "Playback" : "Capture");
            goto errout;
        }
    }

    usbh_audio_list_info(audio_class);

    snprintf(hport->config.intf[intf].devname, CONFIG_USBHOST_DEV_NAMELEN, DEV_FORMAT, audio_class->minor);
    USB_LOG_INFO("Register Audio Class:%s\r\n", hport->config.intf[intf].devname);

    usbh_audio_run(audio_class);
    return 0;
errout:
    usbh_set_intf_data(hport, intf, NULL);
    usbh_audio_class_free(audio_class);
    return ret;
}

static int usbh_audio_ctrl_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret = 0;

    struct usbh_audio *audio_class = (struct usbh_audio *)usbh_get_intf_data(hport, intf);

    if (audio_class->isoin) {
    }

    if (audio_class->isoout) {
    }

    usb_osal_thread_schedule_other();
    USB_LOG_INFO("Unregister Audio Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_audio_stop(audio_class);

    usbh_set_intf_data(hport, intf, NULL);
    usbh_audio_class_free(audio_class);
    return ret;
}

static int usbh_audio_data_connect(struct usbh_hubport *hport, uint8_t intf)
{
    uint8_t protocol = hport->config.intf[intf].altsetting[0].intf_desc.bInterfaceProtocol;

    if (protocol != AUDIO_PROTOCOL_UNDEFINED && protocol != AUDIO_PROTOCOLv20) {
        return -USB_ERR_NOTSUPP;
    }
    return 0;
}

static int usbh_audio_data_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    usbh_set_intf_data(hport, intf, NULL);
    return 0;
}

__WEAK void usbh_audio_run(struct usbh_audio *audio_class)
{
    (void)audio_class;
}

__WEAK void usbh_audio_stop(struct usbh_audio *audio_class)
{
    (void)audio_class;
}

const struct usbh_class_driver audio_ctrl_class_driver = {
    .driver_name = "audio_ctrl",
    .connect = usbh_audio_ctrl_connect,
    .disconnect = usbh_audio_ctrl_disconnect
};

const struct usbh_class_driver audio_streaming_class_driver = {
    .driver_name = "audio_streaming",
    .connect = usbh_audio_data_connect,
    .disconnect = usbh_audio_data_disconnect
};

CLASS_INFO_DEFINE const struct usbh_class_info audio_ctrl_intf_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS,
    .bInterfaceClass = USB_DEVICE_CLASS_AUDIO,
    .bInterfaceSubClass = AUDIO_SUBCLASS_AUDIOCONTROL,
    .bInterfaceProtocol = 0x00,
    .id_table = NULL,
    .class_driver = &audio_ctrl_class_driver
};

CLASS_INFO_DEFINE const struct usbh_class_info audio_streaming_intf_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS,
    .bInterfaceClass = USB_DEVICE_CLASS_AUDIO,
    .bInterfaceSubClass = AUDIO_SUBCLASS_AUDIOSTREAMING,
    .bInterfaceProtocol = 0x00,
    .id_table = NULL,
    .class_driver = &audio_streaming_class_driver
};
