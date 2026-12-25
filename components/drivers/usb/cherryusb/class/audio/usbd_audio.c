/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbd_core.h"
#include "usbd_audio.h"

struct usbd_audio_priv {
    struct audio_entity_info *table;
    uint8_t num;
    uint16_t uac_version;
} g_usbd_audio[CONFIG_USBDEV_MAX_BUS];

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

static float volume_align_to_res(int16_t volume_hex, int16_t res_hex)
{
    float val = volume_hex2float(volume_hex);
    float res = volume_hex2float(res_hex);

    if (res == 0.0f) {
        return val;
    }

    return volume_roundf(val / res) * res;
}

static int audio_class_endpoint_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    uint8_t control_selector;
    uint32_t sampling_freq = 0;
    uint8_t ep;

    control_selector = HI_BYTE(setup->wValue);
    ep = LO_BYTE(setup->wIndex);

    switch (control_selector) {
        case AUDIO_EP_CONTROL_SAMPLING_FEQ:
            switch (setup->bRequest) {
                case AUDIO_REQUEST_SET_CUR:
                    if (setup->wLength != 3) {
                        return -1;
                    }

                    memcpy((uint8_t *)&sampling_freq, *data, 3);
                    USB_LOG_DBG("Set ep:0x%02x %d Hz\r\n", ep, (int)sampling_freq);
                    usbd_audio_set_sampling_freq(busid, ep, sampling_freq);
                    break;
                case AUDIO_REQUEST_GET_CUR:
                case AUDIO_REQUEST_GET_MIN:
                case AUDIO_REQUEST_GET_MAX:
                case AUDIO_REQUEST_GET_RES:
                    sampling_freq = usbd_audio_get_sampling_freq(busid, ep);
                    memcpy(*data, &sampling_freq, 3);
                    USB_LOG_DBG("Get ep:0x%02x %d Hz\r\n", ep, (int)sampling_freq);
                    *len = 3;
                    break;
            }

            break;
        default:
            return -1;
    }
    return 0;
}

