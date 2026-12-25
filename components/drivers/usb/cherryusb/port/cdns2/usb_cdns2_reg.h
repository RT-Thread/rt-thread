/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef __USB_CDNS2_REG_H__
#define __USB_CDNS2_REG_H__

#include <stdint.h>

#define CDNS2_MAX_ENDPOINTS 16U
#define CDNS2_EP0_FIFO_SIZE 64U
#define CDNS2_FIFO_SIZE     1024U

/* Device EP0 control and status */
#define CDNS2_EP0CS_STALL  (1U << 0)
#define CDNS2_EP0CS_HSNAK  (1U << 1)
#define CDNS2_EP0CS_TXBSY  (1U << 2)
#define CDNS2_EP0CS_RXBSY  (1U << 3)
#define CDNS2_EP0CS_DSTALL (1U << 4)
#define CDNS2_EP0CS_CHGSET (1U << 7)

/* Host EP0 control */
#define CDNS2_EP0CS_HCSETUP     (1U << 4)
#define CDNS2_EP0CS_HCCLRTOGGLE (1U << 5)
#define CDNS2_EP0CS_HCSETTOGGLE (1U << 6)
#define CDNS2_EP0CS_HCLPM       (1U << 7)

/* Device link power management */
#define CDNS2_LPMCTRL_HIRD_SHIFT    4
#define CDNS2_LPMCTRL_HIRD_MASK     (0xfU << CDNS2_LPMCTRL_HIRD_SHIFT)
#define CDNS2_LPMCTRL_BREMOTEWAKEUP (1U << 8)
#define CDNS2_LPMCTRL_BLINKST_SHIFT 0
#define CDNS2_LPMCTRL_BLINKST_MASK  (0xfU << CDNS2_LPMCTRL_BLINKST_SHIFT)
#define CDNS2_LPMCTRL_LPMNYET       (1U << 15)
#define CDNS2_LPMCLOCK_SLEEP_ENTRY  (1U << 7)

#define CDNS2_EP0FIFO_IO_TX  (1U << 4)
#define CDNS2_EP0FIFO_AUTO   (1U << 5)
#define CDNS2_EP0FIFO_COMMIT (1U << 6)
#define CDNS2_EP0FIFO_ACCESS (1U << 7)

#define CDNS2_FIFOCTRL_EP_SHIFT 0
#define CDNS2_FIFOCTRL_EP_MASK  (0xfU << CDNS2_FIFOCTRL_EP_SHIFT)
#define CDNS2_FIFOCTRL_IO_TX    (1U << 4)
#define CDNS2_FIFOCTRL_AUTO     (1U << 5)
#define CDNS2_FIFOCTRL_COMMIT   (1U << 6)
#define CDNS2_FIFOCTRL_ACCESS   (1U << 7)

/* RX endpoint configuration and status */
#define CDNS2_RXCON_BUF_SHIFT  0
#define CDNS2_RXCON_BUF_MASK   (0x3U << CDNS2_RXCON_BUF_SHIFT)
#define CDNS2_RXCON_BUF_SINGLE (0U << CDNS2_RXCON_BUF_SHIFT)
#define CDNS2_RXCON_BUF_DOUBLE (1U << CDNS2_RXCON_BUF_SHIFT)
#define CDNS2_RXCON_BUF_TRIPLE (2U << CDNS2_RXCON_BUF_SHIFT)
#define CDNS2_RXCON_BUF_QUAD   (3U << CDNS2_RXCON_BUF_SHIFT)
#define CDNS2_RXCON_TYPE_SHIFT 2
#define CDNS2_RXCON_TYPE_MASK  (0x3U << CDNS2_RXCON_TYPE_SHIFT)
#define CDNS2_RXCON_TYPE_ISO   (1U << CDNS2_RXCON_TYPE_SHIFT)
#define CDNS2_RXCON_TYPE_BULK  (2U << CDNS2_RXCON_TYPE_SHIFT)
#define CDNS2_RXCON_TYPE_INT   (3U << CDNS2_RXCON_TYPE_SHIFT)
#define CDNS2_RXCON_ISOD_SHIFT 4
#define CDNS2_RXCON_ISOD_MASK  (0x3U << CDNS2_RXCON_ISOD_SHIFT)
#define CDNS2_RXCON_ISOD_1     (0U << CDNS2_RXCON_ISOD_SHIFT)
#define CDNS2_RXCON_ISOD_2     (1U << CDNS2_RXCON_ISOD_SHIFT)
#define CDNS2_RXCON_ISOD_3     (2U << CDNS2_RXCON_ISOD_SHIFT)
#define CDNS2_RXCON_ISOD_AUTO  (3U << CDNS2_RXCON_ISOD_SHIFT)
#define CDNS2_RXCON_STALL      (1U << 6)
#define CDNS2_RXCON_VAL        (1U << 7)
#define CDNS2_RXCS_ERR         (1U << 0)
#define CDNS2_RXCS_BUSY        (1U << 1)
#define CDNS2_RXCS_NPAK_SHIFT  2
#define CDNS2_RXCS_NPAK_MASK   (0x3U << CDNS2_RXCS_NPAK_SHIFT)
#define CDNS2_RXCS_AUTO        (1U << 4)

