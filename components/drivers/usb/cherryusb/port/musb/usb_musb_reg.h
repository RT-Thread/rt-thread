/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef __USB_MUSB_REG_H__
#define __USB_MUSB_REG_H__

#include <stdint.h>

/* Common registers */
#define MUSB_FADDR_VALUE_SHIFT 0
#define MUSB_FADDR_VALUE_MASK  (0x7fU << MUSB_FADDR_VALUE_SHIFT)

#define MUSB_POWER_ISOUP    (1U << 7)
#define MUSB_POWER_SOFTCONN (1U << 6)
#define MUSB_POWER_HSENAB   (1U << 5)
#define MUSB_POWER_HSMODE   (1U << 4)
#define MUSB_POWER_RESET    (1U << 3)
#define MUSB_POWER_RESUME   (1U << 2)
#define MUSB_POWER_SUSPEND  (1U << 1)
#define MUSB_POWER_PWRDNPHY (1U << 0)

#define MUSB_TXIS_EP(n) (1U << (n))
#define MUSB_RXIS_EP(n) (1U << (n))
#define MUSB_TXIE_EP(n) (1U << (n))
#define MUSB_RXIE_EP(n) (1U << (n))

#define MUSB_IS_VBUSERR (1U << 7)
#define MUSB_IS_SESREQ  (1U << 6)
#define MUSB_IS_DISCON  (1U << 5)
#define MUSB_IS_CONN    (1U << 4)
#define MUSB_IS_SOF     (1U << 3)
#define MUSB_IS_BABBLE  (1U << 2)
#define MUSB_IS_RESET   (1U << 2)
#define MUSB_IS_RESUME  (1U << 1)
#define MUSB_IS_SUSPEND (1U << 0)

#define MUSB_IE_VBUSERR (1U << 7)
#define MUSB_IE_SESREQ  (1U << 6)
#define MUSB_IE_DISCON  (1U << 5)
#define MUSB_IE_CONN    (1U << 4)
#define MUSB_IE_SOF     (1U << 3)
#define MUSB_IE_BABBLE  (1U << 2)
#define MUSB_IE_RESET   (1U << 2)
#define MUSB_IE_RESUME  (1U << 1)
#define MUSB_IE_SUSPEND (1U << 0)

#define MUSB_FRAME_VALUE_SHIFT 0
#define MUSB_FRAME_VALUE_MASK  (0x7ffU << MUSB_FRAME_VALUE_SHIFT)

#define MUSB_EPIDX_VALUE_SHIFT 0
#define MUSB_EPIDX_VALUE_MASK  (0xfU << MUSB_EPIDX_VALUE_SHIFT)

#define MUSB_TEST_FORCEH     (1U << 7)
#define MUSB_TEST_FIFOACC    (1U << 6)
#define MUSB_TEST_FORCEFS    (1U << 5)
#define MUSB_TEST_FORCEHS    (1U << 4)
#define MUSB_TEST_TESTPKT    (1U << 3)
#define MUSB_TEST_TESTK      (1U << 2)
#define MUSB_TEST_TESTJ      (1U << 1)
#define MUSB_TEST_TESTSE0NAK (1U << 0)

#define MUSB_DEVCTL_DEV         (1U << 7)
#define MUSB_DEVCTL_FSDEV       (1U << 6)
#define MUSB_DEVCTL_LSDEV       (1U << 5)
#define MUSB_DEVCTL_VBUS_SHIFT  3
#define MUSB_DEVCTL_VBUS_MASK   (0x3U << MUSB_DEVCTL_VBUS_SHIFT)
#define MUSB_DEVCTL_VBUS_NONE   (0U << MUSB_DEVCTL_VBUS_SHIFT)
#define MUSB_DEVCTL_VBUS_SEND   (1U << MUSB_DEVCTL_VBUS_SHIFT)
#define MUSB_DEVCTL_VBUS_AVALID (2U << MUSB_DEVCTL_VBUS_SHIFT)
#define MUSB_DEVCTL_VBUS_VALID  (3U << MUSB_DEVCTL_VBUS_SHIFT)
#define MUSB_DEVCTL_HOST        (1U << 2)
#define MUSB_DEVCTL_HOSTREQ     (1U << 1)
#define MUSB_DEVCTL_SESSION     (1U << 0)

#define MUSB_CCONF_TXEDMA (1U << 1)
#define MUSB_CCONF_RXEDMA (1U << 0)

#define MUSB_TXFIFOSZ_DPB        (1U << 4)
#define MUSB_TXFIFOSZ_SIZE_SHIFT 0
#define MUSB_TXFIFOSZ_SIZE_MASK  (0xfU << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_8     (0U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_16    (1U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_32    (2U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_64    (3U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_128   (4U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_256   (5U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_512   (6U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_1024  (7U << MUSB_TXFIFOSZ_SIZE_SHIFT)
#define MUSB_TXFIFOSZ_SIZE_2048  (8U << MUSB_TXFIFOSZ_SIZE_SHIFT)

