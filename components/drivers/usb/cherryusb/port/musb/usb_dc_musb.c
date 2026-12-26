/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbd_core.h"
#include "usb_musb_reg.h"

#if defined(CONFIG_USB_MUSB_SUNXI) && defined(CONFIG_USB_MUSB_DMA_ENABLE)
#error "MUSB device DMA is not supported on sunxi. Disable CONFIG_USB_MUSB_DMA_ENABLE."
#undef CONFIG_USB_MUSB_DMA_ENABLE
#endif

#define MUSB_REGS ((struct musb_regs *)(uintptr_t)g_usbdev_bus[0].reg_base)

typedef enum {
    USB_EP0_STATE_SETUP = 0x0,      /**< SETUP DATA */
    USB_EP0_STATE_IN_DATA = 0x1,    /**< IN DATA */
    USB_EP0_STATE_OUT_DATA = 0x3,   /**< OUT DATA */
    USB_EP0_STATE_IN_STATUS = 0x4,  /**< IN status */
    USB_EP0_STATE_OUT_STATUS = 0x5, /**< OUT status */
    USB_EP0_STATE_IN_ZLP = 0x6,     /**< OUT status */
    USB_EP0_STATE_STALL = 0x7,      /**< STALL status */
} ep0_state_t;

/* Endpoint state */
struct musb_ep_state {
    uint16_t ep_mps;    /* Endpoint max packet size */
    uint8_t ep_type;    /* Endpoint type */
    uint8_t ep_stalled; /* Endpoint stall flag */
    uint8_t ep_enable;  /* Endpoint enable */
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    bool dma_active;
    uint16_t rx_count;
#endif
    uint8_t *xfer_buf;
    uint32_t xfer_len;
    uint32_t actual_xfer_len;
};

/* Driver state */
struct musb_udc {
    volatile uint8_t dev_addr;
    uint8_t total_ep_num;
    uint8_t dma_channels;
    uint32_t ram_size;
    __attribute__((aligned(32))) struct usb_setup_packet setup;
    struct musb_ep_state in_ep[8];  /*!< IN endpoint parameters*/
    struct musb_ep_state out_ep[8]; /*!< OUT endpoint parameters */
} g_musb_udc;

static volatile uint8_t usb_ep0_state = USB_EP0_STATE_SETUP;

static void musb_write_packet(uint8_t ep_idx, uint8_t *buffer, uint16_t len)
{
    uint32_t *buf32;
    uint8_t *buf8;
    uint32_t count32;
    uint32_t count8;
    int i;

    if ((uint32_t)buffer & 0x03) {
        buf8 = buffer;
        for (i = 0; i < len; i++) {
            MUSB_REGS->fifo[ep_idx].byte = *buf8++;
        }
    } else {
        count32 = len >> 2;
        count8 = len & 0x03;

        buf32 = (uint32_t *)buffer;

        while (count32--) {
            MUSB_REGS->fifo[ep_idx].word = *buf32++;
        }

        buf8 = (uint8_t *)buf32;

        while (count8--) {
            MUSB_REGS->fifo[ep_idx].byte = *buf8++;
        }
    }
}

static void musb_read_packet(uint8_t ep_idx, uint8_t *buffer, uint16_t len)
{
    uint32_t *buf32;
    uint8_t *buf8;
    uint32_t count32;
    uint32_t count8;
    int i;

    if ((uint32_t)buffer & 0x03) {
        buf8 = buffer;
        for (i = 0; i < len; i++) {
            *buf8++ = MUSB_REGS->fifo[ep_idx].byte;
        }
    } else {
        count32 = len >> 2;
        count8 = len & 0x03;

        buf32 = (uint32_t *)buffer;

        while (count32--) {
            *buf32++ = MUSB_REGS->fifo[ep_idx].word;
        }

        buf8 = (uint8_t *)buf32;

        while (count8--) {
            *buf8++ = MUSB_REGS->fifo[ep_idx].byte;
        }
    }
}

static uint32_t musb_get_fifo_size(uint16_t mps, uint16_t *used)
{
    uint32_t size;

    for (uint8_t i = MUSB_TXFIFOSZ_SIZE_8; i <= MUSB_TXFIFOSZ_SIZE_2048; i++) {
        size = (8 << i);
        if (mps <= size) {
            *used = size;
            return i;
        }
    }

    *used = 0;
    return MUSB_TXFIFOSZ_SIZE_8;
}

