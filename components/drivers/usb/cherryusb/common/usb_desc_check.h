/*
 * Copyright (c) 2026, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB configuration descriptor checker (header-only).
 *
 * Walks a Configuration descriptor once and verifies:
 *
 *   Configuration header
 *     - bLength == 9, bDescriptorType == CONFIGURATION
 *     - wTotalLength equals the length passed in by the caller
 *
 *   Descriptor chain
 *     - every bLength > 2 and stays inside wTotalLength
 *     - CS_INTERFACE and CS_ENDPOINT descriptors carry more than 3 bytes
 *     - the chain ends exactly at wTotalLength
 *
 *   Interface
 *     - bLength == 9
 *     - bInterfaceNumber is below USB_DESC_CHECK_MAX_IFACE
 *     - bAlternateSetting starts at 0 and increments by 1 per interface
 *     - bNumEndpoints matches the number of endpoints actually present
 *     - the number of distinct interfaces equals bNumInterfaces
 *
 *   Endpoint
 *     - bLength >= 7
 *     - appears only after an interface descriptor
 *     - endpoint number is not 0, address reserved bits are clear
 *     - transfer type is not Control
 *     - endpoint address is unique within one alternate setting and across all
 *       interfaces; different alternate settings of the same interface may reuse it
 *     - wMaxPacketSize matches the transfer type and the given speed:
 *         Low    Interrupt 1..8, Bulk and Isochronous not allowed
 *         Full   Bulk 8/16/32/64, Interrupt 1..64, Iso 1..1023
 *         High   Bulk 512, Interrupt/Iso 1..1024 with high-bandwidth limits
 *         Super  Bulk 1024, Interrupt/Iso 1..1024 (Super and SuperPlus share the rules)
 *         Iso endpoints in alternate setting 0 may declare zero bandwidth.
 *     - every SuperSpeed endpoint is followed by an endpoint companion descriptor
 *     - bInterval matches the transfer type and the given speed
 *
 *   Control and data interfaces
 *     - ACM, ECM, NCM and RNDIS Unions reference the next CDC Data interface
 *     - UAC1 and UVC headers list consecutive streaming interfaces
 *     - data interface class and subclass match on every alternate setting
 */
#ifndef USB_DESC_CHECK_H
#define USB_DESC_CHECK_H

#include <stdint.h>
#include <stddef.h>

#include "usb_util.h"
#include "usb_def.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef USB_DESC_CHECK_MAX_IFACE
#define USB_DESC_CHECK_MAX_IFACE      16u
#endif
#if (USB_DESC_CHECK_MAX_IFACE < 1u) || (USB_DESC_CHECK_MAX_IFACE > 255u)
#error "USB_DESC_CHECK_MAX_IFACE must be 1..255"
#endif

#define CFG_OFF_BLENGTH     0u
#define CFG_OFF_TYPE        1u
#define CFG_OFF_TOTAL_LEN   2u
#define CFG_OFF_NUM_IFACE   4u

#define IF_OFF_NUM          2u
#define IF_OFF_ALT          3u
#define IF_OFF_NUM_EP       4u
#define IF_OFF_CLASS        5u
#define IF_OFF_SUBCLASS     6u
#define IF_OFF_PROTOCOL     7u

#define EP_OFF_ADDR         2u
#define EP_OFF_ATTR         3u
#define EP_OFF_MPS          4u
#define EP_OFF_INTERVAL     6u

#ifndef USB_SIZEOF_ENDPOINT_COMPANION_DESC
#define USB_SIZEOF_ENDPOINT_COMPANION_DESC  6u
#endif

#define USB_DESC_CHECK_EP_MIN_LEN   7u
#define USB_DESC_CHECK_IF_LEN       9u
#define USB_DESC_CHECK_CDC_UNION    0x06u

