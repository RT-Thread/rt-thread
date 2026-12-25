/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_hub.h"
#include "usb_dwc2_reg.h"
#include "usb_dwc2_param.h"

#define USB_OTG_GLB     ((DWC2_GlobalTypeDef *)(bus->hcd.reg_base))
#define USB_OTG_PCGCCTL *(__IO uint32_t *)((uint32_t)bus->hcd.reg_base + USB_OTG_PCGCCTL_BASE)
#define USB_OTG_HPRT    *(__IO uint32_t *)((uint32_t)bus->hcd.reg_base + USB_OTG_HOST_PORT_BASE)
#define USB_OTG_HOST    ((DWC2_HostTypeDef *)(bus->hcd.reg_base + USB_OTG_HOST_BASE))
#define USB_OTG_HC(i)   ((DWC2_HostChannelTypeDef *)(bus->hcd.reg_base + USB_OTG_HOST_CHANNEL_BASE + ((i)*USB_OTG_HOST_CHANNEL_SIZE)))

struct dwc2_chan {
    usb_dlist_t list;
    uint16_t start_frame;
    bool start_frame_valid;
    bool split_requeue;
    uint8_t ep0_state;
    uint16_t num_packets;
    uint32_t xferlen;
    uint8_t chidx;
    bool inuse;
    bool is_timeout;
    bool do_ssplit;
    bool do_csplit;
    uint8_t hub_addr;
    uint8_t hub_port;
    uint16_t ssplit_frame;
    uint16_t csplit_frame;
    usb_osal_sem_t waitsem;
    struct usbh_urb *urb;
};

struct dwc2_hcd {
    volatile bool port_csc;
    volatile bool port_pec;
    volatile bool port_occ;
    struct dwc2_hw_params hw_params;
    struct dwc2_user_params user_params;
    usb_dlist_t intr_list;
    usb_dlist_t iso_list;
    uint16_t sof_frame;
    struct dwc2_chan chan_pool[16];
} g_dwc2_hcd[CONFIG_USBHOST_MAX_BUS];

#define DWC2_EP0_STATE_SETUP     0
#define DWC2_EP0_STATE_INDATA    1
#define DWC2_EP0_STATE_OUTDATA   2
#define DWC2_EP0_STATE_INSTATUS  3
#define DWC2_EP0_STATE_OUTSTATUS 4

static inline int dwc2_reset(struct usbh_bus *bus)
{
    volatile uint32_t count = 0U;

    /* Wait for AHB master IDLE state. */
    do {
        if (++count > 200000U) {
            return -1;
        }
    } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_AHBIDL) == 0U);

    /* Core Soft Reset */
    count = 0U;
    USB_OTG_GLB->GRSTCTL |= USB_OTG_GRSTCTL_CSRST;

    if (g_dwc2_hcd[bus->hcd.hcd_id].hw_params.snpsid < 0x4F54420AU) {
        do {
            if (++count > 200000U) {
                USB_ASSERT_MSG(count < 200000U, "DWC2 reset timeout because of incorrect phy config");
                return -1;
            }
        } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_CSRST) == USB_OTG_GRSTCTL_CSRST);
    } else {
        do {
            if (++count > 200000U) {
                USB_ASSERT_MSG(count < 200000U, "DWC2 reset timeout because of incorrect phy config");
                return -1;
            }
        } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_CSRSTDONE) != USB_OTG_GRSTCTL_CSRSTDONE);

        USB_OTG_GLB->GRSTCTL &= ~USB_OTG_GRSTCTL_CSRST;
        USB_OTG_GLB->GRSTCTL |= USB_OTG_GRSTCTL_CSRSTDONE;
    }

    return 0;
}

static inline int dwc2_core_init(struct usbh_bus *bus)
{
    int ret;
    uint32_t regval;

    if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_type == DWC2_PHY_TYPE_PARAM_FS) {
        /* Select FS Embedded PHY */
        USB_OTG_GLB->GUSBCFG |= USB_OTG_GUSBCFG_PHYSEL;
    } else {
        regval = USB_OTG_GLB->GUSBCFG;
        regval &= ~USB_OTG_GUSBCFG_PHYSEL;
        /* disable external vbus source */
        regval &= ~(USB_OTG_GUSBCFG_ULPIEVBUSD | USB_OTG_GUSBCFG_ULPIEVBUSI);
        /* disable ULPI FS/LS */
        regval &= ~(USB_OTG_GUSBCFG_ULPIFSLS | USB_OTG_GUSBCFG_ULPICSM);

        switch (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_type) {
            case DWC2_PHY_TYPE_PARAM_ULPI:
                regval |= USB_OTG_GUSBCFG_ULPI_UTMI_SEL;
                regval &= ~USB_OTG_GUSBCFG_PHYIF16;
                regval &= ~USB_OTG_GUSBCFG_DDR_SEL;

                break;
            case DWC2_PHY_TYPE_PARAM_UTMI:
                regval &= ~USB_OTG_GUSBCFG_ULPI_UTMI_SEL;
                regval &= ~USB_OTG_GUSBCFG_PHYIF16;

                if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_utmi_width == 16) {
                    regval |= USB_OTG_GUSBCFG_PHYIF16;
                }
                break;

            default:
                break;
        }
        USB_OTG_GLB->GUSBCFG = regval;
    }

    /* Reset after a PHY select */
    ret = dwc2_reset(bus);
    return ret;
}

static inline void dwc2_set_mode(struct usbh_bus *bus, uint8_t mode)
{
    USB_OTG_GLB->GUSBCFG &= ~(USB_OTG_GUSBCFG_FHMOD | USB_OTG_GUSBCFG_FDMOD);

    if (mode == USB_OTG_MODE_HOST) {
        USB_OTG_GLB->GUSBCFG |= USB_OTG_GUSBCFG_FHMOD;
    } else if (mode == USB_OTG_MODE_DEVICE) {
        USB_OTG_GLB->GUSBCFG |= USB_OTG_GUSBCFG_FDMOD;
    }

    while (1) {
        if ((USB_OTG_GLB->GINTSTS & 0x1U) == USB_OTG_MODE_HOST) {
            break;
        }
        usb_osal_msleep(10);
    }
}

static inline int dwc2_flush_rxfifo(struct usbh_bus *bus)
{
    volatile uint32_t count = 0U;

    /* Wait for AHB master IDLE state. */
    do {
        if (++count > 200000U) {
            return -1;
        }
    } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_AHBIDL) == 0U);

    count = 0;
    USB_OTG_GLB->GRSTCTL = USB_OTG_GRSTCTL_RXFFLSH;

    do {
        if (++count > 200000U) {
            return -1;
        }
    } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_RXFFLSH) == USB_OTG_GRSTCTL_RXFFLSH);

    return 0;
}

static inline int dwc2_flush_txfifo(struct usbh_bus *bus, uint32_t num)
{
    volatile uint32_t count = 0U;

    /* Wait for AHB master IDLE state. */
    do {
        if (++count > 200000U) {
            return -1;
        }
    } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_AHBIDL) == 0U);

    count = 0;
    USB_OTG_GLB->GRSTCTL = (USB_OTG_GRSTCTL_TXFFLSH | (num << 6));

    do {
        if (++count > 200000U) {
            return -1;
        }
    } while ((USB_OTG_GLB->GRSTCTL & USB_OTG_GRSTCTL_TXFFLSH) == USB_OTG_GRSTCTL_TXFFLSH);

    return 0;
}

static inline void dwc2_drivebus(struct usbh_bus *bus, uint8_t state)
{
    __IO uint32_t hprt0 = 0U;

    hprt0 = USB_OTG_HPRT;

    hprt0 &= ~(USB_OTG_HPRT_PENA | USB_OTG_HPRT_PCDET |
               USB_OTG_HPRT_PENCHNG | USB_OTG_HPRT_POCCHNG);

    if (((hprt0 & USB_OTG_HPRT_PPWR) == 0U) && (state == 1U)) {
        USB_OTG_HPRT = (USB_OTG_HPRT_PPWR | hprt0);
    }
    if (((hprt0 & USB_OTG_HPRT_PPWR) == USB_OTG_HPRT_PPWR) && (state == 0U)) {
        USB_OTG_HPRT = ((~USB_OTG_HPRT_PPWR) & hprt0);
    }
}