/* TX endpoint configuration and status */
#define CDNS2_TXCON_BUF_SHIFT  0
#define CDNS2_TXCON_BUF_MASK   (0x3U << CDNS2_TXCON_BUF_SHIFT)
#define CDNS2_TXCON_BUF_SINGLE (0U << CDNS2_TXCON_BUF_SHIFT)
#define CDNS2_TXCON_BUF_DOUBLE (1U << CDNS2_TXCON_BUF_SHIFT)
#define CDNS2_TXCON_BUF_TRIPLE (2U << CDNS2_TXCON_BUF_SHIFT)
#define CDNS2_TXCON_BUF_QUAD   (3U << CDNS2_TXCON_BUF_SHIFT)
#define CDNS2_TXCON_TYPE_SHIFT 2
#define CDNS2_TXCON_TYPE_MASK  (0x3U << CDNS2_TXCON_TYPE_SHIFT)
#define CDNS2_TXCON_TYPE_ISO   (1U << CDNS2_TXCON_TYPE_SHIFT)
#define CDNS2_TXCON_TYPE_BULK  (2U << CDNS2_TXCON_TYPE_SHIFT)
#define CDNS2_TXCON_TYPE_INT   (3U << CDNS2_TXCON_TYPE_SHIFT)
#define CDNS2_TXCON_ISOD_SHIFT 4
#define CDNS2_TXCON_ISOD_MASK  (0x3U << CDNS2_TXCON_ISOD_SHIFT)
#define CDNS2_TXCON_ISOD_1     (0U << CDNS2_TXCON_ISOD_SHIFT)
#define CDNS2_TXCON_ISOD_2     (1U << CDNS2_TXCON_ISOD_SHIFT)
#define CDNS2_TXCON_ISOD_3     (2U << CDNS2_TXCON_ISOD_SHIFT)
#define CDNS2_TXCON_ISOD_AUTO  (3U << CDNS2_TXCON_ISOD_SHIFT)
#define CDNS2_TXCON_STALL      (1U << 6)
#define CDNS2_TXCON_VAL        (1U << 7)
#define CDNS2_TXCS_ERR         (1U << 0)
#define CDNS2_TXCS_BUSY        (1U << 1)
#define CDNS2_TXCS_NPAK_SHIFT  2
#define CDNS2_TXCS_NPAK_MASK   (0x3U << CDNS2_TXCS_NPAK_SHIFT)
#define CDNS2_TXCS_AUTO        (1U << 4)

/* Host TX endpoint control and error status */
#define CDNS2_HCTXCTRL_EPNUM_SHIFT  0
#define CDNS2_HCTXCTRL_EPNUM_MASK   (0xfU << CDNS2_HCTXCTRL_EPNUM_SHIFT)
#define CDNS2_HCTXERR_TYPE_SHIFT    2
#define CDNS2_HCTXERR_TYPE_MASK     (0x7U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_NONE     (0U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_CRC      (1U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_TOGGLE   (2U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_STALL    (3U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_TIMEOUT  (4U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_PID      (5U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_OVERFLOW (6U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_TYPE_UNDERRUN (7U << CDNS2_HCTXERR_TYPE_SHIFT)
#define CDNS2_HCTXERR_COUNT_SHIFT   0
#define CDNS2_HCTXERR_COUNT_MASK    (0x3U << CDNS2_HCTXERR_COUNT_SHIFT)
#define CDNS2_HCTXERR_RESEND        (1U << 6)
#define CDNS2_HCTXERR_UNDERRIEN     (1U << 7)

/* Host RX endpoint control and error status */
#define CDNS2_HCRXCTRL_EPNUM_SHIFT  0
#define CDNS2_HCRXCTRL_EPNUM_MASK   (0xfU << CDNS2_HCRXCTRL_EPNUM_SHIFT)
#define CDNS2_HCRXERR_TYPE_SHIFT    2
#define CDNS2_HCRXERR_TYPE_MASK     (0x7U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_NONE     (0U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_CRC      (1U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_TOGGLE   (2U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_STALL    (3U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_TIMEOUT  (4U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_PID      (5U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_OVERFLOW (6U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_TYPE_UNDERRUN (7U << CDNS2_HCRXERR_TYPE_SHIFT)
#define CDNS2_HCRXERR_COUNT_SHIFT   0
#define CDNS2_HCRXERR_COUNT_MASK    (0x3U << CDNS2_HCRXERR_COUNT_SHIFT)
#define CDNS2_HCRXERR_RESEND        (1U << 6)
#define CDNS2_HCRXERR_UNDERRIEN     (1U << 7)

#define CDNS2_USBIRQ_SUDAV   (1U << 0)
#define CDNS2_USBIRQ_SOF     (1U << 1)
#define CDNS2_USBIRQ_SUTOK   (1U << 2)
#define CDNS2_USBIRQ_SUSPEND (1U << 3)
#define CDNS2_USBIRQ_URESET  (1U << 4)
#define CDNS2_USBIRQ_HSPEED  (1U << 5)
#define CDNS2_USBIRQ_LPM     (1U << 7)

