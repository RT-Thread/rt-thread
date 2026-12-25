/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_rndis.h"
#include "rndis_protocol.h"

#undef USB_DBG_TAG
#define USB_DBG_TAG "usbh_rndis"
#include "usb_log.h"

#define DEV_FORMAT "/dev/rndis"

#if CONFIG_USBHOST_RNDIS_ETH_MAX_RX_SIZE > (16 * 1024)
#error "CONFIG_USBHOST_RNDIS_ETH_MAX_RX_SIZE must be less than 16K"
#endif

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_rndis_buf[512];

static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_rndis_rx_buffer[USB_ALIGN_UP(CONFIG_USBHOST_RNDIS_ETH_MAX_RX_SIZE, CONFIG_USB_ALIGN_SIZE)];
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_rndis_tx_buffer[USB_ALIGN_UP(CONFIG_USBHOST_RNDIS_ETH_MAX_TX_SIZE, CONFIG_USB_ALIGN_SIZE)];
struct rndis_notification {
    uint32_t notification;
    uint32_t reserved;
} __PACKED;

static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t g_rndis_intr_buffer[USB_ALIGN_UP(sizeof(struct rndis_notification), CONFIG_USB_ALIGN_SIZE)];

static struct usbh_rndis g_rndis_class;

static void usbh_rndis_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV);
static int usbh_rndis_parse_resp(struct usbh_rndis *rndis_class);

static void usbh_rndis_update_link_state(struct usbh_rndis *rndis_class, bool up)
{
    if (up) {
        if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_DOWN) {
            rndis_class->link_state = USBH_RNDIS_LINK_STATE_PENDING_UP;
        }
    } else if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_UP ||
               rndis_class->link_state == USBH_RNDIS_LINK_STATE_PENDING_UP) {
        rndis_class->link_state = USBH_RNDIS_LINK_STATE_PENDING_DOWN;
    }
}

static void usbh_rndis_rx_complete(void *arg, int nbytes)
{
    struct usbh_rndis *rndis_class = (struct usbh_rndis *)arg;

    (void)nbytes;
    usb_osal_sem_give(rndis_class->rx_sem);
}

static void usbh_rndis_link_timeout(void *arg)
{
    struct usbh_rndis *rndis_class = (struct usbh_rndis *)arg;
    int ret;

    if (!rndis_class->hport->connected) {
        return;
    }

    if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_DOWN ||
        rndis_class->link_state == USBH_RNDIS_LINK_STATE_UP) {
        if (usb_osal_sem_take(rndis_class->notify_sem, 0) == 0) {
            if (rndis_class->intin_urb.errorcode < 0 && rndis_class->intin_urb.errorcode != -USB_ERR_BUSY) {
                ret = rndis_class->intin_urb.errorcode;
            } else {
                ret = usbh_rndis_parse_resp(rndis_class);
            }
            if (ret < 0) {
                USB_LOG_ERR("notification response error, ret: %d\r\n", ret);
            }
        }
    }

    if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_PENDING_UP) {
        usb_osal_sem_give(rndis_class->link_sem);
    } else if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_PENDING_DOWN) {
        usb_osal_sem_give(rndis_class->rx_sem);
        usb_osal_sem_give(rndis_class->link_sem);
    }
}

static void usbh_rndis_intr_complete(void *arg, int nbytes)
{
    struct usbh_rndis *rndis_class = (struct usbh_rndis *)arg;
    struct rndis_notification *notification = (struct rndis_notification *)g_rndis_intr_buffer;

    if (nbytes < 0) {
        USB_LOG_ERR("int transfer error: %d\r\n", nbytes);
        return;
    }

    if (nbytes >= (int)sizeof(struct rndis_notification) && notification->notification == CDC_RESPONSE_AVAILABLE) {
        usb_osal_sem_give(rndis_class->notify_sem);
    }

    usbh_int_urb_fill(&rndis_class->intin_urb, rndis_class->hport, rndis_class->intin,
                      g_rndis_intr_buffer, sizeof(struct rndis_notification), 0, usbh_rndis_intr_complete, rndis_class);
    usbh_submit_urb(&rndis_class->intin_urb);
}