#define MUSB_RXFIFOSZ_DPB        (1U << 4)
#define MUSB_RXFIFOSZ_SIZE_SHIFT 0
#define MUSB_RXFIFOSZ_SIZE_MASK  (0xfU << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_8     (0U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_16    (1U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_32    (2U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_64    (3U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_128   (4U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_256   (5U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_512   (6U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_1024  (7U << MUSB_RXFIFOSZ_SIZE_SHIFT)
#define MUSB_RXFIFOSZ_SIZE_2048  (8U << MUSB_RXFIFOSZ_SIZE_SHIFT)

#define MUSB_TXFIFOADD_ADDR_SHIFT 0
#define MUSB_TXFIFOADD_ADDR_MASK  (0x1ffU << MUSB_TXFIFOADD_ADDR_SHIFT)

#define MUSB_RXFIFOADD_ADDR_SHIFT 0
#define MUSB_RXFIFOADD_ADDR_MASK  (0x1ffU << MUSB_RXFIFOADD_ADDR_SHIFT)

#define MUSB_ULPIVBUSCTL_USEEXTVBUSIND (1U << 1)
#define MUSB_ULPIVBUSCTL_USEEXTVBUS    (1U << 0)

#define MUSB_ULPIREGDATA_REGDATA_SHIFT 0
#define MUSB_ULPIREGDATA_REGDATA_MASK  (0xffU << MUSB_ULPIREGDATA_REGDATA_SHIFT)

#define MUSB_ULPIREGADDR_ADDR_SHIFT 0
#define MUSB_ULPIREGADDR_ADDR_MASK  (0xffU << MUSB_ULPIREGADDR_ADDR_SHIFT)

#define MUSB_ULPIREGCTL_RDWR     (1U << 2)
#define MUSB_ULPIREGCTL_REGCMPLT (1U << 1)
#define MUSB_ULPIREGCTL_REGACC   (1U << 0)

#define MUSB_EPINFO_RXEP_SHIFT 4
#define MUSB_EPINFO_RXEP_MASK  (0xfU << MUSB_EPINFO_RXEP_SHIFT)
#define MUSB_EPINFO_TXEP_SHIFT 0
#define MUSB_EPINFO_TXEP_MASK  (0xfU << MUSB_EPINFO_TXEP_SHIFT)

#define MUSB_RAMINFO_DMACHAN_SHIFT 4
#define MUSB_RAMINFO_DMACHAN_MASK  (0xfU << MUSB_RAMINFO_DMACHAN_SHIFT)
#define MUSB_RAMINFO_RAMBITS_SHIFT 0
#define MUSB_RAMINFO_RAMBITS_MASK  (0xfU << MUSB_RAMINFO_RAMBITS_SHIFT)

#define MUSB_CONTIM_WTCON_SHIFT 4
#define MUSB_CONTIM_WTCON_MASK  (0xfU << MUSB_CONTIM_WTCON_SHIFT)
#define MUSB_CONTIM_WTID_SHIFT  0
#define MUSB_CONTIM_WTID_MASK   (0xfU << MUSB_CONTIM_WTID_SHIFT)

#define MUSB_VPLEN_VPLEN_SHIFT 0
#define MUSB_VPLEN_VPLEN_MASK  (0xffU << MUSB_VPLEN_VPLEN_SHIFT)

#define MUSB_HSEOF_HSEOFG_SHIFT 0
#define MUSB_HSEOF_HSEOFG_MASK  (0xffU << MUSB_HSEOF_HSEOFG_SHIFT)

#define MUSB_FSEOF_FSEOFG_SHIFT 0
#define MUSB_FSEOF_FSEOFG_MASK  (0xffU << MUSB_FSEOF_FSEOFG_SHIFT)

#define MUSB_LSEOF_LSEOFG_SHIFT 0
#define MUSB_LSEOF_LSEOFG_MASK  (0xffU << MUSB_LSEOF_LSEOFG_SHIFT)

/* Multipoint bus control: device address and hub/TT routing. */
#define MUSB_TXFUNCADDR_ADDR_SHIFT 0
#define MUSB_TXFUNCADDR_ADDR_MASK  (0x7fU << MUSB_TXFUNCADDR_ADDR_SHIFT)

#define MUSB_TXHUBADDR_ADDR_SHIFT 0
#define MUSB_TXHUBADDR_ADDR_MASK  (0x7fU << MUSB_TXHUBADDR_ADDR_SHIFT)

#define MUSB_TXHUBPORT_PORT_SHIFT 0
#define MUSB_TXHUBPORT_PORT_MASK  (0x7fU << MUSB_TXHUBPORT_PORT_SHIFT)

#define MUSB_RXFUNCADDR_ADDR_SHIFT 0
#define MUSB_RXFUNCADDR_ADDR_MASK  (0x7fU << MUSB_RXFUNCADDR_ADDR_SHIFT)

#define MUSB_RXHUBADDR_ADDR_SHIFT 0
#define MUSB_RXHUBADDR_ADDR_MASK  (0x7fU << MUSB_RXHUBADDR_ADDR_SHIFT)

#define MUSB_RXHUBPORT_PORT_SHIFT 0
#define MUSB_RXHUBPORT_PORT_MASK  (0x7fU << MUSB_RXHUBPORT_PORT_SHIFT)

