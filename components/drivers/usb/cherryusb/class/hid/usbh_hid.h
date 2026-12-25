/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBH_HID_H
#define USBH_HID_H

#include "usb_hid.h"

struct usbh_hid_usage_range {
    uint32_t first;
    uint32_t last;
};

struct usbh_hid_report_item_attribute {
    uint16_t usage_page;
    uint16_t usage_min;
    uint16_t usage_max;
    int32_t logical_min;
    int32_t logical_max;
    uint32_t physical_min;
    uint32_t physical_max;
    uint32_t unit_exponent;
    uint32_t unit;
    uint32_t report_count;
    uint8_t report_size;
    uint8_t report_id;
};

struct usbh_hid_report_item {
    uint8_t report_type; /* input, output, feature */
    uint16_t report_flags;
    uint32_t report_bit_offset;
    uint32_t application_usage;
    uint32_t usage_index;
    uint32_t usage_count;

    struct usbh_hid_report_item_attribute attribute;
};

struct usbh_hid_report_info {
    struct usbh_hid_report_item *report_items;
    uint32_t report_item_count;
    bool using_report_id;
    struct usbh_hid_usage_range *usages;
};

enum usbh_hid_mouse_fields {
    USBH_HID_MOUSE_BUTTONS = 1U << 0,
    USBH_HID_MOUSE_X = 1U << 1,
    USBH_HID_MOUSE_Y = 1U << 2,
    USBH_HID_MOUSE_WHEEL = 1U << 3,
    USBH_HID_MOUSE_PAN = 1U << 4
};

struct usbh_hid_mouse_data {
    uint32_t buttons; /* Bit 0 is Button Usage 1. */
    int32_t x;
    int32_t y;
    int32_t wheel;
    int32_t pan;
    uint8_t fields;   /* USBH_HID_MOUSE_* fields present in this report. */
    uint8_t relative; /* USBH_HID_MOUSE_* axes reported as relative values. */
};

struct usbh_hid_keyboard_data {
    uint8_t modifiers; /* HID_MODIFIER_* */
    uint8_t keys[32];  /* Non-modifier Usage n is bit (n % 8) in keys[n / 8]. */
    bool rollover;     /* A keyboard error usage was reported (0x01 to 0x03). */
};

struct usbh_hid {
    struct usbh_hubport *hport;
    struct usbh_endpoint *intin;  /* INTR IN endpoint */
    struct usbh_endpoint *intout; /* INTR OUT endpoint */
    struct usbh_urb intin_urb;
    struct usbh_urb intout_urb;

    uint16_t report_size;

    uint8_t protocol;
    uint8_t intf; /* interface number */
    uint8_t minor;

    void *user_data;
};

#ifdef __cplusplus
extern "C" {
#endif

int usbh_hid_get_report_descriptor(struct usbh_hid *hid_class, uint8_t *buffer, uint32_t buflen);
int usbh_hid_set_idle(struct usbh_hid *hid_class, uint8_t report_id, uint8_t duration);
int usbh_hid_get_idle(struct usbh_hid *hid_class, uint8_t *buffer);
int usbh_hid_set_protocol(struct usbh_hid *hid_class, uint8_t protocol);
int usbh_hid_get_protocol(struct usbh_hid *hid_class, uint8_t *protocol);
int usbh_hid_set_report(struct usbh_hid *hid_class, uint8_t report_type, uint8_t report_id, uint8_t *buffer, uint32_t buflen);
int usbh_hid_get_report(struct usbh_hid *hid_class, uint8_t report_type, uint8_t report_id, uint8_t *buffer, uint32_t buflen);

int usbh_hid_parse_report_descriptor(const uint8_t *report_data, uint32_t report_size, struct usbh_hid_report_info **report);
void usbh_hid_free_report(struct usbh_hid_report_info *report_info);

int usbh_hid_get_input_report_id(const struct usbh_hid_report_info *report_info,
                                 const uint8_t *report_buf, uint16_t report_len);
int usbh_hid_get_output_report_id(const struct usbh_hid_report_info *report_info,
                                  const uint8_t *report_buf, uint16_t report_len);
int usbh_hid_get_mouse_data(const struct usbh_hid_report_info *report_info,
                            const uint8_t *report_buf, uint16_t report_len,
                            struct usbh_hid_mouse_data *mouse);
int usbh_hid_get_keyboard_data(const struct usbh_hid_report_info *report_info,
                               const uint8_t *report_buf, uint16_t report_len,
                               struct usbh_hid_keyboard_data *keyboard);

void usbh_hid_run(struct usbh_hid *hid_class);
void usbh_hid_stop(struct usbh_hid *hid_class);

int lshid(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* USBH_HID_H */