static int usbh_rndis_get_notification(struct usbh_rndis *rndis_class)
{
    int ret;

    ret = usb_osal_sem_take(rndis_class->notify_sem, USB_OSAL_WAITING_FOREVER);
    if (ret < 0) {
        return ret;
    }

    if (!rndis_class->hport->connected) {
        return -USB_ERR_NOTCONN;
    }

    if (rndis_class->intin_urb.errorcode < 0 && rndis_class->intin_urb.errorcode != -USB_ERR_BUSY) {
        return rndis_class->intin_urb.errorcode;
    }
    return 0;
}

static int usbh_rndis_parse_resp(struct usbh_rndis *rndis_class)
{
    struct usb_setup_packet setup;
    rndis_generic_msg_t *resp_generic;
    int ret;

    if (!rndis_class || !rndis_class->hport) {
        return -USB_ERR_INVAL;
    }

    setup.bmRequestType = USB_REQUEST_DIR_IN | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = CDC_REQUEST_GET_ENCAPSULATED_RESPONSE;
    setup.wValue = 0;
    setup.wIndex = rndis_class->ctrl_intf;
    setup.wLength = sizeof(g_rndis_buf);

    ret = usbh_control_transfer(rndis_class->hport, &setup, g_rndis_buf);
    if (ret < 0) {
        return ret;
    }

    if (ret == 1 && g_rndis_buf[0] == 0) {
        return 0;
    }

    if (ret < sizeof(rndis_generic_msg_t)) {
        USB_LOG_ERR("resp recv error, ret: %d\r\n", ret);
        return -USB_ERR_RANGE;
    }

    resp_generic = (rndis_generic_msg_t *)g_rndis_buf;
    if (resp_generic->MessageLength != ret) {
        USB_LOG_ERR("resp length error, expect: %u, actual: %d\r\n", (unsigned int)resp_generic->MessageLength, ret);
        return -USB_ERR_RANGE;
    }

    switch (resp_generic->MessageType) {
        case REMOTE_NDIS_INITIALIZE_CMPLT:
            if (ret != sizeof(rndis_initialize_cmplt_t)) {
                return -USB_ERR_RANGE;
            }
            rndis_initialize_cmplt_t *resp_init;

            resp_init = (rndis_initialize_cmplt_t *)g_rndis_buf;

            rndis_class->max_transfer_pkts = resp_init->MaxPacketsPerTransfer;
            rndis_class->max_transfer_size = resp_init->MaxTransferSize;
            USB_LOG_INFO("MaxPacketsPerTransfer: %u\r\n", (unsigned int)resp_init->MaxPacketsPerTransfer);
            USB_LOG_INFO("MaxTransferSize: %u\r\n", (unsigned int)resp_init->MaxTransferSize);
            break;
        case REMOTE_NDIS_QUERY_CMPLT:
            if (ret < sizeof(rndis_query_cmplt_t)) {
                return -USB_ERR_RANGE;
            }

            rndis_query_cmplt_t *resp_query;
            resp_query = (rndis_query_cmplt_t *)g_rndis_buf;

            if (ret != (sizeof(rndis_query_cmplt_t) + resp_query->InformationBufferLength)) {
                return -USB_ERR_RANGE;
            }
            if (resp_query->InformationBufferOffset != (sizeof(rndis_query_cmplt_t) - sizeof(rndis_generic_msg_t))) {
                return -USB_ERR_RANGE;
            }

            break;
        case REMOTE_NDIS_SET_CMPLT:
            if (ret != sizeof(rndis_set_cmplt_t)) {
                return -USB_ERR_RANGE;
            }
            break;
        case REMOTE_NDIS_RESET_CMPLT:
            break;
        case REMOTE_NDIS_KEEPALIVE_CMPLT:
            if (ret != sizeof(rndis_keepalive_cmplt_t)) {
                return -USB_ERR_RANGE;
            }
            break;
        case REMOTE_NDIS_INDICATE_STATUS_MSG:
            if (ret != sizeof(rndis_indicate_status_t)) {
                return -USB_ERR_RANGE;
            }

            rndis_indicate_status_t *resp_indicate;
            resp_indicate = (rndis_indicate_status_t *)g_rndis_buf;

            if (resp_indicate->Status == RNDIS_STATUS_MEDIA_CONNECT) {
                usbh_rndis_update_link_state(rndis_class, true);
            } else if (resp_indicate->Status == RNDIS_STATUS_MEDIA_DISCONNECT) {
                usbh_rndis_update_link_state(rndis_class, false);
            }
            break;

        default:
            break;
    }

    return ret;
}