static uint32_t usbd_musb_fifo_config(struct musb_fifo_cfg *cfg, uint32_t offset)
{
    uint16_t fifo_used;
    uint8_t c_size;
    uint16_t c_off;

    c_off = offset >> 3;
    c_size = musb_get_fifo_size(cfg->maxpacket, &fifo_used);

    MUSB_REGS->epidx = cfg->ep_num;

    switch (cfg->style) {
        case FIFO_TX:
            MUSB_REGS->txfifosz = c_size & MUSB_TXFIFOSZ_SIZE_MASK;
            MUSB_REGS->txfifoadd = c_off;
            break;
        case FIFO_RX:
            MUSB_REGS->rxfifosz = c_size & MUSB_RXFIFOSZ_SIZE_MASK;
            MUSB_REGS->rxfifoadd = c_off;
            break;
        case FIFO_TXRX:
            MUSB_REGS->txfifosz = c_size & MUSB_TXFIFOSZ_SIZE_MASK;
            MUSB_REGS->txfifoadd = c_off;
            MUSB_REGS->rxfifosz = c_size & MUSB_RXFIFOSZ_SIZE_MASK;
            MUSB_REGS->rxfifoadd = c_off;
            break;

        default:
            break;
    }

    return (offset + fifo_used);
}

#ifdef CONFIG_USB_MUSB_DMA_ENABLE
static struct musb_ep_state *musb_ep_state(uint8_t ep)
{
    uint8_t idx = USB_EP_GET_IDX(ep);

    return USB_EP_DIR_IS_IN(ep) ? &g_musb_udc.in_ep[idx] : &g_musb_udc.out_ep[idx];
}

static void musb_dma_start(uint8_t ep, uint32_t len)
{
    uint8_t idx = USB_EP_GET_IDX(ep);
    struct musb_ep_state *state = musb_ep_state(ep);
    struct __musb_dma_regs *dma = MUSB_DMA(idx);
    uint16_t ctl = (idx << MUSB_DMACTL_EP_SHIFT) | MUSB_DMACTL_BRSTM_INC16 | MUSB_DMACTL_IE;
    uint8_t csr = 0;

    if (USB_EP_DIR_IS_IN(ep)) {
        csr = MUSB_EP(idx)->txcsrh | MUSB_TXCSRH_MODE | MUSB_TXCSRH_DMAEN;

        ctl |= MUSB_DMACTL_DIR;
        if (len > state->ep_mps) {
            csr |= MUSB_TXCSRH_AUTOSET | MUSB_TXCSRH_DMAMOD;
            ctl |= MUSB_DMACTL_MODE;
        }
    }

    state->dma_active = true;
    dma->dmaaddr = (uint32_t)(uintptr_t)state->xfer_buf;
    dma->dmacount = len;
    dma->dmactl = ctl | MUSB_DMACTL_ENABLE;

    /* Arm the channel before allowing the FIFO to request DMA. */
    if (USB_EP_DIR_IS_IN(ep)) {
        MUSB_EP(idx)->txcsrh = csr;
        MUSB_REGS->txie |= MUSB_TXIE_EP(idx);
    } else {
        MUSB_EP(idx)->rxcsrh |= MUSB_RXCSRH_DMAEN;
    }
}

static void musb_dma_stop(uint8_t ep)
{
    struct musb_ep_state *state = musb_ep_state(ep);
    uint8_t idx = USB_EP_GET_IDX(ep);

    if (!state->dma_active) {
        return;
    }

    if (USB_EP_DIR_IS_IN(ep)) {
        /* DMAEN must be cleared before DMAMOD. */
        MUSB_EP(idx)->txcsrh &= ~(MUSB_TXCSRH_DMAEN | MUSB_TXCSRH_AUTOSET);
        MUSB_EP(idx)->txcsrh &= ~MUSB_TXCSRH_DMAMOD;
    } else {
        MUSB_EP(idx)->rxcsrh &= ~MUSB_RXCSRH_DMAEN;
    }
    MUSB_DMA(idx)->dmactl = 0;
    state->dma_active = false;
}

static void musb_dma_reset(void)
{
    for (uint8_t idx = 1; idx < g_musb_udc.total_ep_num; idx++) {
        musb_dma_stop(g_musb_udc.in_ep[idx].ep_enable ? USB_ENDPOINT_IN(idx) : idx);
    }
    if (g_musb_udc.dma_channels) {
        (void)MUSB_REGS->dmaintr;
    }
}
#endif

extern void usb_dc_low_level_init(uint8_t busid);
extern void usb_dc_low_level_deinit(uint8_t busid);