/* Endpoint zero */
#define MUSB_CSRL0_NAKTO   (1U << 7)
#define MUSB_CSRL0_SETENDC (1U << 7)
#define MUSB_CSRL0_STATUS  (1U << 6)
#define MUSB_CSRL0_RXRDYC  (1U << 6)
#define MUSB_CSRL0_REQPKT  (1U << 5)
#define MUSB_CSRL0_STALL   (1U << 5)
#define MUSB_CSRL0_SETEND  (1U << 4)
#define MUSB_CSRL0_ERROR   (1U << 4)
#define MUSB_CSRL0_DATAEND (1U << 3)
#define MUSB_CSRL0_SETUP   (1U << 3)
#define MUSB_CSRL0_STALLED (1U << 2)
#define MUSB_CSRL0_TXRDY   (1U << 1)
#define MUSB_CSRL0_RXRDY   (1U << 0)

#define MUSB_CSRH0_DISPING (1U << 3)
#define MUSB_CSRH0_DTWE    (1U << 2)
#define MUSB_CSRH0_DT      (1U << 1)
#define MUSB_CSRH0_FLUSH   (1U << 0)

#define MUSB_COUNT0_COUNT_SHIFT 0
#define MUSB_COUNT0_COUNT_MASK  (0x7fU << MUSB_COUNT0_COUNT_SHIFT)

#define MUSB_TYPE0_SPEED_SHIFT 6
#define MUSB_TYPE0_SPEED_MASK  (0x3U << MUSB_TYPE0_SPEED_SHIFT)
#define MUSB_TYPE0_SPEED_HIGH  (1U << MUSB_TYPE0_SPEED_SHIFT)
#define MUSB_TYPE0_SPEED_FULL  (2U << MUSB_TYPE0_SPEED_SHIFT)
#define MUSB_TYPE0_SPEED_LOW   (3U << MUSB_TYPE0_SPEED_SHIFT)

#define MUSB_NAKLMT_NAKLMT_SHIFT 0
#define MUSB_NAKLMT_NAKLMT_MASK  (0x1fU << MUSB_NAKLMT_NAKLMT_SHIFT)

/* Transmit and receive endpoints */
#define MUSB_TXMAXP_MAXLOAD_SHIFT 0
#define MUSB_TXMAXP_MAXLOAD_MASK  (0x7ffU << MUSB_TXMAXP_MAXLOAD_SHIFT)

#define MUSB_TXCSRL_NAKTO   (1U << 7)
#define MUSB_TXCSRL_CLRDT   (1U << 6)
#define MUSB_TXCSRL_STALLED (1U << 5)
#define MUSB_TXCSRL_STALL   (1U << 4)
#define MUSB_TXCSRL_SETUP   (1U << 4)
#define MUSB_TXCSRL_FLUSH   (1U << 3)
#define MUSB_TXCSRL_ERROR   (1U << 2)
#define MUSB_TXCSRL_UNDRN   (1U << 2)
#define MUSB_TXCSRL_FIFONE  (1U << 1)
#define MUSB_TXCSRL_TXRDY   (1U << 0)

#define MUSB_TXCSRH_AUTOSET (1U << 7)
#define MUSB_TXCSRH_ISO     (1U << 6)
#define MUSB_TXCSRH_MODE    (1U << 5)
#define MUSB_TXCSRH_DMAEN   (1U << 4)
#define MUSB_TXCSRH_FDT     (1U << 3)
#define MUSB_TXCSRH_DMAMOD  (1U << 2)
#define MUSB_TXCSRH_DTWE    (1U << 1)
#define MUSB_TXCSRH_DT      (1U << 0)

#define MUSB_RXMAXP_MAXLOAD_SHIFT 0
#define MUSB_RXMAXP_MAXLOAD_MASK  (0x7ffU << MUSB_RXMAXP_MAXLOAD_SHIFT)

#define MUSB_RXCSRL_CLRDT   (1U << 7)
#define MUSB_RXCSRL_STALLED (1U << 6)
#define MUSB_RXCSRL_STALL   (1U << 5)
#define MUSB_RXCSRL_REQPKT  (1U << 5)
#define MUSB_RXCSRL_FLUSH   (1U << 4)
#define MUSB_RXCSRL_DATAERR (1U << 3)
#define MUSB_RXCSRL_NAKTO   (1U << 3)
#define MUSB_RXCSRL_OVER    (1U << 2)
#define MUSB_RXCSRL_ERROR   (1U << 2)
#define MUSB_RXCSRL_FULL    (1U << 1)
#define MUSB_RXCSRL_RXRDY   (1U << 0)

#define MUSB_RXCSRH_AUTOCL   (1U << 7)
#define MUSB_RXCSRH_AUTORQ   (1U << 6)
#define MUSB_RXCSRH_ISO      (1U << 6)
#define MUSB_RXCSRH_DMAEN    (1U << 5)
#define MUSB_RXCSRH_DISNYET  (1U << 4)
#define MUSB_RXCSRH_PIDERR   (1U << 4)
#define MUSB_RXCSRH_DMAMOD   (1U << 3)
#define MUSB_RXCSRH_DTWE     (1U << 2)
#define MUSB_RXCSRH_DT       (1U << 1)
#define MUSB_RXCSRH_INCOMPRX (1U << 0)