typedef enum {
    USB_DESC_CHECK_OK              =   0,
    USB_DESC_CHECK_ERR_PARAM       =  -1,
    USB_DESC_CHECK_ERR_SPEED       =  -2,
    USB_DESC_CHECK_ERR_BUF_SHORT   =  -3,
    USB_DESC_CHECK_ERR_CFG_HEADER  =  -4,
    USB_DESC_CHECK_ERR_TOTAL_LEN   =  -5,
    USB_DESC_CHECK_ERR_DESC_LEN    =  -6,
    USB_DESC_CHECK_ERR_IFACE_NUM   =  -7,
    USB_DESC_CHECK_ERR_EP_ADDR     =  -8,
    USB_DESC_CHECK_ERR_EP_ATTR     =  -9,
    USB_DESC_CHECK_ERR_EP_MPS      = -10,
    USB_DESC_CHECK_ERR_EP_INTERVAL = -11,
    USB_DESC_CHECK_ERR_CDC         = -13,
    USB_DESC_CHECK_ERR_AUDIO       = -14,
    USB_DESC_CHECK_ERR_VIDEO       = -15,
    USB_DESC_CHECK_ERR_DESC_ORDER  = -16,
    USB_DESC_CHECK_ERR_RNDIS       = -17,
    USB_DESC_CHECK_ERR_EP_COUNT    = -18,
    USB_DESC_CHECK_ERR_EP_DUP      = -19,
    USB_DESC_CHECK_ERR_ALT_SETTING = -20,
    USB_DESC_CHECK_ERR_EP_COMPANION = -21,
} usb_desc_check_err_t;

static inline int32_t usb_desc_check_fail(int32_t err, uint32_t offset, uint32_t *err_offset)
{
    if (err_offset != NULL) {
        *err_offset = offset;
    }
    return err;
}

static inline uint16_t usb_desc_check_rd_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8));
}

static inline uint8_t usb_desc_check_is_ss(uint8_t speed)
{
    return (uint8_t)(((speed == (uint8_t)USB_SPEED_SUPER) ||
                      (speed == (uint8_t)USB_SPEED_SUPER_PLUS)) ? 1u : 0u);
}

static inline int32_t usb_desc_check_group_err(const uint8_t *intf)
{
    uint8_t cls = intf[IF_OFF_CLASS];
    uint8_t sub = intf[IF_OFF_SUBCLASS];
    uint8_t proto = intf[IF_OFF_PROTOCOL];

    /* Match all three RNDIS control interface variants in usbh_rndis.c. */
    if (((cls == USB_DEVICE_CLASS_WIRELESS) && (sub == 0x01u) && (proto == 0x03u)) ||
        ((cls == USB_DEVICE_CLASS_CDC) && (sub == 0x02u) && (proto == 0xffu)) ||
        ((cls == USB_DEVICE_CLASS_MISC) && (sub == 0x04u) && (proto == 0x01u))) {
        return USB_DESC_CHECK_ERR_RNDIS;
    }
    if ((cls == USB_DEVICE_CLASS_CDC) &&
        ((sub == 0x02u) || (sub == 0x06u) || (sub == 0x0du))) { /* ACM, ECM, NCM */
        return USB_DESC_CHECK_ERR_CDC;
    }
    /* UAC2 and later do not carry baInterfaceNr in the AC header. */
    if ((cls == USB_DEVICE_CLASS_AUDIO) && (sub == 0x01u) && (proto < 0x20u)) {
        return USB_DESC_CHECK_ERR_AUDIO;
    }
    if ((cls == USB_DEVICE_CLASS_VIDEO) && (sub == 0x01u)) {
        return USB_DESC_CHECK_ERR_VIDEO;
    }
    return USB_DESC_CHECK_OK;
}

static inline uint8_t usb_desc_check_is_data(int32_t group, const uint8_t *intf)
{
    uint8_t cls = intf[IF_OFF_CLASS];
    uint8_t sub = intf[IF_OFF_SUBCLASS];

    if (group == USB_DESC_CHECK_ERR_AUDIO) {
        return (cls == USB_DEVICE_CLASS_AUDIO) && (sub == 0x02u);
    }
    if (group == USB_DESC_CHECK_ERR_VIDEO) {
        return (cls == USB_DEVICE_CLASS_VIDEO) && (sub == 0x02u);
    }
    return (cls == USB_DEVICE_CLASS_CDC_DATA) && (sub == 0u);
}