static inline uint8_t usbh_get_port_speed(struct usbh_bus *bus, const uint8_t port)
{
    __IO uint32_t hprt0 = 0U;
    uint8_t speed;

    hprt0 = USB_OTG_HPRT;

    speed = (hprt0 & USB_OTG_HPRT_PSPD) >> 17;

    if (speed == HPRT0_PRTSPD_HIGH_SPEED) {
        return USB_SPEED_HIGH;
    } else if (speed == HPRT0_PRTSPD_FULL_SPEED) {
        return USB_SPEED_FULL;
    } else if (speed == HPRT0_PRTSPD_LOW_SPEED) {
        return USB_SPEED_LOW;
    } else {
        return USB_SPEED_UNKNOWN;
    }
}

static int usbh_reset_port(struct usbh_bus *bus, const uint8_t port)
{
    __IO uint32_t hprt0 = 0U;
    volatile uint32_t timeout = 0;

    hprt0 = USB_OTG_HPRT;

    hprt0 &= ~(USB_OTG_HPRT_PENA | USB_OTG_HPRT_PCDET |
               USB_OTG_HPRT_PENCHNG | USB_OTG_HPRT_POCCHNG);

    USB_OTG_HPRT = (USB_OTG_HPRT_PRST | hprt0);
    usb_osal_msleep(100U);
    USB_OTG_HPRT = ((~USB_OTG_HPRT_PRST) & hprt0);
    usb_osal_msleep(10U);

    while (!(USB_OTG_HPRT & USB_OTG_HPRT_PENA)) {
        if (!(USB_OTG_HPRT & USB_OTG_HPRT_PCSTS)) {
            return -USB_ERR_NOTCONN; /* Port not connected */
        }
        timeout++;
        if (timeout > 10) {
            USB_LOG_ERR("Reset port timeout\r\n");
            return -USB_ERR_TIMEOUT;
        }
        usb_osal_msleep(10U);
    }
    return 0;
}

/**
  * @brief  dwc2_get_glb_intstatus: return the global USB interrupt status
  * @retval status
  */
static inline uint32_t dwc2_get_glb_intstatus(struct usbh_bus *bus)
{
    uint32_t tmpreg;

    tmpreg = USB_OTG_GLB->GINTSTS;
    tmpreg &= USB_OTG_GLB->GINTMSK;

    return tmpreg;
}

static void dwc2_halt(struct usbh_bus *bus, uint8_t ch_num)
{
    volatile uint32_t ChannelEna = (USB_OTG_HC(ch_num)->HCCHAR & USB_OTG_HCCHAR_CHENA) >> 31;
    volatile uint32_t count = 0U;
    volatile uint32_t value;

    if (((USB_OTG_GLB->GAHBCFG & USB_OTG_GAHBCFG_DMAEN) == USB_OTG_GAHBCFG_DMAEN) &&
        (ChannelEna == 0U)) {
        return;
    }

    USB_OTG_HC(ch_num)->HCINTMSK = 0;

    value = USB_OTG_HC(ch_num)->HCCHAR;
    value |= USB_OTG_HCCHAR_CHDIS;
    value |= USB_OTG_HCCHAR_CHENA;
    USB_OTG_HC(ch_num)->HCCHAR = value;
    do {
        if (++count > 200000U) {
            USB_ASSERT_MSG(count < 200000U, "Halt channel %u timeout", ch_num);
            break;
        }
    } while (USB_OTG_HC(ch_num)->HCCHAR & USB_OTG_HCCHAR_CHENA);

    USB_OTG_HC(ch_num)->HCINT = USB_OTG_HC(ch_num)->HCINT;
}

/**
 * dwc2_calc_frame_interval() - Calculates the correct frame Interval value for
 * the HFIR register according to PHY type and speed
 *
 * NOTE: The caller can modify the value of the HFIR register only after the
 * Port Enable bit of the Host Port Control and Status register (HPRT.EnaPort)
 * has been set
 */
uint32_t dwc2_calc_frame_interval(struct usbh_bus *bus)
{
    uint32_t usbcfg;
    uint32_t hprt0;
    int clock = 60; /* default value */

    usbcfg = USB_OTG_GLB->GUSBCFG;
    hprt0 = USB_OTG_HPRT;

    if (!(usbcfg & USB_OTG_GUSBCFG_PHYSEL) && (usbcfg & USB_OTG_GUSBCFG_ULPI_UTMI_SEL) &&
        !(usbcfg & USB_OTG_GUSBCFG_PHYIF16))
        clock = 60;
    if ((usbcfg & USB_OTG_GUSBCFG_PHYSEL) && g_dwc2_hcd[bus->hcd.hcd_id].hw_params.fs_phy_type ==
                                                 GHWCFG2_FS_PHY_TYPE_SHARED_ULPI)
        clock = 48;
    if (!(usbcfg & USB_OTG_GUSBCFG_PHYLPCS) && !(usbcfg & USB_OTG_GUSBCFG_PHYSEL) &&
        !(usbcfg & USB_OTG_GUSBCFG_ULPI_UTMI_SEL) && (usbcfg & USB_OTG_GUSBCFG_PHYIF16))
        clock = 30;
    if (!(usbcfg & USB_OTG_GUSBCFG_PHYLPCS) && !(usbcfg & USB_OTG_GUSBCFG_PHYSEL) &&
        !(usbcfg & USB_OTG_GUSBCFG_ULPI_UTMI_SEL) && !(usbcfg & USB_OTG_GUSBCFG_PHYIF16))
        clock = 60;
    if ((usbcfg & USB_OTG_GUSBCFG_PHYLPCS) && !(usbcfg & USB_OTG_GUSBCFG_PHYSEL) &&
        !(usbcfg & USB_OTG_GUSBCFG_ULPI_UTMI_SEL) && (usbcfg & USB_OTG_GUSBCFG_PHYIF16))
        clock = 48;
    if ((usbcfg & USB_OTG_GUSBCFG_PHYSEL) && !(usbcfg & USB_OTG_GUSBCFG_PHYIF16) &&
        g_dwc2_hcd[bus->hcd.hcd_id].hw_params.fs_phy_type == GHWCFG2_FS_PHY_TYPE_SHARED_UTMI)
        clock = 48;
    if ((usbcfg & USB_OTG_GUSBCFG_PHYSEL) &&
        g_dwc2_hcd[bus->hcd.hcd_id].hw_params.fs_phy_type == GHWCFG2_FS_PHY_TYPE_DEDICATED)
        clock = 48;

    if ((hprt0 & USB_OTG_HPRT_PSPD) >> USB_OTG_HPRT_PSPD_Pos == HPRT0_PRTSPD_HIGH_SPEED)
        /* High speed case */
        return 125 * clock - 1;

    /* FS/LS case */
    return 1000 * clock - 1;
}

static inline void dwc2_chan_char_init(struct usbh_bus *bus,
                                       uint8_t ch_num,
                                       uint8_t dev_addr,
                                       uint8_t ep_addr,
                                       uint8_t ep_type,
                                       uint16_t ep_mps,
                                       uint8_t ep_mult,
                                       uint8_t speed)
{
    uint32_t regval;

    /* Program the HCCHAR register */
    regval = (((uint32_t)ep_mps << USB_OTG_HCCHAR_MPSIZ_Pos) & USB_OTG_HCCHAR_MPSIZ) |
             ((((uint32_t)ep_addr & 0x7FU) << USB_OTG_HCCHAR_EPNUM_Pos) & USB_OTG_HCCHAR_EPNUM) |
             (((uint32_t)ep_type << USB_OTG_HCCHAR_EPTYP_Pos) & USB_OTG_HCCHAR_EPTYP) |
             (((uint32_t)ep_mult << USB_OTG_HCCHAR_MC_Pos) & USB_OTG_HCCHAR_MC) |
             (((uint32_t)dev_addr << USB_OTG_HCCHAR_DAD_Pos) & USB_OTG_HCCHAR_DAD);

    if ((ep_addr & 0x80U) == 0x80U) {
        regval |= USB_OTG_HCCHAR_EPDIR;
    }

    /* LS device plugged to HUB */
    if ((speed == USB_SPEED_LOW) && (usbh_get_port_speed(bus, 0) != USB_SPEED_LOW)) {
        regval |= USB_OTG_HCCHAR_LSDEV;
    }

    if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
        regval |= USB_OTG_HCCHAR_ODDFRM;
    }

    USB_OTG_HC((uint32_t)ch_num)->HCCHAR = regval;
}

