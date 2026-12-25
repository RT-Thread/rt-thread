/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_cdc_ncm.h"

#undef USB_DBG_TAG
#define USB_DBG_TAG "usbh_cdc_ncm"
#include "usb_log.h"

#define DEV_FORMAT "/dev/cdc_ncm"

/* general descriptor field offsets */
#define DESC_bLength            0 /** Length offset */
#define DESC_bDescriptorType    1 /** Descriptor type offset */
#define DESC_bDescriptorSubType 2 /** Descriptor subtype offset */

/* interface descriptor field offsets */
#define INTF_DESC_bInterfaceNumber  2 /** Interface number offset */
#define INTF_DESC_bAlternateSetting 3 /** Alternate setting offset */

#define CONFIG_USBHOST_CDC_NCM_ETH_MAX_SEGSZE 1514U

#if CONFIG_USBHOST_CDC_NCM_ETH_MAX_RX_SIZE > (16 * 1024)
#error "CONFIG_USBHOST_CDC_NCM_ETH_MAX_RX_SIZE must be less than 16K"
#endif

static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_cdc_ncm_rx_buffer[CONFIG_USBHOST_CDC_NCM_ETH_MAX_RX_SIZE];
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_cdc_ncm_tx_buffer[CONFIG_USBHOST_CDC_NCM_ETH_MAX_TX_SIZE];
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_cdc_ncm_intr_buffer[USB_ALIGN_UP(sizeof(struct cdc_eth_notification), CONFIG_USB_ALIGN_SIZE)];

static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_cdc_ncm_buf[USB_ALIGN_UP(32, CONFIG_USB_ALIGN_SIZE)];

static struct usbh_cdc_ncm g_cdc_ncm_class;

static void usbh_cdc_ncm_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV);