static int audio_class_interface_request_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    USB_LOG_DBG("Audio Class request: "
                "bRequest 0x%02x\r\n",
                setup->bRequest);

    uint8_t entity_id;
    uint8_t ep = 0;
    uint8_t subtype = 0x01;
    uint8_t control_selector;
    uint8_t ch;
    uint8_t mute;
    int16_t volume_hex_curr;
    int16_t volume_hex_min;
    int16_t volume_hex_max;
    int16_t volume_hex_res;
    float volume_db_curr = 0.0f;
    float volume_db_min = 0.0f;
    float volume_db_max = 0.0f;
    float volume_db_res = 0.0f;
    uint32_t sampling_freq = 0;

    const char *mute_string[2] = { "off", "on" };

    entity_id = HI_BYTE(setup->wIndex);
    control_selector = HI_BYTE(setup->wValue);
    ch = LO_BYTE(setup->wValue);

    ARG_UNUSED(mute_string);

    for (uint8_t i = 0; i < g_usbd_audio[busid].num; i++) {
        if (g_usbd_audio[busid].table[i].bEntityId == entity_id) {
            subtype = g_usbd_audio[busid].table[i].bDescriptorSubtype;
            ep = g_usbd_audio[busid].table[i].ep;
            break;
        }
    }

    if (subtype == 0x01) {
        USB_LOG_ERR("Do not find subtype for 0x%02x\r\n", entity_id);
        return -1;
    }

    USB_LOG_DBG("Audio entity_id:%02x, subtype:%02x, cs:%02x\r\n", entity_id, subtype, control_selector);

    usbd_audio_get_volume_range(busid, ep, ch, &volume_db_min, &volume_db_max, &volume_db_res);
    volume_hex_res = volume_float2hex(volume_db_res);
    volume_hex_min = volume_float2hex(volume_db_min);
    volume_hex_max = volume_float2hex(volume_db_max);

    switch (subtype) {
        case AUDIO_CONTROL_FEATURE_UNIT:
            switch (control_selector) {
                case AUDIO_FU_CONTROL_MUTE:
                    if (g_usbd_audio[busid].uac_version < 0x0200) {
                        switch (setup->bRequest) {
                            case AUDIO_REQUEST_SET_CUR:
                                if (setup->wLength != 1) {
                                    return -1;
                                }

                                mute = (*data)[0];
                                usbd_audio_set_mute(busid, ep, ch, mute);
                                break;
                            case AUDIO_REQUEST_GET_CUR:
                                (*data)[0] = usbd_audio_get_mute(busid, ep, ch);
                                *len = 1;
                                break;
                            default:
                                return -1;
                        }
                    } else {
                        switch (setup->bRequest) {
                            case AUDIO_REQUEST_CUR:
                                if (setup->bmRequestType & USB_REQUEST_DIR_MASK) {
                                    (*data)[0] = usbd_audio_get_mute(busid, ep, ch);
                                    *len = 1;
                                } else {
                                    if (setup->wLength != 1) {
                                        return -1;
                                    }

                                    mute = (*data)[0];
                                    usbd_audio_set_mute(busid, ep, ch, mute);
                                }
                                break;
                            default:
                                return -1;
                        }
                    }
                    break;
                case AUDIO_FU_CONTROL_VOLUME:
                    if (g_usbd_audio[busid].uac_version < 0x0200) {
                        switch (setup->bRequest) {
                            case AUDIO_REQUEST_SET_CUR:
                                if (setup->wLength != 2) {
                                    return -1;
                                }

                                volume_hex_curr = (int16_t)GET_LE16(*data);
                                volume_db_curr = volume_align_to_res(volume_hex_curr, volume_hex_res);
                                volume_db_curr = MIN(MAX(volume_db_curr, volume_db_min), volume_db_max);
                                USB_LOG_DBG("Set ep:0x%02x ch:%d vol_hex:0x%04x, vol_db:%.2f dB\r\n", ep, ch, volume_hex_curr, volume_db_curr);
                                usbd_audio_set_volume(busid, ep, ch, volume_db_curr);
                                break;
                            case AUDIO_REQUEST_GET_CUR:
                                volume_db_curr = usbd_audio_get_volume(busid, ep, ch);
                                volume_hex_curr = volume_float2hex(volume_db_curr);
                                USB_LOG_DBG("Get ep:0x%02x ch:%d vol_hex:0x%04x, vol_db:%.2f dB\r\n", ep, ch, volume_hex_curr, volume_db_curr);
                                memcpy(*data, &volume_hex_curr, 2);
                                *len = 2;
                                break;
                            case AUDIO_REQUEST_GET_MIN:
                                memcpy(*data, &volume_hex_min, 2);
                                *len = 2;
                                break;
                            case AUDIO_REQUEST_GET_MAX:
                                memcpy(*data, &volume_hex_max, 2);
                                *len = 2;
                                break;
                            case AUDIO_REQUEST_GET_RES:
                                memcpy(*data, &volume_hex_res, 2);
                                *len = 2;
                                break;
                            default:
                                return -1;
                        }
                    } else {
                        switch (setup->bRequest) {
                            case AUDIO_REQUEST_CUR:
                                if (setup->bmRequestType & USB_REQUEST_DIR_MASK) {
                                    volume_db_curr = usbd_audio_get_volume(busid, ep, ch);
                                    volume_hex_curr = volume_float2hex(volume_db_curr);
                                    USB_LOG_DBG("Get ep:0x%02x ch:%d vol_hex:0x%04x, vol_db:%d dB\r\n", ep, ch, volume_hex_curr, volume_db_curr);
                                    memcpy(*data, &volume_hex_curr, 2);
                                    *len = 2;
                                } else {
                                    if (setup->wLength != 2) {
                                        return -1;
                                    }

                                    volume_hex_curr = (int16_t)GET_LE16(*data);
                                    volume_db_curr = volume_align_to_res(volume_hex_curr, volume_hex_res);
                                    volume_db_curr = MIN(MAX(volume_db_curr, volume_db_min), volume_db_max);
                                    USB_LOG_DBG("Set ep:0x%02x ch:%d vol_hex:0x%04x, vol_db:%d dB\r\n", ep, ch, volume_hex_curr, volume_db_curr);
                                    usbd_audio_set_volume(busid, ep, ch, volume_db_curr);
                                }
                                break;
                            case AUDIO_REQUEST_RANGE:
                                if (setup->bmRequestType & USB_REQUEST_DIR_MASK) {
                                    *((uint16_t *)(*data + 0)) = 1;

                                    *((uint16_t *)(*data + 2)) = volume_hex_min;
                                    *((uint16_t *)(*data + 4)) = volume_hex_max;
                                    *((uint16_t *)(*data + 6)) = volume_hex_res;
                                    *len = 8;
                                } else {
                                }
                                break;
                            default:
                                return -1;
                        }
                    }
                    break;

                default:
                    return -1;
            }
            break;
        case AUDIO_CONTROL_CLOCK_SOURCE:
            switch (control_selector) {
                case AUDIO_CS_CONTROL_SAM_FREQ:
                    switch (setup->bRequest) {
                        case AUDIO_REQUEST_CUR:
                            if (setup->bmRequestType & USB_REQUEST_DIR_MASK) {
                                sampling_freq = usbd_audio_get_sampling_freq(busid, ep);
                                memcpy(*data, &sampling_freq, 4);
                                USB_LOG_DBG("Get ep:0x%02x %d Hz\r\n", ep, (int)sampling_freq);
                                *len = 4;
                            } else {
                                if (setup->wLength != 4) {
                                    return -1;
                                }

                                memcpy(&sampling_freq, *data, 4);
                                USB_LOG_DBG("Set ep:0x%02x %d Hz\r\n", ep, (int)sampling_freq);
                                usbd_audio_set_sampling_freq(busid, ep, sampling_freq);
                            }
                            break;
                        case AUDIO_REQUEST_RANGE:
                            if (setup->bmRequestType & USB_REQUEST_DIR_MASK) {
                                uint8_t *sampling_freq_table = NULL;
                                uint16_t num;

                                usbd_audio_get_sampling_freq_table(busid, ep, &sampling_freq_table);
                                if (!sampling_freq_table) {
                                    return -1;
                                }
                                num = GET_LE16(sampling_freq_table);
                                *len = MIN(12U * num + 2U, setup->wLength);
                                if (*len > CONFIG_USBDEV_REQUEST_BUFFER_LEN) {
                                    return -1;
                                }
                                memcpy(*data, sampling_freq_table, *len);
                            } else {
                            }
                            break;
                        default:
                            return -1;
                    }
                    break;
                case AUDIO_CS_CONTROL_CLOCK_VALID:
                    if (setup->bmRequestType & USB_REQUEST_DIR_MASK) {
                        (*data)[0] = 1;
                        *len = 1;
                    } else {
                        return -1;
                    }
                    break;

                default:
                    return -1;
            }
            break;

        default:
            break;
    }
    return 0;
}