#define CDNS2_USBIEN_SUDAV   (1U << 0)
#define CDNS2_USBIEN_SOF     (1U << 1)
#define CDNS2_USBIEN_SUTOK   (1U << 2)
#define CDNS2_USBIEN_SUSPEND (1U << 3)
#define CDNS2_USBIEN_URESET  (1U << 4)
#define CDNS2_USBIEN_HSPEED  (1U << 5)
#define CDNS2_USBIEN_LPM     (1U << 7)

#define CDNS2_EXTIRQ_VBUSFAULT_FALL (1U << 0)
#define CDNS2_EXTIRQ_VBUSFAULT_RISE (1U << 1)
#define CDNS2_EXTIRQ_WAKEUP         (1U << 7)

#define CDNS2_EXTIEN_VBUSFAULT_FALL (1U << 0)
#define CDNS2_EXTIEN_VBUSFAULT_RISE (1U << 1)
#define CDNS2_EXTIEN_WAKEUP         (1U << 7)

#define CDNS2_RXIRQ_EP(n)       (1U << (n))
#define CDNS2_TXIRQ_EP(n)       (1U << (n))
#define CDNS2_RXIEN_EP(n)       (1U << (n))
#define CDNS2_TXIEN_EP(n)       (1U << (n))
#define CDNS2_RXPNGIRQ_EP(n)    (1U << (n))
#define CDNS2_RXPNGIEN_EP(n)    (1U << (n))
#define CDNS2_TXFULLIRQ_EP(n)   (1U << (n))
#define CDNS2_RXEMPTIRQ_EP(n)   (1U << (n))
#define CDNS2_TXFULLIEN_EP(n)   (1U << (n))
#define CDNS2_RXEMPTIEN_EP(n)   (1U << (n))
#define CDNS2_RXERRIRQ_EP(n)    (1U << (n))
#define CDNS2_TXERRIRQ_EP(n)    (1U << (n))
#define CDNS2_RXERRIEN_EP(n)    (1U << (n))
#define CDNS2_TXERRIEN_EP(n)    (1U << (n))
#define CDNS2_ISOAUTOARM_EP(n)  (1U << (n))
#define CDNS2_ISODCTRL_EP(n)    (1U << (n))
#define CDNS2_ISOAUTODUMP_EP(n) (1U << (n))

/* Endpoint reset and data toggle */
#define CDNS2_ENDPRST_EP_SHIFT 0
#define CDNS2_ENDPRST_EP_MASK  (0xfU << CDNS2_ENDPRST_EP_SHIFT)
#define CDNS2_ENDPRST_IO_TX    (1U << 4)
#define CDNS2_ENDPRST_TOGRST   (1U << 5)
#define CDNS2_ENDPRST_FIFORST  (1U << 6)
#define CDNS2_ENDPRST_TOGSETQ  (1U << 7)

#define CDNS2_USBCS_LPMNYET   (1U << 2)
#define CDNS2_USBCS_SIGRESUME (1U << 5)
#define CDNS2_USBCS_DISCON    (1U << 6)
#define CDNS2_USBCS_WAKESRC   (1U << 7)
#define CDNS2_USBCS_LSMODE    (1U << 0)
#define CDNS2_USBCS_RWAKEN    (1U << 3)
#define CDNS2_USBCS_ENUM      (1U << 3)

/* K510 USBCS uses bit 1 for LPMNYET and bit 2 for self power. */
#define CDNS2_K510_USBCS_LPMNYET (1U << 1)
#define CDNS2_K510_USBCS_SLFPWR  (1U << 2)

#define CDNS2_CLKGATE_WUIDEN   (1U << 0)
#define CDNS2_CLKGATE_WUDPEN   (1U << 1)
#define CDNS2_CLKGATE_WUVBUSEN (1U << 2)

#define CDNS2_FRMNR_FRAME_SHIFT 0
#define CDNS2_FRMNR_FRAME_MASK  (0x7ffU << CDNS2_FRMNR_FRAME_SHIFT)
#define CDNS2_FNADDR_ADDR_SHIFT 0
#define CDNS2_FNADDR_ADDR_MASK  (0x7fU << CDNS2_FNADDR_ADDR_SHIFT)

#define CDNS2_SPEEDCTRL_LS        (1U << 0)
#define CDNS2_SPEEDCTRL_FS        (1U << 1)
#define CDNS2_SPEEDCTRL_HS        (1U << 2)
#define CDNS2_SPEEDCTRL_HSDISABLE (1U << 7)

#define CDNS2_TESTMODE_J            (1U << 0)
#define CDNS2_TESTMODE_K            (1U << 1)
#define CDNS2_TESTMODE_SE0_NAK      (1U << 2)
#define CDNS2_TESTMODE_PACKET       (1U << 3)
#define CDNS2_TESTMODE_FORCE_ENABLE (1U << 4)

#define CDNS2_PORTCTRL_PORRST           (1U << 5)
#define CDNS2_PORTCTRL_HCPORTCTRL_SHIFT 6
#define CDNS2_PORTCTRL_HCPORTCTRL_MASK  (0x3U << CDNS2_PORTCTRL_HCPORTCTRL_SHIFT)
#define CDNS2_PORTCTRL_HCPORTCTRL_10MS  (0U << CDNS2_PORTCTRL_HCPORTCTRL_SHIFT)
#define CDNS2_PORTCTRL_HCPORTCTRL_55MS  (1U << CDNS2_PORTCTRL_HCPORTCTRL_SHIFT)
#define CDNS2_PORTCTRL_HCPORTCTRL_1_6MS (2U << CDNS2_PORTCTRL_HCPORTCTRL_SHIFT)