static inline void dwc2_chan_splt_init(struct usbh_bus *bus, uint8_t ch_num)
{
    struct dwc2_chan *chan;
    uint32_t hcsplt;

    chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[ch_num];

    if (chan->do_ssplit) {
        hcsplt = USB_OTG_HCSPLT_SPLITEN;
        hcsplt |= (chan->hub_addr << USB_OTG_HCSPLT_HUBADDR_Pos);
        hcsplt |= chan->hub_port;

        if (chan->do_csplit) {
            hcsplt |= USB_OTG_HCSPLT_COMPLSPLT;
        } else {
            hcsplt &= ~USB_OTG_HCSPLT_COMPLSPLT;
        }

        USB_OTG_HC((uint32_t)ch_num)->HCSPLT = hcsplt;
    } else {
        USB_OTG_HC((uint32_t)ch_num)->HCSPLT = 0U;
    }
}

static void dwc2_chan_init(struct usbh_bus *bus,
                           uint8_t ch_num,
                           uint8_t dev_addr,
                           uint8_t ep_addr,
                           uint8_t ep_type,
                           uint16_t ep_mps,
                           uint8_t ep_mult,
                           uint8_t speed)
{
    USB_OTG_HC((uint32_t)ch_num)->HCINTMSK = 0U;

    /* Clear old interrupt conditions for this host channel. */
    USB_OTG_HC((uint32_t)ch_num)->HCINT = 0xFFFFFFFFU;

    /* Enable the top level host channel interrupt. */
    USB_OTG_HOST->HAINTMSK |= 1UL << (ch_num & 0xFU);

    dwc2_chan_char_init(bus, ch_num, dev_addr, ep_addr, ep_type, ep_mps, ep_mult, speed);
    dwc2_chan_splt_init(bus, ch_num);
}

static uint32_t dwc2_periodic_xfer_time_us(struct usbh_bus *bus, uint8_t ch_num, uint32_t size, uint16_t num_packets)
{
    struct dwc2_chan *chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[ch_num];
    uint32_t fifo_words;
    uint32_t bits;
    uint32_t xfer_us;

    fifo_words = g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_perio_tx_fifo_size;
    fifo_words -= MIN(fifo_words, USB_OTG_HOST->HPTXSTS & USB_OTG_HPTXSTS_PTXFSAVL);
    size += fifo_words * 4U;
    /* Conservative periodic transfer estimate, including bit stuffing and protocol overhead. */
    bits = (size * 56U + 5U) / 6U;
    if (chan->urb->hport->speed == USB_SPEED_HIGH || chan->do_ssplit) {
        xfer_us = num_packets + (bits * 21U + 9999U) / 10000U;
    } else if (chan->urb->hport->speed == USB_SPEED_FULL) {
        xfer_us = 11U * num_packets + (bits * 84U + 999U) / 1000U;
    } else {
        xfer_us = 68U * num_packets + (bits * 677U + 999U) / 1000U;
    }
    /* Leave time for the final channel register writes. */
    return xfer_us + 2U;
}

static inline void dwc2_chan_transfer(struct usbh_bus *bus, uint8_t ch_num, uint8_t ep_addr, uint8_t *buf, uint32_t size, uint16_t num_packets, uint8_t pid)
{
    __IO uint32_t tmpreg;
    uint8_t is_oddframe;
    uint16_t frame_number;
    struct dwc2_chan *chan;
    uint32_t hfnum;
    uint32_t frame_us = 0;
    uint32_t xfer_us = 0;
    uint32_t remaining_us;
    size_t flags;

    chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[ch_num];
    if (USB_GET_ENDPOINT_TYPE(chan->urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_INTERRUPT ||
        USB_GET_ENDPOINT_TYPE(chan->urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        /* An interrupt OUT CSPLIT only collects the TT handshake. */
        uint32_t wire_len = chan->do_csplit && !(ep_addr & USB_EP_DIR_IN) ? 0U : size;
        xfer_us = dwc2_periodic_xfer_time_us(bus, ch_num, wire_len, num_packets);
        frame_us = chan->urb->hport->speed == USB_SPEED_HIGH || chan->do_ssplit ? 125U : 1000U;
    }

    /* Initialize the HCTSIZn register */
    USB_OTG_HC(ch_num)->HCTSIZ = (size & USB_OTG_HCTSIZ_XFRSIZ) |
                                 (((uint32_t)num_packets << 19) & USB_OTG_HCTSIZ_PKTCNT) |
                                 (((uint32_t)pid << 29) & USB_OTG_HCTSIZ_DPID);

    /* xfer_buff MUST be 32-bits aligned */
    USB_OTG_HC(ch_num)->HCDMA = (uint32_t)buf;

    flags = usb_osal_enter_critical_section();

    chan->split_requeue = false;
    hfnum = USB_OTG_HOST->HFNUM;
    frame_number = hfnum & 0x3FFFU;
    is_oddframe = (frame_number & 0x01U) != 0U ? 0U : 1U;
    if (frame_us) {
        remaining_us = ((hfnum >> 16) * frame_us) / ((USB_OTG_HOST->HFIR & USB_OTG_HFIR_FRIVL) + 1U);
        if (chan->do_csplit && (frame_number != g_dwc2_hcd[bus->hcd.hcd_id].sof_frame || remaining_us <= xfer_us)) {
            /* Let the next SOF check the remaining CSPLIT window. */
            chan->csplit_frame = (frame_number + 1U) & 0x3FFFU;
            chan->split_requeue = true;
            usb_osal_leave_critical_section(flags);
            return;
        }
        if (remaining_us <= xfer_us) {
            frame_number = (frame_number + 1U) & 0x3FFFU;
        }
        if (chan->do_ssplit && !chan->do_csplit && (frame_number & 7U) == 6U) {
            /*
             * USB 2.0 section 11.18.4, item 1, forbids periodic SSPLITs in
             * microframe Y6. The hub's transaction translator (TT) has no
             * downstream periodic budget in Y7, and its response to an
             * SSPLIT in Y6 is undefined.
             *
             * Check the actual target microframe after any deferral.
             * Requeue for Y7 and let the SOF handler schedule the SSPLIT.
             */
            chan->start_frame = (frame_number + 1U) & 0x3FFFU;
            chan->split_requeue = true;
            usb_osal_leave_critical_section(flags);
            return;
        }
        is_oddframe = frame_number & 0x01U;
        if (!chan->do_csplit) {
            /* Base the next interval on the selected wire frame, including deferral. */
            chan->start_frame = (chan->start_frame + ((frame_number - g_dwc2_hcd[bus->hcd.hcd_id].sof_frame) & 0x3FFFU)) & 0x3FFFU;
            if (chan->do_ssplit) {
                chan->ssplit_frame = frame_number;
            }
        }
    }

    /* Enable the channel halt interrupt before starting the transfer. */
    USB_OTG_HC((uint32_t)ch_num)->HCINTMSK = USB_OTG_HCINTMSK_CHHM;

    tmpreg = USB_OTG_HC(ch_num)->HCCHAR;
    tmpreg &= ~(USB_OTG_HCCHAR_CHDIS | USB_OTG_HCCHAR_ODDFRM);
    tmpreg |= USB_OTG_HCCHAR_CHENA | ((uint32_t)is_oddframe << 29);
    USB_OTG_HC(ch_num)->HCCHAR = tmpreg;

    usb_osal_leave_critical_section(flags);
}

static inline void dwc2_chan_enable_csplit(struct usbh_bus *bus, uint8_t ch_num, bool enable)
{
    if (enable) {
        USB_OTG_HC((uint32_t)ch_num)->HCSPLT |= USB_OTG_HCSPLT_COMPLSPLT;
    } else {
        USB_OTG_HC((uint32_t)ch_num)->HCSPLT &= ~USB_OTG_HCSPLT_COMPLSPLT;
    }
}

static int dwc2_chan_alloc(struct usbh_bus *bus)
{
    size_t flags;
    int chidx;

    flags = usb_osal_enter_critical_section();
    for (chidx = 0; chidx < g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels; chidx++) {
        if (!g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].inuse) {
            g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].inuse = true;
            usb_dlist_init(&g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].list);
            usb_osal_leave_critical_section(flags);

            g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].do_ssplit = 0;
            g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].do_csplit = 0;
            return chidx;
        }
    }
    usb_osal_leave_critical_section(flags);
    return -1;
}

static void dwc2_chan_free(struct dwc2_chan *chan)
{
    size_t flags;

    flags = usb_osal_enter_critical_section();
    if (chan->urb) {
        chan->urb->hcpriv = NULL;
        chan->urb = NULL;
    }
    chan->start_frame_valid = false;
    chan->inuse = false;
    usb_osal_leave_critical_section(flags);
}