#define MUSB_RXCOUNT_COUNT_SHIFT 0
#define MUSB_RXCOUNT_COUNT_MASK  (0x1fffU << MUSB_RXCOUNT_COUNT_SHIFT)

#define MUSB_TXTYPE_SPEED_SHIFT 6
#define MUSB_TXTYPE_SPEED_MASK  (0x3U << MUSB_TXTYPE_SPEED_SHIFT)
#define MUSB_TXTYPE_SPEED_DFLT  (0U << MUSB_TXTYPE_SPEED_SHIFT)
#define MUSB_TXTYPE_SPEED_HIGH  (1U << MUSB_TXTYPE_SPEED_SHIFT)
#define MUSB_TXTYPE_SPEED_FULL  (2U << MUSB_TXTYPE_SPEED_SHIFT)
#define MUSB_TXTYPE_SPEED_LOW   (3U << MUSB_TXTYPE_SPEED_SHIFT)
#define MUSB_TXTYPE_PROTO_SHIFT 4
#define MUSB_TXTYPE_PROTO_MASK  (0x3U << MUSB_TXTYPE_PROTO_SHIFT)
#define MUSB_TXTYPE_PROTO_CTRL  (0U << MUSB_TXTYPE_PROTO_SHIFT)
#define MUSB_TXTYPE_PROTO_ISOC  (1U << MUSB_TXTYPE_PROTO_SHIFT)
#define MUSB_TXTYPE_PROTO_BULK  (2U << MUSB_TXTYPE_PROTO_SHIFT)
#define MUSB_TXTYPE_PROTO_INT   (3U << MUSB_TXTYPE_PROTO_SHIFT)
#define MUSB_TXTYPE_TEP_SHIFT   0
#define MUSB_TXTYPE_TEP_MASK    (0xfU << MUSB_TXTYPE_TEP_SHIFT)

#define MUSB_TXINTERVAL_NAKLMT_SHIFT 0
#define MUSB_TXINTERVAL_NAKLMT_MASK  (0xffU << MUSB_TXINTERVAL_NAKLMT_SHIFT)
#define MUSB_TXINTERVAL_TXPOLL_SHIFT 0
#define MUSB_TXINTERVAL_TXPOLL_MASK  (0xffU << MUSB_TXINTERVAL_TXPOLL_SHIFT)

#define MUSB_RXTYPE_SPEED_SHIFT 6
#define MUSB_RXTYPE_SPEED_MASK  (0x3U << MUSB_RXTYPE_SPEED_SHIFT)
#define MUSB_RXTYPE_SPEED_DFLT  (0U << MUSB_RXTYPE_SPEED_SHIFT)
#define MUSB_RXTYPE_SPEED_HIGH  (1U << MUSB_RXTYPE_SPEED_SHIFT)
#define MUSB_RXTYPE_SPEED_FULL  (2U << MUSB_RXTYPE_SPEED_SHIFT)
#define MUSB_RXTYPE_SPEED_LOW   (3U << MUSB_RXTYPE_SPEED_SHIFT)
#define MUSB_RXTYPE_PROTO_SHIFT 4
#define MUSB_RXTYPE_PROTO_MASK  (0x3U << MUSB_RXTYPE_PROTO_SHIFT)
#define MUSB_RXTYPE_PROTO_CTRL  (0U << MUSB_RXTYPE_PROTO_SHIFT)
#define MUSB_RXTYPE_PROTO_ISOC  (1U << MUSB_RXTYPE_PROTO_SHIFT)
#define MUSB_RXTYPE_PROTO_BULK  (2U << MUSB_RXTYPE_PROTO_SHIFT)
#define MUSB_RXTYPE_PROTO_INT   (3U << MUSB_RXTYPE_PROTO_SHIFT)
#define MUSB_RXTYPE_TEP_SHIFT   0
#define MUSB_RXTYPE_TEP_MASK    (0xfU << MUSB_RXTYPE_TEP_SHIFT)

#define MUSB_RXINTERVAL_RXPOLL_SHIFT 0
#define MUSB_RXINTERVAL_RXPOLL_MASK  (0xffU << MUSB_RXINTERVAL_RXPOLL_SHIFT)
#define MUSB_RXINTERVAL_NAKLMT_SHIFT 0
#define MUSB_RXINTERVAL_NAKLMT_MASK  (0xffU << MUSB_RXINTERVAL_NAKLMT_SHIFT)

/* DMA channels */
#define MUSB_DMA_CHANNELS 8U

#ifdef CONFIG_USB_MUSB_SUNXI
#define MUSB_SUNXI_EP_NUM       4U
#define MUSB_SUNXI_DMA_CHANNELS 0U
#define MUSB_SUNXI_RAM_SIZE     8192U
#endif

#ifdef CONFIG_USB_MUSB_SUNXI
#define MUSB_DMAINTE_CH(n) (1U << (n))
#define MUSB_DMAINTS_CH(n) (1U << (n))
#define MUSB_DMAINTC_CH(n) (1U << (n))