int usb_dc_init(uint8_t busid)
{
    uint16_t offset = 0;
    uint8_t cfg_num;
    struct musb_fifo_cfg *cfg;

    usb_dc_low_level_init(busid);

    memset(&g_musb_udc, 0, sizeof(g_musb_udc));
#ifdef CONFIG_USB_MUSB_SUNXI
    g_musb_udc.total_ep_num = MUSB_SUNXI_EP_NUM;
    g_musb_udc.dma_channels = MUSB_SUNXI_DMA_CHANNELS;
    g_musb_udc.ram_size = MUSB_SUNXI_RAM_SIZE;
#else
    uint8_t raminfo = MUSB_REGS->raminfo;
    uint8_t epinfo = MUSB_REGS->epinfo;
    uint8_t ram_bits = (raminfo & MUSB_RAMINFO_RAMBITS_MASK) >> MUSB_RAMINFO_RAMBITS_SHIFT;
    uint8_t tx_ep = (epinfo & MUSB_EPINFO_TXEP_MASK) >> MUSB_EPINFO_TXEP_SHIFT;
    uint8_t rx_ep = (epinfo & MUSB_EPINFO_RXEP_MASK) >> MUSB_EPINFO_RXEP_SHIFT;

    /* TX and RX share endpoint numbers. EP0 is separate. */
    g_musb_udc.total_ep_num = MIN(MAX(tx_ep, rx_ep) + 1U, ARRAY_SIZE(g_musb_udc.in_ep));
    g_musb_udc.dma_channels = (raminfo & MUSB_RAMINFO_DMACHAN_MASK) >> MUSB_RAMINFO_DMACHAN_SHIFT;
    g_musb_udc.ram_size = 1U << ram_bits;

    USB_LOG_INFO("MUSB RAMINFO=0x%02x RAM bits=%u RAM size=%u bytes DMA channels=%u\r\n",
                 raminfo, ram_bits, (unsigned int)g_musb_udc.ram_size, g_musb_udc.dma_channels);
    USB_LOG_INFO("MUSB EPINFO=0x%02x TX endpoints=%u RX endpoints=%u\r\n", epinfo, tx_ep, rx_ep);
#endif

#ifdef CONFIG_USB_HS
    MUSB_REGS->power |= MUSB_POWER_HSENAB;
#else
    MUSB_REGS->power &= ~MUSB_POWER_HSENAB;
#endif

    MUSB_REGS->epidx = 0;
    MUSB_REGS->faddr = 0;

    MUSB_REGS->devctl |= MUSB_DEVCTL_SESSION;

    cfg_num = usbd_get_musb_fifo_cfg(&cfg);

    for (uint8_t i = 0; i < cfg_num; i++) {
        offset = usbd_musb_fifo_config(&cfg[i], offset);
    }

    USB_ASSERT_MSG(offset <= g_musb_udc.ram_size, "Your fifo config is overflow, please check");

    /* Enable USB interrupts */
    MUSB_REGS->ie = MUSB_IE_RESET | MUSB_IE_SUSPEND | MUSB_IE_RESUME;
    MUSB_REGS->txie = MUSB_TXIE_EP(0);
    MUSB_REGS->rxie = 0;

#ifdef CONFIG_USBDEV_SOF_ENABLE
    MUSB_REGS->ie |= MUSB_IE_SOF;
#endif

    MUSB_REGS->power |= MUSB_POWER_SOFTCONN;
    return 0;
}

int usb_dc_deinit(uint8_t busid)
{
    MUSB_REGS->ie = 0;
    MUSB_REGS->txie = 0;
    MUSB_REGS->rxie = 0;

#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    musb_dma_reset();
#endif
    MUSB_REGS->power &= ~MUSB_POWER_SOFTCONN;

    usb_dc_low_level_deinit(busid);
    return 0;
}

int usbd_set_address(uint8_t busid, const uint8_t addr)
{
    if (addr == 0) {
        MUSB_REGS->faddr = 0;
    }

    g_musb_udc.dev_addr = addr;
    return 0;
}

int usbd_set_remote_wakeup(uint8_t busid)
{
    MUSB_REGS->power |= MUSB_POWER_RESUME;
    usbd_musb_delay_ms(10);
    MUSB_REGS->power &= ~MUSB_POWER_RESUME;
    return 0;
}

uint8_t usbd_get_port_speed(uint8_t busid)
{
    uint8_t speed = USB_SPEED_UNKNOWN;

    if (MUSB_REGS->power & MUSB_POWER_HSMODE) {
        speed = USB_SPEED_HIGH;
    } else if (MUSB_REGS->devctl & MUSB_DEVCTL_FSDEV) {
        speed = USB_SPEED_FULL;
    } else if (MUSB_REGS->devctl & MUSB_DEVCTL_LSDEV) {
        speed = USB_SPEED_LOW;
    }

    return speed;
}

int usbd_ep_open(uint8_t busid, const struct usb_endpoint_descriptor *ep)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep->bEndpointAddress);
    uint8_t old_ep_idx;
    uint8_t csr = 0;

    if (ep_idx == 0) {
        g_musb_udc.out_ep[0].ep_mps = USB_CTRL_EP_MPS;
        g_musb_udc.out_ep[0].ep_type = 0x00;
        g_musb_udc.out_ep[0].ep_enable = true;
        g_musb_udc.in_ep[0].ep_mps = USB_CTRL_EP_MPS;
        g_musb_udc.in_ep[0].ep_type = 0x00;
        g_musb_udc.in_ep[0].ep_enable = true;
        return 0;
    }

    USB_ASSERT_MSG(ep_idx < g_musb_udc.total_ep_num, "Ep addr %02x overflow", ep->bEndpointAddress);