static int usbh_rndis_wait_resp(struct usbh_rndis *rndis_class, uint32_t complete_type, uint32_t request_id)
{
    rndis_generic_msg_t *resp;
    int ret;

    ret = usbh_rndis_get_notification(rndis_class);
    if (ret < 0) {
        return ret;
    }

    ret = usbh_rndis_parse_resp(rndis_class);
    if (ret < 0) {
        return ret;
    }

    resp = (rndis_generic_msg_t *)g_rndis_buf;
    if (resp->MessageType != complete_type) {
        return -USB_ERR_INVAL;
    }

    return ret;
}

static int usbh_rndis_init_msg_transfer(struct usbh_rndis *rndis_class)
{
    struct usb_setup_packet setup;
    int ret;
    rndis_initialize_msg_t *cmd;

    if (!rndis_class || !rndis_class->hport) {
        return -USB_ERR_INVAL;
    }

    cmd = (rndis_initialize_msg_t *)g_rndis_buf;

    cmd->MessageType = REMOTE_NDIS_INITIALIZE_MSG;
    cmd->MessageLength = sizeof(rndis_initialize_msg_t);
    cmd->RequestId = rndis_class->request_id++;
    cmd->MajorVersion = 1;
    cmd->MinorVersion = 0;
    cmd->MaxTransferSize = 0x4000;

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = CDC_REQUEST_SEND_ENCAPSULATED_COMMAND;
    setup.wValue = 0;
    setup.wIndex = rndis_class->ctrl_intf;
    setup.wLength = sizeof(rndis_initialize_msg_t);

    ret = usbh_control_transfer(rndis_class->hport, &setup, (uint8_t *)cmd);
    if (ret < 0) {
        USB_LOG_ERR("init msg send error, ret: %d\r\n", ret);
        return ret;
    }

    ret = usbh_rndis_wait_resp(rndis_class, REMOTE_NDIS_INITIALIZE_CMPLT, cmd->RequestId);
    return ret;
}