#define MUSB_DMACTL_ENABLE     (1U << 31)
#define MUSB_DMACTL_MAXP_SHIFT 16
#define MUSB_DMACTL_MAXP_MASK  (0x7ffU << MUSB_DMACTL_MAXP_SHIFT)
#define MUSB_DMACTL_DIR        (1U << 4)
#define MUSB_DMACTL_DIR_TX     0U
#define MUSB_DMACTL_DIR_RX     MUSB_DMACTL_DIR
#define MUSB_DMACTL_EP_SHIFT   0
#define MUSB_DMACTL_EP_MASK    (0xfU << MUSB_DMACTL_EP_SHIFT)
#else
#define MUSB_DMAINTR_CH(n) (1U << (n))

#define MUSB_DMACTL_BRSTM_SHIFT 9
#define MUSB_DMACTL_BRSTM_MASK  (0x3U << MUSB_DMACTL_BRSTM_SHIFT)
#define MUSB_DMACTL_BRSTM_ANY   (0U << MUSB_DMACTL_BRSTM_SHIFT)
#define MUSB_DMACTL_BRSTM_INC4  (1U << MUSB_DMACTL_BRSTM_SHIFT)
#define MUSB_DMACTL_BRSTM_INC8  (2U << MUSB_DMACTL_BRSTM_SHIFT)
#define MUSB_DMACTL_BRSTM_INC16 (3U << MUSB_DMACTL_BRSTM_SHIFT)
#define MUSB_DMACTL_ERR         (1U << 8)
#define MUSB_DMACTL_EP_SHIFT    4
#define MUSB_DMACTL_EP_MASK     (0xfU << MUSB_DMACTL_EP_SHIFT)
#define MUSB_DMACTL_IE          (1U << 3)
#define MUSB_DMACTL_MODE        (1U << 2)
#define MUSB_DMACTL_DIR         (1U << 1)
#define MUSB_DMACTL_ENABLE      (1U << 0)
#endif

#define MUSB_DMAADDR_ADDR_SHIFT 2
#define MUSB_DMAADDR_ADDR_MASK  (0x3fffffffU << MUSB_DMAADDR_ADDR_SHIFT)

#define MUSB_DMACOUNT_COUNT_SHIFT 2
#define MUSB_DMACOUNT_COUNT_MASK  (0x3fffffffU << MUSB_DMACOUNT_COUNT_SHIFT)

#define MUSB_RQPKTCOUNT_VALUE_SHIFT 0
#define MUSB_RQPKTCOUNT_VALUE_MASK  (0xffffU << MUSB_RQPKTCOUNT_VALUE_SHIFT)

#define MUSB_RXDPKTBUFDIS_EP(n) (1U << (n))
#define MUSB_TXDPKTBUFDIS_EP(n) (1U << (n))

#define MUSB_CTO_CCTV_SHIFT 0
#define MUSB_CTO_CCTV_MASK  (0xffffU << MUSB_CTO_CCTV_SHIFT)

#define MUSB_HHSRTN_HHSRTN_SHIFT 0
#define MUSB_HHSRTN_HHSRTN_MASK  (0xffffU << MUSB_HHSRTN_HHSRTN_SHIFT)

#define MUSB_HSBT_HSBT_SHIFT 0
#define MUSB_HSBT_HSBT_MASK  (0xfU << MUSB_HSBT_HSBT_SHIFT)

/* Link power management */
#define MUSB_LPMATTR_ENDPT_SHIFT 12
#define MUSB_LPMATTR_ENDPT_MASK  (0xfU << MUSB_LPMATTR_ENDPT_SHIFT)
#define MUSB_LPMATTR_RMTWAK      (1U << 8)
#define MUSB_LPMATTR_HIRD_SHIFT  4
#define MUSB_LPMATTR_HIRD_MASK   (0xfU << MUSB_LPMATTR_HIRD_SHIFT)
#define MUSB_LPMATTR_LS_SHIFT    0
#define MUSB_LPMATTR_LS_MASK     (0xfU << MUSB_LPMATTR_LS_SHIFT)
#define MUSB_LPMATTR_LS_L1       (1U << MUSB_LPMATTR_LS_SHIFT)

#define MUSB_LPMCNTRL_NAK       (1U << 4)
#define MUSB_LPMCNTRL_EN_SHIFT  2
#define MUSB_LPMCNTRL_EN_MASK   (0x3U << MUSB_LPMCNTRL_EN_SHIFT)
#define MUSB_LPMCNTRL_EN_NONE   (0U << MUSB_LPMCNTRL_EN_SHIFT)
#define MUSB_LPMCNTRL_EN_EXT    (1U << MUSB_LPMCNTRL_EN_SHIFT)
#define MUSB_LPMCNTRL_EN_LPMEXT (3U << MUSB_LPMCNTRL_EN_SHIFT)
#define MUSB_LPMCNTRL_RES       (1U << 1)
#define MUSB_LPMCNTRL_TXLPM     (1U << 0)

#define MUSB_LPMIM_ERR   (1U << 5)
#define MUSB_LPMIM_RES   (1U << 4)
#define MUSB_LPMIM_NC    (1U << 3)
#define MUSB_LPMIM_ACK   (1U << 2)
#define MUSB_LPMIM_NY    (1U << 1)
#define MUSB_LPMIM_STALL (1U << 0)