#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    if (musb_ep_state(ep->bEndpointAddress)->ep_enable) {
        usbd_ep_close(busid, ep->bEndpointAddress);
    }
#endif

    old_ep_idx = MUSB_REGS->epidx;
    MUSB_REGS->epidx = ep_idx;

    if (USB_EP_DIR_IS_OUT(ep->bEndpointAddress)) {
        g_musb_udc.out_ep[ep_idx].ep_mps = USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize);
        g_musb_udc.out_ep[ep_idx].ep_type = USB_GET_ENDPOINT_TYPE(ep->bmAttributes);
        g_musb_udc.out_ep[ep_idx].ep_enable = true;

#ifndef CONFIG_USB_MUSB_SIFLI
        USB_ASSERT_MSG((8 << MUSB_REGS->rxfifosz) >= g_musb_udc.out_ep[ep_idx].ep_mps,
                       "Ep %02x fifo is overflow", ep->bEndpointAddress);
#endif

        MUSB_EP(ep_idx)->rxmaxp = USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize);

        if (USB_GET_ENDPOINT_TYPE(ep->bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
            csr = MUSB_RXCSRH_ISO;
        }
        MUSB_EP(ep_idx)->rxcsrh = csr;

        // Reset the Data toggle to zero.
        if (MUSB_EP(ep_idx)->rxcsrl & MUSB_RXCSRL_RXRDY) {
            MUSB_EP(ep_idx)->rxcsrl = (MUSB_RXCSRL_CLRDT | MUSB_RXCSRL_FLUSH);
        } else {
            MUSB_EP(ep_idx)->rxcsrl = MUSB_RXCSRL_CLRDT;
        }

        if (!g_musb_udc.in_ep[ep_idx].ep_enable) {
            MUSB_EP(ep_idx)->txcsrh &= ~MUSB_TXCSRH_MODE;
        }
    } else {
        g_musb_udc.in_ep[ep_idx].ep_mps = USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize);
        g_musb_udc.in_ep[ep_idx].ep_type = USB_GET_ENDPOINT_TYPE(ep->bmAttributes);
        g_musb_udc.in_ep[ep_idx].ep_enable = true;

#ifndef CONFIG_USB_MUSB_SIFLI
        USB_ASSERT_MSG((8 << MUSB_REGS->txfifosz) >= g_musb_udc.in_ep[ep_idx].ep_mps,
                       "Ep %02x fifo is overflow", ep->bEndpointAddress);
#endif

        MUSB_EP(ep_idx)->txmaxp = USB_GET_MAXPACKETSIZE(ep->wMaxPacketSize);

        if (USB_GET_ENDPOINT_TYPE(ep->bmAttributes) == USB_ENDPOINT_TYPE_ISOCHRONOUS) {
            csr = MUSB_TXCSRH_ISO;
        }
        MUSB_EP(ep_idx)->txcsrh = csr | MUSB_TXCSRH_MODE;

        // Reset the Data toggle to zero.
        if (MUSB_EP(ep_idx)->txcsrl & MUSB_TXCSRL_TXRDY) {
            MUSB_EP(ep_idx)->txcsrl = (MUSB_TXCSRL_CLRDT | MUSB_TXCSRL_FLUSH);
        } else {
            MUSB_EP(ep_idx)->txcsrl = MUSB_TXCSRL_CLRDT;
        }
    }

    MUSB_REGS->epidx = old_ep_idx;

    return 0;
}

int usbd_ep_close(uint8_t busid, const uint8_t ep)
{
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    uint8_t idx = USB_EP_GET_IDX(ep);
    struct musb_ep_state *state = musb_ep_state(ep);

    if (idx && state->ep_enable) {
        if (USB_EP_DIR_IS_IN(ep)) {
            MUSB_REGS->txie &= ~MUSB_TXIE_EP(idx);
        } else {
            MUSB_REGS->rxie &= ~MUSB_RXIE_EP(idx);
        }
        musb_dma_stop(ep);
        state->ep_enable = false;
    }
#endif
    return 0;
}