static inline int32_t usb_desc_check_ep_mps(uint8_t speed, uint8_t ep_type, uint16_t mps, uint8_t alt)
{
    uint16_t base;
    uint8_t  hb;

    /* USB 2.0 section 5.6.3 permits zero bandwidth in the default setting. */
    if ((mps == 0u) && (ep_type == USB_ENDPOINT_TYPE_ISOCHRONOUS) &&
        (alt == 0u) && (speed != USB_SPEED_LOW)) {
        return USB_DESC_CHECK_OK;
    }

    if ((mps & 0xE000u) != 0u) {
        return USB_DESC_CHECK_ERR_EP_MPS;
    }

    base = (uint16_t)(mps & (uint16_t)USB_MAXPACKETSIZE_MASK);
    hb   = (uint8_t)((mps & (uint16_t)USB_MAXPACKETSIZE_ADDITIONAL_TRANSCATION_MASK)
                     >> USB_MAXPACKETSIZE_ADDITIONAL_TRANSCATION_SHIFT);

    if (usb_desc_check_is_ss(speed) != 0u) {
        if ((mps & 0x1800u) != 0u) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        }
        if (ep_type == USB_ENDPOINT_TYPE_BULK) {
            if (mps != 1024u) {
                return USB_DESC_CHECK_ERR_EP_MPS;
            }
        } else if ((base == 0u) || (base > 1024u)) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        } else {
        }
    } else if (speed == USB_SPEED_HIGH) {
        if (ep_type == USB_ENDPOINT_TYPE_BULK) {
            if (mps != USB_BULK_EP_MPS_HS) {
                return USB_DESC_CHECK_ERR_EP_MPS;
            }
        } else if ((base == 0u) || (base > 1024u) || (hb == 3u) ||
                   ((hb == 1u) && (base < 513u)) ||
                   ((hb == 2u) && (base < 683u))) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        } else {
        }
    } else if (speed == USB_SPEED_LOW) {
        if ((hb != 0u) ||
            (ep_type == USB_ENDPOINT_TYPE_BULK) ||
            (ep_type == USB_ENDPOINT_TYPE_ISOCHRONOUS)) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        }
        if ((base == 0u) || (base > 8u)) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        }
    } else {
        if (hb != 0u) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        }
        if (ep_type == USB_ENDPOINT_TYPE_BULK) {
            if ((base != 8u) && (base != 16u) && (base != 32u) && (base != 64u)) {
                return USB_DESC_CHECK_ERR_EP_MPS;
            }
        } else if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
            if ((base == 0u) || (base > 64u)) {
                return USB_DESC_CHECK_ERR_EP_MPS;
            }
        } else if ((base == 0u) || (base > 1023u)) {
            return USB_DESC_CHECK_ERR_EP_MPS;
        } else {
        }
    }

    return USB_DESC_CHECK_OK;
}

static inline int32_t usb_desc_check_ep_interval(uint8_t speed, uint8_t ep_type, uint8_t interval)
{
    if (ep_type == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        if ((interval == 0u) || (interval > 16u)) {
            return USB_DESC_CHECK_ERR_EP_INTERVAL;
        }
    } else if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
        if (interval == 0u) {
            return USB_DESC_CHECK_ERR_EP_INTERVAL;
        }
        if (((speed == USB_SPEED_HIGH) || (usb_desc_check_is_ss(speed) != 0u)) &&
            (interval > 16u)) {
            return USB_DESC_CHECK_ERR_EP_INTERVAL;
        }
    } else {
    }

    return USB_DESC_CHECK_OK;
}