static void audio_notify_handler(uint8_t busid, uint8_t event, void *arg)
{
    switch (event) {
        case USBD_EVENT_RESET:

            break;

        case USBD_EVENT_SET_INTERFACE: {
            struct usb_interface_descriptor *intf = (struct usb_interface_descriptor *)arg;
            if (intf->bAlternateSetting) {
                usbd_audio_open(busid, intf->bInterfaceNumber);
            } else {
                usbd_audio_close(busid, intf->bInterfaceNumber);
            }
        }

        break;

        default:
            break;
    }
}

struct usbd_interface *usbd_audio_init_intf(uint8_t busid,
                                            struct usbd_interface *intf,
                                            uint16_t uac_version,
                                            struct audio_entity_info *table,
                                            uint8_t num)
{
    if (uac_version < 0x0200) {
        intf->class_interface_handler = audio_class_interface_request_handler;
        intf->class_endpoint_handler = audio_class_endpoint_request_handler;
        intf->vendor_handler = NULL;
        intf->notify_handler = audio_notify_handler;
    } else {
        intf->class_interface_handler = audio_class_interface_request_handler;
        intf->class_endpoint_handler = NULL;
        intf->vendor_handler = NULL;
        intf->notify_handler = audio_notify_handler;
    }

    g_usbd_audio[busid].uac_version = uac_version;
    g_usbd_audio[busid].table = table;
    g_usbd_audio[busid].num = num;

    return intf;
}

__WEAK void usbd_audio_set_volume(uint8_t busid, uint8_t ep, uint8_t ch, float volume_db)
{
    (void)busid;
    (void)ep;
    (void)ch;
    (void)volume_db;
}

__WEAK float usbd_audio_get_volume(uint8_t busid, uint8_t ep, uint8_t ch)
{
    (void)busid;
    (void)ep;
    (void)ch;

    return 0.0f;
}

__WEAK void usbd_audio_get_volume_range(uint8_t busid, uint8_t ep, uint8_t ch, float *min, float *max, float *res)
{
    (void)busid;
    (void)ep;
    (void)ch;

    *min = -100.0f;
    *max = 0.0f;
    *res = 1.0f;
}

__WEAK void usbd_audio_set_mute(uint8_t busid, uint8_t ep, uint8_t ch, bool mute)
{
    (void)busid;
    (void)ep;
    (void)ch;
    (void)mute;
}

__WEAK bool usbd_audio_get_mute(uint8_t busid, uint8_t ep, uint8_t ch)
{
    (void)busid;
    (void)ep;
    (void)ch;

    return 0;
}

__WEAK void usbd_audio_set_sampling_freq(uint8_t busid, uint8_t ep, uint32_t sampling_freq)
{
    (void)busid;
    (void)ep;
    (void)sampling_freq;
}

__WEAK uint32_t usbd_audio_get_sampling_freq(uint8_t busid, uint8_t ep)
{
    (void)busid;
    (void)ep;

    return 0;
}

__WEAK void usbd_audio_get_sampling_freq_table(uint8_t busid, uint8_t ep, uint8_t **sampling_freq_table)
{
    (void)busid;
    (void)ep;
    (void)sampling_freq_table;
}

__WEAK void usbd_audio_open(uint8_t busid, uint8_t intf)
{
    (void)busid;
    (void)intf;
}

__WEAK void usbd_audio_close(uint8_t busid, uint8_t intf)
{
    (void)busid;
    (void)intf;
}