int usbd_ep_set_stall(uint8_t busid, const uint8_t ep)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep);
    uint8_t old_ep_idx;

    old_ep_idx = MUSB_REGS->epidx;
    MUSB_REGS->epidx = ep_idx;

    if (USB_EP_DIR_IS_OUT(ep)) {
        if (ep_idx == 0x00) {
            usb_ep0_state = USB_EP0_STATE_STALL;
            MUSB_EP(ep_idx)->csrl0 |= (MUSB_CSRL0_STALL | MUSB_CSRL0_RXRDYC);
        } else {
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
            MUSB_REGS->rxie &= ~MUSB_RXIE_EP(ep_idx);
            musb_dma_stop(ep);
#endif
            MUSB_EP(ep_idx)->rxcsrl |= MUSB_RXCSRL_STALL;
        }
    } else {
        if (ep_idx == 0x00) {
            usb_ep0_state = USB_EP0_STATE_STALL;
            MUSB_EP(ep_idx)->csrl0 |= (MUSB_CSRL0_STALL | MUSB_CSRL0_RXRDYC);
        } else {
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
            MUSB_REGS->txie &= ~MUSB_TXIE_EP(ep_idx);
            musb_dma_stop(ep);
#endif
            MUSB_EP(ep_idx)->txcsrl |= MUSB_TXCSRL_STALL;
        }
    }

    MUSB_REGS->epidx = old_ep_idx;
    return 0;
}

int usbd_ep_clear_stall(uint8_t busid, const uint8_t ep)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep);
    uint8_t old_ep_idx;

    old_ep_idx = MUSB_REGS->epidx;
    MUSB_REGS->epidx = ep_idx;

    if (USB_EP_DIR_IS_OUT(ep)) {
        if (ep_idx == 0x00) {
            MUSB_EP(ep_idx)->csrl0 &= ~MUSB_CSRL0_STALLED;
        } else {
            // Clear the stall on an OUT endpoint.
            MUSB_EP(ep_idx)->rxcsrl &= ~(MUSB_RXCSRL_STALL | MUSB_RXCSRL_STALLED);
            // Reset the data toggle.
            MUSB_EP(ep_idx)->rxcsrl |= MUSB_RXCSRL_CLRDT;
        }
    } else {
        if (ep_idx == 0x00) {
            MUSB_EP(ep_idx)->csrl0 &= ~MUSB_CSRL0_STALLED;
        } else {
            // Clear the stall on an IN endpoint.
            MUSB_EP(ep_idx)->txcsrl &= ~(MUSB_TXCSRL_STALL | MUSB_TXCSRL_STALLED);
            // Reset the data toggle.
            MUSB_EP(ep_idx)->txcsrl |= MUSB_TXCSRL_CLRDT;
        }
    }

    MUSB_REGS->epidx = old_ep_idx;
    return 0;
}

int usbd_ep_is_stalled(uint8_t busid, const uint8_t ep, uint8_t *stalled)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep);
    uint8_t old_ep_idx;

    old_ep_idx = MUSB_REGS->epidx;
    MUSB_REGS->epidx = ep_idx;

    if (USB_EP_DIR_IS_OUT(ep)) {
        if (MUSB_EP(ep_idx)->rxcsrl & MUSB_RXCSRL_STALL) {
            *stalled = 1;
        } else {
            *stalled = 0;
        }
    } else {
        if (MUSB_EP(ep_idx)->txcsrl & MUSB_TXCSRL_STALL) {
            *stalled = 1;
        } else {
            *stalled = 0;
        }
    }
    MUSB_REGS->epidx = old_ep_idx;
    return 0;
}

int usbd_ep_start_write(uint8_t busid, const uint8_t ep, const uint8_t *data, uint32_t data_len)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep);
    uint8_t old_ep_idx;

    USB_ASSERT_MSG(!((uintptr_t)data % CONFIG_USB_ALIGN_SIZE), "data is not aligned %d", CONFIG_USB_ALIGN_SIZE);

    if (!data && data_len) {
        return -1;
    }

    if (!g_musb_udc.in_ep[ep_idx].ep_enable) {
        return -2;
    }
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    if (g_musb_udc.in_ep[ep_idx].dma_active) {
        return -3;
    }
#endif

    old_ep_idx = MUSB_REGS->epidx;
    MUSB_REGS->epidx = ep_idx;

    if (MUSB_EP(ep_idx)->txcsrl & MUSB_TXCSRL_TXRDY) {
        MUSB_REGS->epidx = old_ep_idx;
        return -3;
    }

    g_musb_udc.in_ep[ep_idx].xfer_buf = (uint8_t *)data;
    g_musb_udc.in_ep[ep_idx].xfer_len = data_len;
    g_musb_udc.in_ep[ep_idx].actual_xfer_len = 0;

    if (data_len == 0) {
        if (ep_idx == 0x00) {
            if (g_musb_udc.setup.wLength == 0) {
                usb_ep0_state = USB_EP0_STATE_IN_STATUS;
            } else {
                usb_ep0_state = USB_EP0_STATE_IN_ZLP;
            }
            MUSB_EP(ep_idx)->csrl0 = (MUSB_CSRL0_TXRDY | MUSB_CSRL0_DATAEND);
        } else {
            MUSB_EP(ep_idx)->txcsrl = MUSB_TXCSRL_TXRDY;
            MUSB_REGS->txie |= MUSB_TXIE_EP(ep_idx);
        }
        MUSB_REGS->epidx = old_ep_idx;
        return 0;
    }

