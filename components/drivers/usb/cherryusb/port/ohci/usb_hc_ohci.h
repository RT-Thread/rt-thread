/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef _USB_OHCI_PRIV_H
#define _USB_OHCI_PRIV_H

#include "usbh_core.h"
#include "usbh_hub.h"
#include "usb_ohci_reg.h"

#define OHCI_HCOR ((struct ohci_hcor *)(uintptr_t)(bus->hcd.reg_base + CONFIG_USB_OHCI_HCOR_OFFSET))

#define OHCI_PTR2ADDR(x) ((uint32_t)(uintptr_t)(x) & ~0x0F)
#define OHCI_ADDR2ED(x)  ((struct ohci_ed_hw *)(uintptr_t)((uint32_t)(x) & ~0x0F))
#define OHCI_ADDR2TD(x)  ((struct ohci_td_hw *)(uintptr_t)((uint32_t)(x) & ~0x0F))

#ifndef CONFIG_USB_OHCI_MAX_EDS
#define CONFIG_USB_OHCI_MAX_EDS 10
#endif
#ifndef CONFIG_USB_OHCI_MAX_TDS
#define CONFIG_USB_OHCI_MAX_TDS (CONFIG_USB_OHCI_MAX_EDS * 3)
#endif

#if CONFIG_USB_ALIGN_SIZE <= 32
#define CONFIG_USB_OHCI_ALIGN_SIZE 32
#elif CONFIG_USB_ALIGN_SIZE <= 64
#define CONFIG_USB_OHCI_ALIGN_SIZE 64
#else
#error "CONFIG_USB_ALIGN_SIZE must be 32 or 64"
#endif

struct ohci_ed_hw;
struct ohci_td_hw {
    union {
        struct ohci_gtd hw;
        struct ohci_itd itd;
        uint8_t pad[CONFIG_USB_OHCI_ALIGN_SIZE];
    };
    struct ohci_ed_hw *ed;
    struct ohci_td_hw *next;
    struct ohci_td_hw *done_next;
    bool inuse;
    bool dir_in;
    uint32_t buf_start;
    uint32_t length;
    uint32_t packet_index;
} __attribute__((aligned(CONFIG_USB_OHCI_ALIGN_SIZE)));

struct ohci_ed_hw {
    union {
        struct ohci_ed hw;
        uint8_t pad[CONFIG_USB_OHCI_ALIGN_SIZE];
    };
    struct ohci_td_hw *first_td;
    uint32_t td_count;
    bool inuse;
    bool is_timeout;
    usb_osal_sem_t waitsem;
    struct usbh_urb *urb;
} __attribute__((aligned(CONFIG_USB_OHCI_ALIGN_SIZE)));

struct ohci_dma {
    struct ohci_hcca hcca;
    struct ohci_ed_hw ed_pool[CONFIG_USB_OHCI_MAX_EDS];
    struct ohci_td_hw td_pool[CONFIG_USB_OHCI_MAX_TDS];
    struct ohci_ed_hw period_head[6];
    struct ohci_ed_hw iso_head;
    struct ohci_td_hw tail_td;
};

struct ohci_hcd {
    struct ohci_dma *dma;
    uint8_t n_ports;
};

int ohci_init(struct usbh_bus *bus);
int ohci_deinit(struct usbh_bus *bus);
uint16_t ohci_get_frame_number(struct usbh_bus *bus);
int ohci_roothub_control(struct usbh_bus *bus, struct usb_setup_packet *setup, uint8_t *buf);
int ohci_submit_urb(struct usbh_urb *urb);
int ohci_kill_urb(struct usbh_urb *urb);

void OHCI_IRQHandler(uint8_t busid);

#endif