static int usbh_rndis_query_msg_transfer(struct usbh_rndis *rndis_class,
                                         uint32_t oid,
                                         uint32_t query_len,
                                         uint8_t *info,
                                         uint32_t info_max_len,
                                         uint32_t *info_len)
{
    struct usb_setup_packet setup;
    int ret;
    rndis_query_msg_t *cmd;
    rndis_query_cmplt_t *resp;

    if (!rndis_class || !rndis_class->hport) {
        return -USB_ERR_INVAL;
    }

    if (query_len > (sizeof(g_rndis_buf) - sizeof(rndis_query_msg_t))) {
        return -USB_ERR_NOMEM;
    }

    cmd = (rndis_query_msg_t *)g_rndis_buf;

    cmd->MessageType = REMOTE_NDIS_QUERY_MSG;
    cmd->MessageLength = query_len + sizeof(rndis_query_msg_t);
    cmd->RequestId = rndis_class->request_id++;
    cmd->Oid = oid;
    cmd->InformationBufferLength = query_len;
    cmd->InformationBufferOffset = 20;
    cmd->DeviceVcHandle = 0;

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = CDC_REQUEST_SEND_ENCAPSULATED_COMMAND;
    setup.wValue = 0;
    setup.wIndex = rndis_class->ctrl_intf;
    setup.wLength = query_len + sizeof(rndis_query_msg_t);

    ret = usbh_control_transfer(rndis_class->hport, &setup, (uint8_t *)cmd);
    if (ret < 0) {
        USB_LOG_ERR("query oid:%08x msg send error, ret: %d\r\n", (unsigned int)oid, ret);
        return ret;
    }

    ret = usbh_rndis_wait_resp(rndis_class, REMOTE_NDIS_QUERY_CMPLT, cmd->RequestId);
    if (ret < 0) {
        return ret;
    }

    if (ret < (int)sizeof(rndis_generic_msg_t)) {
        ret = -USB_ERR_INVAL;
        return ret;
    }

    resp = (rndis_query_cmplt_t *)g_rndis_buf;

    *info_len = 0;
    if (resp->MessageType != REMOTE_NDIS_QUERY_CMPLT) {
        return -USB_ERR_INVAL;
    }

    if ((ret != (int)(sizeof(rndis_query_cmplt_t) + resp->InformationBufferLength)) ||
        (query_len != 0 && resp->InformationBufferLength != query_len)) {
        ret = -USB_ERR_INVAL;
        return ret;
    }

    if (resp->InformationBufferLength > info_max_len) {
        ret = -USB_ERR_NOMEM;
        return ret;
    }

    memcpy(info, ((uint8_t *)resp + sizeof(rndis_query_cmplt_t)), resp->InformationBufferLength);
    *info_len = resp->InformationBufferLength;

    return ret;
}

static int usbh_rndis_set_msg_transfer(struct usbh_rndis *rndis_class, uint32_t oid, uint8_t *info, uint32_t info_len)
{
    struct usb_setup_packet setup;
    int ret;
    rndis_set_msg_t *cmd;

    if (!rndis_class || !rndis_class->hport) {
        return -USB_ERR_INVAL;
    }

    if (info_len > (sizeof(g_rndis_buf) - sizeof(rndis_set_msg_t))) {
        return -USB_ERR_NOMEM;
    }

    cmd = (rndis_set_msg_t *)g_rndis_buf;

    cmd->MessageType = REMOTE_NDIS_SET_MSG;
    cmd->MessageLength = info_len + sizeof(rndis_set_msg_t);
    cmd->RequestId = rndis_class->request_id++;
    cmd->Oid = oid;
    cmd->InformationBufferLength = info_len;
    cmd->InformationBufferOffset = 20;
    cmd->DeviceVcHandle = 0;

    memcpy(((uint8_t *)cmd + sizeof(rndis_set_msg_t)), info, info_len);
    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = CDC_REQUEST_SEND_ENCAPSULATED_COMMAND;
    setup.wValue = 0;
    setup.wIndex = rndis_class->ctrl_intf;
    setup.wLength = info_len + sizeof(rndis_set_msg_t);

    ret = usbh_control_transfer(rndis_class->hport, &setup, (uint8_t *)cmd);
    if (ret < 0) {
        USB_LOG_ERR("oid:%08x send error, ret: %d\r\n", (unsigned int)oid, ret);
        return ret;
    }

    ret = usbh_rndis_wait_resp(rndis_class, REMOTE_NDIS_SET_CMPLT, cmd->RequestId);
    return ret;
}

int usbh_rndis_keepalive(struct usbh_rndis *rndis_class)
{
    struct usb_setup_packet setup;
    int ret = 0;
    rndis_keepalive_msg_t *cmd;

    if (!rndis_class || !rndis_class->hport) {
        return -USB_ERR_INVAL;
    }

    cmd = (rndis_keepalive_msg_t *)g_rndis_buf;

    cmd->MessageType = REMOTE_NDIS_KEEPALIVE_MSG;
    cmd->MessageLength = sizeof(rndis_keepalive_msg_t);
    cmd->RequestId = rndis_class->request_id++;

    setup.bmRequestType = USB_REQUEST_DIR_OUT | USB_REQUEST_CLASS | USB_REQUEST_RECIPIENT_INTERFACE;
    setup.bRequest = CDC_REQUEST_SEND_ENCAPSULATED_COMMAND;
    setup.wValue = 0;
    setup.wIndex = rndis_class->ctrl_intf;
    setup.wLength = sizeof(rndis_keepalive_msg_t);

    ret = usbh_control_transfer(rndis_class->hport, &setup, (uint8_t *)cmd);
    if (ret < 0) {
        USB_LOG_ERR("keepalive send error, ret: %d\r\n", ret);
        return ret;
    }

    ret = usbh_rndis_wait_resp(rndis_class, REMOTE_NDIS_KEEPALIVE_CMPLT, cmd->RequestId);
    return ret;
}