#define CDNS2_OTGIRQ_IDLE       (1U << 0)
#define CDNS2_OTGIRQ_SRP        (1U << 1)
#define CDNS2_OTGIRQ_CONN       (1U << 2)
#define CDNS2_OTGIRQ_VBUSERR    (1U << 3)
#define CDNS2_OTGIRQ_PERIPH     (1U << 4)
#define CDNS2_OTGIRQ_IDCHANGE   (1U << 5)
#define CDNS2_OTGIRQ_HOSTDISCON (1U << 6)
#define CDNS2_OTGIRQ_BSE0SRP    (1U << 7)

#define CDNS2_OTGIEN_IDLE       (1U << 0)
#define CDNS2_OTGIEN_SRP        (1U << 1)
#define CDNS2_OTGIEN_CONN       (1U << 2)
#define CDNS2_OTGIEN_VBUSERR    (1U << 3)
#define CDNS2_OTGIEN_PERIPH     (1U << 4)
#define CDNS2_OTGIEN_IDCHANGE   (1U << 5)
#define CDNS2_OTGIEN_HOSTDISCON (1U << 6)
#define CDNS2_OTGIEN_BSE0SRP    (1U << 7)

/* PUSB2 enables bit 7 together with the four host OTG events. */
#define CDNS2_OTGIEN_HOST (CDNS2_OTGIEN_IDLE | CDNS2_OTGIEN_SRP | CDNS2_OTGIEN_CONN | CDNS2_OTGIEN_VBUSERR | (1U << 7))

#define CDNS2_OTGCTRL_BUSREQ       (1U << 0)
#define CDNS2_OTGCTRL_BUSDROP      (1U << 1)
#define CDNS2_OTGCTRL_ASETBHNPEN   (1U << 2)
#define CDNS2_OTGCTRL_BHNPEN       (1U << 3)
#define CDNS2_OTGCTRL_SRPVBUSDETEN (1U << 4)
#define CDNS2_OTGCTRL_SRPDATDETEN  (1U << 5)
#define CDNS2_OTGCTRL_FORCEBCONN   (1U << 7)

#define CDNS2_OTGSTATUS_BSE0SRP  (1U << 0)
#define CDNS2_OTGSTATUS_CONN     (1U << 1)
#define CDNS2_OTGSTATUS_BSESSVAL (1U << 2)
#define CDNS2_OTGSTATUS_ASESSVAL (1U << 3)
#define CDNS2_OTGSTATUS_BSESSEND (1U << 4)
#define CDNS2_OTGSTATUS_AVBUSVAL (1U << 5)
#define CDNS2_OTGSTATUS_ID       (1U << 6)

#define CDNS2_OTG2CTRL_OTG2EN     (1U << 0)
#define CDNS2_OTG2CTRL_ADP_CHANGE (1U << 1)

#define CDNS2_OTGSTATE_A_IDLE       0x00U
#define CDNS2_OTGSTATE_A_WAIT_VRISE 0x01U
#define CDNS2_OTGSTATE_A_WAIT_BCON  0x02U
#define CDNS2_OTGSTATE_A_HOST       0x03U
#define CDNS2_OTGSTATE_A_SUSPEND    0x04U
#define CDNS2_OTGSTATE_A_PERIPHERAL 0x05U
#define CDNS2_OTGSTATE_A_VBUS_ERR   0x06U
#define CDNS2_OTGSTATE_A_WAIT_VFALL 0x07U

#define CDNS2_OTGSTATE_B_IDLE       0x10U
#define CDNS2_OTGSTATE_B_PERIPHERAL 0x11U
#define CDNS2_OTGSTATE_B_WAIT_ACON  0x12U
#define CDNS2_OTGSTATE_B_HOST       0x13U
#define CDNS2_OTGSTATE_B_SRP_INIT1  0x15U
#define CDNS2_OTGSTATE_B_SRP_INIT2  0x16U
#define CDNS2_OTGSTATE_B_DISCHRG1   0x17U
#define CDNS2_OTGSTATE_B_DISCHRG2   0x18U

#define CDNS2_CPUCTRL_UPCLK  (1U << 0)
#define CDNS2_CPUCTRL_SW_RST (1U << 1)
#define CDNS2_CPUCTRL_WUEN   (1U << 7)

/* Optional attach detection and battery charging. */
#define CDNS2_ADPBCCTRL0_ADP_EN                (1U << 0)
#define CDNS2_ADPBCCTRL0_ADP_PROBE_EN          (1U << 1)
#define CDNS2_ADPBCCTRL0_ADP_SENSE_EN          (1U << 2)
#define CDNS2_ADPBCCTRL0_ADP_SINK_CURRENT_EN   (1U << 3)
#define CDNS2_ADPBCCTRL0_ADP_SOURCE_CURRENT_EN (1U << 4)
#define CDNS2_ADPBCCTRL0_R3SWITCH              (1U << 5)
#define CDNS2_ADPBCCTRL0_R3SWITCH_AUTOSET      (1U << 6)