static inline int32_t usb_desc_check_config_desc(uint8_t speed, const uint8_t *buffer,
                                                 uint32_t len, uint32_t *err_offset)
{
    uint8_t  alt_next[USB_DESC_CHECK_MAX_IFACE];
    uint8_t  ep_mask[32];
    uint8_t  ep_owner[32];

    uint32_t total;
    uint32_t off;
    uint8_t  num_iface;
    uint8_t  if_num     = 0u;
    uint8_t  if_cnt     = 0u;
    int32_t  group      = USB_DESC_CHECK_OK;
    uint8_t  ctrl_num   = 0u;
    uint8_t  data_count = 0u;
    uint8_t  data_seen  = 0u;
    uint8_t  in_iface   = 0u;
    uint8_t  need_comp  = 0u;
    uint32_t cur_if_off = 0u;
    uint8_t  cur_ep_decl = 0u;
    uint8_t  cur_ep_cnt  = 0u;
    uint8_t  i;
    uint8_t  j;
    int32_t  rc;

    if (err_offset != NULL) {
        *err_offset = 0u;
    }

    if (buffer == NULL) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_PARAM, 0u, err_offset);
    }
    if (len < (uint32_t)USB_SIZEOF_CONFIG_DESC) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_BUF_SHORT, 0u, err_offset);
    }
    if ((speed != (uint8_t)USB_SPEED_LOW) && (speed != (uint8_t)USB_SPEED_FULL) &&
        (speed != (uint8_t)USB_SPEED_HIGH) && (speed != (uint8_t)USB_SPEED_SUPER) &&
        (speed != (uint8_t)USB_SPEED_SUPER_PLUS)) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_SPEED, 0u, err_offset);
    }

    if ((buffer[CFG_OFF_BLENGTH] != (uint8_t)USB_SIZEOF_CONFIG_DESC) ||
        (buffer[CFG_OFF_TYPE] != (uint8_t)USB_DESCRIPTOR_TYPE_CONFIGURATION)) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_CFG_HEADER, 0u, err_offset);
    }

    total = (uint32_t)usb_desc_check_rd_u16(&buffer[CFG_OFF_TOTAL_LEN]);
    if (total != len) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_TOTAL_LEN, 0u, err_offset);
    }

    num_iface = buffer[CFG_OFF_NUM_IFACE];
    if ((num_iface == 0u) || (num_iface > USB_DESC_CHECK_MAX_IFACE)) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_IFACE_NUM, 0u, err_offset);
    }

    for (i = 0u; i < USB_DESC_CHECK_MAX_IFACE; i++) {
        alt_next[i]  = 0u;
    }
    for (i = 0u; i < 32u; i++) {
        ep_mask[i]  = 0u;
        ep_owner[i] = 0xFFu;
    }

    off = (uint32_t)USB_SIZEOF_CONFIG_DESC;

    while (off < total) {
        uint8_t bl;
        uint8_t type;

        if ((off + 2u) > total) {
            return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_LEN, off, err_offset);
        }

        bl   = buffer[off];
        type = buffer[off + 1u];

        if ((bl <= 2u) || ((off + (uint32_t)bl) > total)) {
            return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_LEN, off, err_offset);
        }

        if (type == USB_DESCRIPTOR_TYPE_INTERFACE) {
            uint8_t n;
            uint8_t alt;
            uint8_t nep;

            if (need_comp != 0u) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COMPANION, off, err_offset);
            }
            if (bl != USB_DESC_CHECK_IF_LEN) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_LEN, off, err_offset);
            }

            n   = buffer[off + IF_OFF_NUM];
            alt = buffer[off + IF_OFF_ALT];
            nep = buffer[off + IF_OFF_NUM_EP];

            if (in_iface != 0u) {
                if (cur_ep_cnt != cur_ep_decl) {
                    return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COUNT,
                                               cur_if_off, err_offset);
                }
            }

            if (n >= USB_DESC_CHECK_MAX_IFACE) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_IFACE_NUM, off, err_offset);
            }

            if ((alt_next[n] == 0xFFu) || (alt != alt_next[n])) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_ALT_SETTING, off, err_offset);
            }
            if (alt == 0u) {
                if_cnt++;
            }
            if_num = n;
            alt_next[n]++;

            if ((group != USB_DESC_CHECK_OK) && (n != ctrl_num) && (data_count == 0u)) {
                return usb_desc_check_fail(group, cur_if_off, err_offset);
            }
            if ((group != USB_DESC_CHECK_OK) && (n > ctrl_num) && (n <= (ctrl_num + data_count))) {
                if (usb_desc_check_is_data(group, &buffer[off]) == 0u) {
                    return usb_desc_check_fail(group, off, err_offset);
                }
                if (alt == 0u) {
                    data_seen++;
                }
            } else if (alt == 0u) {
                if (data_seen != data_count) {
                    return usb_desc_check_fail(group, off, err_offset);
                }
                data_seen = 0u;
                group = usb_desc_check_group_err(&buffer[off]);
                ctrl_num = n;
                data_count = 0u;
            }

            in_iface    = 1u;
            cur_if_off  = off;
            cur_ep_decl = nep;
            cur_ep_cnt  = 0u;
            for (j = 0u; j < 32u; j++) {
                ep_mask[j] = 0u;
            }
        } else if (type == USB_DESCRIPTOR_TYPE_ENDPOINT) {
            uint8_t  ea;
            uint8_t  at;
            uint8_t  ep_num;
            uint8_t  dir_in;
            uint8_t  oidx;
            uint16_t mps;

            if (in_iface == 0u) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_ORDER, off, err_offset);
            }
            if (need_comp != 0u) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COMPANION, off, err_offset);
            }
            if (bl < USB_DESC_CHECK_EP_MIN_LEN) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_LEN, off, err_offset);
            }

            ea     = buffer[off + EP_OFF_ADDR];
            at     = (uint8_t)USB_GET_ENDPOINT_TYPE(buffer[off + EP_OFF_ATTR]);
            ep_num = (uint8_t)(ea & 0x0Fu);
            dir_in = (uint8_t)(((ea & USB_EP_DIR_MASK) != 0u) ? 1u : 0u);
            mps    = usb_desc_check_rd_u16(&buffer[off + EP_OFF_MPS]);

            if ((ep_num == 0u) || ((ea & 0x70u) != 0u)) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_ADDR, off, err_offset);
            }
            if (at == USB_ENDPOINT_TYPE_CONTROL) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_ATTR, off, err_offset);
            }

            oidx = (uint8_t)(ep_num + ((dir_in != 0u) ? 16u : 0u));
            if (ep_mask[oidx] != 0u) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_DUP, off, err_offset);
            }
            ep_mask[oidx] = 1u;

            if (ep_owner[oidx] == 0xFFu) {
                ep_owner[oidx] = if_num;
            } else if (ep_owner[oidx] != if_num) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_DUP, off, err_offset);
            }

            cur_ep_cnt++;
            if (cur_ep_cnt > cur_ep_decl) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COUNT, cur_if_off, err_offset);
            }

            rc = usb_desc_check_ep_mps(speed, at, mps, buffer[cur_if_off + IF_OFF_ALT]);
            if (rc != USB_DESC_CHECK_OK) {
                return usb_desc_check_fail(rc, off, err_offset);
            }
            rc = usb_desc_check_ep_interval(speed, at, buffer[off + EP_OFF_INTERVAL]);
            if (rc != USB_DESC_CHECK_OK) {
                return usb_desc_check_fail(rc, off, err_offset);
            }

            if (usb_desc_check_is_ss(speed) != 0u) {
                need_comp = 1u;
            }
        } else if (type == USB_DESCRIPTOR_TYPE_SUPERSPEED_ENDPOINT_COMPANION) {
            if ((need_comp == 0u) || (bl != USB_SIZEOF_ENDPOINT_COMPANION_DESC)) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COMPANION, off, err_offset);
            }
            need_comp = 0u;
        } else if ((type == USB_CS_DESCRIPTOR_TYPE_INTERFACE) ||
                   (type == USB_CS_DESCRIPTOR_TYPE_ENDPOINT)) {
            if (bl <= 3u) {
                return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_LEN, off, err_offset);
            }
            if ((type == USB_CS_DESCRIPTOR_TYPE_INTERFACE) && (group != USB_DESC_CHECK_OK) &&
                (if_num == ctrl_num) && (alt_next[if_num] == 1u)) {
                uint8_t subtype = buffer[off + 2u];

                if ((group == USB_DESC_CHECK_ERR_CDC) || (group == USB_DESC_CHECK_ERR_RNDIS)) {
                    if (subtype == USB_DESC_CHECK_CDC_UNION) {
                        if ((data_count != 0u) || (bl != 5u) || (buffer[off + 3u] != ctrl_num) ||
                            (buffer[off + 4u] != (ctrl_num + 1u))) {
                            return usb_desc_check_fail(group, off, err_offset);
                        }
                        data_count = 1u;
                    }
                } else if (subtype == 0x01u) {
                    /* bInCollection precedes baInterfaceNr in AC and VC headers. */
                    uint8_t first = (group == USB_DESC_CHECK_ERR_AUDIO) ? 8u : 12u;

                    if ((data_count != 0u) || (bl <= first) || (buffer[off + first - 1u] != (bl - first))) {
                        return usb_desc_check_fail(group, off, err_offset);
                    }
                    data_count = bl - first;
                    for (j = 0u; j < data_count; j++) {
                        if (buffer[off + first + j] != (ctrl_num + 1u + j)) {
                            return usb_desc_check_fail(group, off, err_offset);
                        }
                    }
                }
                if ((ctrl_num + data_count) >= USB_DESC_CHECK_MAX_IFACE) {
                    return usb_desc_check_fail(group, off, err_offset);
                }
            }
        } else {
        }

        off += (uint32_t)bl;
    }

    if (need_comp != 0u) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COMPANION, total, err_offset);
    }
    if (in_iface != 0u) {
        if (cur_ep_cnt != cur_ep_decl) {
            return usb_desc_check_fail(USB_DESC_CHECK_ERR_EP_COUNT, cur_if_off, err_offset);
        }
    }
    if (off != total) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_DESC_LEN, off, err_offset);
    }
    if (if_cnt != num_iface) {
        return usb_desc_check_fail(USB_DESC_CHECK_ERR_IFACE_NUM, 0u, err_offset);
    }

    if ((group != USB_DESC_CHECK_OK) && ((data_count == 0u) || (data_seen != data_count))) {
        return usb_desc_check_fail(group, cur_if_off, err_offset);
    }

    return USB_DESC_CHECK_OK;
}

#ifdef __cplusplus
}
#endif

#endif /* USB_DESC_CHECK_H */