#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    if (ep_idx && ep_idx < g_musb_udc.dma_channels) {
        usb_dcache_clean((uintptr_t)data, USB_ALIGN_UP(data_len, CONFIG_USB_ALIGN_SIZE));
        musb_dma_start(ep, data_len);
        MUSB_REGS->epidx = old_ep_idx;
        return 0;
    }
#endif
    data_len = MIN(data_len, g_musb_udc.in_ep[ep_idx].ep_mps);

    musb_write_packet(ep_idx, (uint8_t *)data, data_len);
    MUSB_REGS->txie |= MUSB_TXIE_EP(ep_idx);

    if (ep_idx == 0x00) {
        usb_ep0_state = USB_EP0_STATE_IN_DATA;
        if (data_len < g_musb_udc.in_ep[ep_idx].ep_mps) {
            MUSB_EP(ep_idx)->csrl0 = (MUSB_CSRL0_TXRDY | MUSB_CSRL0_DATAEND);
        } else {
            MUSB_EP(ep_idx)->csrl0 = MUSB_CSRL0_TXRDY;
        }
    } else {
        MUSB_EP(ep_idx)->txcsrl = MUSB_TXCSRL_TXRDY;
    }

    MUSB_REGS->epidx = old_ep_idx;
    return 0;
}

int usbd_ep_start_read(uint8_t busid, const uint8_t ep, uint8_t *data, uint32_t data_len)
{
    uint8_t ep_idx = USB_EP_GET_IDX(ep);
    uint8_t old_ep_idx;

    USB_ASSERT_MSG(!((uintptr_t)data % CONFIG_USB_ALIGN_SIZE), "data is not aligned %d", CONFIG_USB_ALIGN_SIZE);

    if (!data && data_len) {
        return -1;
    }

    if (!g_musb_udc.out_ep[ep_idx].ep_enable) {
        return -2;
    }
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    if (g_musb_udc.out_ep[ep_idx].dma_active) {
        return -3;
    }
#endif

    old_ep_idx = MUSB_REGS->epidx;
    MUSB_REGS->epidx = ep_idx;

    g_musb_udc.out_ep[ep_idx].xfer_buf = data;
    g_musb_udc.out_ep[ep_idx].xfer_len = data_len;
    g_musb_udc.out_ep[ep_idx].actual_xfer_len = 0;

    if (data_len == 0) {
        if (ep_idx == 0) {
            usb_ep0_state = USB_EP0_STATE_SETUP;
        }
        MUSB_REGS->epidx = old_ep_idx;
        return 0;
    }
    if (ep_idx == 0) {
        usb_ep0_state = USB_EP0_STATE_OUT_DATA;
    } else {
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
        if (ep_idx < g_musb_udc.dma_channels) {
            usb_dcache_invalidate((uintptr_t)data, USB_ALIGN_UP(data_len, CONFIG_USB_ALIGN_SIZE));
        }
#endif
        MUSB_REGS->rxie |= MUSB_RXIE_EP(ep_idx);
    }
    MUSB_REGS->epidx = old_ep_idx;
    return 0;
}