#define CDNS2_ADPBCCTRL1_BC_EN       (1U << 0)
#define CDNS2_ADPBCCTRL1_IDM_SINK_EN (1U << 1)
#define CDNS2_ADPBCCTRL1_IDP_SINK_EN (1U << 2)
#define CDNS2_ADPBCCTRL1_IDP_SRC_EN  (1U << 3)
#define CDNS2_ADPBCCTRL1_VDM_SRC_EN  (1U << 4)
#define CDNS2_ADPBCCTRL1_VDP_SRC_EN  (1U << 5)

#define CDNS2_ADPBCCTRL2_DM_VDAT_REF_COMP_EN  (1U << 0)
#define CDNS2_ADPBCCTRL2_DM_VLGC_COMP_EN      (1U << 1)
#define CDNS2_ADPBCCTRL2_DP_VDAT_REF_COMP_EN  (1U << 2)
#define CDNS2_ADPBCCTRL2_RID_FLOAT_COMP_EN    (1U << 3)
#define CDNS2_ADPBCCTRL2_RID_NONFLOAT_COMP_EN (1U << 4)
#define CDNS2_ADPBCCTRL2_BC_DMPULLDOWN        (1U << 5)
#define CDNS2_ADPBCCTRL2_BC_DPPULLDOWN        (1U << 6)
#define CDNS2_ADPBCCTRL2_BC_PULLDOWNCTRL      (1U << 7)

#define CDNS2_ADPBC1IRQ_PROBE_RISE        (1U << 0)
#define CDNS2_ADPBC1IRQ_SENSE_RISE        (1U << 1)
#define CDNS2_ADPBC1IRQ_OTGSESSVALID_RISE (1U << 2)
#define CDNS2_ADPBC1IRQ_SESSEND_RISE      (1U << 3)
#define CDNS2_ADPBC1IRQ_DM_VDAT_REF_RISE  (1U << 4)
#define CDNS2_ADPBC1IRQ_DP_VDAT_REF_RISE  (1U << 5)
#define CDNS2_ADPBC1IRQ_DCD_COMP_RISE     (1U << 6)
#define CDNS2_ADPBC1IRQ_DCD_COMP_FALL     (1U << 7)

#define CDNS2_ADPBC2IRQ_RID_A_RISE        (1U << 0)
#define CDNS2_ADPBC2IRQ_RID_B_RISE        (1U << 1)
#define CDNS2_ADPBC2IRQ_RID_C_RISE        (1U << 2)
#define CDNS2_ADPBC2IRQ_RID_GND_RISE      (1U << 3)
#define CDNS2_ADPBC2IRQ_RID_FLOAT_RISE    (1U << 4)
#define CDNS2_ADPBC2IRQ_RID_FLOAT_FALL    (1U << 5)
#define CDNS2_ADPBC2IRQ_DM_VLGC_COMP_RISE (1U << 6)

#define CDNS2_ADPBCSTATUS0_DP_VDAT_REF_COMP (1U << 0)
#define CDNS2_ADPBCSTATUS0_DM_VLGC_COMP     (1U << 1)
#define CDNS2_ADPBCSTATUS0_DM_VDAT_REF_COMP (1U << 2)
#define CDNS2_ADPBCSTATUS0_DCD_COMP         (1U << 3)
#define CDNS2_ADPBCSTATUS0_OTGSESSVALID     (1U << 4)
#define CDNS2_ADPBCSTATUS0_ADP_PROBE_ANA    (1U << 5)
#define CDNS2_ADPBCSTATUS0_ADP_SENSE_ANA    (1U << 6)
#define CDNS2_ADPBCSTATUS0_SESSEND          (1U << 7)

#define CDNS2_ADPBCSTATUS1_RID_FLOAT_COMP (1U << 0)
#define CDNS2_ADPBCSTATUS1_RID_GND_COMP   (1U << 1)
#define CDNS2_ADPBCSTATUS1_RID_C_COMP     (1U << 2)
#define CDNS2_ADPBCSTATUS1_RID_B_COMP     (1U << 3)
#define CDNS2_ADPBCSTATUS1_RID_A_COMP     (1U << 4)
#define CDNS2_ADPBCSTATUS1_LINESTATE0     (1U << 6)
#define CDNS2_ADPBCSTATUS1_LINESTATE1     (1U << 7)

#define CDNS2_ADPBCSTATUS2_RID_FLOAT (1U << 0)
#define CDNS2_ADPBCSTATUS2_RID_GND   (1U << 1)
#define CDNS2_ADPBCSTATUS2_RID_C     (1U << 2)
#define CDNS2_ADPBCSTATUS2_RID_B     (1U << 3)
#define CDNS2_ADPBCSTATUS2_RID_A     (1U << 4)

#define CDNS2_ADPBC1IEN_PROBE_RISE        (1U << 0)
#define CDNS2_ADPBC1IEN_SENSE_RISE        (1U << 1)
#define CDNS2_ADPBC1IEN_OTGSESSVALID_RISE (1U << 2)
#define CDNS2_ADPBC1IEN_SESSEND_RISE      (1U << 3)
#define CDNS2_ADPBC1IEN_DM_VDAT_REF_RISE  (1U << 4)
#define CDNS2_ADPBC1IEN_DP_VDAT_REF_RISE  (1U << 5)
#define CDNS2_ADPBC1IEN_DCD_COMP_RISE     (1U << 6)
#define CDNS2_ADPBC1IEN_DCD_COMP_FALL     (1U << 7)