static uint16_t dwc2_calculate_packet_num(uint32_t input_size, uint8_t ep_addr, uint16_t ep_mps, uint32_t *output_size)
{
    uint16_t num_packets;

    num_packets = (uint16_t)((input_size + ep_mps - 1U) / ep_mps);

    if (num_packets > 0x3FF) {
        num_packets = 0x3FF; // pktcnt 10bits
    }

    if (input_size == 0) {
        num_packets = 1;
    }

    if (ep_addr & 0x80) {
        input_size = num_packets * ep_mps;
    } else {
        input_size = MIN(0x3FF * ep_mps, input_size);
    }

    *output_size = input_size;
    return num_packets;
}

static void dwc2_control_urb_init(struct usbh_bus *bus, uint8_t chidx, struct usbh_urb *urb, struct usb_setup_packet *setup, uint8_t *buffer, uint32_t buflen)
{
    struct dwc2_chan *chan;
    uint32_t datalen;
    uint8_t data_pid;

    chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx];

    /* split buflen with ep mps */
    if (chan->do_ssplit && (chan->ep0_state == DWC2_EP0_STATE_INDATA || chan->ep0_state == DWC2_EP0_STATE_OUTDATA)) {
        if (buflen > USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize)) {
            datalen = USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize);
        } else {
            datalen = buflen;
        }

        if (urb->ep->data_toggle == 0) {
            data_pid = HC_PID_DATA0;
        } else {
            data_pid = HC_PID_DATA1;
        }
    } else {
        datalen = buflen; // buflen = setup->wLength
        data_pid = HC_PID_DATA1;
    }

    if (chan->ep0_state == DWC2_EP0_STATE_SETUP) /* fill setup */
    {
        chan->num_packets = dwc2_calculate_packet_num(8, 0x00, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize), &chan->xferlen);
        dwc2_chan_init(bus,
                       chidx,
                       urb->hport->dev_addr,
                       0x00,
                       USB_ENDPOINT_TYPE_CONTROL,
                       USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                       1,
                       urb->hport->speed);
        dwc2_chan_transfer(bus, chidx, 0x00, (uint8_t *)setup, chan->xferlen, chan->num_packets, HC_PID_SETUP);
    } else if (chan->ep0_state == DWC2_EP0_STATE_INDATA) /* fill in data */
    {
        chan->num_packets = dwc2_calculate_packet_num(datalen, 0x80, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize), &chan->xferlen);
        dwc2_chan_init(bus,
                       chidx,
                       urb->hport->dev_addr,
                       0x80,
                       USB_ENDPOINT_TYPE_CONTROL,
                       USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                       1,
                       urb->hport->speed);
        dwc2_chan_transfer(bus, chidx, 0x80, buffer, chan->xferlen, chan->num_packets, data_pid);
    } else if (chan->ep0_state == DWC2_EP0_STATE_OUTDATA) /* fill out data */
    {
        chan->num_packets = dwc2_calculate_packet_num(datalen, 0x00, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize), &chan->xferlen);
        dwc2_chan_init(bus,
                       chidx,
                       urb->hport->dev_addr,
                       0x00,
                       USB_ENDPOINT_TYPE_CONTROL,
                       USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                       1,
                       urb->hport->speed);
        dwc2_chan_transfer(bus, chidx, 0x00, buffer, chan->xferlen, chan->num_packets, data_pid);
    } else if (chan->ep0_state == DWC2_EP0_STATE_INSTATUS) /* fill in status */
    {
        chan->num_packets = dwc2_calculate_packet_num(0, 0x80, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize), &chan->xferlen);
        dwc2_chan_init(bus,
                       chidx,
                       urb->hport->dev_addr,
                       0x80,
                       USB_ENDPOINT_TYPE_CONTROL,
                       USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                       1,
                       urb->hport->speed);
        dwc2_chan_transfer(bus, chidx, 0x80, NULL, chan->xferlen, chan->num_packets, HC_PID_DATA1);
    } else if (chan->ep0_state == DWC2_EP0_STATE_OUTSTATUS) /* fill out status */
    {
        chan->num_packets = dwc2_calculate_packet_num(0, 0x00, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize), &chan->xferlen);
        dwc2_chan_init(bus,
                       chidx,
                       urb->hport->dev_addr,
                       0x00,
                       USB_ENDPOINT_TYPE_CONTROL,
                       USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                       1,
                       urb->hport->speed);
        dwc2_chan_transfer(bus, chidx, 0x00, NULL, chan->xferlen, chan->num_packets, HC_PID_DATA1);
    }
}

static void dwc2_bulk_intr_urb_init(struct usbh_bus *bus, uint8_t chidx, struct usbh_urb *urb, uint8_t *buffer, uint32_t buflen)
{
    struct dwc2_chan *chan;
    uint32_t datalen;

    chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx];

    if (chan->do_ssplit) {
        if (buflen > USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize)) {
            datalen = USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize);
        } else {
            datalen = buflen;
        }
    } else {
        datalen = buflen;
    }

    if (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_INTERRUPT) {
        datalen = MIN(datalen, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize) * (USB_GET_MULT(urb->ep->ep_desc.wMaxPacketSize) + 1U));
    }

    chan->num_packets = dwc2_calculate_packet_num(datalen, urb->ep->ep_desc.bEndpointAddress, USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize), &chan->xferlen);
    dwc2_chan_init(bus,
                   chidx,
                   urb->hport->dev_addr,
                   urb->ep->ep_desc.bEndpointAddress,
                   USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes),
                   USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize),
                   USB_GET_MULT(urb->ep->ep_desc.wMaxPacketSize) + 1,
                   urb->hport->speed);
    dwc2_chan_transfer(bus, chidx, urb->ep->ep_desc.bEndpointAddress, buffer, chan->xferlen, chan->num_packets, urb->ep->data_toggle == 0 ? HC_PID_DATA0 : HC_PID_DATA1);
}

static void dwc2_intr_urb_enqueue(struct usbh_bus *bus, struct dwc2_chan *chan)
{
    size_t flags;
    uint16_t frame;
    uint16_t next_frame;
    uint16_t elapsed;

    flags = usb_osal_enter_critical_section();
    if (!chan->do_csplit) {
        frame = usbh_get_frame_number(bus) & 0x3FFFU;
        next_frame = chan->start_frame;
        elapsed = (frame - next_frame) & 0x3FFFU;
        if (!chan->start_frame_valid || elapsed < 0x2000U) {
            /* First submission or missed deadline: start at the next SOF. */
            next_frame = frame + 1U;
        }
        chan->start_frame = next_frame & 0x3FFFU;
        chan->start_frame_valid = true;
    }
    if (!(USB_OTG_GLB->GINTMSK & USB_OTG_GINTMSK_SOFM)) {
        USB_OTG_GLB->GINTSTS = USB_OTG_GINTSTS_SOF;
    }
    usb_dlist_insert_before(&g_dwc2_hcd[bus->hcd.hcd_id].intr_list, &chan->list);
    USB_OTG_GLB->GINTMSK |= USB_OTG_GINTMSK_SOFM;
    usb_osal_leave_critical_section(flags);
}

static void dwc2_sof_disable_if_idle(struct usbh_bus *bus)
{
    if (!usb_dlist_isempty(&g_dwc2_hcd[bus->hcd.hcd_id].intr_list)) {
        return;
    }
    if (!usb_dlist_isempty(&g_dwc2_hcd[bus->hcd.hcd_id].iso_list)) {
        return;
    }
    USB_OTG_GLB->GINTMSK &= ~USB_OTG_GINTMSK_SOFM;
}

static void dwc2_urb_waitup(struct usbh_urb *urb)
{
    struct dwc2_chan *chan;

    chan = (struct dwc2_chan *)urb->hcpriv;
    if (!chan) {
        return;
    }

    if (urb->timeout) {
        urb->timeout = 0;
        usb_osal_sem_give(chan->waitsem);
        return;
    }

    dwc2_chan_free(chan);

    if (urb->complete) {
        if (urb->errorcode < 0) {
            urb->complete(urb->arg, urb->errorcode);
        } else {
            urb->complete(urb->arg, urb->actual_length);
        }
    }
}

extern void usb_hc_low_level_init(struct usbh_bus *bus);
extern void usb_hc_low_level_deinit(struct usbh_bus *bus);