static int usbh_cdc_ncm_get_ntb_parameters(struct usbh_cdc_ncm *cdc_ncm_class, struct cdc_ncm_ntb_parameters *param)
{
    struct usb_setup_packet setup;
    int ret;

    if (!cdc_ncm_class || !cdc_ncm_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = CDC_REQUEST_GET_NTB_PARAMETERS;
    setup.wValue = 0;
    setup.wIndex = cdc_ncm_class->ctrl_intf;
    setup.wLength = 28;

    ret = usbh_control_transfer(cdc_ncm_class->hport, &setup, g_cdc_ncm_buf);
    if (ret < sizeof(struct cdc_ncm_ntb_parameters)) {
        return ret;
    }

    memcpy((uint8_t *)param, g_cdc_ncm_buf, sizeof(struct cdc_ncm_ntb_parameters));
    return 0;
}

static void print_ntb_parameters(struct cdc_ncm_ntb_parameters *param)
{
    USB_LOG_RAW("CDC NCM ntb parameters:\r\n");
    USB_LOG_RAW("wLength: 0x%02x             \r\n", param->wLength);
    USB_LOG_RAW("bmNtbFormatsSupported: %s     \r\n", param->bmNtbFormatsSupported ? "NTB16" : "NTB32");

    USB_LOG_RAW("dwNtbInMaxSize: 0x%08x           \r\n", (unsigned int)param->dwNtbInMaxSize);
    USB_LOG_RAW("wNdbInDivisor: 0x%02x \r\n", param->wNdbInDivisor);
    USB_LOG_RAW("wNdbInPayloadRemainder: 0x%02x      \r\n", param->wNdbInPayloadRemainder);
    USB_LOG_RAW("wNdbInAlignment: 0x%02x    \r\n", param->wNdbInAlignment);

    USB_LOG_RAW("dwNtbOutMaxSize: 0x%08x     \r\n", (unsigned int)param->dwNtbOutMaxSize);
    USB_LOG_RAW("wNdbOutDivisor: 0x%02x     \r\n", param->wNdbOutDivisor);
    USB_LOG_RAW("wNdbOutPayloadRemainder: 0x%02x     \r\n", param->wNdbOutPayloadRemainder);
    USB_LOG_RAW("wNdbOutAlignment: 0x%02x     \r\n", param->wNdbOutAlignment);

    USB_LOG_RAW("wNtbOutMaxDatagrams: 0x%02x     \r\n", param->wNtbOutMaxDatagrams);
}

static void usbh_cdc_ncm_rx_complete(void *arg, int nbytes)
{
    struct usbh_cdc_ncm *cdc_ncm_class = (struct usbh_cdc_ncm *)arg;

    (void)nbytes;
    usb_osal_sem_give(cdc_ncm_class->rx_sem);
}

static void usbh_cdc_ncm_intr_complete(void *arg, int nbytes)
{
    struct usbh_cdc_ncm *cdc_ncm_class = (struct usbh_cdc_ncm *)arg;
    struct cdc_eth_notification *notification = (struct cdc_eth_notification *)g_cdc_ncm_intr_buffer;

    if (nbytes < 0) {
        USB_LOG_ERR("int transfer error: %d\r\n", nbytes);
        return;
    }

    if (nbytes >= (int)offsetof(struct cdc_eth_notification, data)) {
        if (notification->bNotificationType == CDC_ECM_NOTIFY_CODE_NETWORK_CONNECTION) {
            if (notification->wValue == CDC_ECM_NET_CONNECTED) {
                if (cdc_ncm_class->link_state == USBH_CDC_NCM_LINK_STATE_DOWN) {
                    cdc_ncm_class->link_state = USBH_CDC_NCM_LINK_STATE_PENDING_UP;
                    usb_osal_sem_give(cdc_ncm_class->link_sem);
                }
            } else if (cdc_ncm_class->link_state == USBH_CDC_NCM_LINK_STATE_UP) {
                cdc_ncm_class->link_state = USBH_CDC_NCM_LINK_STATE_PENDING_DOWN;
                usb_osal_sem_give(cdc_ncm_class->rx_sem);
                usb_osal_sem_give(cdc_ncm_class->link_sem);
            }
        } else if (notification->bNotificationType == CDC_ECM_NOTIFY_CODE_CONNECTION_SPEED_CHANGE &&
                   nbytes >= sizeof(struct cdc_eth_notification)) {
            memcpy(&cdc_ncm_class->link_speed, notification->data, sizeof(cdc_ncm_class->link_speed));
        }
    }

    usbh_int_urb_fill(&cdc_ncm_class->intin_urb, cdc_ncm_class->hport, cdc_ncm_class->intin,
                      g_cdc_ncm_intr_buffer, sizeof(struct cdc_eth_notification), 0, usbh_cdc_ncm_intr_complete, cdc_ncm_class);
    usbh_submit_urb(&cdc_ncm_class->intin_urb);
}

static int usbh_cdc_ncm_connect(struct usbh_hubport *hport, uint8_t intf)
{
    struct usbh_endpoint *ep;
    int ret;
    uint8_t altsetting = 0;
    char mac_buffer[12];
    uint8_t *p;
    uint8_t cur_iface = 0xff;
    uint8_t mac_str_idx = 0xff;
    uint32_t desc_len = 0;

    struct usbh_cdc_ncm *cdc_ncm_class = &g_cdc_ncm_class;

    memset(cdc_ncm_class, 0, sizeof(struct usbh_cdc_ncm));

    cdc_ncm_class->hport = hport;
    cdc_ncm_class->ctrl_intf = intf;
    cdc_ncm_class->data_intf = intf + 1;

    usbh_set_intf_data(hport, intf, cdc_ncm_class);
    usbh_set_intf_data(hport, intf + 1, NULL);

    p = hport->raw_config_desc;
    while (desc_len < hport->config.config_desc.wTotalLength) {
        switch (p[DESC_bDescriptorType]) {
            case USB_DESCRIPTOR_TYPE_INTERFACE:
                cur_iface = p[INTF_DESC_bInterfaceNumber];
                //cur_alt_setting = p[INTF_DESC_bAlternateSetting];
                break;
            case CDC_CS_INTERFACE:
                if ((cur_iface == cdc_ncm_class->ctrl_intf) &&
                    (p[DESC_bDescriptorSubType] == CDC_FUNC_DESC_ETHERNET_NETWORKING) &&
                    (p[DESC_bLength] == sizeof(struct cdc_eth_descriptor))) {
                    struct cdc_eth_descriptor *desc = (struct cdc_eth_descriptor *)p;
                    mac_str_idx = desc->iMACAddress;
                    cdc_ncm_class->max_segment_size = desc->wMaxSegmentSize;
                    goto get_mac;
                }
                break;

            default:
                break;
        }
        /* skip to next descriptor */
        desc_len += p[DESC_bLength];
        p += p[DESC_bLength];
    }

get_mac:
    if (mac_str_idx == 0xff) {
        USB_LOG_ERR("Do not find cdc ncm mac string\r\n");
        ret = -1;
        goto errout;
    }

    memset(mac_buffer, 0, 12);
    ret = usbh_get_string_desc(cdc_ncm_class->hport, mac_str_idx, (uint8_t *)mac_buffer, 12);
    if (ret < 0) {
        goto errout;
    }

    for (int i = 0, j = 0; i < 12; i += 2, j++) {
        char byte_str[3];
        byte_str[0] = mac_buffer[i];
        byte_str[1] = mac_buffer[i + 1];
        byte_str[2] = '\0';

        uint32_t byte = strtoul(byte_str, NULL, 16);
        cdc_ncm_class->mac[j] = (unsigned char)byte;
    }

    USB_LOG_INFO("MAC address %02x:%02x:%02x:%02x:%02x:%02x\r\n",
                 cdc_ncm_class->mac[0],
                 cdc_ncm_class->mac[1],
                 cdc_ncm_class->mac[2],
                 cdc_ncm_class->mac[3],
                 cdc_ncm_class->mac[4],
                 cdc_ncm_class->mac[5]);

    if (cdc_ncm_class->max_segment_size > CONFIG_USBHOST_CDC_NCM_ETH_MAX_SEGSZE) {
        USB_LOG_ERR("Max Segment Size is overflow, default is %u, but now %u\r\n", CONFIG_USBHOST_CDC_NCM_ETH_MAX_SEGSZE, cdc_ncm_class->max_segment_size);
    } else {
        USB_LOG_INFO("Max Segment Size:%u\r\n", cdc_ncm_class->max_segment_size);
    }

    usbh_cdc_ncm_get_ntb_parameters(cdc_ncm_class, &cdc_ncm_class->ntb_param);
    print_ntb_parameters(&cdc_ncm_class->ntb_param);

    /* enable int ep */
    ep = &hport->config.intf[intf].altsetting[0].ep[0];
    USBH_EP_INIT(cdc_ncm_class->intin, ep);

    if (hport->config.intf[intf + 1].altsetting_num > 1) {
        altsetting = hport->config.intf[intf + 1].altsetting_num - 1;

        for (uint8_t i = 0; i < hport->config.intf[intf + 1].altsetting[altsetting].intf_desc.bNumEndpoints; i++) {
            ep = &hport->config.intf[intf + 1].altsetting[altsetting].ep[i];

            if (ep->ep_desc.bEndpointAddress & 0x80) {
                USBH_EP_INIT(cdc_ncm_class->bulkin, ep);
            } else {
                USBH_EP_INIT(cdc_ncm_class->bulkout, ep);
            }
        }

        USB_LOG_INFO("Select altsetting: %d\r\n", altsetting);
        usbh_set_interface(cdc_ncm_class->hport, cdc_ncm_class->data_intf, altsetting);
    } else {
        for (uint8_t i = 0; i < hport->config.intf[intf + 1].altsetting[0].intf_desc.bNumEndpoints; i++) {
            ep = &hport->config.intf[intf + 1].altsetting[0].ep[i];

            if (ep->ep_desc.bEndpointAddress & 0x80) {
                USBH_EP_INIT(cdc_ncm_class->bulkin, ep);
            } else {
                USBH_EP_INIT(cdc_ncm_class->bulkout, ep);
            }
        }
    }

    strncpy(hport->config.intf[intf].devname, DEV_FORMAT, CONFIG_USBHOST_DEV_NAMELEN);

    USB_LOG_INFO("Register CDC NCM Class:%s\r\n", hport->config.intf[intf].devname);

    cdc_ncm_class->link_sem = usb_osal_sem_create(0);
    if (cdc_ncm_class->link_sem == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    cdc_ncm_class->rx_sem = usb_osal_sem_create(0);
    if (cdc_ncm_class->rx_sem == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    cdc_ncm_class->thread = usb_osal_thread_create("usbh_cdc_ncm", CONFIG_USBHOST_NET_STACKSIZE,
                                                   CONFIG_USBHOST_NET_PRIO, usbh_cdc_ncm_thread, NULL);
    if (cdc_ncm_class->thread == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    usbh_cdc_ncm_run(cdc_ncm_class);
    usbh_int_urb_fill(&cdc_ncm_class->intin_urb, cdc_ncm_class->hport, cdc_ncm_class->intin,
                      g_cdc_ncm_intr_buffer, sizeof(struct cdc_eth_notification), 0, usbh_cdc_ncm_intr_complete, cdc_ncm_class);
    usbh_submit_urb(&cdc_ncm_class->intin_urb);
    return 0;
errout:
    if (cdc_ncm_class->rx_sem) {
        usb_osal_sem_delete(cdc_ncm_class->rx_sem);
    }
    if (cdc_ncm_class->link_sem) {
        usb_osal_sem_delete(cdc_ncm_class->link_sem);
    }
    usbh_set_intf_data(hport, intf, NULL);
    memset(cdc_ncm_class, 0, sizeof(struct usbh_cdc_ncm));
    return ret;
}

static int usbh_cdc_ncm_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret = 0;

    struct usbh_cdc_ncm *cdc_ncm_class = (struct usbh_cdc_ncm *)usbh_get_intf_data(hport, intf);

    cdc_ncm_class->link_state = USBH_CDC_NCM_LINK_STATE_DOWN;

    usbh_kill_urb(&cdc_ncm_class->intin_urb);
    usbh_kill_urb(&cdc_ncm_class->bulkin_urb);
    usbh_kill_urb(&cdc_ncm_class->bulkout_urb);

    usb_osal_thread_schedule_other();

    usb_osal_thread_delete(cdc_ncm_class->thread);
    usb_osal_sem_delete(cdc_ncm_class->rx_sem);
    usb_osal_sem_delete(cdc_ncm_class->link_sem);
    USB_LOG_INFO("Unregister CDC NCM Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_cdc_ncm_stop(cdc_ncm_class);

    usbh_set_intf_data(hport, intf, NULL);
    memset(cdc_ncm_class, 0, sizeof(struct usbh_cdc_ncm));
    return ret;
}

static void usbh_cdc_ncm_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    struct usbh_cdc_ncm *cdc_ncm_class = &g_cdc_ncm_class;
    uint32_t actual_length;
    int ret;

    (void)CONFIG_USB_OSAL_THREAD_GET_ARGV;

    USB_LOG_INFO("Link Down\r\n");
    while (1) {
        usb_osal_sem_take(cdc_ncm_class->link_sem, USB_OSAL_WAITING_FOREVER);
        if (cdc_ncm_class->link_state == USBH_CDC_NCM_LINK_STATE_PENDING_UP) {
            cdc_ncm_class->link_state = USBH_CDC_NCM_LINK_STATE_UP;

            usb_osal_sem_reset(cdc_ncm_class->rx_sem);
            usbh_cdc_ncm_link_up(true);
            USB_LOG_INFO("Link Up\r\n");

            while (cdc_ncm_class->link_state == USBH_CDC_NCM_LINK_STATE_UP) {
                usbh_bulk_urb_fill(&cdc_ncm_class->bulkin_urb, cdc_ncm_class->hport, cdc_ncm_class->bulkin,
                                   g_cdc_ncm_rx_buffer, CONFIG_USBHOST_CDC_NCM_ETH_MAX_RX_SIZE, 0, usbh_cdc_ncm_rx_complete, cdc_ncm_class);
                ret = usbh_submit_urb(&cdc_ncm_class->bulkin_urb);
                if (ret < 0) {
                    break;
                }

                usb_osal_sem_take(cdc_ncm_class->rx_sem, USB_OSAL_WAITING_FOREVER);
                if (cdc_ncm_class->link_state != USBH_CDC_NCM_LINK_STATE_UP) {
                    break;
                }

                if (cdc_ncm_class->bulkin_urb.errorcode < 0) {
                    break;
                }

                actual_length = cdc_ncm_class->bulkin_urb.actual_length;
                if (actual_length == 0) {
                    continue;
                }

                if (actual_length < CONFIG_USBHOST_CDC_NCM_ETH_MAX_RX_SIZE) {
                    USB_LOG_DBG("rxlen:%d\r\n", actual_length);

                    if (actual_length < sizeof(struct cdc_ncm_nth16)) {
                        continue;
                    }
                    struct cdc_ncm_nth16 *nth16 = (struct cdc_ncm_nth16 *)&g_cdc_ncm_rx_buffer[0];
                    if ((nth16->dwSignature != CDC_NCM_NTH16_SIGNATURE) ||
                        (nth16->wHeaderLength != 12) ||
                        (nth16->wBlockLength != actual_length)) {
                        USB_LOG_ERR("invalid rx nth16\r\n");
                        continue;
                    }

                    if (nth16->wNdpIndex < sizeof(struct cdc_ncm_nth16) ||
                        (nth16->wNdpIndex & 3) ||
                        nth16->wNdpIndex > actual_length - sizeof(struct cdc_ncm_ndp16)) {
                        USB_LOG_ERR("invalid rx ndp16 index\r\n");
                        continue;
                    }
                    struct cdc_ncm_ndp16 *ndp16 = (struct cdc_ncm_ndp16 *)&g_cdc_ncm_rx_buffer[nth16->wNdpIndex];
                    if ((ndp16->dwSignature != CDC_NCM_NDP16_SIGNATURE_NCM0) && (ndp16->dwSignature != CDC_NCM_NDP16_SIGNATURE_NCM1)) {
                        USB_LOG_ERR("invalid rx ndp16\r\n");
                        continue;
                    }

                    if (ndp16->wLength < sizeof(struct cdc_ncm_ndp16) + sizeof(struct cdc_ncm_ndp16_datagram) ||
                        (ndp16->wLength & 3) ||
                        ndp16->wLength > actual_length - nth16->wNdpIndex) {
                        USB_LOG_ERR("invalid rx ndp16 length\r\n");
                        continue;
                    }
                    uint16_t datagram_num = (ndp16->wLength - 8) / 4;

                    USB_LOG_DBG("datagram num:%02x\r\n", datagram_num);
                    for (uint16_t i = 0; i < datagram_num; i++) {
                        struct cdc_ncm_ndp16_datagram *ndp16_datagram = (struct cdc_ncm_ndp16_datagram *)&g_cdc_ncm_rx_buffer[nth16->wNdpIndex + 8 + 4 * i];
                        if (!ndp16_datagram->wDatagramIndex && !ndp16_datagram->wDatagramLength) {
                            break;
                        }
                        if (ndp16_datagram->wDatagramIndex < sizeof(struct cdc_ncm_nth16) ||
                            ndp16_datagram->wDatagramIndex > actual_length ||
                            !ndp16_datagram->wDatagramLength ||
                            ndp16_datagram->wDatagramLength > actual_length - ndp16_datagram->wDatagramIndex) {
                            USB_LOG_ERR("invalid rx datagram range\r\n");
                            break;
                        }
                        USB_LOG_DBG("ndp16_datagram index:%02x, length:%02x\r\n", ndp16_datagram->wDatagramIndex, ndp16_datagram->wDatagramLength);

                        uint8_t *buf = (uint8_t *)&g_cdc_ncm_rx_buffer[ndp16_datagram->wDatagramIndex];
                        usbh_cdc_ncm_eth_input(buf, ndp16_datagram->wDatagramLength);
                    }
                } else {
                    USB_LOG_ERR("rx packet overflow\r\n");
                }
            }
        } else if (cdc_ncm_class->link_state == USBH_CDC_NCM_LINK_STATE_PENDING_DOWN) {
            cdc_ncm_class->link_state = USBH_CDC_NCM_LINK_STATE_DOWN;
            usbh_cdc_ncm_link_up(false);

            usbh_kill_urb(&cdc_ncm_class->bulkin_urb);
            usbh_kill_urb(&cdc_ncm_class->bulkout_urb);
            USB_LOG_INFO("Link Down\r\n");
        }
    }
}

uint8_t *usbh_cdc_ncm_get_eth_txbuf(void)
{
    return &g_cdc_ncm_tx_buffer[16];
}

int usbh_cdc_ncm_eth_output(uint32_t buflen)
{
    struct cdc_ncm_ndp16_datagram *ndp16_datagram;

    if (g_cdc_ncm_class.link_state != USBH_CDC_NCM_LINK_STATE_UP) {
        return -USB_ERR_NOTCONN;
    }

    if (USB_ALIGN_UP(buflen, 4) > (sizeof(g_cdc_ncm_tx_buffer) - 32)) {
        return -USB_ERR_NOMEM;
    }

    struct cdc_ncm_nth16 *nth16 = (struct cdc_ncm_nth16 *)&g_cdc_ncm_tx_buffer[0];

    nth16->dwSignature = CDC_NCM_NTH16_SIGNATURE;
    nth16->wHeaderLength = 12;
    nth16->wSequence = g_cdc_ncm_class.bulkout_sequence++;
    nth16->wBlockLength = 16 + 16 + USB_ALIGN_UP(buflen, 4);
    nth16->wNdpIndex = 16 + USB_ALIGN_UP(buflen, 4);

    struct cdc_ncm_ndp16 *ndp16 = (struct cdc_ncm_ndp16 *)&g_cdc_ncm_tx_buffer[nth16->wNdpIndex];

    ndp16->dwSignature = CDC_NCM_NDP16_SIGNATURE_NCM0;
    ndp16->wLength = 16;
    ndp16->wNextNdpIndex = 0;

    ndp16_datagram = (struct cdc_ncm_ndp16_datagram *)&g_cdc_ncm_tx_buffer[nth16->wNdpIndex + 8 + 4 * 0];
    ndp16_datagram->wDatagramIndex = 16;
    ndp16_datagram->wDatagramLength = buflen;

    ndp16_datagram = (struct cdc_ncm_ndp16_datagram *)&g_cdc_ncm_tx_buffer[nth16->wNdpIndex + 8 + 4 * 1];
    ndp16_datagram->wDatagramIndex = 0;
    ndp16_datagram->wDatagramLength = 0;

    USB_LOG_DBG("txlen:%d\r\n", nth16->wBlockLength);

    usbh_bulk_urb_fill(&g_cdc_ncm_class.bulkout_urb, g_cdc_ncm_class.hport, g_cdc_ncm_class.bulkout, g_cdc_ncm_tx_buffer, nth16->wBlockLength, USB_OSAL_WAITING_FOREVER, NULL, NULL);
    return usbh_submit_urb(&g_cdc_ncm_class.bulkout_urb);
}

const struct usbh_class_driver cdc_ncm_class_driver = {
    .driver_name = "cdc_ncm",
    .connect = usbh_cdc_ncm_connect,
    .disconnect = usbh_cdc_ncm_disconnect
};

CLASS_INFO_DEFINE const struct usbh_class_info cdc_ncm_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = USB_DEVICE_CLASS_CDC,
    .bInterfaceSubClass = CDC_NETWORK_CONTROL_MODEL,
    .bInterfaceProtocol = CDC_COMMON_PROTOCOL_NONE,
    .id_table = NULL,
    .class_driver = &cdc_ncm_class_driver
};