#define MUSB_LPMRIS_ERR   (1U << 5)
#define MUSB_LPMRIS_RES   (1U << 4)
#define MUSB_LPMRIS_NC    (1U << 3)
#define MUSB_LPMRIS_ACK   (1U << 2)
#define MUSB_LPMRIS_NY    (1U << 1)
#define MUSB_LPMRIS_LPMST (1U << 0)

#define MUSB_LPMFADDR_ADDR_SHIFT 0
#define MUSB_LPMFADDR_ADDR_MASK  (0x7fU << MUSB_LPMFADDR_ADDR_SHIFT)

/* TI controller extensions */
#define MUSB_EPC_PFLTACT_SHIFT 8
#define MUSB_EPC_PFLTACT_MASK  (0x3U << MUSB_EPC_PFLTACT_SHIFT)
#define MUSB_EPC_PFLTACT_UNCHG (0U << MUSB_EPC_PFLTACT_SHIFT)
#define MUSB_EPC_PFLTACT_TRIS  (1U << MUSB_EPC_PFLTACT_SHIFT)
#define MUSB_EPC_PFLTACT_LOW   (2U << MUSB_EPC_PFLTACT_SHIFT)
#define MUSB_EPC_PFLTACT_HIGH  (3U << MUSB_EPC_PFLTACT_SHIFT)
#define MUSB_EPC_PFLTAEN       (1U << 6)
#define MUSB_EPC_PFLTSEN_HIGH  (1U << 5)
#define MUSB_EPC_PFLTEN        (1U << 4)
#define MUSB_EPC_EPENDE        (1U << 2)
#define MUSB_EPC_EPEN_SHIFT    0
#define MUSB_EPC_EPEN_MASK     (0x3U << MUSB_EPC_EPEN_SHIFT)
#define MUSB_EPC_EPEN_LOW      (0U << MUSB_EPC_EPEN_SHIFT)
#define MUSB_EPC_EPEN_HIGH     (1U << MUSB_EPC_EPEN_SHIFT)
#define MUSB_EPC_EPEN_VBLOW    (2U << MUSB_EPC_EPEN_SHIFT)
#define MUSB_EPC_EPEN_VBHIGH   (3U << MUSB_EPC_EPEN_SHIFT)

#define MUSB_EPCRIS_PF (1U << 0)

#define MUSB_EPCIM_PF (1U << 0)

#define MUSB_EPCISC_PF (1U << 0)

#define MUSB_DRRIS_RESUME (1U << 0)

#define MUSB_DRIM_RESUME (1U << 0)

#define MUSB_DRISC_RESUME (1U << 0)

#define MUSB_GPCS_DEVMOD_SHIFT    0
#define MUSB_GPCS_DEVMOD_MASK     (0x7U << MUSB_GPCS_DEVMOD_SHIFT)
#define MUSB_GPCS_DEVMOD_OTG      (0U << MUSB_GPCS_DEVMOD_SHIFT)
#define MUSB_GPCS_DEVMOD_HOST     (2U << MUSB_GPCS_DEVMOD_SHIFT)
#define MUSB_GPCS_DEVMOD_DEV      (3U << MUSB_GPCS_DEVMOD_SHIFT)
#define MUSB_GPCS_DEVMOD_HOSTVBUS (4U << MUSB_GPCS_DEVMOD_SHIFT)
#define MUSB_GPCS_DEVMOD_DEVVBUS  (5U << MUSB_GPCS_DEVMOD_SHIFT)
#define MUSB_GPCS_DEVMODOTG       (1U << 1)
#define MUSB_GPCS_DEVMOD          (1U << 0)

#define MUSB_VDC_VBDEN (1U << 0)

#define MUSB_VDCRIS_VD (1U << 0)

#define MUSB_VDCIM_VD (1U << 0)

#define MUSB_VDCISC_VD (1U << 0)

#define MUSB_IDVRIS_ID (1U << 0)

#define MUSB_IDVIM_ID (1U << 0)

#define MUSB_IDVISC_ID (1U << 0)

#define MUSB_PP_ECNT_SHIFT     8
#define MUSB_PP_ECNT_MASK      (0xffU << MUSB_PP_ECNT_SHIFT)
#define MUSB_PP_USB_SHIFT      6
#define MUSB_PP_USB_MASK       (0x3U << MUSB_PP_USB_SHIFT)
#define MUSB_PP_USB_DEVICE     (1U << MUSB_PP_USB_SHIFT)
#define MUSB_PP_USB_HOSTDEVICE (2U << MUSB_PP_USB_SHIFT)
#define MUSB_PP_USB_OTG        (3U << MUSB_PP_USB_SHIFT)
#define MUSB_PP_ULPI           (1U << 5)
#define MUSB_PP_PHY            (1U << 4)

#define MUSB_PC_ULPIEN (1U << 16)

#define MUSB_CC_CLKEN        (1U << 9)
#define MUSB_CC_CSD          (1U << 8)
#define MUSB_CC_CLKDIV_SHIFT 0
#define MUSB_CC_CLKDIV_MASK  (0xfU << MUSB_CC_CLKDIV_SHIFT)