int usb_hc_init(struct usbh_bus *bus)
{
    int ret;

    memset(&g_dwc2_hcd[bus->hcd.hcd_id], 0, sizeof(struct dwc2_hcd));
    usb_dlist_init(&g_dwc2_hcd[bus->hcd.hcd_id].intr_list);
    usb_dlist_init(&g_dwc2_hcd[bus->hcd.hcd_id].iso_list);

    usb_hc_low_level_init(bus);

    USB_LOG_INFO("========== dwc2 hcd params ==========\r\n");
    USB_LOG_INFO("CID:%08x\r\n", (unsigned int)USB_OTG_GLB->CID);
    USB_LOG_INFO("GSNPSID:%08x\r\n", (unsigned int)USB_OTG_GLB->GSNPSID);
    USB_LOG_INFO("GHWCFG1:%08x\r\n", (unsigned int)USB_OTG_GLB->GHWCFG1);
    USB_LOG_INFO("GHWCFG2:%08x\r\n", (unsigned int)USB_OTG_GLB->GHWCFG2);
    USB_LOG_INFO("GHWCFG3:%08x\r\n", (unsigned int)USB_OTG_GLB->GHWCFG3);
    USB_LOG_INFO("GHWCFG4:%08x\r\n", (unsigned int)USB_OTG_GLB->GHWCFG4);

    dwc2_get_hwparams(bus->hcd.reg_base, &g_dwc2_hcd[bus->hcd.hcd_id].hw_params);
    dwc2_get_user_params(bus->hcd.reg_base, &g_dwc2_hcd[bus->hcd.hcd_id].user_params);

    if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_utmi_width == 0) {
        g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_utmi_width = 8;
    }
    if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.total_fifo_size == 0) {
        g_dwc2_hcd[bus->hcd.hcd_id].user_params.total_fifo_size = g_dwc2_hcd[bus->hcd.hcd_id].hw_params.total_fifo_size;
    }

    for (uint8_t chidx = 0; chidx < g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels; chidx++) {
        g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].waitsem = usb_osal_sem_create(0);
        USB_ASSERT(g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].waitsem != NULL);
    }

    USB_LOG_INFO("dwc2 has %d channels and dfifo depth(32-bit words) is %d\r\n",
                 g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels,
                 g_dwc2_hcd[bus->hcd.hcd_id].user_params.total_fifo_size);

    USB_ASSERT_MSG(g_dwc2_hcd[bus->hcd.hcd_id].hw_params.arch == GHWCFG2_INT_DMA_ARCH, "This dwc2 version does not support dma mode, so stop working");
    USB_ASSERT_MSG((g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_rx_fifo_size +
                    g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_nperio_tx_fifo_size +
                    g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_perio_tx_fifo_size) <=
                       g_dwc2_hcd[bus->hcd.hcd_id].user_params.total_fifo_size,
                   "Your fifo config is overflow, please check");

    USB_OTG_GLB->GAHBCFG &= ~USB_OTG_GAHBCFG_GINT;

    /* This is vendor register */
    USB_OTG_GLB->GCCFG = g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_gccfg;

    if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_type != DWC2_PHY_TYPE_PARAM_FS) {
        USB_ASSERT_MSG(g_dwc2_hcd[bus->hcd.hcd_id].hw_params.hs_phy_type != 0, "This dwc2 version does not support hs, so stop working");
    }

    ret = dwc2_core_init(bus);

    /* Force Host Mode*/
    dwc2_set_mode(bus, USB_OTG_MODE_HOST);

    USB_ASSERT_MSG((USB_OTG_GLB->GRXFSIZ & 0xffff) >= g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_rx_fifo_size,
                   "host_rx_fifo_size cannot be larger than power_on_value %u", (unsigned int)(USB_OTG_GLB->GRXFSIZ & 0xffff));
    USB_ASSERT_MSG(((USB_OTG_GLB->DIEPTXF0_HNPTXFSIZ >> 16) & 0xffff) >= g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_nperio_tx_fifo_size,
                   "host_nperio_tx_fifo_size cannot be larger than power_on_value %u", (unsigned int)((USB_OTG_GLB->DIEPTXF0_HNPTXFSIZ >> 16) & 0xffff));
    USB_ASSERT_MSG(((USB_OTG_GLB->HPTXFSIZ >> 16) & 0xffff) >= g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_perio_tx_fifo_size,
                   "host_perio_tx_fifo_size cannot be larger than power_on_value %u", (unsigned int)((USB_OTG_GLB->HPTXFSIZ >> 16) & 0xffff));

    /* B-peripheral session valid override enable */
    USB_OTG_GLB->GOTGCTL &= ~USB_OTG_GOTGCTL_BVALOEN;
    USB_OTG_GLB->GOTGCTL &= ~USB_OTG_GOTGCTL_BVALOVAL;

    USB_OTG_GLB->GUSBCFG |= USB_OTG_GUSBCFG_TOCAL;

    /* Restart the Phy Clock */
    USB_OTG_PCGCCTL = 0U;

    /* Set default Max speed support */
    USB_OTG_HOST->HCFG &= ~USB_OTG_HCFG_FSLSS;

    USB_OTG_HOST->HCFG &= ~USB_OTG_HCFG_FSLSPCS;
    if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_type == DWC2_PHY_TYPE_PARAM_FS) {
        bus->hcd.roothub.speed = USB_SPEED_FULL;
        USB_OTG_HOST->HCFG |= USB_OTG_HCFG_FSLSPCLKSEL_48_MHZ;
    } else {
        bus->hcd.roothub.speed = USB_SPEED_HIGH;
        USB_OTG_HOST->HCFG |= USB_OTG_HCFG_FSLSPCLKSEL_30_60_MHZ;
    }

    if (g_dwc2_hcd[bus->hcd.hcd_id].hw_params.snpsid > 0x4F54292AU) {
        USB_OTG_HOST->HFIR |= USB_OTG_HFIR_RELOAD_CTRL;
    }

    /* Clear all pending HC Interrupts */
    for (uint8_t i = 0U; i < g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels; i++) {
        USB_OTG_HC(i)->HCINT = 0xFFFFFFFFU;
        USB_OTG_HC(i)->HCINTMSK = 0U;
    }

    /* Disable all interrupts. */
    USB_OTG_GLB->GINTMSK = 0U;

    /* Clear any pending interrupts */
    USB_OTG_GLB->GINTSTS = 0xFFFFFFFFU;

    /* set FIFO size */
    USB_OTG_GLB->GRXFSIZ = g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_rx_fifo_size;
    USB_OTG_GLB->DIEPTXF0_HNPTXFSIZ = (uint32_t)(((g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_nperio_tx_fifo_size << 16) & USB_OTG_NPTXFD) |
                                                 g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_rx_fifo_size);
    USB_OTG_GLB->HPTXFSIZ = (uint32_t)(((g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_perio_tx_fifo_size << 16) & USB_OTG_HPTXFSIZ_PTXFD) |
                                       (g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_rx_fifo_size + g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_nperio_tx_fifo_size));

    ret = dwc2_flush_txfifo(bus, 0x10U);
    ret = dwc2_flush_rxfifo(bus);

    USB_OTG_GLB->GAHBCFG &= ~USB_OTG_GAHBCFG_HBSTLEN;
    USB_OTG_GLB->GAHBCFG |= USB_OTG_GAHBCFG_HBSTLEN_4;
    USB_OTG_GLB->GAHBCFG |= USB_OTG_GAHBCFG_DMAEN;

    /* Enable interrupts matching to the Host mode ONLY */
    USB_OTG_GLB->GINTMSK |= (USB_OTG_GINTMSK_PRTIM | USB_OTG_GINTMSK_HCIM |
                             USB_OTG_GINTSTS_DISCINT);

    dwc2_drivebus(bus, 1);
    usb_osal_msleep(200);

    USB_OTG_GLB->GAHBCFG |= USB_OTG_GAHBCFG_GINT;

    return ret;
}

int usb_hc_deinit(struct usbh_bus *bus)
{
    USB_OTG_GLB->GAHBCFG &= ~USB_OTG_GAHBCFG_GINT;

    dwc2_flush_txfifo(bus, 0x10U);
    dwc2_flush_rxfifo(bus);

    /* Flush out any leftover queued requests. */
    for (uint8_t chidx = 0; chidx < g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels; chidx++) {
        dwc2_halt(bus, chidx);
    }

    /* Disable all interrupts. */
    USB_OTG_GLB->GINTMSK = 0U;

    /* Clear any pending Host interrupts */
    USB_OTG_HOST->HAINT = 0xFFFFFFFFU;
    USB_OTG_GLB->GINTSTS = 0xFFFFFFFFU;

    dwc2_drivebus(bus, 0);
    usb_osal_msleep(200);

    for (uint8_t chidx = 0; chidx < g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels; chidx++) {
        usb_osal_sem_delete(g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx].waitsem);
    }

    usb_hc_low_level_deinit(bus);
    return 0;
}

