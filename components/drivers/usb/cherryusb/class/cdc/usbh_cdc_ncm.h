/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBH_CDC_NCM_H
#define USBH_CDC_NCM_H

#include "usb_cdc.h"

#define USBH_CDC_NCM_LINK_STATE_DOWN         0
#define USBH_CDC_NCM_LINK_STATE_UP           1
#define USBH_CDC_NCM_LINK_STATE_PENDING_UP   2
#define USBH_CDC_NCM_LINK_STATE_PENDING_DOWN 3

struct usbh_cdc_ncm {
    struct usbh_hubport *hport;
    struct usbh_endpoint *bulkin;  /* Bulk IN endpoint */
    struct usbh_endpoint *bulkout; /* Bulk OUT endpoint */
    struct usbh_endpoint *intin;   /* Interrupt IN endpoint */
    struct usbh_urb bulkout_urb;
    struct usbh_urb bulkin_urb;
    struct usbh_urb intin_urb;

    uint8_t ctrl_intf; /* Control interface number */
    uint8_t data_intf; /* Data interface number */
    uint8_t minor;

    struct cdc_ncm_ntb_parameters ntb_param;
    uint16_t bulkin_sequence;
    uint16_t bulkout_sequence;

    uint16_t max_segment_size;

    uint8_t mac[6];
    uint8_t link_state;
    uint32_t link_speed;
    usb_osal_sem_t link_sem;
    usb_osal_sem_t rx_sem;
    usb_osal_thread_t thread;

    void *user_data;
};

#ifdef __cplusplus
extern "C" {
#endif

void usbh_cdc_ncm_run(struct usbh_cdc_ncm *cdc_ncm_class);
void usbh_cdc_ncm_stop(struct usbh_cdc_ncm *cdc_ncm_class);

uint8_t *usbh_cdc_ncm_get_eth_txbuf(void);
int usbh_cdc_ncm_eth_output(uint32_t buflen);
void usbh_cdc_ncm_eth_input(uint8_t *buf, uint32_t buflen);
void usbh_cdc_ncm_link_up(bool up);

#ifdef __cplusplus
}
#endif

#endif /* USBH_CDC_NCM_H */