#define CDNS2_ADPBC2IEN_RID_A_RISE        (1U << 0)
#define CDNS2_ADPBC2IEN_RID_B_RISE        (1U << 1)
#define CDNS2_ADPBC2IEN_RID_C_RISE        (1U << 2)
#define CDNS2_ADPBC2IEN_RID_GND_RISE      (1U << 3)
#define CDNS2_ADPBC2IEN_RID_FLOAT_RISE    (1U << 4)
#define CDNS2_ADPBC2IEN_RID_FLOAT_FALL    (1U << 5)
#define CDNS2_ADPBC2IEN_DM_VLGC_COMP_RISE (1U << 6)

#define CDNS2_WA1_CNT_MASK          0xfU
#define CDNS2_ENDIAN_SFR_CS_LENDIAN (1U << 0)
#define CDNS2_ENDIAN_SFR_CS_BENDIAN (1U << 1)
#define CDNS2_ENDIAN_SFR_CS_ENDIAN  (1U << 7)

/* ADMA */
#define CDNS2_DMA_CONF_CFGRST  (1U << 0)
#define CDNS2_DMA_CONF_LENDIAN (1U << 5)
#define CDNS2_DMA_CONF_BENDIAN (1U << 6)
#define CDNS2_DMA_CONF_SWRST   (1U << 7)
#define CDNS2_DMA_CONF_DSING   (1U << 8)
#define CDNS2_DMA_CONF_DMULT   (1U << 9)
#define CDNS2_DMA_STS_DTRANS   (1U << 3)
#define CDNS2_DMA_STS_ENDIAN   (1U << 7)
#define CDNS2_DMA_STS_ENDIAN2  (1U << 31)

#define CDNS2_DMA_EP_SEL_EPNUM_SHIFT 0
#define CDNS2_DMA_EP_SEL_EPNUM_MASK  (0xfU << CDNS2_DMA_EP_SEL_EPNUM_SHIFT)
#define CDNS2_DMA_EP_SEL_TX          (1U << 7)
#define CDNS2_DMA_EP_CFG_ENABLE      (1U << 0)
#define CDNS2_DMA_EP_CFG_ENDIAN      (1U << 7)
#define CDNS2_DMA_EP_CFG_DSING       (1U << 12)
#define CDNS2_DMA_EP_CFG_DMULT       (1U << 13)

#define CDNS2_DMA_EP_CMD_EPRST  (1U << 0)
#define CDNS2_DMA_EP_CMD_DRDY   (1U << 6)
#define CDNS2_DMA_EP_CMD_DFLUSH (1U << 7)

#define CDNS2_DMA_EP_STS_IOC     (1U << 2)
#define CDNS2_DMA_EP_STS_ISP     (1U << 3)
#define CDNS2_DMA_EP_STS_DESCMIS (1U << 4)
#define CDNS2_DMA_EP_STS_TRBERR  (1U << 7)
#define CDNS2_DMA_EP_STS_DBUSY   (1U << 9)
#define CDNS2_DMA_EP_STS_CCS     (1U << 11)
#define CDNS2_DMA_EP_STS_OUTSMM  (1U << 14)
#define CDNS2_DMA_EP_STS_ISOERR  (1U << 15)
#define CDNS2_DMA_EP_STS_DTRANS  (1U << 31)

#define CDNS2_DMA_EP_STS_EN_DESCMIS (1U << 4)
#define CDNS2_DMA_EP_STS_EN_TRBERR  (1U << 7)
#define CDNS2_DMA_EP_STS_EN_OUTSMM  (1U << 14)
#define CDNS2_DMA_EP_STS_EN_ISOERR  (1U << 15)

#define CDNS2_DMA_DRBL_RX(n)    (1U << (n))
#define CDNS2_DMA_DRBL_TX(n)    (1U << (16U + (n)))
#define CDNS2_DMA_EP_IEN_RX(n)  (1U << (n))
#define CDNS2_DMA_EP_IEN_TX(n)  (1U << (16U + (n)))
#define CDNS2_DMA_EP_ISTS_RX(n) (1U << (n))
#define CDNS2_DMA_EP_ISTS_TX(n) (1U << (16U + (n)))

/* Scatter/gather DMA transfer descriptor */
#define CDNS2_TRB_LENGTH_SIZE_SHIFT      0
#define CDNS2_TRB_LENGTH_SIZE_MASK       (0x1ffffU << CDNS2_TRB_LENGTH_SIZE_SHIFT)
#define CDNS2_TRB_LENGTH_BURST_SHIFT     24
#define CDNS2_TRB_LENGTH_BURST_MASK      (0xffU << CDNS2_TRB_LENGTH_BURST_SHIFT)
#define CDNS2_TRB_CONTROL_CYCLE          (1U << 0)
#define CDNS2_TRB_CONTROL_TOGGLE         (1U << 1)
#define CDNS2_TRB_CONTROL_ISP            (1U << 2)
#define CDNS2_TRB_CONTROL_FIFO_MODE      (1U << 3)
#define CDNS2_TRB_CONTROL_CHAIN          (1U << 4)
#define CDNS2_TRB_CONTROL_IOC            (1U << 5)
#define CDNS2_TRB_CONTROL_STREAMID_VALID (1U << 9)
#define CDNS2_TRB_CONTROL_TYPE_SHIFT     10
#define CDNS2_TRB_CONTROL_TYPE_MASK      (0x3fU << CDNS2_TRB_CONTROL_TYPE_SHIFT)
#define CDNS2_TRB_CONTROL_TYPE_NORMAL    (1U << CDNS2_TRB_CONTROL_TYPE_SHIFT)
#define CDNS2_TRB_CONTROL_TYPE_LINK      (6U << CDNS2_TRB_CONTROL_TYPE_SHIFT)

