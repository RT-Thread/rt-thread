/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usb_hc_ehci.h"
#ifdef CONFIG_USB_EHCI_WITH_OHCI
#include "usb_hc_ohci.h"
#endif

#if defined(CONFIG_USBHOST_MULT_HC)
#define usb_hc_init           usbh_ehci_hc_init
#define usb_hc_deinit         usbh_ehci_hc_deinit
#define usbh_get_frame_number usbh_ehci_get_frame_number
#define usbh_roothub_control  usbh_ehci_roothub_control
#define usbh_submit_urb       usbh_ehci_submit_urb
#define usbh_kill_urb         usbh_ehci_kill_urb
#define USBH_IRQHandler       usbh_ehci_irq_handler

int usbh_ehci_kill_urb(struct usbh_urb *urb);
#endif

#define EHCI_TUNE_CERR    3 /* 0-3 qtd retries; 0 == don't stop */
#define EHCI_TUNE_RL_HS   4 /* nak throttle; see 4.9 */
#define EHCI_TUNE_RL_TT   0
#define EHCI_TUNE_MULT_HS 1 /* 1-3 transactions/uframe; 4.10.3 */
#define EHCI_TUNE_MULT_TT 1

#define EHCI_QTD_MAX_XFER_SIZE 0x4000

#if CONFIG_USB_EHCI_FRAME_LIST_SIZE == 1024
#define EHCI_PERIODIC_QH_NUM 11
#elif CONFIG_USB_EHCI_FRAME_LIST_SIZE == 512
#define EHCI_PERIODIC_QH_NUM 10
#else
#define EHCI_PERIODIC_QH_NUM 9
#endif

struct ehci_hcd g_ehci_hcd[CONFIG_USBHOST_MAX_BUS];

USB_NOCACHE_RAM_SECTION struct ehci_qh_hw ehci_qh_pool[CONFIG_USBHOST_MAX_BUS][CONFIG_USB_EHCI_QH_NUM];
USB_NOCACHE_RAM_SECTION struct ehci_qtd_hw ehci_qtd_pool[CONFIG_USBHOST_MAX_BUS][CONFIG_USB_EHCI_QTD_NUM];

/* The head of the asynchronous queue */
USB_NOCACHE_RAM_SECTION struct ehci_qh_hw g_async_qh_head[CONFIG_USBHOST_MAX_BUS];
/* The head of the periodic queue */
USB_NOCACHE_RAM_SECTION struct ehci_qh_hw g_periodic_qh_head[CONFIG_USBHOST_MAX_BUS][EHCI_PERIODIC_QH_NUM];

/* The frame list */
USB_NOCACHE_RAM_SECTION uint32_t g_framelist[CONFIG_USBHOST_MAX_BUS][USB_ALIGN_UP(CONFIG_USB_EHCI_FRAME_LIST_SIZE, 1024)] __attribute__((aligned(4096)));

static struct ehci_qtd_hw *ehci_qtd_alloc(struct usbh_bus *bus)
{
    struct ehci_qtd_hw *qtd;
    size_t flags;

    flags = usb_osal_enter_critical_section();
    for (uint32_t i = 0; i < CONFIG_USB_EHCI_QTD_NUM; i++) {
        qtd = &ehci_qtd_pool[bus->hcd.hcd_id][i];
        if (!qtd->inuse) {
            qtd->inuse = true;
            usb_osal_leave_critical_section(flags);

            memset(&qtd->hw, 0, sizeof(struct ehci_qtd));
            qtd->hw.next_qtd = QTD_LIST_END;
            qtd->hw.alt_next_qtd = QTD_LIST_END;
            qtd->hw.token = QTD_TOKEN_STATUS_HALTED;
            qtd->urb = NULL;
            qtd->bufaddr = 0;
            qtd->length = 0;

            return qtd;
        }
    }
    usb_osal_leave_critical_section(flags);
    return NULL;
}

static void ehci_qtd_free(struct ehci_qtd_hw *qtd)
{
    size_t flags;

    flags = usb_osal_enter_critical_section();
    qtd->inuse = false;
    qtd->urb = NULL;
    usb_osal_leave_critical_section(flags);
}

static void ehci_qtd_free_list(struct ehci_qtd_hw *qtd)
{
    struct ehci_qtd_hw *next;

    while (qtd) {
        next = EHCI_ADDR2QTD(qtd->hw.next_qtd);
        ehci_qtd_free(qtd);
        qtd = next;
    }
}

static struct ehci_qtd_hw *ehci_qtd_alloc_list(struct usbh_bus *bus, uint32_t count)
{
    struct ehci_qtd_hw *first_qtd = NULL;
    struct ehci_qtd_hw *last_qtd = NULL;
    struct ehci_qtd_hw *qtd;

    if (count > CONFIG_USB_EHCI_QTD_NUM) {
        return NULL;
    }

    for (uint32_t i = 0; i < count; i++) {
        qtd = ehci_qtd_alloc(bus);
        if (!qtd) {
            ehci_qtd_free_list(first_qtd);
            return NULL;
        }
        if (last_qtd) {
            last_qtd->hw.next_qtd = EHCI_PTR2ADDR(qtd);
        } else {
            first_qtd = qtd;
        }
        last_qtd = qtd;
    }
    return first_qtd;
}

static struct ehci_qh_hw *ehci_qh_alloc(struct usbh_bus *bus)
{
    struct ehci_qh_hw *qh;
    size_t flags;

    flags = usb_osal_enter_critical_section();
    for (uint32_t i = 0; i < CONFIG_USB_EHCI_QH_NUM; i++) {
        qh = &ehci_qh_pool[bus->hcd.hcd_id][i];
        if (!qh->inuse) {
            qh->inuse = true;
            usb_osal_leave_critical_section(flags);

            memset(&qh->hw, 0, sizeof(struct ehci_qh));
            qh->hw.hlp = QTD_LIST_END;
            qh->hw.overlay.next_qtd = QTD_LIST_END;
            qh->hw.overlay.alt_next_qtd = QTD_LIST_END;
            qh->urb = NULL;
            qh->first_qtd = QTD_LIST_END;

            return qh;
        }
    }
    usb_osal_leave_critical_section(flags);
    return NULL;
}