static int usbh_rndis_connect(struct usbh_hubport *hport, uint8_t intf)
{
    struct usbh_endpoint *ep;
    int ret;
    uint32_t *oid_support_list;
    uint32_t oid = 0;
    uint32_t oid_num = 0;
    uint32_t data_len;
    uint8_t tmp_buffer[512];
    uint8_t data[6];

    struct usbh_rndis *rndis_class = &g_rndis_class;

    memset(rndis_class, 0, sizeof(struct usbh_rndis));

    rndis_class->hport = hport;
    rndis_class->ctrl_intf = intf;
    rndis_class->data_intf = intf + 1;

    usbh_set_intf_data(hport, intf, rndis_class);
    usbh_set_intf_data(hport, intf + 1, NULL);

    for (uint8_t i = 0; i < hport->config.intf[intf].altsetting[0].intf_desc.bNumEndpoints; i++) {
        ep = &hport->config.intf[intf].altsetting[0].ep[i];
        if (USB_GET_ENDPOINT_TYPE(ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_INTERRUPT &&
            (ep->ep_desc.bEndpointAddress & USB_EP_DIR_IN)) {
            USBH_EP_INIT(rndis_class->intin, ep);
            break;
        }
    }

    if (rndis_class->intin == NULL) {
        ret = -USB_ERR_INVAL;
        goto errout;
    }

    rndis_class->notify_sem = usb_osal_sem_create(0);
    if (rndis_class->notify_sem == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    usbh_int_urb_fill(&rndis_class->intin_urb, rndis_class->hport, rndis_class->intin,
                      g_rndis_intr_buffer, sizeof(struct rndis_notification), 0, usbh_rndis_intr_complete, rndis_class);
    ret = usbh_submit_urb(&rndis_class->intin_urb);
    if (ret < 0) {
        goto errout;
    }

    for (uint8_t i = 0; i < hport->config.intf[intf + 1].altsetting[0].intf_desc.bNumEndpoints; i++) {
        ep = &hport->config.intf[intf + 1].altsetting[0].ep[i];

        if (ep->ep_desc.bEndpointAddress & 0x80) {
            USBH_EP_INIT(rndis_class->bulkin, ep);
        } else {
            USBH_EP_INIT(rndis_class->bulkout, ep);
        }
    }

    ret = usbh_rndis_init_msg_transfer(rndis_class);
    if (ret < 0) {
        goto errout;
    }

    ret = usbh_rndis_query_msg_transfer(rndis_class, OID_GEN_SUPPORTED_LIST, 0, tmp_buffer, sizeof(tmp_buffer), &data_len);
    if (ret < 0) {
        goto errout;
    }
    oid_num = (data_len / 4);
    USB_LOG_INFO("rndis query OID_GEN_SUPPORTED_LIST success,oid num: %u\r\n", (unsigned int)oid_num);

    oid_support_list = (uint32_t *)tmp_buffer;

    for (uint8_t i = 0; i < oid_num; i++) {
        oid = oid_support_list[i];
        switch (oid) {
            case OID_GEN_PHYSICAL_MEDIUM:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_GEN_PHYSICAL_MEDIUM, 4, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }
                break;
            case OID_GEN_MAXIMUM_FRAME_SIZE:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_GEN_MAXIMUM_FRAME_SIZE, 4, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }
                break;
            case OID_GEN_LINK_SPEED:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_GEN_LINK_SPEED, 4, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }

                memcpy(&rndis_class->link_speed, data, 4);
                break;
            case OID_GEN_MEDIA_CONNECT_STATUS:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_GEN_MEDIA_CONNECT_STATUS, 4, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }

                usbh_rndis_update_link_state(rndis_class, data[0] == NDIS_MEDIA_STATE_CONNECTED);
                break;
            case OID_802_3_MAXIMUM_LIST_SIZE:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_802_3_MAXIMUM_LIST_SIZE, 4, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }
                break;
            case OID_802_3_CURRENT_ADDRESS:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_802_3_CURRENT_ADDRESS, 6, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }

                for (uint8_t j = 0; j < 6; j++) {
                    rndis_class->mac[j] = data[j];
                }
                break;
            case OID_802_3_PERMANENT_ADDRESS:
                ret = usbh_rndis_query_msg_transfer(rndis_class, OID_802_3_PERMANENT_ADDRESS, 6, data, sizeof(data), &data_len);
                if (ret < 0) {
                    goto query_errorout;
                }
                break;
            default:
                break;
        }
    }

    uint32_t packet_filter = 0x0f;
    ret = usbh_rndis_set_msg_transfer(rndis_class, OID_GEN_CURRENT_PACKET_FILTER, (uint8_t *)&packet_filter, 4);
    if (ret < 0) {
        goto errout;
    }

    uint8_t multicast_list[6] = { 0x01, 0x00, 0x5E, 0x00, 0x00, 0x01 };
    ret = usbh_rndis_set_msg_transfer(rndis_class, OID_802_3_MULTICAST_LIST, multicast_list, 6);
    if (ret < 0) {
        goto errout;
    }

    USB_LOG_INFO("MAC address %02x:%02x:%02x:%02x:%02x:%02x\r\n",
                 rndis_class->mac[0],
                 rndis_class->mac[1],
                 rndis_class->mac[2],
                 rndis_class->mac[3],
                 rndis_class->mac[4],
                 rndis_class->mac[5]);

    strncpy(hport->config.intf[intf].devname, DEV_FORMAT, CONFIG_USBHOST_DEV_NAMELEN);

    rndis_class->link_sem = usb_osal_sem_create(0);
    if (rndis_class->link_sem == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    rndis_class->rx_sem = usb_osal_sem_create(0);
    if (rndis_class->rx_sem == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    rndis_class->link_timer = usb_osal_timer_create("rndis_link", 100, usbh_rndis_link_timeout, rndis_class, true);
    if (rndis_class->link_timer == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    rndis_class->thread = usb_osal_thread_create("usbh_rndis", CONFIG_USBHOST_NET_STACKSIZE,
                                                 CONFIG_USBHOST_NET_PRIO, usbh_rndis_thread, NULL);
    if (rndis_class->thread == NULL) {
        ret = -USB_ERR_NOMEM;
        goto errout;
    }

    USB_LOG_INFO("Register RNDIS Class:%s\r\n", hport->config.intf[intf].devname);

    usbh_rndis_run(rndis_class);
    usb_osal_timer_start(rndis_class->link_timer);
    return 0;
query_errorout:
    USB_LOG_ERR("rndis query iod:%08x error\r\n", (unsigned int)oid);
errout:
    if (rndis_class->notify_sem) {
        usbh_kill_urb(&rndis_class->intin_urb);
        usb_osal_sem_delete(rndis_class->notify_sem);
    }
    if (rndis_class->link_timer) {
        usb_osal_timer_delete(rndis_class->link_timer);
    }
    if (rndis_class->rx_sem) {
        usb_osal_sem_delete(rndis_class->rx_sem);
    }
    if (rndis_class->link_sem) {
        usb_osal_sem_delete(rndis_class->link_sem);
    }
    usbh_set_intf_data(hport, intf, NULL);
    memset(rndis_class, 0, sizeof(struct usbh_rndis));
    return ret;
}

static int usbh_rndis_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret = 0;

    struct usbh_rndis *rndis_class = (struct usbh_rndis *)usbh_get_intf_data(hport, intf);

    rndis_class->link_state = USBH_RNDIS_LINK_STATE_DOWN;
    usb_osal_timer_stop(rndis_class->link_timer);
    usb_osal_timer_delete(rndis_class->link_timer);

    usbh_kill_urb(&rndis_class->intin_urb);
    usb_osal_sem_give(rndis_class->notify_sem);
    usbh_kill_urb(&rndis_class->bulkin_urb);
    usbh_kill_urb(&rndis_class->bulkout_urb);

    usb_osal_thread_schedule_other();

    usb_osal_thread_delete(rndis_class->thread);
    usb_osal_sem_delete(rndis_class->rx_sem);
    usb_osal_sem_delete(rndis_class->link_sem);
    usb_osal_sem_delete(rndis_class->notify_sem);
    USB_LOG_INFO("Unregister RNDIS Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_rndis_stop(rndis_class);

    usbh_set_intf_data(hport, intf, NULL);
    memset(rndis_class, 0, sizeof(struct usbh_rndis));
    return ret;
}

static void usbh_rndis_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    struct usbh_rndis *rndis_class = &g_rndis_class;
    uint32_t actual_length;
    int ret;
    uint32_t pmg_offset;

    (void)CONFIG_USB_OSAL_THREAD_GET_ARGV;

    USB_LOG_INFO("Link Down\r\n");
    while (1) {
        usb_osal_sem_take(rndis_class->link_sem, USB_OSAL_WAITING_FOREVER);
        if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_PENDING_UP) {
            rndis_class->link_state = USBH_RNDIS_LINK_STATE_UP;

            usb_osal_sem_reset(rndis_class->rx_sem);
            usbh_rndis_link_up(true);
            USB_LOG_INFO("Link Up\r\n");

            while (rndis_class->link_state == USBH_RNDIS_LINK_STATE_UP) {
                usbh_bulk_urb_fill(&rndis_class->bulkin_urb, rndis_class->hport, rndis_class->bulkin,
                                   g_rndis_rx_buffer, CONFIG_USBHOST_RNDIS_ETH_MAX_RX_SIZE, 0, usbh_rndis_rx_complete, rndis_class);
                ret = usbh_submit_urb(&rndis_class->bulkin_urb);
                if (ret < 0) {
                    break;
                }

                usb_osal_sem_take(rndis_class->rx_sem, USB_OSAL_WAITING_FOREVER);
                if (rndis_class->link_state != USBH_RNDIS_LINK_STATE_UP) {
                    break;
                }

                if (rndis_class->bulkin_urb.errorcode < 0) {
                    break;
                }

                actual_length = rndis_class->bulkin_urb.actual_length;
                if (actual_length == 0) {
                    continue;
                }
                if (actual_length < CONFIG_USBHOST_RNDIS_ETH_MAX_RX_SIZE) {
                    pmg_offset = 0;
                    USB_LOG_DBG("rxlen:%d\r\n", actual_length);

                    while (actual_length > 0) {
                        USB_LOG_DBG("rxlen:%u\r\n", (unsigned int)actual_length);

                        if (actual_length < sizeof(rndis_data_packet_t)) {
                            break;
                        }
                        /* A packet following another message may be unaligned. */
                        uint8_t *msg = &g_rndis_rx_buffer[pmg_offset];
                        uint32_t msg_len = GET_LE32(&msg[4]);
                        uint32_t data_offset = GET_LE32(&msg[8]);
                        uint32_t data_len = GET_LE32(&msg[12]);

                        if (GET_LE32(msg) == REMOTE_NDIS_PACKET_MSG &&
                            msg_len >= sizeof(rndis_data_packet_t) &&
                            msg_len <= actual_length &&
                            data_offset >= sizeof(rndis_data_packet_t) - sizeof(rndis_generic_msg_t) &&
                            data_offset <= msg_len - sizeof(rndis_generic_msg_t) &&
                            data_len <= msg_len - sizeof(rndis_generic_msg_t) - data_offset) {
                            uint8_t *buf = msg + sizeof(rndis_generic_msg_t) + data_offset;

                            usbh_rndis_eth_input(buf, data_len);
                            pmg_offset += msg_len;
                            actual_length -= msg_len;

                            /* drop the last dummy byte, it is a short packet to tell us we have received a multiple of wMaxPacketSize */
                            if (actual_length < 4) {
                                actual_length = 0;
                            }
                        } else {
                            USB_LOG_ERR("Error rndis packet message, offset:%u, remain:%u\r\n", (unsigned int)pmg_offset, (unsigned int)actual_length);
                            actual_length = 0;
                        }
                    }
                } else {
                    USB_LOG_ERR("rndis packet overflow\r\n");
                }
            }
        } else if (rndis_class->link_state == USBH_RNDIS_LINK_STATE_PENDING_DOWN) {
            rndis_class->link_state = USBH_RNDIS_LINK_STATE_DOWN;
            usbh_rndis_link_up(false);

            usbh_kill_urb(&rndis_class->bulkin_urb);
            usbh_kill_urb(&rndis_class->bulkout_urb);
            USB_LOG_INFO("Link Down\r\n");
        }
    }
}