uint16_t usbh_get_frame_number(struct usbh_bus *bus)
{
    return (USB_OTG_HOST->HFNUM & USB_OTG_HFNUM_FRNUM);
}

int usbh_roothub_control(struct usbh_bus *bus, struct usb_setup_packet *setup, uint8_t *buf)
{
    __IO uint32_t hprt0;
    uint8_t nports;
    uint8_t port;
    uint32_t status;

    nports = CONFIG_USBHOST_MAX_RHPORTS;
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
        switch (setup->bRequest) {
            case HUB_REQUEST_CLEAR_FEATURE:
                if (!port || port > nports) {
                    return -USB_ERR_INVAL;
                }

                switch (setup->wValue) {
                    case HUB_PORT_FEATURE_ENABLE:
                        USB_OTG_HPRT &= ~USB_OTG_HPRT_PENA;
                        break;
                    case HUB_PORT_FEATURE_SUSPEND:
                    case HUB_PORT_FEATURE_C_SUSPEND:
                        break;
                    case HUB_PORT_FEATURE_POWER:
                        dwc2_drivebus(bus, 0);
                        break;
                    case HUB_PORT_FEATURE_C_CONNECTION:
                        g_dwc2_hcd[bus->hcd.hcd_id].port_csc = 0;
                        break;
                    case HUB_PORT_FEATURE_C_ENABLE:
                        g_dwc2_hcd[bus->hcd.hcd_id].port_pec = 0;
                        break;
                    case HUB_PORT_FEATURE_C_OVER_CURREN:
                        g_dwc2_hcd[bus->hcd.hcd_id].port_occ = 0;
                        break;
                    case HUB_PORT_FEATURE_C_RESET:
                        break;
                    default:
                        return -USB_ERR_NOTSUPP;
                }
                break;
            case HUB_REQUEST_SET_FEATURE:
                if (!port || port > nports) {
                    return -USB_ERR_INVAL;
                }

                switch (setup->wValue) {
                    case HUB_PORT_FEATURE_SUSPEND:
                        break;
                    case HUB_PORT_FEATURE_POWER:
                        dwc2_drivebus(bus, 1);
                        break;
                    case HUB_PORT_FEATURE_RESET:
                        return usbh_reset_port(bus, port);

                    default:
                        return -USB_ERR_NOTSUPP;
                }
                break;
            case HUB_REQUEST_GET_STATUS:
                if (!port || port > nports) {
                    return -USB_ERR_INVAL;
                }
                hprt0 = USB_OTG_HPRT;

                status = 0;
                if (g_dwc2_hcd[bus->hcd.hcd_id].port_csc) {
                    status |= (1 << HUB_PORT_FEATURE_C_CONNECTION);
                }
                if (g_dwc2_hcd[bus->hcd.hcd_id].port_pec) {
                    status |= (1 << HUB_PORT_FEATURE_C_ENABLE);
                }
                if (g_dwc2_hcd[bus->hcd.hcd_id].port_occ) {
                    status |= (1 << HUB_PORT_FEATURE_C_OVER_CURREN);
                }

                if (hprt0 & USB_OTG_HPRT_PCSTS) {
                    status |= (1 << HUB_PORT_FEATURE_CONNECTION);
                }
                if (hprt0 & USB_OTG_HPRT_PENA) {
                    status |= (1 << HUB_PORT_FEATURE_ENABLE);
                    if (usbh_get_port_speed(bus, port) == USB_SPEED_LOW) {
                        status |= (1 << HUB_PORT_FEATURE_LOWSPEED);
                    } else if (usbh_get_port_speed(bus, port) == USB_SPEED_HIGH) {
                        status |= (1 << HUB_PORT_FEATURE_HIGHSPEED);
                    }
                }
                if (hprt0 & USB_OTG_HPRT_POCA) {
                    status |= (1 << HUB_PORT_FEATURE_OVERCURRENT);
                }
                if (hprt0 & USB_OTG_HPRT_PRST) {
                    status |= (1 << HUB_PORT_FEATURE_RESET);
                }
                if (hprt0 & USB_OTG_HPRT_PPWR) {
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
    struct usbh_hubport *ttport = NULL;
    struct dwc2_chan *chan;
    struct usbh_bus *bus;
    size_t flags;
    int ret = 0;
    int chidx;
    uint32_t timeout;
    uint16_t fifo_mps;

    if (!urb || !urb->hport || !urb->ep || !urb->hport->bus) {
        return -USB_ERR_INVAL;
    }

    USB_ASSERT_MSG(!((uintptr_t)urb->setup % CONFIG_USB_ALIGN_SIZE) &&
                       !((uintptr_t)urb->transfer_buffer % CONFIG_USB_ALIGN_SIZE),
                   "urb->setup or urb->transfer_buffer is not aligned %d", CONFIG_USB_ALIGN_SIZE);

    fifo_mps = USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize);
    if (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
#ifndef CONFIG_USB_DWC2_ISO
        return -USB_ERR_NOTSUPP;
#else
        if (urb->hport->speed != USB_SPEED_HIGH && usbh_get_port_speed(urb->hport->bus, 0) == USB_SPEED_HIGH) {
            if (urb->hport->speed != USB_SPEED_FULL) {
                return -USB_ERR_NOTSUPP;
            }
            fifo_mps = MIN(fifo_mps, DWC2_ISO_SPLIT_MAX_PAYLOAD);
        }
#endif
    }

    bus = urb->hport->bus;

    if (urb->ep->ep_desc.bEndpointAddress & 0x80) {
        /* Check if pipe rx fifo is overflow */
        if (fifo_mps > (g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_rx_fifo_size * 4)) {
            return -USB_ERR_RANGE;
        }
    } else {
        /* Check if intr and iso pipe tx fifo is overflow */
        if ((USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) ||
            (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_INTERRUPT)) {
            if (fifo_mps > (g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_perio_tx_fifo_size * 4)) {
                return -USB_ERR_RANGE;
            }
        } else {
            /* Check if control and bulk pipe tx fifo is overflow */
            if (fifo_mps > (g_dwc2_hcd[bus->hcd.hcd_id].user_params.host_nperio_tx_fifo_size * 4)) {
                return -USB_ERR_RANGE;
            }
        }
    }

    flags = usb_osal_enter_critical_section();
    if (!(USB_OTG_HPRT & USB_OTG_HPRT_PCSTS) || !urb->hport->connected) {
        usb_osal_leave_critical_section(flags);
        return -USB_ERR_NOTCONN;
    }

    if (urb->hcpriv || urb->errorcode == -USB_ERR_BUSY) {
        usb_osal_leave_critical_section(flags);
        return -USB_ERR_BUSY;
    }

    if (urb->hport->speed != USB_SPEED_HIGH && usbh_get_port_speed(bus, 0) == USB_SPEED_HIGH) {
        /* Walk past FS hubs to the downstream port of the HS hub containing the TT. */
        ttport = urb->hport;
        while (ttport && ttport->parent && ttport->parent->speed != USB_SPEED_HIGH) {
            ttport = ttport->parent->parent;
        }
        if (!ttport || !ttport->parent || ttport->parent->is_roothub) {
            usb_osal_leave_critical_section(flags);
            return -USB_ERR_NOTSUPP;
        }
    }

#ifdef CONFIG_USB_DWC2_ISO
    if (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        ret = dwc2_iso_urb_enqueue(bus, urb, ttport);
        usb_osal_leave_critical_section(flags);
        return ret;
    }
#endif
    chidx = dwc2_chan_alloc(bus);
    if (chidx == -1) {
        usb_osal_leave_critical_section(flags);
        return -USB_ERR_NOMEM;
    }

    chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[chidx];
    chan->chidx = chidx;
    chan->urb = urb;
    chan->is_timeout = false;
    if (ttport) {
        chan->do_ssplit = true;
        chan->hub_port = ttport->port;
        chan->hub_addr = ttport->parent->hub_addr;
    }

    urb->hcpriv = chan;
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

    switch (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes)) {
        case USB_ENDPOINT_TYPE_CONTROL:
            chan->ep0_state = DWC2_EP0_STATE_SETUP;
            dwc2_control_urb_init(bus, chidx, urb, urb->setup, urb->transfer_buffer, urb->transfer_buffer_length);
            break;
        case USB_ENDPOINT_TYPE_BULK:
            dwc2_bulk_intr_urb_init(bus, chidx, urb, urb->transfer_buffer, urb->transfer_buffer_length);
            break;
        case USB_ENDPOINT_TYPE_INTERRUPT:
            dwc2_intr_urb_enqueue(bus, chan);
            break;
        default:
            break;
    }

    if (timeout > 0) {
        ret = usb_osal_sem_take(chan->waitsem, timeout);
        if (ret < 0) {
            goto errout_timeout;
        }
        ret = urb->errorcode;
        dwc2_chan_free(chan);
    }
    return ret;
errout_timeout:
    chan->is_timeout = true;
    usbh_kill_urb(urb);
    return ret;
}