struct cdns2_trb {
    uint32_t buffer;
    uint32_t length;
    uint32_t control;
};

/* RX is Host IN / Device OUT. TX is Host OUT / Device IN. */
struct cdns2_ep_regs {
    volatile uint16_t rxbc;
    volatile uint8_t rxcon;
    volatile uint8_t rxcs;
    volatile uint16_t txbc;
    volatile uint8_t txcon;
    volatile uint8_t txcs;
};

struct cdns2_hcep_regs {
    volatile uint8_t hctxctrl;
    volatile uint8_t hctxerr;
    volatile uint8_t hcrxctrl;
    volatile uint8_t hcrxerr;
};

/* Host and Device share the register block. EP1..15 arrays use epnum - 1.
 * hcep[] includes EP0 and is indexed directly by endpoint number.
 * FIFO data, OTG2, ADP/BC and debug windows depend on the IP configuration.
 * K510 labels the IRQ and IEN pairs at 0x188 and 0x194 TX first. */
struct cdns2_regs {
    volatile uint8_t ep0rxbc; /* 0x000 */
    volatile uint8_t ep0txbc; /* 0x001 */
    volatile uint8_t ep0cs;   /* 0x002 */
    uint8_t reserved003;
    volatile uint16_t lpmctrl;                        /* 0x004 */
    volatile uint8_t lpmclock;                        /* 0x006 */
    volatile uint8_t ep0fifo;                         /* 0x007 */
    struct cdns2_ep_regs ep[CDNS2_MAX_ENDPOINTS - 1]; /* 0x008 */
    uint8_t reserved080[4];                           /* 0x080 */
    volatile uint32_t fifodat[15];                    /* 0x084 */
    struct cdns2_hcep_regs hcep[CDNS2_MAX_ENDPOINTS]; /* 0x0c0 */
    volatile uint8_t ep0datatx[64];                   /* 0x100 */
    volatile uint8_t ep0datarx[64];                   /* 0x140 */

    volatile uint8_t setupdat[8]; /* 0x180 */
    volatile uint16_t rxirq;      /* 0x188 */
    volatile uint16_t txirq;      /* 0x18a */
    volatile uint8_t usbirq;      /* 0x18c */
    volatile uint8_t extirq;      /* 0x18d */
    volatile uint16_t rxpngirq;   /* 0x18e */
    volatile uint16_t txfullirq;  /* 0x190 */
    volatile uint16_t rxemptirq;  /* 0x192 */
    volatile uint16_t rxien;      /* 0x194 */
    volatile uint16_t txien;      /* 0x196 */
    volatile uint8_t usbien;      /* 0x198 */
    volatile uint8_t extien;      /* 0x199 */
    volatile uint16_t rxpngien;   /* 0x19a */
    volatile uint16_t txfullien;  /* 0x19c */
    volatile uint16_t rxemptien;  /* 0x19e */

    volatile uint8_t usbivect;      /* 0x1a0 */
    volatile uint8_t fifoivect;     /* 0x1a1 */
    volatile uint8_t endprst;       /* 0x1a2 */
    volatile uint8_t usbcs;         /* 0x1a3 */
    volatile uint16_t frmnr;        /* 0x1a4 */
    volatile uint8_t fnaddr;        /* 0x1a6 */
    volatile uint8_t clkgate;       /* 0x1a7 */
    volatile uint8_t fifoctrl;      /* 0x1a8 */
    volatile uint8_t speedctrl;     /* 0x1a9 */
    volatile uint8_t sleep_clkgate; /* 0x1aa */
    union {
        volatile uint8_t testmode; /* 0x1ab */
        volatile uint8_t portctrl; /* 0x1ab */
    };
    volatile uint16_t hcfrmnr;     /* 0x1ac */
    volatile uint16_t hcfrmremain; /* 0x1ae */
    uint8_t reserved1b0[4];        /* 0x1b0 */

    volatile uint16_t rxerrirq;    /* 0x1b4 */
    volatile uint16_t txerrirq;    /* 0x1b6 */
    volatile uint16_t rxerrien;    /* 0x1b8 */
    volatile uint16_t txerrien;    /* 0x1ba */
    volatile uint8_t otgirq;       /* 0x1bc */
    volatile uint8_t otgstate;     /* 0x1bd */
    volatile uint8_t otgctrl;      /* 0x1be */
    volatile uint8_t otgstatus;    /* 0x1bf */
    volatile uint8_t otgien;       /* 0x1c0 */
    volatile uint8_t taaidlbdis;   /* 0x1c1 */
    volatile uint8_t tawaitbcon;   /* 0x1c2 */
    volatile uint8_t tbvbuspls;    /* 0x1c3 */
    volatile uint8_t otg2ctrl;     /* 0x1c4 */
    uint8_t reserved1c5[2];        /* 0x1c5 */
    volatile uint8_t tbvbusdispls; /* 0x1c7 */
    volatile uint8_t traddr;       /* 0x1c8 */
    volatile uint8_t trwdata;      /* 0x1c9 */
    volatile uint8_t trrdata;      /* 0x1ca */
    volatile uint8_t trctrl;       /* 0x1cb */