union __musb_fifo {
    volatile uint8_t byte;
    volatile uint16_t halfword;
    volatile uint32_t word;
};

struct __musb_ep_regs {
    volatile uint16_t txmaxp; /* 0x00 */
    union {
        volatile uint8_t csrl0;
        volatile uint8_t txcsrl;
    }; /* 0x02 */
    union {
        volatile uint8_t csrh0;
        volatile uint8_t txcsrh;
    };                        /* 0x03 */
    volatile uint16_t rxmaxp; /* 0x04 */
    volatile uint8_t rxcsrl;  /* 0x06 */
    volatile uint8_t rxcsrh;  /* 0x07 */
    union {
        volatile uint16_t count0;
        volatile uint16_t rxcount;
    }; /* 0x08 */
#ifdef CONFIG_USB_MUSB_SUNXI
    volatile uint8_t type0;      /* 0x0a */
    volatile uint8_t naklmt;     /* 0x0b */
    volatile uint8_t txtype;     /* 0x0c */
    volatile uint8_t txinterval; /* 0x0d */
    volatile uint8_t rxtype;     /* 0x0e */
    volatile uint8_t rxinterval; /* 0x0f */
#else
    union {
        volatile uint8_t type0;
        volatile uint8_t txtype;
    }; /* 0x0a */
    union {
        volatile uint8_t naklmt;
        volatile uint8_t txinterval;
    };                           /* 0x0b */
    volatile uint8_t rxtype;     /* 0x0c */
    volatile uint8_t rxinterval; /* 0x0d */
    uint8_t reserved0e;
    union {
        volatile uint8_t configdata;
        volatile uint8_t fifosize;
    };                        /* 0x0f */
#endif
};

struct musb_hubctl_regs {
    volatile uint8_t txfuncaddr; /* 0x00 */
    uint8_t reserved01;
    volatile uint8_t txhubaddr;  /* 0x02 */
    volatile uint8_t txhubport;  /* 0x03 */
    volatile uint8_t rxfuncaddr; /* 0x04 */
    uint8_t reserved05;
    volatile uint8_t rxhubaddr; /* 0x06 */
    volatile uint8_t rxhubport; /* 0x07 */
};

struct __musb_dma_regs {
#ifdef CONFIG_USB_MUSB_SUNXI
    volatile uint32_t dmactl; /* 0x00 */
#else
    volatile uint16_t dmactl; /* 0x00 */
    uint16_t reserved02;
#endif
    volatile uint32_t dmaaddr;  /* 0x04 */
    volatile uint32_t dmacount; /* 0x08 */
    uint32_t reserved0c;
};

#ifdef CONFIG_USB_MUSB_SUNXI
struct musb_regs {
    union __musb_fifo fifo[16]; /* 0x00 */
    volatile uint8_t power;     /* 0x40 */
    volatile uint8_t devctl;    /* 0x41 */
    volatile uint8_t epidx;     /* 0x42 */
    volatile uint8_t vend0;     /* 0x43 */
    volatile uint16_t txis;     /* 0x44 */
    volatile uint16_t rxis;     /* 0x46 */
    volatile uint16_t txie;     /* 0x48 */
    volatile uint16_t rxie;     /* 0x4a */
    volatile uint8_t is;        /* 0x4c */
    uint8_t reserved4d[3];
    volatile uint8_t ie; /* 0x50 */
    uint8_t reserved51[3];
    volatile uint16_t frame; /* 0x54 */
    uint8_t reserved56[0x22];
    volatile uint8_t epinfo;   /* 0x78 */
    volatile uint8_t raminfo;  /* 0x79 */
    volatile uint8_t linkinfo; /* 0x7a */
    volatile uint8_t vplen;    /* 0x7b */
    volatile uint8_t hseof;    /* 0x7c */
    volatile uint8_t fseof;    /* 0x7d */
    volatile uint8_t lseof;    /* 0x7e */
    uint8_t reserved7f;

    struct __musb_ep_regs ep;  /* 0x80 */
    volatile uint8_t txfifosz; /* 0x90 */
    uint8_t reserved91;
    volatile uint16_t txfifoadd; /* 0x92 */
    volatile uint8_t rxfifosz;   /* 0x94 */
    uint8_t reserved95;
    volatile uint16_t rxfifoadd; /* 0x96 */
    union {
        volatile uint8_t faddr;
        struct musb_hubctl_regs hubctl;
    }; /* 0x98 */
    uint8_t reserved0a0[0x460];

    volatile uint16_t dmainte; /* 0x500 */
    uint16_t reserved502;
    union {
        volatile uint16_t dmaints;
        volatile uint32_t dmaintc;
    }; /* 0x504, read status or write one to clear */
    uint8_t reserved508[0x38];
    struct __musb_dma_regs dma[MUSB_DMA_CHANNELS]; /* 0x540 */
};

/* EPIDX selects both windows on Allwinner controllers. */
#define MUSB_EP(n)     (&MUSB_REGS->ep)
#define MUSB_HUBCTL(n) (&MUSB_REGS->hubctl)
#else
struct musb_reqpkt_regs {
    volatile uint16_t rqpktcount; /* 0x00 */
    uint16_t reserved02;
};