static void handle_ep0(void)
{
    uint8_t ep_idx = 0; // EP0 index is always 0
    uint8_t ep0_status = MUSB_EP(ep_idx)->csrl0;
    uint16_t read_count;

    if (ep0_status & MUSB_CSRL0_STALLED) {
        MUSB_EP(ep_idx)->csrl0 &= ~MUSB_CSRL0_STALLED;
        usb_ep0_state = USB_EP0_STATE_SETUP;
        return;
    }

    if (ep0_status & MUSB_CSRL0_SETEND) {
        MUSB_EP(ep_idx)->csrl0 = MUSB_CSRL0_SETENDC;
    }

    if (g_musb_udc.dev_addr > 0) {
        MUSB_REGS->faddr = g_musb_udc.dev_addr;
        g_musb_udc.dev_addr = 0;
    }

    /* The next SETUP can already be in the FIFO at the status IN interrupt. */
    if (usb_ep0_state == USB_EP0_STATE_IN_STATUS || usb_ep0_state == USB_EP0_STATE_IN_ZLP) {
        usb_ep0_state = USB_EP0_STATE_SETUP;
        usbd_event_ep_in_complete_handler(0, 0x80, 0);
    }

    switch (usb_ep0_state) {
        case USB_EP0_STATE_SETUP:
            if (ep0_status & MUSB_CSRL0_RXRDY) {
                read_count = MUSB_EP(ep_idx)->count0;

                if (read_count != 8) {
                    return;
                }

                musb_read_packet(ep_idx, (uint8_t *)&g_musb_udc.setup, 8);
                if (g_musb_udc.setup.wLength) {
                    MUSB_EP(ep_idx)->csrl0 = MUSB_CSRL0_RXRDYC;
                } else {
                    MUSB_EP(ep_idx)->csrl0 = (MUSB_CSRL0_RXRDYC | MUSB_CSRL0_DATAEND);
                }

                usbd_event_ep0_setup_complete_handler(0, (uint8_t *)&g_musb_udc.setup);
            }
            break;

        case USB_EP0_STATE_IN_DATA:
            if (g_musb_udc.in_ep[0].xfer_len > g_musb_udc.in_ep[0].ep_mps) {
                g_musb_udc.in_ep[0].actual_xfer_len += g_musb_udc.in_ep[0].ep_mps;
                g_musb_udc.in_ep[0].xfer_len -= g_musb_udc.in_ep[0].ep_mps;
            } else {
                g_musb_udc.in_ep[0].actual_xfer_len += g_musb_udc.in_ep[0].xfer_len;
                g_musb_udc.in_ep[0].xfer_len = 0;
            }

            usbd_event_ep_in_complete_handler(0, 0x80, g_musb_udc.in_ep[0].actual_xfer_len);

            break;
        case USB_EP0_STATE_OUT_DATA:
            if (ep0_status & MUSB_CSRL0_RXRDY) {
                read_count = MUSB_EP(ep_idx)->count0;

                musb_read_packet(0, g_musb_udc.out_ep[0].xfer_buf, read_count);
                g_musb_udc.out_ep[0].xfer_buf += read_count;
                g_musb_udc.out_ep[0].actual_xfer_len += read_count;

                if (read_count < g_musb_udc.out_ep[0].ep_mps) {
                    usbd_event_ep_out_complete_handler(0, 0x00, g_musb_udc.out_ep[0].actual_xfer_len);
                    MUSB_EP(ep_idx)->csrl0 = (MUSB_CSRL0_RXRDYC | MUSB_CSRL0_DATAEND);
                    usb_ep0_state = USB_EP0_STATE_IN_STATUS;
                } else {
                    MUSB_EP(ep_idx)->csrl0 = MUSB_CSRL0_RXRDYC;
                }
            }
            break;
        default:
            break;
    }
}

static void musb_rx_complete(uint8_t idx, uint16_t count)
{
    struct musb_ep_state *state = &g_musb_udc.out_ep[idx];

    MUSB_EP(idx)->rxcsrl &= ~MUSB_RXCSRL_RXRDY;
    state->xfer_buf += count;
    state->actual_xfer_len += count;
    state->xfer_len -= count;

    if (count < state->ep_mps || !state->xfer_len) {
        MUSB_REGS->rxie &= ~MUSB_RXIE_EP(idx);
        usbd_event_ep_out_complete_handler(0, idx, state->actual_xfer_len);
    } else {
        MUSB_REGS->rxie |= MUSB_RXIE_EP(idx);
    }
}

#ifdef CONFIG_USB_MUSB_DMA_ENABLE
static uint32_t musb_dma_irq(uint32_t txis)
{
    uint8_t status = MUSB_REGS->dmaintr;

    for (uint8_t idx = 1; status && idx < g_musb_udc.total_ep_num; idx++) {
        uint8_t ep;
        struct musb_ep_state *state;
        uint16_t ctl;

        ep = g_musb_udc.in_ep[idx].ep_enable ? USB_ENDPOINT_IN(idx) : idx;
        state = musb_ep_state(ep);
        if (!state->dma_active || !(status & MUSB_DMAINTR_CH(idx))) {
            continue;
        }
        status &= ~MUSB_DMAINTR_CH(idx);

        MUSB_REGS->epidx = idx;
        ctl = MUSB_DMA(idx)->dmactl;
        musb_dma_stop(ep);
        if (ctl & MUSB_DMACTL_ERR) {
            if (USB_EP_DIR_IS_IN(ep)) {
                txis &= ~MUSB_TXIS_EP(idx);
            }
            USB_LOG_ERR("MUSB DMA bus error on ep %02x\r\n", ep);
            usbd_ep_set_stall(0, ep);
            continue;
        }

        if (USB_EP_DIR_IS_OUT(ep)) {
            musb_rx_complete(idx, state->rx_count);
        } else if (!(ctl & MUSB_DMACTL_MODE) || (state->xfer_len % state->ep_mps)) {
            /* AUTOSET leaves a short tail in the FIFO. */
            txis &= ~MUSB_TXIS_EP(idx);
            MUSB_EP(idx)->txcsrl = MUSB_TXCSRL_TXRDY;
        } else {
            /* The host may already have consumed the last full packet. */
            txis |= MUSB_TXIS_EP(idx);
        }
    }
    return txis;
}
#endif