int usbh_kill_urb(struct usbh_urb *urb)
{
    struct dwc2_chan *chan;
    struct usbh_bus *bus;
    size_t flags;

    if (!urb || !urb->hport || !urb->ep || !urb->hport->bus) {
        return -USB_ERR_INVAL;
    }

    bus = urb->hport->bus;

    flags = usb_osal_enter_critical_section();
    chan = (struct dwc2_chan *)urb->hcpriv;
    if (!chan) {
        usb_osal_leave_critical_section(flags);
        return -USB_ERR_INVAL;
    }

#ifdef CONFIG_USB_DWC2_ISO
    if (USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        if (chan->urb == urb && chan->iso_active) {
            dwc2_halt(bus, chan->chidx);
        }
        dwc2_iso_urb_complete(bus, chan->chidx, urb, -USB_ERR_SHUTDOWN);
        usb_osal_leave_critical_section(flags);
        return 0;
    }
#endif

    /* URB is not completed yet */
    if (urb->errorcode == -USB_ERR_BUSY) {
        if (!usb_dlist_isempty(&chan->list)) {
            usb_dlist_remove(&chan->list);
            dwc2_sof_disable_if_idle(bus);
        } else {
            dwc2_halt(bus, chan->chidx);
        }
        urb->errorcode = -USB_ERR_SHUTDOWN;

        if (!chan->is_timeout) {
            dwc2_urb_waitup(urb);
        }
    }

    /* URB is timed out */
    if (chan->is_timeout) {
        urb->timeout = 0;
        usb_osal_sem_reset(chan->waitsem);
        dwc2_chan_free(chan);
    }

    usb_osal_leave_critical_section(flags);
    return 0;
}

static void dwc2_chan_irq_handler(struct usbh_bus *bus, uint8_t ch_num)
{
    struct dwc2_chan *chan = &g_dwc2_hcd[bus->hcd.hcd_id].chan_pool[ch_num];
    struct usbh_urb *urb = chan->urb;
    uint32_t chan_intstatus = USB_OTG_HC(ch_num)->HCINT;
    uint8_t ep_type;
    bool in;

    if (!urb || urb->errorcode != -USB_ERR_BUSY) {
        USB_OTG_HC(ch_num)->HCINTMSK = 0;
        USB_OTG_HC(ch_num)->HCINT = chan_intstatus;
        return;
    }

    ep_type = USB_GET_ENDPOINT_TYPE(urb->ep->ep_desc.bmAttributes);
#ifdef CONFIG_USB_DWC2_ISO
    if (ep_type == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
        dwc2_iso_chan_irq_handler(bus, ch_num, chan_intstatus);
        return;
    }
#endif

    if (!(chan_intstatus & USB_OTG_HCINT_CHH)) {
        return;
    }

    in = (USB_OTG_HC(ch_num)->HCCHAR & USB_OTG_HCCHAR_EPDIR) != 0;
    USB_OTG_HC(ch_num)->HCINT = chan_intstatus;

    if (chan_intstatus & USB_OTG_HCINT_XFRC) {
        uint32_t hctsiz = USB_OTG_HC(ch_num)->HCTSIZ;
        uint32_t count = hctsiz & USB_OTG_HCTSIZ_XFRSIZ;
        uint16_t mps = USB_GET_MAXPACKETSIZE(urb->ep->ep_desc.wMaxPacketSize);

        if (in) {
            count = chan->xferlen - count;
            urb->transfer_buffer_length -= count;
        } else {
            uint32_t packets = chan->num_packets - ((hctsiz & USB_OTG_HCTSIZ_PKTCNT) >> USB_OTG_HCTSIZ_PKTCNT_Pos);

            /* For OUT, XFRSIZ holds the last packet size. */
            count += (packets - 1U) * mps;
            if (chan->ep0_state == DWC2_EP0_STATE_OUTDATA || urb->setup == NULL) {
                urb->transfer_buffer_length -= MIN(urb->transfer_buffer_length, count);
            }
        }
        urb->actual_length += count;
        urb->ep->data_toggle = ((hctsiz & USB_OTG_HCTSIZ_DPID) >> USB_OTG_HCTSIZ_DPID_Pos) != HC_PID_DATA0;

        if (chan->do_csplit) {
            chan->do_csplit = 0;
            dwc2_chan_enable_csplit(bus, ch_num, false);
        }

        bool more_split = chan->do_ssplit && urb->transfer_buffer_length && (!in || count == mps);

        if (ep_type == USB_ENDPOINT_TYPE_CONTROL) {
            switch (chan->ep0_state) {
                case DWC2_EP0_STATE_SETUP:
                    if (urb->setup->wLength) {
                        chan->ep0_state = (urb->setup->bmRequestType & USB_EP_DIR_IN) ? DWC2_EP0_STATE_INDATA : DWC2_EP0_STATE_OUTDATA;
                    } else {
                        chan->ep0_state = DWC2_EP0_STATE_INSTATUS;
                    }
                    break;
                case DWC2_EP0_STATE_INDATA:
                case DWC2_EP0_STATE_OUTDATA:
                    if (!more_split) {
                        chan->ep0_state = in ? DWC2_EP0_STATE_OUTSTATUS : DWC2_EP0_STATE_INSTATUS;
                    }
                    break;
                case DWC2_EP0_STATE_INSTATUS:
                case DWC2_EP0_STATE_OUTSTATUS:
                    if (!in) {
                        usb_dcache_invalidate((uintptr_t)urb->transfer_buffer, USB_ALIGN_UP(urb->actual_length - sizeof(struct usb_setup_packet), CONFIG_USB_ALIGN_SIZE));
                    }
                    chan->ep0_state = DWC2_EP0_STATE_SETUP;
                    urb->errorcode = 0;
                    break;
                default:
                    return;
            }
        } else {
            bool more_intr = ep_type == USB_ENDPOINT_TYPE_INTERRUPT && urb->transfer_buffer_length && (!in || (count && count % mps == 0));

            if (!more_intr && !more_split) {
                if (in) {
                    usb_dcache_invalidate((uintptr_t)urb->transfer_buffer, USB_ALIGN_UP(urb->actual_length, CONFIG_USB_ALIGN_SIZE));
                }
                urb->errorcode = 0;
            }
        }
    } else if (chan_intstatus & USB_OTG_HCINT_AHBERR) {
        urb->errorcode = -USB_ERR_IO;
    } else if (chan_intstatus & USB_OTG_HCINT_STALL) {
        urb->errorcode = -USB_ERR_STALL;
    } else if (chan_intstatus & USB_OTG_HCINT_TXERR) {
        urb->errorcode = -USB_ERR_IO;
    } else if (chan_intstatus & USB_OTG_HCINT_BBERR) {
        urb->errorcode = -USB_ERR_BABBLE;
    } else if (chan_intstatus & USB_OTG_HCINT_DTERR) {
        urb->errorcode = -USB_ERR_DT;
    } else if (chan_intstatus & USB_OTG_HCINT_FRMOR) {
        if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
            /* A missed periodic slot must not terminate interrupt polling. */
            chan->do_csplit = 0;
        } else {
            urb->errorcode = -USB_ERR_IO;
        }
    } else if (chan_intstatus & USB_OTG_HCINT_NYET) {
        if (!chan->do_ssplit) {
            urb->errorcode = -USB_ERR_NAK;
        } else if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
            if (chan->do_csplit) {
                chan->csplit_frame = (usbh_get_frame_number(bus) + 1U) & 0x3FFFU;
            }
        } else {
            chan->do_csplit = 1;
        }
    } else if (chan_intstatus & USB_OTG_HCINT_NAK) {
        chan->do_csplit = 0;
    } else if (chan_intstatus & USB_OTG_HCINT_ACK) {
        if (!chan->do_ssplit) {
            return;
        }

        chan->do_csplit = 1;
        if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
            /* Leave one microframe for the TT to service the downstream bus. */
            chan->csplit_frame = (chan->ssplit_frame + 2U) & 0x3FFFU;
        }
    } else {
        return;
    }

    if (urb->errorcode != -USB_ERR_BUSY) {
        dwc2_urb_waitup(urb);
    } else if (ep_type == USB_ENDPOINT_TYPE_CONTROL) {
        uint8_t *buffer = urb->transfer_buffer;

        if (chan->ep0_state == DWC2_EP0_STATE_INDATA || chan->ep0_state == DWC2_EP0_STATE_OUTDATA) {
            buffer += urb->actual_length - sizeof(struct usb_setup_packet);
        }
        dwc2_control_urb_init(bus, ch_num, urb, urb->setup, buffer, urb->transfer_buffer_length);
    } else if (ep_type == USB_ENDPOINT_TYPE_BULK) {
        dwc2_bulk_intr_urb_init(bus, ch_num, urb, urb->transfer_buffer + urb->actual_length, urb->transfer_buffer_length);
    } else if (ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
        dwc2_intr_urb_enqueue(bus, chan);
    }
}