struct musb_regs {
    volatile uint8_t faddr;        /* 0x000 */
    volatile uint8_t power;        /* 0x001 */
    volatile uint16_t txis;        /* 0x002 */
    volatile uint16_t rxis;        /* 0x004 */
    volatile uint16_t txie;        /* 0x006 */
    volatile uint16_t rxie;        /* 0x008 */
    volatile uint8_t is;           /* 0x00a */
    volatile uint8_t ie;           /* 0x00b */
    volatile uint16_t frame;       /* 0x00c */
    volatile uint8_t epidx;        /* 0x00e */
    volatile uint8_t test;         /* 0x00f */
    struct __musb_ep_regs indexed; /* 0x010 */
    union __musb_fifo fifo[16];    /* 0x020 */
    volatile uint8_t devctl;       /* 0x060 */
    volatile uint8_t cconf;        /* 0x061 */
    volatile uint8_t txfifosz;     /* 0x062 */
    volatile uint8_t rxfifosz;     /* 0x063 */
    volatile uint16_t txfifoadd;   /* 0x064 */
    volatile uint16_t rxfifoadd;   /* 0x066 */
    uint8_t reserved068[8];
    volatile uint8_t ulpivbusctl; /* 0x070 */
    uint8_t reserved071[3];
    volatile uint8_t ulpiregdata; /* 0x074 */
    volatile uint8_t ulpiregaddr; /* 0x075 */
    volatile uint8_t ulpiregctl;  /* 0x076 */
    uint8_t reserved077;
    volatile uint8_t epinfo;  /* 0x078 */
    volatile uint8_t raminfo; /* 0x079 */
    volatile uint8_t contim;  /* 0x07a */
    volatile uint8_t vplen;   /* 0x07b */
    volatile uint8_t hseof;   /* 0x07c */
    volatile uint8_t fseof;   /* 0x07d */
    volatile uint8_t lseof;   /* 0x07e */
    uint8_t reserved07f;

    struct musb_hubctl_regs hubctl[16]; /* 0x080 */
    struct __musb_ep_regs ep[16];       /* 0x100 */
    volatile uint8_t dmaintr;           /* 0x200 */
    uint8_t reserved201[3];
    struct __musb_dma_regs dma[MUSB_DMA_CHANNELS]; /* 0x204 */
    uint8_t reserved284[0x80];
    struct musb_reqpkt_regs reqpkt[15]; /* 0x304, EP1..15 */
    volatile uint16_t rxdpktbufdis;     /* 0x340 */
    volatile uint16_t txdpktbufdis;     /* 0x342 */
    volatile uint16_t cto;              /* 0x344 */
    volatile uint16_t hhsrtn;           /* 0x346 */
    volatile uint16_t hsbt;             /* 0x348 */
    uint8_t reserved34a[0x16];
    volatile uint16_t lpmattr; /* 0x360 */
    volatile uint8_t lpmcntrl; /* 0x362 */
    volatile uint8_t lpmim;    /* 0x363 */
    volatile uint8_t lpmris;   /* 0x364 */
    volatile uint8_t lpmfaddr; /* 0x365 */
    uint8_t reserved366[0x9a];

    /* TI controller extensions */
    volatile uint32_t epc;    /* 0x400 */
    volatile uint32_t epcris; /* 0x404 */
    volatile uint32_t epcim;  /* 0x408 */
    volatile uint32_t epcisc; /* 0x40c */
    volatile uint32_t drris;  /* 0x410 */
    volatile uint32_t drim;   /* 0x414 */
    volatile uint32_t drisc;  /* 0x418 */
    volatile uint8_t gpcs;    /* 0x41c */
    uint8_t reserved41d[0x13];
    volatile uint32_t vdc;    /* 0x430 */
    volatile uint32_t vdcris; /* 0x434 */
    volatile uint32_t vdcim;  /* 0x438 */
    volatile uint32_t vdcisc; /* 0x43c */
    uint32_t reserved440;
    volatile uint32_t idvris; /* 0x444 */
    volatile uint32_t idvim;  /* 0x448 */
    volatile uint32_t idvisc; /* 0x44c */
    uint8_t reserved450[0xb70];
    volatile uint32_t pp; /* 0xfc0 */
    volatile uint32_t pc; /* 0xfc4 */
    volatile uint32_t cc; /* 0xfc8 */
};

#define MUSB_EP(n)     (&MUSB_REGS->ep[(n)])
#define MUSB_HUBCTL(n) (&MUSB_REGS->hubctl[(n)])
#endif

#define MUSB_DMA(n) (&MUSB_REGS->dma[(n)])

#define FIFO_TX   0
#define FIFO_RX   1
#define FIFO_TXRX 2

struct musb_fifo_cfg {
    uint8_t ep_num;
    uint8_t style;
    uint8_t mode;
    uint32_t maxpacket;
};

uint8_t usbd_get_musb_fifo_cfg(struct musb_fifo_cfg **cfg);
uint8_t usbh_get_musb_fifo_cfg(struct musb_fifo_cfg **cfg);
void usbd_musb_delay_ms(uint8_t ms);

#endif