void USBD_IRQHandler(uint8_t busid)
{
    uint32_t is;
    uint32_t txis;
    uint32_t rxis;
    uint8_t old_ep_idx;
    uint8_t ep_idx;

    if (MUSB_REGS->devctl & MUSB_DEVCTL_HOST) {
        return;
    }

    is = MUSB_REGS->is;
    txis = MUSB_REGS->txis;
    rxis = MUSB_REGS->rxis;

    MUSB_REGS->is = is;

    old_ep_idx = MUSB_REGS->epidx;

    /* Receive a reset signal from the USB bus */
    if (is & MUSB_IS_RESET) {
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
        musb_dma_reset();
#endif
        g_musb_udc.dev_addr = 0;
        memset(&g_musb_udc.setup, 0, sizeof(g_musb_udc.setup));
        memset(g_musb_udc.in_ep, 0, sizeof(g_musb_udc.in_ep));
        memset(g_musb_udc.out_ep, 0, sizeof(g_musb_udc.out_ep));
        usbd_event_reset_handler(0);
        MUSB_REGS->txie = MUSB_TXIE_EP(0);
        MUSB_REGS->rxie = 0;

        usb_ep0_state = USB_EP0_STATE_SETUP;
    }

#ifdef CONFIG_USBDEV_SOF_ENABLE
    if (is & MUSB_IS_SOF) {
        usbd_event_sof_handler(0);
    }
#endif

    if (is & MUSB_IS_RESUME) {
        usbd_event_resume_handler(0);
    }

    if (is & MUSB_IS_SUSPEND) {
        usbd_event_suspend_handler(0);
    }

    txis &= MUSB_REGS->txie;
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
    if (g_musb_udc.dma_channels) {
        txis = musb_dma_irq(txis);
    }
#endif

    /* Handle EP0 interrupt */
    if (txis & MUSB_TXIS_EP(0)) {
        MUSB_REGS->txis = MUSB_TXIS_EP(0);
        MUSB_REGS->epidx = 0;
        handle_ep0();
        txis &= ~MUSB_TXIS_EP(0);
    }

    for (ep_idx = 1; txis && ep_idx < g_musb_udc.total_ep_num; ep_idx++) {
        if (txis & MUSB_TXIS_EP(ep_idx)) {
            struct musb_ep_state *state = &g_musb_udc.in_ep[ep_idx];
            uint32_t count = MIN(state->xfer_len, state->ep_mps);

            MUSB_REGS->epidx = ep_idx;
            MUSB_REGS->txis = MUSB_TXIS_EP(ep_idx);
            txis &= ~MUSB_TXIS_EP(ep_idx);
            if (MUSB_EP(ep_idx)->txcsrl & MUSB_TXCSRL_UNDRN) {
                MUSB_EP(ep_idx)->txcsrl &= ~MUSB_TXCSRL_UNDRN;
            }

#ifdef CONFIG_USB_MUSB_DMA_ENABLE
            if (ep_idx < g_musb_udc.dma_channels) {
                if (state->dma_active || (MUSB_EP(ep_idx)->txcsrl & (MUSB_TXCSRL_TXRDY | MUSB_TXCSRL_FIFONE))) {
                    continue;
                }
                count = state->xfer_len;
            }
#endif
            state->actual_xfer_len += count;
            state->xfer_len -= count;
            if (!state->xfer_len) {
                MUSB_REGS->txie &= ~MUSB_TXIE_EP(ep_idx);
                usbd_event_ep_in_complete_handler(0, ep_idx | 0x80, state->actual_xfer_len);
            } else {
                state->xfer_buf += count;
                musb_write_packet(ep_idx, state->xfer_buf, MIN(state->xfer_len, state->ep_mps));
                MUSB_EP(ep_idx)->txcsrl = MUSB_TXCSRL_TXRDY;
            }
        }
    }

    rxis &= MUSB_REGS->rxie;
    for (ep_idx = 1; rxis && ep_idx < g_musb_udc.total_ep_num; ep_idx++) {
        if (rxis & MUSB_RXIS_EP(ep_idx)) {
            struct musb_ep_state *state = &g_musb_udc.out_ep[ep_idx];

            MUSB_REGS->epidx = ep_idx;
            MUSB_REGS->rxis = MUSB_RXIS_EP(ep_idx);
            rxis &= ~MUSB_RXIS_EP(ep_idx);
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
            if (state->dma_active) {
                continue;
            }
#endif
            if (MUSB_EP(ep_idx)->rxcsrl & MUSB_RXCSRL_RXRDY) {
                uint16_t read_count = MUSB_EP(ep_idx)->rxcount;

                read_count = MIN(read_count, state->xfer_len);
#ifdef CONFIG_USB_MUSB_DMA_ENABLE
                if (ep_idx < g_musb_udc.dma_channels && read_count) {
                    state->rx_count = read_count;
                    musb_dma_start(ep_idx, read_count);
                    continue;
                }
#endif
                musb_read_packet(ep_idx, state->xfer_buf, read_count);
                musb_rx_complete(ep_idx, read_count);
            }
        }
    }

    MUSB_REGS->epidx = old_ep_idx;
}