uint8_t *usbh_rndis_get_eth_txbuf(void)
{
    return (g_rndis_tx_buffer + sizeof(rndis_data_packet_t));
}

int usbh_rndis_eth_output(uint32_t buflen)
{
    rndis_data_packet_t *hdr;
    uint32_t len;

    if (g_rndis_class.link_state != USBH_RNDIS_LINK_STATE_UP) {
        return -USB_ERR_NOTCONN;
    }

    if (buflen > (sizeof(g_rndis_tx_buffer) - sizeof(rndis_data_packet_t) - 1)) {
        return -USB_ERR_NOMEM;
    }

    hdr = (rndis_data_packet_t *)g_rndis_tx_buffer;
    memset(hdr, 0, sizeof(rndis_data_packet_t));

    hdr->MessageType = REMOTE_NDIS_PACKET_MSG;
    hdr->MessageLength = sizeof(rndis_data_packet_t) + buflen;
    hdr->DataOffset = sizeof(rndis_data_packet_t) - sizeof(rndis_generic_msg_t);
    hdr->DataLength = buflen;

    len = hdr->MessageLength;
    /* if message length is the multiple of wMaxPacketSize, we should add a short packet to tell device transfer is over. */
    if (!(len % g_rndis_class.bulkout->ep_desc.wMaxPacketSize)) {
        len += 1;
    }

    USB_LOG_DBG("txlen:%d\r\n", len);

    usbh_bulk_urb_fill(&g_rndis_class.bulkout_urb, g_rndis_class.hport, g_rndis_class.bulkout, g_rndis_tx_buffer, len, USB_OSAL_WAITING_FOREVER, NULL, NULL);
    return usbh_submit_urb(&g_rndis_class.bulkout_urb);
}

static const struct usbh_class_driver rndis_class_driver = {
    .driver_name = "rndis",
    .connect = usbh_rndis_connect,
    .disconnect = usbh_rndis_disconnect
};

CLASS_INFO_DEFINE const struct usbh_class_info rndis_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = USB_DEVICE_CLASS_WIRELESS,
    .bInterfaceSubClass = 0x01,
    .bInterfaceProtocol = 0x03,
    .id_table = NULL,
    .class_driver = &rndis_class_driver
};

CLASS_INFO_DEFINE const struct usbh_class_info rndis_cdcacm_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = USB_DEVICE_CLASS_CDC,
    .bInterfaceSubClass = CDC_ABSTRACT_CONTROL_MODEL,
    .bInterfaceProtocol = 0xff,
    .id_table = NULL,
    .class_driver = &rndis_class_driver
};

CLASS_INFO_DEFINE const struct usbh_class_info rndis_android_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = USB_DEVICE_CLASS_MISC,
    .bInterfaceSubClass = 0x04,
    .bInterfaceProtocol = 0x01,
    .id_table = NULL,
    .class_driver = &rndis_class_driver
};