static void dwc2_sof_irq_handler(struct usbh_bus *bus)
{
    struct dwc2_chan *chan;
    struct usbh_urb *urb;
    usb_dlist_t *list, *next;
    uint16_t frame_number;
    uint32_t interval;

    USB_OTG_GLB->GINTSTS = USB_OTG_GINTSTS_SOF;
    frame_number = usbh_get_frame_number(bus) & 0x3FFFU;
    g_dwc2_hcd[bus->hcd.hcd_id].sof_frame = frame_number;

#ifdef CONFIG_USB_DWC2_ISO
    dwc2_iso_sof_irq_handler(bus, frame_number);
#endif

    usb_dlist_for_each_safe(list, next, &g_dwc2_hcd[bus->hcd.hcd_id].intr_list)
    {
        chan = usb_dlist_entry(list, struct dwc2_chan, list);
        urb = chan->urb;
        if (chan->do_csplit) {
            /* INTR CSPLITs use S+2..S+4, or S+2..S+3 for an SSPLIT in Y5. */
            uint16_t last = (chan->ssplit_frame & 7U) == 5U ? 3U : 4U;
            if (((frame_number - chan->ssplit_frame) & 0x3FFFU) > last) {
                chan->do_csplit = false;
            }
        }
        uint16_t target = chan->do_csplit ? chan->csplit_frame : chan->start_frame;
        if (((frame_number - target) & 0x3FFFU) >= 0x2000U) {
            continue;
        }
        /* Leave remaining URBs queued if the ISR has crossed a frame. */
        if ((usbh_get_frame_number(bus) & 0x3FFFU) != frame_number) {
            break;
        }
        usb_dlist_remove(list);
        if (!chan->do_csplit) {
            if (urb->hport->speed == USB_SPEED_HIGH) {
                interval = 1UL << (urb->ep->ep_desc.bInterval - 1U);
                interval = MIN(interval, 8192U);
            } else {
                interval = urb->ep->ep_desc.bInterval;
                if (chan->do_ssplit) {
                    interval *= 8U;
                }
            }
            chan->start_frame = (frame_number + interval) & 0x3FFFU;
        }
        dwc2_bulk_intr_urb_init(bus, chan->chidx, urb, urb->transfer_buffer + urb->actual_length, urb->transfer_buffer_length);
        if (chan->split_requeue) {
            dwc2_intr_urb_enqueue(bus, chan);
        }
    }

    dwc2_sof_disable_if_idle(bus);
}

static void dwc2_port_irq_handler(struct usbh_bus *bus)
{
    __IO uint32_t hprt0, hprt0_dup, regval;

    /* Handle Host Port Interrupts */
    hprt0 = USB_OTG_HPRT;
    hprt0_dup = USB_OTG_HPRT;

    hprt0_dup &= ~(USB_OTG_HPRT_PENA | USB_OTG_HPRT_PCDET |
                   USB_OTG_HPRT_PENCHNG | USB_OTG_HPRT_POCCHNG);

    /* Check whether Port Connect detected */
    if ((hprt0 & USB_OTG_HPRT_PCDET) == USB_OTG_HPRT_PCDET) {
        if ((hprt0 & USB_OTG_HPRT_PCSTS) == USB_OTG_HPRT_PCSTS) {
            bus->hcd.roothub.int_buffer[0] = (1 << 1);
            usbh_hub_thread_wakeup(&bus->hcd.roothub);
        }
        hprt0_dup |= USB_OTG_HPRT_PCDET;
        g_dwc2_hcd[bus->hcd.hcd_id].port_csc = 1;
    }

    /* Check whether Port Enable Changed */
    if ((hprt0 & USB_OTG_HPRT_PENCHNG) == USB_OTG_HPRT_PENCHNG) {
        hprt0_dup |= USB_OTG_HPRT_PENCHNG;
        g_dwc2_hcd[bus->hcd.hcd_id].port_pec = 1;

        if ((hprt0 & USB_OTG_HPRT_PENA) == USB_OTG_HPRT_PENA) {
            regval = USB_OTG_HOST->HFIR;
            regval &= ~USB_OTG_HFIR_FRIVL;
            regval |= dwc2_calc_frame_interval(bus) & USB_OTG_HFIR_FRIVL;
            USB_OTG_HOST->HFIR = regval;

            if (g_dwc2_hcd[bus->hcd.hcd_id].user_params.phy_type == DWC2_PHY_TYPE_PARAM_FS) {
                if ((hprt0 & USB_OTG_HPRT_PSPD) == (HPRT0_PRTSPD_LOW_SPEED << 17)) {
                    if ((USB_OTG_HOST->HCFG & USB_OTG_HCFG_FSLSPCS) != USB_OTG_HCFG_FSLSPCLKSEL_6_MHZ) {
                        regval = USB_OTG_HOST->HCFG;
                        regval &= ~USB_OTG_HCFG_FSLSPCS;
                        regval |= USB_OTG_HCFG_FSLSPCLKSEL_6_MHZ;
                        USB_OTG_HOST->HCFG = regval;
                    }
                } else {
                    if ((USB_OTG_HOST->HCFG & USB_OTG_HCFG_FSLSPCS) != USB_OTG_HCFG_FSLSPCLKSEL_48_MHZ) {
                        regval = USB_OTG_HOST->HCFG;
                        regval &= ~USB_OTG_HCFG_FSLSPCS;
                        regval |= USB_OTG_HCFG_FSLSPCLKSEL_48_MHZ;
                        USB_OTG_HOST->HCFG = regval;
                    }
                }
            }
        } else {
        }
    }

    /* Check for an overcurrent */
    if ((hprt0 & USB_OTG_HPRT_POCCHNG) == USB_OTG_HPRT_POCCHNG) {
        hprt0_dup |= USB_OTG_HPRT_POCCHNG;
        g_dwc2_hcd[bus->hcd.hcd_id].port_occ = 1;
    }
    /* Clear Port Interrupts */
    USB_OTG_HPRT = hprt0_dup;
}

void USBH_IRQHandler(uint8_t busid)
{
    uint32_t gint_status, chan_int;
    struct usbh_bus *bus;

    bus = &g_usbhost_bus[busid];
    gint_status = dwc2_get_glb_intstatus(bus);
    if ((USB_OTG_GLB->GINTSTS & 0x1U) == USB_OTG_MODE_HOST) {
        /* Avoid spurious interrupt */
        if (gint_status == 0) {
            return;
        }

        if (gint_status & USB_OTG_GINTSTS_HPRTINT) {
            dwc2_port_irq_handler(bus);
        }
        if (gint_status & USB_OTG_GINTSTS_DISCINT) {
            g_dwc2_hcd[bus->hcd.hcd_id].port_csc = 1;
            bus->hcd.roothub.int_buffer[0] = (1 << 1);
            usbh_hub_thread_wakeup(&bus->hcd.roothub);

            USB_OTG_GLB->GINTSTS = USB_OTG_GINTSTS_DISCINT;
        }
        if (gint_status & USB_OTG_GINTSTS_HCINT) {
            chan_int = (USB_OTG_HOST->HAINT & USB_OTG_HOST->HAINTMSK) & 0xFFFFU;
            for (uint8_t i = 0U; i < g_dwc2_hcd[bus->hcd.hcd_id].hw_params.host_channels; i++) {
                if ((chan_int & (1UL << (i & 0xFU))) != 0U) {
                    dwc2_chan_irq_handler(bus, i);
                }
            }
            USB_OTG_GLB->GINTSTS = USB_OTG_GINTSTS_HCINT;
        }
        if (gint_status & USB_OTG_GINTSTS_SOF) {
            dwc2_sof_irq_handler(bus);
        }
    }
}