    volatile uint16_t isoautoarm;  /* 0x1cc */
    volatile uint8_t adpbc1ien;    /* 0x1ce */
    volatile uint8_t adpbc2ien;    /* 0x1cf */
    volatile uint8_t adpbcctrl0;   /* 0x1d0 */
    volatile uint8_t adpbcctrl1;   /* 0x1d1 */
    volatile uint8_t adpbcctrl2;   /* 0x1d2 */
    volatile uint8_t adpbc1irq;    /* 0x1d3 */
    volatile uint8_t adpbcstatus0; /* 0x1d4 */
    volatile uint8_t adpbcstatus1; /* 0x1d5 */
    volatile uint8_t adpbcstatus2; /* 0x1d6 */
    volatile uint8_t adpbc2irq;    /* 0x1d7 */
    volatile uint16_t isodctrl;    /* 0x1d8 */
    uint8_t reserved1da[2];
    volatile uint16_t isoautodump; /* 0x1dc */
    uint8_t reserved1de[2];
    volatile uint8_t ep0maxpack; /* 0x1e0 */
    uint8_t reserved1e1;
    volatile uint16_t rxmaxpack[CDNS2_MAX_ENDPOINTS - 1];    /* 0x1e2 */
    volatile uint32_t hcrxinterval0;                         /* 0x200 */
    volatile uint32_t hcrxinterval[CDNS2_MAX_ENDPOINTS - 1]; /* 0x204 */
    volatile uint32_t hctxinterval0;                         /* 0x240 */
    volatile uint32_t hctxinterval[CDNS2_MAX_ENDPOINTS - 1]; /* 0x244 */
    uint8_t reserved280[0x84];
    volatile uint32_t rxstaddr[CDNS2_MAX_ENDPOINTS - 1]; /* 0x304 */
    uint8_t reserved340[4];
    volatile uint32_t txstaddr[CDNS2_MAX_ENDPOINTS - 1]; /* 0x344 */
    uint8_t reserved380[0x40];
    volatile uint8_t cpuctrl;                             /* 0x3c0 */
    uint8_t reserved3c1[15];                              /* 0x3c1 */
    volatile uint8_t debug_rx_bcl;                        /* 0x3d0 */
    volatile uint8_t debug_rx_bch;                        /* 0x3d1 */
    volatile uint8_t debug_rx_status;                     /* 0x3d2 */
    volatile uint8_t debug_irq;                           /* 0x3d3 */
    volatile uint8_t debug_tx_bcl;                        /* 0x3d4 */
    volatile uint8_t debug_tx_bch;                        /* 0x3d5 */
    volatile uint8_t debug_tx_status;                     /* 0x3d6 */
    volatile uint8_t debug_ien;                           /* 0x3d7 */
    volatile uint8_t phywa_en;                            /* 0x3d8 */
    volatile uint8_t wa1_cnt;                             /* 0x3d9 */
    uint8_t reserved3da[2];                               /* 0x3da */
    volatile uint8_t endian_sfr_cs;                       /* 0x3dc */
    uint8_t reserved3dd[2];                               /* 0x3dd */
    volatile uint8_t endian_sfr_s;                        /* 0x3df */
    uint8_t reserved3e0[2];                               /* 0x3e0 */
    volatile uint16_t txmaxpack[CDNS2_MAX_ENDPOINTS - 1]; /* 0x3e2 */

    volatile uint32_t dma_conf; /* 0x400 */
    volatile uint32_t dma_sts;  /* 0x404 */
    uint32_t reserved408[5];
    volatile uint32_t dma_ep_sel;     /* 0x41c */
    volatile uint32_t dma_ep_traddr;  /* 0x420 */
    volatile uint32_t dma_ep_cfg;     /* 0x424 */
    volatile uint32_t dma_ep_cmd;     /* 0x428 */
    volatile uint32_t dma_ep_sts;     /* 0x42c */
    volatile uint32_t dma_ep_sts_sid; /* 0x430 */
    volatile uint32_t dma_ep_sts_en;  /* 0x434 */
    volatile uint32_t dma_drbl;       /* 0x438 */
    volatile uint32_t dma_ep_ien;     /* 0x43c */
    volatile uint32_t dma_ep_ists;    /* 0x440 */
    volatile uint32_t dma_axim_ctrl;  /* 0x444 */
    volatile uint32_t dma_axim_id;    /* 0x448 */
    uint32_t reserved44c;
    volatile uint32_t dma_axim_cap; /* 0x450 */
    uint32_t reserved454;
    volatile uint32_t dma_axim_ctrl0; /* 0x458 */
    volatile uint32_t dma_axim_ctrl1; /* 0x45c */
};

#endif