static void ehci_qh_free_qtds(struct ehci_qh_hw *qh)
{
    qh->hw.curr_qtd = 0;
    qh->hw.overlay.next_qtd = QTD_LIST_END;
    qh->hw.overlay.alt_next_qtd = QTD_LIST_END;
    qh->hw.overlay.token = QTD_TOKEN_STATUS_HALTED;
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
    usb_dcache_clean((uintptr_t)&qh->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif
    ehci_qtd_free_list(EHCI_ADDR2QTD(qh->first_qtd));

    qh->first_qtd = QTD_LIST_END;
}

static void ehci_qh_free(struct ehci_qh_hw *qh)
{
    size_t flags;

    flags = usb_osal_enter_critical_section();
    ehci_qh_free_qtds(qh);
    if (qh->urb) {
        qh->urb->hcpriv = NULL;
        qh->urb = NULL;
    }
    qh->inuse = false;
    usb_osal_leave_critical_section(flags);
}

#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
static inline void usb_ehci_qh_qtd_flush(struct ehci_qh_hw *qh)
{
    struct ehci_qtd_hw *qtd;

    qtd = EHCI_ADDR2QTD(qh->first_qtd);

    while (qtd) {
        usb_dcache_clean((uintptr_t)&qtd->hw, CONFIG_USB_EHCI_ALIGN_SIZE);
        qtd = EHCI_ADDR2QTD(qtd->hw.next_qtd);
    }
    usb_dcache_clean((uintptr_t)&qh->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
}
#else
#define usb_ehci_qh_qtd_flush(qh)
#endif

static inline void ehci_qh_add_head(struct ehci_qh_hw *head, struct ehci_qh_hw *n)
{
    n->hw.hlp = head->hw.hlp;
    usb_ehci_qh_qtd_flush(n);

    head->hw.hlp = QH_HLP_QH(n);
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
    usb_dcache_clean((uintptr_t)&head->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif
}

static inline void ehci_qh_remove(struct ehci_qh_hw *head, struct ehci_qh_hw *n)
{
    struct ehci_qh_hw *tmp = head;

    while (EHCI_ADDR2QH(tmp->hw.hlp) && EHCI_ADDR2QH(tmp->hw.hlp) != n) {
        tmp = EHCI_ADDR2QH(tmp->hw.hlp);
    }

    if (tmp) {
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
        usb_dcache_invalidate((uintptr_t)&n->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
        usb_dcache_invalidate((uintptr_t)&tmp->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif
        tmp->hw.hlp = n->hw.hlp;
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
        usb_dcache_clean((uintptr_t)&tmp->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif
    }
}

static int ehci_caculate_smask(int binterval)
{
    if (binterval <= 1) {
        return 0xFF;
    }
    if (binterval == 2) {
        return 0x55;
    }
    if (binterval == 3) {
        return 0x22;
    }
    return 0x01;
}

static struct ehci_qh_hw *ehci_periodic_qh_head(struct usbh_bus *bus, struct usbh_urb *urb)
{
    unsigned int order = 0;
    unsigned int interval = urb->ep->ep_desc.bInterval;

    if (urb->hport->speed == USB_SPEED_HIGH) {
        order = interval > 4 ? interval - 4 : 0;
    } else {
        while (interval > 1) {
            interval >>= 1;
            order++;
        }
    }
    if (order >= EHCI_PERIODIC_QH_NUM) {
        order = EHCI_PERIODIC_QH_NUM - 1;
    }
    return &g_periodic_qh_head[bus->hcd.hcd_id][order];
}

static void ehci_qh_fill(struct ehci_qh_hw *qh,
                         uint8_t dev_addr,
                         uint8_t ep_addr,
                         uint8_t ep_type,
                         uint16_t ep_mps,
                         uint8_t ep_mult,
                         uint8_t ep_interval,
                         uint8_t speed,
                         uint8_t hubaddr,
                         uint8_t hubport)
{
    uint32_t epchar = 0;
    uint32_t epcap = 0;

    /* QH endpoint characteristics:
     *
     * FIELD    DESCRIPTION
     * -------- -------------------------------
     * DEVADDR  Device address
     * I        Inactivate on Next Transaction
     * ENDPT    Endpoint number
     * EPS      Endpoint speed
     * DTC      Data toggle control
     * MAXPKT   Max packet size
     * C        Control endpoint
     * RL       NAK count reloaded
    */

    /* QH endpoint capabilities
     *
     * FIELD    DESCRIPTION
     * -------- -------------------------------
     * SSMASK   Interrupt Schedule Mask
     * SCMASK   Split Completion Mask
     * HUBADDR  Hub Address
     * PORT     Port number
     * MULT     High band width multiplier
     */

    epchar |= ((ep_addr & 0xf) << QH_EPCHAR_ENDPT_SHIFT);
    epchar |= (dev_addr << QH_EPCHAR_DEVADDR_SHIFT);
    epchar |= (ep_mps << QH_EPCHAR_MAXPKT_SHIFT);

    if (ep_type == USB_ENDPOINT_TYPE_CONTROL) {
        epchar |= QH_EPCHAR_DTC; /* toggle from qtd */
    }

    switch (speed) {
        case USB_SPEED_LOW:
            epchar |= QH_EPCHAR_EPS_LOW;
            __attribute__((fallthrough));
        case USB_SPEED_FULL:
            if (ep_type == USB_ENDPOINT_TYPE_CONTROL) {
                epchar |= QH_EPCHAR_C; /* for TT */
            }

            if (ep_type != USB_ENDPOINT_TYPE_INTERRUPT) {
                epchar |= (EHCI_TUNE_RL_TT << QH_EPCHAR_RL_SHIFT);
            }

            epcap |= QH_EPCAPS_MULT(EHCI_TUNE_MULT_TT);

            epcap |= QH_EPCAPS_HUBADDR(hubaddr);
            epcap |= QH_EPCAPS_PORT(hubport);

            if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
                epcap |= QH_EPCAPS_SSMASK(2);
                epcap |= QH_EPCAPS_SCMASK(0x78);
            }

            break;
        case USB_SPEED_HIGH:
            epchar |= QH_EPCHAR_EPS_HIGH;
            if (ep_type == USB_ENDPOINT_TYPE_CONTROL) {
                epchar |= (EHCI_TUNE_RL_HS << QH_EPCHAR_RL_SHIFT);

                epcap |= QH_EPCAPS_MULT(EHCI_TUNE_MULT_HS);
            } else if (ep_type == USB_ENDPOINT_TYPE_BULK) {
                epcap |= QH_EPCAPS_MULT(EHCI_TUNE_MULT_HS);
            } else {
                /* only for interrupt ep */
                epcap |= QH_EPCAPS_MULT(ep_mult);
                epcap |= ehci_caculate_smask(ep_interval);
            }
            break;

        default:
            break;
    }

    qh->hw.epchar = epchar;
    qh->hw.epcap = epcap;
}

static void ehci_qtd_bpl_fill(struct ehci_qtd_hw *qtd, uint32_t bufaddr, size_t buflen)
{
    uint32_t rest;

    qtd->hw.bpl[0] = bufaddr;
    rest = 0x1000 - (bufaddr & 0xfff);

    if (buflen > rest) {
        bufaddr += 0x1000;
        bufaddr &= ~0x0fff;

        for (int i = 1; rest < buflen && i < 5; i++) {
            qtd->hw.bpl[i] = bufaddr;
            bufaddr += 0x1000;

            if ((rest + 0x1000) < buflen) {
                rest += 0x1000;
            } else {
                rest = buflen;
            }
        }
    }
}

static void ehci_qtd_fill(struct ehci_qtd_hw *qtd, uint32_t bufaddr, size_t buflen, uint32_t token)
{
    /* qTD token
     *
     * FIELD    DESCRIPTION
     * -------- -------------------------------
     * STATUS   Status
     * PID      PID Code
     * CERR     Error Counter
     * CPAGE    Current Page
     * IOC      Interrupt on complete
     * NBYTES   Total Bytes to Transfer
     * TOGGLE   Data Toggle
     */

    qtd->hw.token = token;

    ehci_qtd_bpl_fill(qtd, usb_phyaddr2ramaddr(bufaddr), buflen);
    qtd->bufaddr = bufaddr;
    qtd->length = buflen;
}

static void ehci_qtd_bind_urb(struct ehci_qtd_hw *qtd, struct usbh_urb *urb)
{
    while (qtd) {
        qtd->urb = urb;
        qtd = EHCI_ADDR2QTD(qtd->hw.next_qtd);
    }
}

static void ehci_control_urb_init(struct usbh_bus *bus, struct usbh_urb *urb, struct usb_setup_packet *setup, uint8_t *buffer, uint32_t buflen)
{
    struct ehci_qh_hw *qh = (struct ehci_qh_hw *)urb->hcpriv;
    struct ehci_qtd_hw *qtd_setup = EHCI_ADDR2QTD(qh->first_qtd);
    struct ehci_qtd_hw *qtd_data = EHCI_ADDR2QTD(qtd_setup->hw.next_qtd);
    struct ehci_qtd_hw *qtd_status = setup->wLength ? EHCI_ADDR2QTD(qtd_data->hw.next_qtd) : qtd_data;
    uint32_t token;
    size_t flags;

    ehci_qh_fill(qh,
                 urb->hport->dev_addr,
                 urb->ep->ep_desc.bEndpointAddress,
                 USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes),
                 USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                 0,
                 0,
                 urb->hport->speed,
                 urb->hport->parent->hub_addr,
                 urb->hport->port);

    /* fill setup qtd */
    token = QTD_TOKEN_STATUS_ACTIVE |
            QTD_TOKEN_PID_SETUP |
            ((uint32_t)EHCI_TUNE_CERR << QTD_TOKEN_CERR_SHIFT) |
            ((uint32_t)8 << QTD_TOKEN_NBYTES_SHIFT);

    ehci_qtd_fill(qtd_setup, (uintptr_t)setup, 8, token);

    /* fill data qtd */
    if (setup->wLength > 0) {
        if ((setup->bmRequestType & 0x80) == 0x80) {
            token = QTD_TOKEN_PID_IN;
        } else {
            token = QTD_TOKEN_PID_OUT;
        }
        token |= QTD_TOKEN_STATUS_ACTIVE |
                 QTD_TOKEN_PID_OUT |
                 QTD_TOKEN_TOGGLE |
                 ((uint32_t)EHCI_TUNE_CERR << QTD_TOKEN_CERR_SHIFT) |
                 ((uint32_t)buflen << QTD_TOKEN_NBYTES_SHIFT);

        ehci_qtd_fill(qtd_data, (uintptr_t)buffer, buflen, token);
    }

    /* fill status qtd */
    if ((setup->bmRequestType & 0x80) == 0x80) {
        token = QTD_TOKEN_PID_OUT;
    } else {
        token = QTD_TOKEN_PID_IN;
    }
    token |= QTD_TOKEN_STATUS_ACTIVE |
             QTD_TOKEN_TOGGLE |
             QTD_TOKEN_IOC |
             ((uint32_t)EHCI_TUNE_CERR << QTD_TOKEN_CERR_SHIFT) |
             ((uint32_t)0 << QTD_TOKEN_NBYTES_SHIFT);

    ehci_qtd_fill(qtd_status, 0, 0, token);

    flags = usb_osal_enter_critical_section();

    /* update qh first qtd */
    ehci_qtd_bind_urb(qtd_setup, urb);
    qh->hw.curr_qtd = qh->first_qtd;
    qh->hw.overlay.next_qtd = qh->first_qtd;
    qh->hw.overlay.token = 0;

    if (!qh->urb) {
        qh->urb = urb;
        ehci_qh_add_head(&g_async_qh_head[bus->hcd.hcd_id], qh);
    } else {
        usb_ehci_qh_qtd_flush(qh);
    }

    EHCI_HCOR->usbcmd |= EHCI_USBCMD_ASEN;

    usb_osal_leave_critical_section(flags);
}

static void ehci_bulk_urb_init(struct usbh_bus *bus, struct usbh_urb *urb, uint8_t *buffer, uint32_t buflen)
{
    struct ehci_qh_hw *qh = (struct ehci_qh_hw *)urb->hcpriv;
    struct ehci_qtd_hw *first_qtd = EHCI_ADDR2QTD(qh->first_qtd);
    struct ehci_qtd_hw *qtd;
    uint32_t xfer_len = 0;
    uint32_t token;
    size_t flags;

    ehci_qh_fill(qh,
                 urb->hport->dev_addr,
                 urb->ep->ep_desc.bEndpointAddress,
                 USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes),
                 USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                 0,
                 0,
                 urb->hport->speed,
                 urb->hport->parent->hub_addr,
                 urb->hport->port);

    for (qtd = first_qtd; qtd; qtd = EHCI_ADDR2QTD(qtd->hw.next_qtd)) {
        if (buflen > EHCI_QTD_MAX_XFER_SIZE) {
            xfer_len = EHCI_QTD_MAX_XFER_SIZE;
            buflen -= EHCI_QTD_MAX_XFER_SIZE;
        } else {
            xfer_len = buflen;
            buflen = 0;
        }

        if (urb->ep->ep_desc.bEndpointAddress & 0x80) {
            token = QTD_TOKEN_PID_IN;
        } else {
            token = QTD_TOKEN_PID_OUT;
        }

        token |= QTD_TOKEN_STATUS_ACTIVE |
                 ((uint32_t)EHCI_TUNE_CERR << QTD_TOKEN_CERR_SHIFT) |
                 ((uint32_t)xfer_len << QTD_TOKEN_NBYTES_SHIFT);

        if (buflen == 0) {
            token |= QTD_TOKEN_IOC;
        }

        ehci_qtd_fill(qtd, (uintptr_t)buffer, xfer_len, token);
        buffer += xfer_len;
    }

    flags = usb_osal_enter_critical_section();

    /* update qh first qtd */
    ehci_qtd_bind_urb(first_qtd, urb);
    qh->hw.curr_qtd = qh->first_qtd;
    qh->hw.overlay.next_qtd = qh->first_qtd;
    qh->hw.overlay.token = urb->ep->data_toggle ? QTD_TOKEN_TOGGLE : 0;

    if (!qh->urb) {
        qh->urb = urb;
        ehci_qh_add_head(&g_async_qh_head[bus->hcd.hcd_id], qh);
    } else {
        usb_ehci_qh_qtd_flush(qh);
    }

    EHCI_HCOR->usbcmd |= EHCI_USBCMD_ASEN;

    usb_osal_leave_critical_section(flags);
}

static void ehci_intr_urb_init(struct usbh_bus *bus, struct usbh_urb *urb, uint8_t *buffer, uint32_t buflen)
{
    struct ehci_qh_hw *qh = (struct ehci_qh_hw *)urb->hcpriv;
    struct ehci_qtd_hw *first_qtd = EHCI_ADDR2QTD(qh->first_qtd);
    struct ehci_qtd_hw *qtd;
    uint32_t xfer_len = 0;
    uint32_t token;
    size_t flags;

    ehci_qh_fill(qh,
                 urb->hport->dev_addr,
                 urb->ep->ep_desc.bEndpointAddress,
                 USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes),
                 USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                 USB_GET_MULT(urb->ep->ep_desc.wMaxPacketSize) + 1,
                 urb->ep->ep_desc.bInterval,
                 urb->hport->speed,
                 urb->hport->parent->hub_addr,
                 urb->hport->port);

    for (qtd = first_qtd; qtd; qtd = EHCI_ADDR2QTD(qtd->hw.next_qtd)) {
        if (buflen > EHCI_QTD_MAX_XFER_SIZE) {
            xfer_len = EHCI_QTD_MAX_XFER_SIZE;
            buflen -= EHCI_QTD_MAX_XFER_SIZE;
        } else {
            xfer_len = buflen;
            buflen = 0;
        }

        if (urb->ep->ep_desc.bEndpointAddress & 0x80) {
            token = QTD_TOKEN_PID_IN;
        } else {
            token = QTD_TOKEN_PID_OUT;
        }

        token |= QTD_TOKEN_STATUS_ACTIVE |
                 ((uint32_t)EHCI_TUNE_CERR << QTD_TOKEN_CERR_SHIFT) |
                 ((uint32_t)xfer_len << QTD_TOKEN_NBYTES_SHIFT);

        if (buflen == 0) {
            token |= QTD_TOKEN_IOC;
        }

        ehci_qtd_fill(qtd, (uintptr_t)buffer, xfer_len, token);
        buffer += xfer_len;
    }

    flags = usb_osal_enter_critical_section();

    /* update qh first qtd */
    ehci_qtd_bind_urb(first_qtd, urb);
    qh->hw.curr_qtd = qh->first_qtd;
    qh->hw.overlay.next_qtd = qh->first_qtd;
    qh->hw.overlay.token = urb->ep->data_toggle ? QTD_TOKEN_TOGGLE : 0;

    if (!qh->urb) {
        qh->urb = urb;
        ehci_qh_add_head(ehci_periodic_qh_head(bus, urb), qh);
    } else {
        usb_ehci_qh_qtd_flush(qh);
    }

    EHCI_HCOR->usbcmd |= EHCI_USBCMD_PSEN;

    usb_osal_leave_critical_section(flags);
}

static void ehci_urb_waitup(struct usbh_urb *urb)
{
    struct ehci_qh_hw *qh = (struct ehci_qh_hw *)urb->hcpriv;

#ifdef CONFIG_USB_DCACHE_ENABLE
    if (urb->transfer_buffer &&
        ((urb->setup && urb->setup->bmRequestType & 0x80) ||
         (!urb->setup && urb->ep->ep_desc.bEndpointAddress & 0x80)) &&
        urb->errorcode == 0) {
        switch (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes)) {
            case USB_ENDPOINT_TYPE_CONTROL:
                usb_dcache_invalidate((uintptr_t)urb->transfer_buffer, USB_ALIGN_UP(urb->actual_length - 8, CONFIG_USB_ALIGN_SIZE));
                break;
            case USB_ENDPOINT_TYPE_BULK:
            case USB_ENDPOINT_TYPE_INTERRUPT:
                usb_dcache_invalidate((uintptr_t)urb->transfer_buffer, USB_ALIGN_UP(urb->actual_length, CONFIG_USB_ALIGN_SIZE));
                break;

            default:
                break;
        }
    }
#endif

    if (urb->timeout) {
        urb->timeout = 0;
        usb_osal_sem_give(qh->waitsem);
        return;
    }

    if (urb->complete) {
        if (urb->errorcode < 0) {
            urb->complete(urb->arg, urb->errorcode);
        } else {
            urb->complete(urb->arg, urb->actual_length);
        }
    }
}

static void ehci_qh_scan_qtds(struct ehci_qh_hw *qh)
{
    struct ehci_qtd_hw *qtd;

    qtd = EHCI_ADDR2QTD(qh->first_qtd);

    while (qtd) {
        qtd->urb->actual_length += (qtd->length - ((qtd->hw.token & QTD_TOKEN_NBYTES_MASK) >> QTD_TOKEN_NBYTES_SHIFT));

        qtd = EHCI_ADDR2QTD(qtd->hw.next_qtd);
    }
}

static void ehci_check_qh(struct ehci_qh_hw *qh)
{
    struct usbh_urb *urb;
    struct ehci_qtd_hw *qtd;
    uint32_t token;

    qtd = EHCI_ADDR2QTD(qh->first_qtd);
    if (!qtd) {
        return;
    }

    /* The initializer binds the qTDs when arming the QH. */
    urb = qtd->urb;
    if (!urb || urb->errorcode != -USB_ERR_BUSY) {
        return;
    }

    while (qtd) {
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
        usb_dcache_invalidate((uintptr_t)&qtd->hw, CONFIG_USB_EHCI_ALIGN_SIZE);
#endif
        token = qtd->hw.token;

        if (token & QTD_TOKEN_STATUS_ACTIVE) {
            return;
        }

        qtd = EHCI_ADDR2QTD(qtd->hw.next_qtd);
    }

#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
    usb_dcache_invalidate((uintptr_t)&qh->hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif
    urb->ep->data_toggle = (qh->hw.overlay.token & QTD_TOKEN_TOGGLE) != 0;

    if ((token & QTD_TOKEN_STATUS_ERRORS) == 0) {
        urb->errorcode = 0;
    } else {
        if (token & QTD_TOKEN_STATUS_BABBLE) {
            urb->errorcode = -USB_ERR_BABBLE;
            urb->ep->data_toggle = 0;
        } else if (token & (QTD_TOKEN_STATUS_DBERR | QTD_TOKEN_STATUS_XACTERR)) {
            urb->errorcode = -USB_ERR_IO;
        } else if (token & QTD_TOKEN_STATUS_HALTED) {
            urb->errorcode = -USB_ERR_STALL;
            urb->ep->data_toggle = 0;
        }
    }

    ehci_qh_scan_qtds(qh);

    ehci_qh_free_qtds(qh);
    ehci_urb_waitup(urb);
}

static int usbh_reset_port(struct usbh_bus *bus, const uint8_t port)
{
    volatile uint32_t timeout = 0;
    uint32_t regval;

#if defined(CONFIG_USB_EHCI_HPMICRO) && CONFIG_USB_EHCI_HPMICRO
    if ((*(volatile uint32_t *)(bus->hcd.reg_base + 0x224) & 0xc0) == (2 << 6)) { /* Hardcode for hpm */
        EHCI_HCOR->portsc[port - 1] |= (1 << 29);
    } else {
        EHCI_HCOR->portsc[port - 1] &= ~(1 << 29);
    }
#endif
    regval = EHCI_HCOR->portsc[port - 1];
    regval &= ~EHCI_PORTSC_PE;
    regval |= EHCI_PORTSC_RESET;
    EHCI_HCOR->portsc[port - 1] = regval;
    usb_osal_msleep(55);

    EHCI_HCOR->portsc[port - 1] &= ~EHCI_PORTSC_RESET;
    while ((EHCI_HCOR->portsc[port - 1] & EHCI_PORTSC_RESET) != 0) {
        usb_osal_msleep(1);
        timeout++;
        if (timeout > 100) {
            return -USB_ERR_TIMEOUT;
        }
    }

    return 0;
}

static void ehci_periodic_list_init(struct usbh_bus *bus)
{
    struct ehci_qh_hw *head = g_periodic_qh_head[bus->hcd.hcd_id];

    memset(head, 0, sizeof(g_periodic_qh_head[bus->hcd.hcd_id]));
    for (uint32_t i = 0; i < EHCI_PERIODIC_QH_NUM; i++) {
        head[i].hw.hlp = i ? QH_HLP_QH(&head[i - 1]) : QH_HLP_END;
        head[i].hw.overlay.next_qtd = QTD_LIST_END;
        head[i].hw.overlay.alt_next_qtd = QTD_LIST_END;
        head[i].hw.overlay.token = QTD_TOKEN_STATUS_HALTED;
        head[i].first_qtd = QTD_LIST_END;

        /* Longer periods share the shorter-period suffix. */
        for (uint32_t j = (1U << i) - 1; j < CONFIG_USB_EHCI_FRAME_LIST_SIZE; j += 1U << i) {
            g_framelist[bus->hcd.hcd_id][j] = QH_HLP_QH(&head[i]);
        }
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
        usb_dcache_clean((uintptr_t)&head[i].hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif
    }
#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
    usb_dcache_clean((uintptr_t)g_framelist[bus->hcd.hcd_id], sizeof(uint32_t) * CONFIG_USB_EHCI_FRAME_LIST_SIZE);
#endif
}

extern void usb_hc_low_level_init(struct usbh_bus *bus);
extern void usb_hc_low_level_deinit(struct usbh_bus *bus);

__WEAK void usb_hc_low_level2_init(struct usbh_bus *bus)
{
    (void)bus;
}

int usb_hc_init(struct usbh_bus *bus)
{
    struct ehci_qh_hw *qh;
    struct ehci_qtd_hw *qtd;

    volatile uint32_t timeout = 0;
    uint32_t regval;

    bus->hcd.roothub.speed = USB_SPEED_HIGH;

    memset(&g_ehci_hcd[bus->hcd.hcd_id], 0, sizeof(struct ehci_hcd));
    memset(ehci_qh_pool[bus->hcd.hcd_id], 0, sizeof(struct ehci_qh_hw) * CONFIG_USB_EHCI_QH_NUM);
    memset(ehci_qtd_pool[bus->hcd.hcd_id], 0, sizeof(struct ehci_qtd_hw) * CONFIG_USB_EHCI_QTD_NUM);

    for (uint8_t index = 0; index < CONFIG_USB_EHCI_QH_NUM; index++) {
        qh = &ehci_qh_pool[bus->hcd.hcd_id][index];
        if ((uint32_t)&qh->hw % 32) {
            USB_LOG_ERR("struct ehci_qh_hw is not align 32\r\n");
            return -USB_ERR_INVAL;
        }
    }

    for (uint8_t index = 0; index < CONFIG_USB_EHCI_QTD_NUM; index++) {
        qtd = &ehci_qtd_pool[bus->hcd.hcd_id][index];
        if ((uint32_t)&qtd->hw % 32) {
            USB_LOG_ERR("struct ehci_qtd_hw is not align 32\r\n");
            return -USB_ERR_INVAL;
        }
    }

    g_ehci_hcd[bus->hcd.hcd_id].iaad_sem = usb_osal_sem_create(0);
    USB_ASSERT(g_ehci_hcd[bus->hcd.hcd_id].iaad_sem != NULL);
    g_ehci_hcd[bus->hcd.hcd_id].iaad_mutex = usb_osal_mutex_create();
    USB_ASSERT(g_ehci_hcd[bus->hcd.hcd_id].iaad_mutex != NULL);

    for (uint8_t index = 0; index < CONFIG_USB_EHCI_QH_NUM; index++) {
        qh = &ehci_qh_pool[bus->hcd.hcd_id][index];
        qh->waitsem = usb_osal_sem_create(0);
        USB_ASSERT(qh->waitsem != NULL);
    }

    memset(&g_async_qh_head[bus->hcd.hcd_id], 0, sizeof(struct ehci_qh_hw));
    g_async_qh_head[bus->hcd.hcd_id].hw.hlp = QH_HLP_QH(&g_async_qh_head[bus->hcd.hcd_id]);
    g_async_qh_head[bus->hcd.hcd_id].hw.epchar = QH_EPCHAR_H;
    g_async_qh_head[bus->hcd.hcd_id].hw.overlay.next_qtd = QTD_LIST_END;
    g_async_qh_head[bus->hcd.hcd_id].hw.overlay.alt_next_qtd = QTD_LIST_END;
    g_async_qh_head[bus->hcd.hcd_id].hw.overlay.token = QTD_TOKEN_STATUS_HALTED;
    g_async_qh_head[bus->hcd.hcd_id].first_qtd = QTD_LIST_END;

    ehci_periodic_list_init(bus);

#if defined(CONFIG_USB_EHCI_DESC_DCACHE_ENABLE)
    usb_dcache_clean((uintptr_t)&g_async_qh_head[bus->hcd.hcd_id].hw, USB_ALIGN_UP(sizeof(struct ehci_qh), CONFIG_USB_EHCI_ALIGN_SIZE));
#endif

    usb_hc_low_level_init(bus);

    USB_LOG_INFO("EHCI HCIVERSION:0x%04x\r\n", (unsigned int)EHCI_HCCR->hciversion);
    USB_LOG_INFO("EHCI HCSPARAMS:0x%06x\r\n", (unsigned int)EHCI_HCCR->hcsparams);
    USB_LOG_INFO("EHCI HCCPARAMS:0x%04x\r\n", (unsigned int)EHCI_HCCR->hccparams);

    g_ehci_hcd[bus->hcd.hcd_id].ppc = (EHCI_HCCR->hcsparams & EHCI_HCSPARAMS_PPC) ? true : false;
    g_ehci_hcd[bus->hcd.hcd_id].n_ports = (EHCI_HCCR->hcsparams & EHCI_HCSPARAMS_NPORTS_MASK) >> EHCI_HCSPARAMS_NPORTS_SHIFT;
    g_ehci_hcd[bus->hcd.hcd_id].n_cc = (EHCI_HCCR->hcsparams & EHCI_HCSPARAMS_NCC_MASK) >> EHCI_HCSPARAMS_NCC_SHIFT;
    g_ehci_hcd[bus->hcd.hcd_id].n_pcc = (EHCI_HCCR->hcsparams & EHCI_HCSPARAMS_NPCC_MASK) >> EHCI_HCSPARAMS_NPCC_SHIFT;
    g_ehci_hcd[bus->hcd.hcd_id].has_tt = g_ehci_hcd[bus->hcd.hcd_id].n_cc ? false : true;
    g_ehci_hcd[bus->hcd.hcd_id].hcor_offset = EHCI_HCCR->caplength;

    USB_LOG_INFO("EHCI ppc:%u, n_ports:%u, n_cc:%u, n_pcc:%u\r\n",
                 g_ehci_hcd[bus->hcd.hcd_id].ppc,
                 g_ehci_hcd[bus->hcd.hcd_id].n_ports,
                 g_ehci_hcd[bus->hcd.hcd_id].n_cc,
                 g_ehci_hcd[bus->hcd.hcd_id].n_pcc);

    EHCI_HCOR->usbcmd &= ~EHCI_USBCMD_RUN;
    usb_osal_msleep(2);
    EHCI_HCOR->usbcmd |= EHCI_USBCMD_HCRESET;
    while (EHCI_HCOR->usbcmd & EHCI_USBCMD_HCRESET) {
        usb_osal_msleep(1);
        timeout++;
        if (timeout > 100) {
            return -USB_ERR_TIMEOUT;
        }
    }

    EHCI_HCOR->usbintr = 0;
    EHCI_HCOR->usbsts = EHCI_HCOR->usbsts;

    usb_hc_low_level2_init(bus);

    /* Set the Current Asynchronous List Address. */
    EHCI_HCOR->asynclistaddr = EHCI_PTR2ADDR(&g_async_qh_head[bus->hcd.hcd_id]);
    /* Set the Periodic Frame List Base Address. */
    EHCI_HCOR->periodiclistbase = EHCI_PTR2ADDR(g_framelist[bus->hcd.hcd_id]);

    regval = EHCI_HCOR->usbcmd;
    regval &= ~(EHCI_USBCMD_ITHRE_MASK | EHCI_USBCMD_FLSIZE_MASK);
#if CONFIG_USB_EHCI_FRAME_LIST_SIZE == 1024
    regval |= EHCI_USBCMD_FLSIZE_1024;
#elif CONFIG_USB_EHCI_FRAME_LIST_SIZE == 512
    regval |= EHCI_USBCMD_FLSIZE_512;
#elif CONFIG_USB_EHCI_FRAME_LIST_SIZE == 256
    regval |= EHCI_USBCMD_FLSIZE_256;
#else
#error Unsupported frame size list size
#endif

#if !defined(CONFIG_USB_EHCI_HPMICRO) || !CONFIG_USB_EHCI_HPMICRO
    regval |= EHCI_USBCMD_ITHRE_1MF;
#endif
    regval |= EHCI_USBCMD_ASEN;
    regval |= EHCI_USBCMD_PSEN;
    regval |= EHCI_USBCMD_RUN;
    EHCI_HCOR->usbcmd = regval;

#ifdef CONFIG_USB_EHCI_CONFIGFLAG
    EHCI_HCOR->configflag = EHCI_CONFIGFLAG;
#endif
    /* Wait for the EHCI to run (no longer report halted) */
    timeout = 0;
    while (EHCI_HCOR->usbsts & EHCI_USBSTS_HALTED) {
        usb_osal_msleep(1);
        timeout++;
        if (timeout > 100) {
            return -USB_ERR_TIMEOUT;
        }
    }

    if (g_ehci_hcd[bus->hcd.hcd_id].ppc) {
        for (uint8_t port = 0; port < g_ehci_hcd[bus->hcd.hcd_id].n_ports; port++) {
            regval = EHCI_HCOR->portsc[port];
            regval |= EHCI_PORTSC_PP;
            regval &= ~(EHCI_PORTSC_CSC | EHCI_PORTSC_PEC | EHCI_PORTSC_OCC);
            EHCI_HCOR->portsc[port] = regval;
        }
    }

    if (g_ehci_hcd[bus->hcd.hcd_id].has_tt) {
#ifdef CONFIG_USB_EHCI_WITH_OHCI
        USB_LOG_INFO("EHCI uses tt for ls/fs device, so cannot enable this macro\r\n");
        return -USB_ERR_INVAL;
#endif
    }

    if (g_ehci_hcd[bus->hcd.hcd_id].has_tt) {
        USB_LOG_INFO("EHCI uses tt for ls/fs device\r\n");
    } else {
#ifdef CONFIG_USB_EHCI_WITH_OHCI
        USB_LOG_INFO("EHCI uses companion controller for ls/fs device\r\n");
        ohci_init(bus);
#else
        USB_LOG_WRN("Do not enable companion controller, you should use a hub to support ls/fs device\r\n");
#endif
    }

    /* Enable EHCI interrupts. */
    EHCI_HCOR->usbintr = EHCI_USBIE_INT | EHCI_USBIE_ERR | EHCI_USBIE_PCD | EHCI_USBIE_FATAL | EHCI_USBIE_IAA;
    return 0;
}

int usb_hc_deinit(struct usbh_bus *bus)
{
    struct ehci_qh_hw *qh;

    volatile uint32_t timeout = 0;
    uint32_t regval;

    EHCI_HCOR->usbintr = 0;

    regval = EHCI_HCOR->usbcmd;
    regval &= ~EHCI_USBCMD_ASEN;
    regval &= ~EHCI_USBCMD_PSEN;
    regval &= ~EHCI_USBCMD_RUN;
    EHCI_HCOR->usbcmd = regval;

    while ((EHCI_HCOR->usbsts & (EHCI_USBSTS_PSS | EHCI_USBSTS_ASS)) || ((EHCI_HCOR->usbsts & EHCI_USBSTS_HALTED) == 0)) {
        usb_osal_msleep(1);
        timeout++;
        if (timeout > 100) {
            return -USB_ERR_TIMEOUT;
        }
    }

    if (g_ehci_hcd[bus->hcd.hcd_id].ppc) {
        for (uint8_t port = 0; port < g_ehci_hcd[bus->hcd.hcd_id].n_ports; port++) {
            regval = EHCI_HCOR->portsc[port];
            regval &= ~EHCI_PORTSC_PP;
            EHCI_HCOR->portsc[port] = regval;
        }
    }

#ifdef CONFIG_USB_EHCI_CONFIGFLAG
    EHCI_HCOR->configflag = 0;
#endif

    EHCI_HCOR->usbsts = EHCI_HCOR->usbsts;
    EHCI_HCOR->usbcmd |= EHCI_USBCMD_HCRESET;

    for (uint8_t index = 0; index < CONFIG_USB_EHCI_QH_NUM; index++) {
        qh = &ehci_qh_pool[bus->hcd.hcd_id][index];
        usb_osal_sem_delete(qh->waitsem);
    }
    usb_osal_sem_delete(g_ehci_hcd[bus->hcd.hcd_id].iaad_sem);
    usb_osal_mutex_delete(g_ehci_hcd[bus->hcd.hcd_id].iaad_mutex);

#ifdef CONFIG_USB_EHCI_WITH_OHCI
    ohci_deinit(bus);
#endif

    usb_hc_low_level_deinit(bus);
    return 0;
}

uint16_t usbh_get_frame_number(struct usbh_bus *bus)
{
#ifdef CONFIG_USB_EHCI_WITH_OHCI
    if (EHCI_HCOR->portsc[0] & EHCI_PORTSC_OWNER) {
        return ohci_get_frame_number(bus);
    }
#endif

    return (((EHCI_HCOR->frindex & EHCI_FRINDEX_MASK) >> 3) & 0x3ff);
}

int usbh_roothub_control(struct usbh_bus *bus, struct usb_setup_packet *setup, uint8_t *buf)
{
    uint8_t nports;
    uint8_t port;
    uint32_t temp, status;

    nports = g_ehci_hcd[bus->hcd.hcd_id].n_ports;

    port = setup->wIndex;

    if ((setup->bmRequestType & USB_REQUEST_RECIPIENT_MASK) == USB_REQUEST_RECIPIENT_DEVICE) {
        switch (setup->bRequest) {
            case HUB_REQUEST_CLEAR_FEATURE:
                switch (setup->wValue) {
                    case HUB_FEATURE_HUB_C_LOCALPOWER:
                        break;
                    case HUB_FEATURE_HUB_C_OVERCURRENT:
                        break;
                    default:
                        return -USB_ERR_NOTSUPP;
                }
                break;
            case HUB_REQUEST_SET_FEATURE:
                switch (setup->wValue) {
                    case HUB_FEATURE_HUB_C_LOCALPOWER:
                        break;
                    case HUB_FEATURE_HUB_C_OVERCURRENT:
                        break;
                    default:
                        return -USB_ERR_NOTSUPP;
                }
                break;
            case HUB_REQUEST_GET_DESCRIPTOR:
                break;
            case HUB_REQUEST_GET_STATUS:
                memset(buf, 0, 4);
                break;
            default:
                break;
        }
    } else if ((setup->bmRequestType & USB_REQUEST_RECIPIENT_MASK) == USB_REQUEST_RECIPIENT_OTHER) {
        if (!port || port > nports) {
            return -USB_ERR_INVAL;
        }
#ifdef CONFIG_USB_EHCI_WITH_OHCI
        temp = EHCI_HCOR->portsc[port - 1];

        if (temp & EHCI_PORTSC_OWNER) {
            return ohci_roothub_control(bus, setup, buf);
        }

        if ((temp & EHCI_PORTSC_LSTATUS_MASK) == EHCI_PORTSC_LSTATUS_KSTATE) {
            EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_OWNER;

            while (!(EHCI_HCOR->portsc[port - 1] & EHCI_PORTSC_OWNER)) {
            }
            USB_LOG_INFO("Switch port %u to OHCI\r\n", port);
            return ohci_roothub_control(bus, setup, buf);
        }
#endif
        switch (setup->bRequest) {
            case HUB_REQUEST_CLEAR_FEATURE:
                switch (setup->wValue) {
                    case HUB_PORT_FEATURE_ENABLE:
                        EHCI_HCOR->portsc[port - 1] &= ~EHCI_PORTSC_PE;
                        break;
                    case HUB_PORT_FEATURE_SUSPEND:
                        EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_RESUME;
                        usb_osal_msleep(20);
                        EHCI_HCOR->portsc[port - 1] &= ~EHCI_PORTSC_RESUME;
                        while (EHCI_HCOR->portsc[port - 1] & EHCI_PORTSC_RESUME) {
                        }

                        temp = EHCI_HCOR->usbcmd;
                        temp |= EHCI_USBCMD_ASEN;
                        temp |= EHCI_USBCMD_PSEN;
                        temp |= EHCI_USBCMD_RUN;
                        EHCI_HCOR->usbcmd = temp;

                        while ((EHCI_HCOR->usbcmd & EHCI_USBCMD_RUN) == 0) {
                        }

                    case HUB_PORT_FEATURE_C_SUSPEND:
                        break;
                    case HUB_PORT_FEATURE_POWER:
                        EHCI_HCOR->portsc[port - 1] &= ~EHCI_PORTSC_PP;
                        break;
                    case HUB_PORT_FEATURE_C_CONNECTION:
                        EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_CSC;
                        break;
                    case HUB_PORT_FEATURE_C_ENABLE:
                        EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_PEC;
                        break;
                    case HUB_PORT_FEATURE_C_OVER_CURREN:
                        EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_OCC;
                        break;
                    case HUB_PORT_FEATURE_C_RESET:
                        break;
                    default:
                        return -USB_ERR_NOTSUPP;
                }
                break;
            case HUB_REQUEST_SET_FEATURE:
                switch (setup->wValue) {
                    case HUB_PORT_FEATURE_SUSPEND:
                        temp = EHCI_HCOR->usbcmd;
                        temp &= ~EHCI_USBCMD_ASEN;
                        temp &= ~EHCI_USBCMD_PSEN;
                        temp &= ~EHCI_USBCMD_RUN;
                        EHCI_HCOR->usbcmd = temp;

                        while (EHCI_HCOR->usbcmd & EHCI_USBCMD_RUN) {
                        }

                        EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_SUSPEND;
                        while ((EHCI_HCOR->portsc[port - 1] & EHCI_PORTSC_SUSPEND) == 0) {
                        }
                        break;
                    case HUB_PORT_FEATURE_POWER:
                        EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_PP;
                        break;
                    case HUB_PORT_FEATURE_RESET:
                        usbh_reset_port(bus, port);
#ifdef CONFIG_USB_EHCI_WITH_OHCI
                        if (!(EHCI_HCOR->portsc[port - 1] & EHCI_PORTSC_PE)) {
                            EHCI_HCOR->portsc[port - 1] |= EHCI_PORTSC_OWNER;

                            while (!(EHCI_HCOR->portsc[port - 1] & EHCI_PORTSC_OWNER)) {
                            }

                            USB_LOG_INFO("Switch port %u to OHCI\r\n", port);
                            return -USB_ERR_NOTSUPP;
                        }
#endif
                        break;

                    default:
                        return -USB_ERR_NOTSUPP;
                }
                break;
            case HUB_REQUEST_GET_STATUS:
                temp = EHCI_HCOR->portsc[port - 1];

                status = 0;
                if (temp & EHCI_PORTSC_CSC) {
                    status |= (1 << HUB_PORT_FEATURE_C_CONNECTION);
                }
                if (temp & EHCI_PORTSC_PEC) {
                    status |= (1 << HUB_PORT_FEATURE_C_ENABLE);
                }
                if (temp & EHCI_PORTSC_OCC) {
                    status |= (1 << HUB_PORT_FEATURE_C_OVER_CURREN);
                }

                if (temp & EHCI_PORTSC_CCS) {
                    status |= (1 << HUB_PORT_FEATURE_CONNECTION);
                }
                if (temp & EHCI_PORTSC_PE) {
                    status |= (1 << HUB_PORT_FEATURE_ENABLE);

                    if (usbh_get_port_speed(bus, port) == USB_SPEED_LOW) {
                        status |= (1 << HUB_PORT_FEATURE_LOWSPEED);
                    } else if (usbh_get_port_speed(bus, port) == USB_SPEED_HIGH) {
                        status |= (1 << HUB_PORT_FEATURE_HIGHSPEED);
                    }
                }
                if (temp & EHCI_PORTSC_SUSPEND) {
                    status |= (1 << HUB_PORT_FEATURE_SUSPEND);
                }
                if (temp & EHCI_PORTSC_OCA) {
                    status |= (1 << HUB_PORT_FEATURE_OVERCURRENT);
                }
                if (temp & EHCI_PORTSC_RESET) {
                    status |= (1 << HUB_PORT_FEATURE_RESET);
                }
                if (temp & EHCI_PORTSC_PP || !(EHCI_HCCR->hcsparams & EHCI_HCSPARAMS_PPC)) {
                    status |= (1 << HUB_PORT_FEATURE_POWER);
                }
                memcpy(buf, &status, 4);
                break;
            default:
                break;
        }
    }
    return 0;
}

int usbh_submit_urb(struct usbh_urb *urb)
{
    struct ehci_qh_hw *qh;
    struct ehci_qtd_hw *first_qtd;
    size_t flags;
    int ret = 0;
    struct usbh_hub *hub;
    struct usbh_hubport *hport;
    struct usbh_bus *bus;
    uint32_t timeout;
    uint32_t qtd_count;
    uint8_t ep_type;

    if (!urb || !urb->hport || !urb->ep || !urb->hport->bus) {
        return -USB_ERR_INVAL;
    }

#ifdef CONFIG_USB_DCACHE_ENABLE
    USB_ASSERT_MSG(!((uintptr_t)urb->setup % CONFIG_USB_ALIGN_SIZE) &&
                       !((uintptr_t)urb->transfer_buffer % CONFIG_USB_ALIGN_SIZE),
                   "urb->setup or urb->transfer_buffer is not aligned %d", CONFIG_USB_ALIGN_SIZE);
#endif
    bus = urb->hport->bus;

    /* find active hubport in roothub */
    hport = urb->hport;
    hub = urb->hport->parent;
    while (!hub->is_roothub) {
        hport = hub->parent;
        hub = hub->parent->parent;
    }

#ifdef CONFIG_USB_EHCI_WITH_OHCI
    if (EHCI_HCOR->portsc[hport->port - 1] & EHCI_PORTSC_OWNER) {
        return ohci_submit_urb(urb);
    }
#endif

    ep_type = USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes);

    flags = usb_osal_enter_critical_section();
    if (!urb->hport->connected || !(EHCI_HCOR->portsc[hport->port - 1] & EHCI_PORTSC_CCS)) {
        usb_osal_leave_critical_section(flags);
        return -USB_ERR_NOTCONN;
    }

    if (urb->errorcode == -USB_ERR_BUSY ||
        (ep_type == USB_ENDPOINT_TYPE_ISOCHRONOUS && urb->hcpriv)) {
        usb_osal_leave_critical_section(flags);
        return -USB_ERR_BUSY;
    }

    qh = (struct ehci_qh_hw *)urb->hcpriv;
    if (ep_type != USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        if (!qh) {
            qh = ehci_qh_alloc(bus);
            if (!qh) {
                urb->errorcode = -USB_ERR_NOMEM;
                usb_osal_leave_critical_section(flags);
                return -USB_ERR_NOMEM;
            }
        }

        if (ep_type == USB_ENDPOINT_TYPE_CONTROL) {
            qtd_count = urb->setup->wLength ? 3 : 2;
        } else {
            qtd_count = urb->transfer_buffer_length ? (urb->transfer_buffer_length - 1) / EHCI_QTD_MAX_XFER_SIZE + 1 : 1;
        }
        first_qtd = ehci_qtd_alloc_list(bus, qtd_count);
        if (!first_qtd) {
            if (!urb->hcpriv) {
                ehci_qh_free(qh);
            }
            urb->errorcode = -USB_ERR_NOMEM;
            usb_osal_leave_critical_section(flags);
            return -USB_ERR_NOMEM;
        }
        qh->first_qtd = EHCI_PTR2ADDR(first_qtd);
        qh->is_timeout = false;

        urb->hcpriv = qh;
    }

    urb->errorcode = -USB_ERR_BUSY;
    urb->actual_length = 0;

    timeout = urb->timeout;

    usb_osal_leave_critical_section(flags);

    if (urb->setup) {
        usb_dcache_clean((uintptr_t)urb->setup, USB_ALIGN_UP(sizeof(struct usb_setup_packet), CONFIG_USB_ALIGN_SIZE));
    }

    if (urb->transfer_buffer) {
        if ((urb->setup && urb->setup->bmRequestType & 0x80) ||
            (!urb->setup && urb->ep->ep_desc.bEndpointAddress & 0x80)) {
            usb_dcache_invalidate((uintptr_t)urb->transfer_buffer, USB_ALIGN_UP(urb->transfer_buffer_length, CONFIG_USB_ALIGN_SIZE));
        } else {
            usb_dcache_clean((uintptr_t)urb->transfer_buffer, USB_ALIGN_UP(urb->transfer_buffer_length, CONFIG_USB_ALIGN_SIZE));
        }
    }

    switch (ep_type) {
        case USB_ENDPOINT_TYPE_CONTROL:
            ehci_control_urb_init(bus, urb, urb->setup, urb->transfer_buffer, urb->transfer_buffer_length);
            break;
        case USB_ENDPOINT_TYPE_BULK:
            ehci_bulk_urb_init(bus, urb, urb->transfer_buffer, urb->transfer_buffer_length);
            break;
        case USB_ENDPOINT_TYPE_INTERRUPT:
            ehci_intr_urb_init(bus, urb, urb->transfer_buffer, urb->transfer_buffer_length);
            break;
        case USB_ENDPOINT_TYPE_ISOCHRONOUS:
#ifdef CONFIG_USB_EHCI_ISO
            return ehci_iso_urb_init(bus, urb);
#else
            USB_ASSERT_MSG(0, "Do not support iso transfer");
#endif
            break;
        default:
            ret = -USB_ERR_NOTSUPP;
            break;
    }

    if (timeout > 0) {
        ret = usb_osal_sem_take(qh->waitsem, timeout);
        if (ret < 0) {
            goto errout_timeout;
        }
        ret = urb->errorcode;
    }
    return ret;
errout_timeout:
    qh->is_timeout = true;
    usbh_kill_urb(urb);
    return ret;
}

int usbh_kill_urb(struct usbh_urb *urb)
{
    struct ehci_qh_hw *qh;
    struct usbh_bus *bus;
    size_t flags;
    uint8_t ep_type;
    bool need_iaad_lock;
    bool need_waitup = false;
    int ret = 0;

    if (!urb || !urb->hport || !urb->ep || !urb->hport->bus) {
        return -USB_ERR_INVAL;
    }

    bus = urb->hport->bus;

#ifdef CONFIG_USB_EHCI_WITH_OHCI
    if (EHCI_HCOR->portsc[urb->hport->port - 1] & EHCI_PORTSC_OWNER) {
        return ohci_kill_urb(urb);
    }
#endif

    ep_type = USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes);
    need_iaad_lock = ep_type != USB_ENDPOINT_TYPE_ISOCHRONOUS;
    if (need_iaad_lock) {
        ret = usb_osal_mutex_take(g_ehci_hcd[bus->hcd.hcd_id].iaad_mutex);
        if (ret < 0) {
            return ret;
        }
    }

    flags = usb_osal_enter_critical_section();
    if (!urb->hcpriv) {
        ret = -USB_ERR_INVAL;
        goto out;
    }

    EHCI_HCOR->usbcmd &= ~(EHCI_USBCMD_PSEN | EHCI_USBCMD_ASEN);
    if (ep_type == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
#ifdef CONFIG_USB_EHCI_ISO
        ehci_kill_iso_urb(bus, urb);
#else
        ret = -USB_ERR_NOTSUPP;
#endif
        EHCI_HCOR->usbcmd |= EHCI_USBCMD_PSEN | EHCI_USBCMD_ASEN;
        goto out;
    }

    qh = (struct ehci_qh_hw *)urb->hcpriv;
    if (ep_type == USB_ENDPOINT_TYPE_CONTROL || ep_type == USB_ENDPOINT_TYPE_BULK) {
        ehci_qh_remove(&g_async_qh_head[bus->hcd.hcd_id], qh);
    } else {
        ehci_qh_remove(ehci_periodic_qh_head(bus, urb), qh);
    }

    /* URB is not completed yet */
    if (urb->errorcode == -USB_ERR_BUSY) {
        urb->errorcode = -USB_ERR_SHUTDOWN;
        need_waitup = true;
    }
    EHCI_HCOR->usbcmd |= EHCI_USBCMD_PSEN | EHCI_USBCMD_ASEN;

    if (need_iaad_lock) {
        usb_osal_sem_reset(g_ehci_hcd[bus->hcd.hcd_id].iaad_sem);
        EHCI_HCOR->usbcmd |= EHCI_USBCMD_IAAD;
        usb_osal_leave_critical_section(flags);

        ret = usb_osal_sem_take(g_ehci_hcd[bus->hcd.hcd_id].iaad_sem, USB_OSAL_WAITING_FOREVER);
        flags = usb_osal_enter_critical_section();
        if (ret < 0) {
            goto out;
        }
    }

    /* URB is timed out */
    if (qh->is_timeout) {
        urb->timeout = 0;
        usb_osal_sem_reset(qh->waitsem);
    } else if (need_waitup) {
        ehci_urb_waitup(urb);
    }
    ehci_qh_free(qh);

out:
    usb_osal_leave_critical_section(flags);
    if (need_iaad_lock) {
        usb_osal_mutex_give(g_ehci_hcd[bus->hcd.hcd_id].iaad_mutex);
    }
    return ret;
}

static void ehci_scan_async_list(struct usbh_bus *bus)
{
    struct ehci_qh_hw *qh;

    qh = EHCI_ADDR2QH(g_async_qh_head[bus->hcd.hcd_id].hw.hlp);
    while ((qh != &g_async_qh_head[bus->hcd.hcd_id]) && qh) {
        if (qh->urb) {
            ehci_check_qh(qh);
        }
        qh = EHCI_ADDR2QH(qh->hw.hlp);
    }
}

static void ehci_scan_periodic_list(struct usbh_bus *bus)
{
    struct ehci_qh_hw *qh = &g_periodic_qh_head[bus->hcd.hcd_id][EHCI_PERIODIC_QH_NUM - 1];

    /* The longest-period chain contains every periodic QH once. */
    while (qh) {
        if (qh->urb) {
            ehci_check_qh(qh);
        }
        qh = EHCI_ADDR2QH(qh->hw.hlp);
    }
}

void USBH_IRQHandler(uint8_t busid)
{
    uint32_t usbsts;
    struct usbh_bus *bus;

    bus = &g_usbhost_bus[busid];

    usbsts = EHCI_HCOR->usbsts & EHCI_HCOR->usbintr;
    EHCI_HCOR->usbsts = usbsts;

    if (usbsts & EHCI_USBSTS_INT) {
        ehci_scan_async_list(bus);
        ehci_scan_periodic_list(bus);
#ifdef CONFIG_USB_EHCI_ISO
        ehci_scan_isochronous_list(bus);
#endif
    }

    if (usbsts & EHCI_USBSTS_ERR) {
        ehci_scan_async_list(bus);
        ehci_scan_periodic_list(bus);
#ifdef CONFIG_USB_EHCI_ISO
        ehci_scan_isochronous_list(bus);
#endif
    }

    if (usbsts & EHCI_USBSTS_PCD) {
        for (int port = 0; port < g_ehci_hcd[bus->hcd.hcd_id].n_ports; port++) {
            uint32_t portsc = EHCI_HCOR->portsc[port];

            if (portsc & EHCI_PORTSC_CSC) {
                if ((portsc & EHCI_PORTSC_CCS) == EHCI_PORTSC_CCS) {
                } else {
#if defined(CONFIG_USB_EHCI_NXP)
                    /* kUSB_ControllerEhci0 and kUSB_ControllerEhci1*/
                    extern void USB_EhcihostPhyDisconnectDetectCmd(uint8_t controllerId, uint8_t enable);
                    USB_EhcihostPhyDisconnectDetectCmd(2 + busid, 0);
#endif
                }
                bus->hcd.roothub.int_buffer[0] |= (1 << (port + 1));
                usbh_hub_thread_wakeup(&bus->hcd.roothub);
            }
        }
    }

    if (usbsts & EHCI_USBSTS_IAA) {
        usb_osal_sem_give(g_ehci_hcd[bus->hcd.hcd_id].iaad_sem);
    }

    if (usbsts & EHCI_USBSTS_FATAL) {
    }
}

#if defined(CONFIG_USBHOST_MULT_HC)
struct usbh_hc_driver ehci_hc_driver = {
    .driver_name = "ehci_hcd",
    .driver_desc = "EHCI Host Controller",
    .init = usb_hc_init,
    .deinit = usb_hc_deinit,
    .get_frame_number = usbh_get_frame_number,
    .roothub_control = usbh_roothub_control,
    .submit_urb = usbh_submit_urb,
    .kill_urb = usbh_kill_urb,
    .irq_handler = USBH_IRQHandler,
};
#endif
