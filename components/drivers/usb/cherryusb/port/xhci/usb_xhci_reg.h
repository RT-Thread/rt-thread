/*
 * Copyright 2026 sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef __USB_XHCI_REG_H__
#define __USB_XHCI_REG_H__

#include <stdint.h>

/* xHCI 1.2b, chapters 5-7. Bit positions are relative to one little-endian DWORD. */

#define XHCI_MAX_SLOTS       255U
#define XHCI_MAX_PORTS       255U
#define XHCI_MAX_INTRS       1024U
#define XHCI_MAX_ENDPOINTS   31U
#define XHCI_MAX_SCRATCHPADS 1023U

/* Default speed IDs when the Supported Protocol capability has no PSI table. */
#define XHCI_FULL_SPEED         1U
#define XHCI_LOW_SPEED          2U
#define XHCI_HIGH_SPEED         3U
#define XHCI_SUPER_SPEED        4U
#define XHCI_SUPER_SPEED_PLUS   5U
#define XHCI_SUPER_SPEED_GEN1X2 6U
#define XHCI_SUPER_SPEED_GEN2X2 7U

/* PCI configuration space (5.2), byte offsets */
#define XHCI_PCI_SBRN           0x60U
#define XHCI_PCI_FLADJ          0x61U
#define XHCI_PCI_DBESL          0x62U
#define XHCI_FLADJ_ADJUST_SHIFT 0
#define XHCI_FLADJ_ADJUST_MASK  (0x3fU << XHCI_FLADJ_ADJUST_SHIFT)
#define XHCI_FLADJ_NFC          (1U << 6)

#define XHCI_DBESL_BESL_SHIFT  0
#define XHCI_DBESL_BESL_MASK   (0xfU << XHCI_DBESL_BESL_SHIFT)
#define XHCI_DBESL_BESLD_SHIFT 4
#define XHCI_DBESL_BESLD_MASK  (0xfU << XHCI_DBESL_BESLD_SHIFT)

/* Host Controller Capability Registers (5.3) */

#define XHCI_CAPBASE_CAPLENGTH_MASK   0xffU
#define XHCI_CAPBASE_HCIVERSION_SHIFT 16
#define XHCI_CAPBASE_HCIVERSION_MASK  (0xffffU << XHCI_CAPBASE_HCIVERSION_SHIFT)

#define XHCI_HCSPARAMS1_MAXSLOTS_SHIFT 0
#define XHCI_HCSPARAMS1_MAXSLOTS_MASK  (0xffU << XHCI_HCSPARAMS1_MAXSLOTS_SHIFT)
#define XHCI_HCSPARAMS1_MAXINTRS_SHIFT 8
#define XHCI_HCSPARAMS1_MAXINTRS_MASK  (0x7ffU << XHCI_HCSPARAMS1_MAXINTRS_SHIFT)
#define XHCI_HCSPARAMS1_MAXPORTS_SHIFT 24
#define XHCI_HCSPARAMS1_MAXPORTS_MASK  (0xffU << XHCI_HCSPARAMS1_MAXPORTS_SHIFT)

#define XHCI_HCSPARAMS2_IST_SHIFT               0
#define XHCI_HCSPARAMS2_IST_MASK                (0xfU << XHCI_HCSPARAMS2_IST_SHIFT)
#define XHCI_HCSPARAMS2_ERSTMAX_SHIFT           4
#define XHCI_HCSPARAMS2_ERSTMAX_MASK            (0xfU << XHCI_HCSPARAMS2_ERSTMAX_SHIFT)
#define XHCI_HCSPARAMS2_MAXSCRATCHPADS_HI_SHIFT 21
#define XHCI_HCSPARAMS2_MAXSCRATCHPADS_HI_MASK  (0x1fU << XHCI_HCSPARAMS2_MAXSCRATCHPADS_HI_SHIFT)
#define XHCI_HCSPARAMS2_SPR                     (1U << 26)
#define XHCI_HCSPARAMS2_MAXSCRATCHPADS_LO_SHIFT 27
#define XHCI_HCSPARAMS2_MAXSCRATCHPADS_LO_MASK  (0x1fU << XHCI_HCSPARAMS2_MAXSCRATCHPADS_LO_SHIFT)

#define XHCI_HCSPARAMS3_U1DEL_SHIFT 0
#define XHCI_HCSPARAMS3_U1DEL_MASK  (0xffU << XHCI_HCSPARAMS3_U1DEL_SHIFT)
#define XHCI_HCSPARAMS3_U2DEL_SHIFT 16
#define XHCI_HCSPARAMS3_U2DEL_MASK  (0xffffU << XHCI_HCSPARAMS3_U2DEL_SHIFT)

#define XHCI_HCCPARAMS1_AC64             (1U << 0)
#define XHCI_HCCPARAMS1_BNC              (1U << 1)
#define XHCI_HCCPARAMS1_CSZ              (1U << 2)
#define XHCI_HCCPARAMS1_PPC              (1U << 3)
#define XHCI_HCCPARAMS1_PIND             (1U << 4)
#define XHCI_HCCPARAMS1_LHRC             (1U << 5)
#define XHCI_HCCPARAMS1_LTC              (1U << 6)
#define XHCI_HCCPARAMS1_NSS              (1U << 7)
#define XHCI_HCCPARAMS1_PAE              (1U << 8)
#define XHCI_HCCPARAMS1_SPC              (1U << 9)
#define XHCI_HCCPARAMS1_SEC              (1U << 10)
#define XHCI_HCCPARAMS1_CFC              (1U << 11)
#define XHCI_HCCPARAMS1_MAXPSASIZE_SHIFT 12
#define XHCI_HCCPARAMS1_MAXPSASIZE_MASK  (0xfU << XHCI_HCCPARAMS1_MAXPSASIZE_SHIFT)
#define XHCI_HCCPARAMS1_XECP_SHIFT       16
#define XHCI_HCCPARAMS1_XECP_MASK        (0xffffU << XHCI_HCCPARAMS1_XECP_SHIFT)

#define XHCI_HCCPARAMS2_U3C     (1U << 0)
#define XHCI_HCCPARAMS2_CMC     (1U << 1)
#define XHCI_HCCPARAMS2_FSC     (1U << 2)
#define XHCI_HCCPARAMS2_CTC     (1U << 3)
#define XHCI_HCCPARAMS2_LEC     (1U << 4)
#define XHCI_HCCPARAMS2_CIC     (1U << 5)
#define XHCI_HCCPARAMS2_ETC     (1U << 6)
#define XHCI_HCCPARAMS2_ETC_TSC (1U << 7)
#define XHCI_HCCPARAMS2_GSC     (1U << 8)
#define XHCI_HCCPARAMS2_VTC     (1U << 9)

#define XHCI_DBOFF_MASK               0xfffffffcU
#define XHCI_RTSOFF_MASK              0xffffffe0U
#define XHCI_VTIOSOFF_MASK            0xfffff000U
#define XHCI_XECP_OFFSET(hccparams1)  ((((hccparams1)&XHCI_HCCPARAMS1_XECP_MASK) >> XHCI_HCCPARAMS1_XECP_SHIFT) * 4U)
#define XHCI_CONTEXT_SIZE(hccparams1) (((hccparams1)&XHCI_HCCPARAMS1_CSZ) ? 64U : 32U)

/* Pass a snapshot of HCSPARAMS2. The two halves of the count are reversed. */
#define XHCI_HCSPARAMS2_MAXSCRATCHPADS(value)                                                              \
    ((((value)&XHCI_HCSPARAMS2_MAXSCRATCHPADS_HI_MASK) >> (XHCI_HCSPARAMS2_MAXSCRATCHPADS_HI_SHIFT - 5)) | \
     (((value)&XHCI_HCSPARAMS2_MAXSCRATCHPADS_LO_MASK) >> XHCI_HCSPARAMS2_MAXSCRATCHPADS_LO_SHIFT))

/* Host Controller Operational Registers (5.4) */

#define XHCI_USBCMD_RUN    (1U << 0)
#define XHCI_USBCMD_HCRST  (1U << 1)
#define XHCI_USBCMD_INTE   (1U << 2)
#define XHCI_USBCMD_HSEE   (1U << 3)
#define XHCI_USBCMD_LHCRST (1U << 7)
#define XHCI_USBCMD_CSS    (1U << 8)
#define XHCI_USBCMD_CRS    (1U << 9)
#define XHCI_USBCMD_EWE    (1U << 10)
#define XHCI_USBCMD_EU3S   (1U << 11)
#define XHCI_USBCMD_CME    (1U << 13)
#define XHCI_USBCMD_ETE    (1U << 14)
#define XHCI_USBCMD_TSC_EN (1U << 15)
#define XHCI_USBCMD_VTIOE  (1U << 16)

#define XHCI_USBSTS_HCH  (1U << 0)
#define XHCI_USBSTS_HSE  (1U << 2)
#define XHCI_USBSTS_EINT (1U << 3)
#define XHCI_USBSTS_PCD  (1U << 4)
#define XHCI_USBSTS_SSS  (1U << 8)
#define XHCI_USBSTS_RSS  (1U << 9)
#define XHCI_USBSTS_SRE  (1U << 10)
#define XHCI_USBSTS_CNR  (1U << 11)
#define XHCI_USBSTS_HCE  (1U << 12)

#define XHCI_CRCR_RCS (1U << 0)
#define XHCI_CRCR_CS  (1U << 1)
#define XHCI_CRCR_CA  (1U << 2)
#define XHCI_CRCR_CRR (1U << 3)

#define XHCI_CONFIG_MAXSLOTSEN_SHIFT 0
#define XHCI_CONFIG_MAXSLOTSEN_MASK  (0xffU << XHCI_CONFIG_MAXSLOTSEN_SHIFT)
#define XHCI_CONFIG_U3E              (1U << 8)
#define XHCI_CONFIG_CIE              (1U << 9)

#define XHCI_USBSTS_W1C_MASK     (XHCI_USBSTS_HSE | XHCI_USBSTS_EINT | XHCI_USBSTS_PCD | XHCI_USBSTS_SRE)
#define XHCI_PAGESIZE_MASK       0xffffU
#define XHCI_PAGESIZE_4K         (1U << 0)
#define XHCI_DNCTRL_ENABLE(type) (1U << (type))
#define XHCI_CRCR_PTR_LO_MASK    0xffffffc0U
#define XHCI_DCBAAP_PTR_LO_MASK  0xffffffc0U

/* Port Register Set (5.4.8-5.4.11) */

#define XHCI_PORTSC_CCS         (1U << 0)
#define XHCI_PORTSC_PED         (1U << 1)
#define XHCI_PORTSC_TM          (1U << 2)
#define XHCI_PORTSC_OCA         (1U << 3)
#define XHCI_PORTSC_PR          (1U << 4)
#define XHCI_PORTSC_PLS_SHIFT   5
#define XHCI_PORTSC_PLS_MASK    (0xfU << XHCI_PORTSC_PLS_SHIFT)
#define XHCI_PORTSC_PP          (1U << 9)
#define XHCI_PORTSC_SPEED_SHIFT 10
#define XHCI_PORTSC_SPEED_MASK  (0xfU << XHCI_PORTSC_SPEED_SHIFT)
#define XHCI_PORTSC_PIC_SHIFT   14
#define XHCI_PORTSC_PIC_MASK    (0x3U << XHCI_PORTSC_PIC_SHIFT)
#define XHCI_PORTSC_LWS         (1U << 16)
#define XHCI_PORTSC_CSC         (1U << 17)
#define XHCI_PORTSC_PEC         (1U << 18)
#define XHCI_PORTSC_WRC         (1U << 19)
#define XHCI_PORTSC_OCC         (1U << 20)
#define XHCI_PORTSC_PRC         (1U << 21)
#define XHCI_PORTSC_PLC         (1U << 22)
#define XHCI_PORTSC_CEC         (1U << 23)
#define XHCI_PORTSC_CAS         (1U << 24)
#define XHCI_PORTSC_WCE         (1U << 25)
#define XHCI_PORTSC_WDE         (1U << 26)
#define XHCI_PORTSC_WOE         (1U << 27)
#define XHCI_PORTSC_DR          (1U << 30)
#define XHCI_PORTSC_WPR         (1U << 31)

#define XHCI_PORTSC_CHANGE_MASK (XHCI_PORTSC_CSC | XHCI_PORTSC_PEC | XHCI_PORTSC_WRC | XHCI_PORTSC_OCC | XHCI_PORTSC_PRC | XHCI_PORTSC_PLC | XHCI_PORTSC_CEC)
#define XHCI_PORTSC_W1C_MASK    (XHCI_PORTSC_PED | XHCI_PORTSC_CHANGE_MASK)
#define XHCI_PORTSC_WAKE_MASK   (XHCI_PORTSC_WCE | XHCI_PORTSC_WDE | XHCI_PORTSC_WOE)

#define XHCI_PLS_U0         0U
#define XHCI_PLS_U1         1U
#define XHCI_PLS_U2         2U
#define XHCI_PLS_U3         3U
#define XHCI_PLS_DISABLED   4U
#define XHCI_PLS_RXDETECT   5U
#define XHCI_PLS_INACTIVE   6U
#define XHCI_PLS_POLLING    7U
#define XHCI_PLS_RECOVERY   8U
#define XHCI_PLS_HOT_RESET  9U
#define XHCI_PLS_COMPLIANCE 10U
#define XHCI_PLS_TEST       11U
#define XHCI_PLS_RESUME     15U

#define XHCI_PORTPMSC_USB2_L1S_SHIFT  0
#define XHCI_PORTPMSC_USB2_L1S_MASK   (0x7U << XHCI_PORTPMSC_USB2_L1S_SHIFT)
#define XHCI_PORTPMSC_USB2_RWE        (1U << 3)
#define XHCI_PORTPMSC_USB2_BESL_SHIFT 4
#define XHCI_PORTPMSC_USB2_BESL_MASK  (0xfU << XHCI_PORTPMSC_USB2_BESL_SHIFT)
#define XHCI_PORTPMSC_USB2_L1DS_SHIFT 8
#define XHCI_PORTPMSC_USB2_L1DS_MASK  (0xffU << XHCI_PORTPMSC_USB2_L1DS_SHIFT)
#define XHCI_PORTPMSC_USB2_HLE        (1U << 16)
#define XHCI_PORTPMSC_USB2_PTC_SHIFT  28
#define XHCI_PORTPMSC_USB2_PTC_MASK   (0xfU << XHCI_PORTPMSC_USB2_PTC_SHIFT)

#define XHCI_PORTPMSC_USB3_U1_TIMEOUT_SHIFT 0
#define XHCI_PORTPMSC_USB3_U1_TIMEOUT_MASK  (0xffU << XHCI_PORTPMSC_USB3_U1_TIMEOUT_SHIFT)
#define XHCI_PORTPMSC_USB3_U2_TIMEOUT_SHIFT 8
#define XHCI_PORTPMSC_USB3_U2_TIMEOUT_MASK  (0xffU << XHCI_PORTPMSC_USB3_U2_TIMEOUT_SHIFT)
#define XHCI_PORTPMSC_USB3_FLA              (1U << 16)

#define XHCI_PORTLI_LEC_SHIFT 0
#define XHCI_PORTLI_LEC_MASK  (0xffffU << XHCI_PORTLI_LEC_SHIFT)
#define XHCI_PORTLI_RLC_SHIFT 16
#define XHCI_PORTLI_RLC_MASK  (0xfU << XHCI_PORTLI_RLC_SHIFT)
#define XHCI_PORTLI_TLC_SHIFT 20
#define XHCI_PORTLI_TLC_MASK  (0xfU << XHCI_PORTLI_TLC_SHIFT)

#define XHCI_PORTEXSC_USB2_HIRDM_SHIFT      0
#define XHCI_PORTEXSC_USB2_HIRDM_MASK       (0x3U << XHCI_PORTEXSC_USB2_HIRDM_SHIFT)
#define XHCI_PORTEXSC_USB2_L1_TIMEOUT_SHIFT 2
#define XHCI_PORTEXSC_USB2_L1_TIMEOUT_MASK  (0xffU << XHCI_PORTEXSC_USB2_L1_TIMEOUT_SHIFT)
#define XHCI_PORTEXSC_USB2_BESLD_SHIFT      10
#define XHCI_PORTEXSC_USB2_BESLD_MASK       (0xfU << XHCI_PORTEXSC_USB2_BESLD_SHIFT)

#define XHCI_PORTEXSC_USB3_LSEC_SHIFT 0
#define XHCI_PORTEXSC_USB3_LSEC_MASK  (0xffffU << XHCI_PORTEXSC_USB3_LSEC_SHIFT)

#define XHCI_L1S_INVALID       0U
#define XHCI_L1S_SUCCESS       1U
#define XHCI_L1S_NOT_YET       2U
#define XHCI_L1S_NOT_SUPPORTED 3U
#define XHCI_L1S_TIMEOUT       4U

#define XHCI_PTC_DISABLED          0U
#define XHCI_PTC_TEST_J            1U
#define XHCI_PTC_TEST_K            2U
#define XHCI_PTC_TEST_SE0_NAK      3U
#define XHCI_PTC_TEST_PACKET       4U
#define XHCI_PTC_TEST_FORCE_ENABLE 5U

/* Runtime Registers and Doorbell Array (5.5-5.6) */

#define XHCI_IMAN_IP (1U << 0)
#define XHCI_IMAN_IE (1U << 1)

#define XHCI_IMOD_IMODI_SHIFT 0
#define XHCI_IMOD_IMODI_MASK  (0xffffU << XHCI_IMOD_IMODI_SHIFT)
#define XHCI_IMOD_IMODC_SHIFT 16
#define XHCI_IMOD_IMODC_MASK  (0xffffU << XHCI_IMOD_IMODC_SHIFT)

#define XHCI_ERDP_DESI_SHIFT 0
#define XHCI_ERDP_DESI_MASK  (0x7U << XHCI_ERDP_DESI_SHIFT)
#define XHCI_ERDP_EHB        (1U << 3)

#define XHCI_DB_TARGET_SHIFT    0
#define XHCI_DB_TARGET_MASK     (0xffU << XHCI_DB_TARGET_SHIFT)
#define XHCI_DB_STREAM_ID_SHIFT 16
#define XHCI_DB_STREAM_ID_MASK  (0xffffU << XHCI_DB_STREAM_ID_SHIFT)

#define XHCI_MFINDEX_MASK       0x3fffU
#define XHCI_ERSTSZ_MASK        0xffffU
#define XHCI_ERSTBA_PTR_LO_MASK 0xffffffc0U
#define XHCI_ERDP_PTR_LO_MASK   0xfffffff0U
#define XHCI_DB_COMMAND         0U
#define XHCI_DB_EP0             1U

/* VTIO Registers (5.7) */

#define XHCI_VTIOCAP_PDMAID_SHIFT 0
#define XHCI_VTIOCAP_PDMAID_MASK  (0xffffU << XHCI_VTIOCAP_PDMAID_SHIFT)
#define XHCI_VTIOCAP_ADMAID_SHIFT 16
#define XHCI_VTIOCAP_ADMAID_MASK  (0xffffU << XHCI_VTIOCAP_ADMAID_SHIFT)

#define XHCI_VTIOCA1_CRDIDA    (1U << 1)
#define XHCI_VTIOCA1_DCBAADIDA (1U << 2)
#define XHCI_VTIOCA1_SPBADIDA  (1U << 3)
#define XHCI_VTIOCA1_SPBDIDA   (1U << 4)
#define XHCI_VTIOCA1_ICDIDA    (1U << 6)
#define XHCI_VTIOCA1_MSIDIDA   (1U << 7)
#define XHCI_VTIOCA1_PBDIDA    (1U << 8)
#define XHCI_VTIOCA1_DCDIDA    (1U << 9)
#define XHCI_VTIOCA1_EPDIDA    (1U << 10)

/* MMIO register layout. Use separate DWORD accesses for 64-bit registers.
 * Only access optional registers advertised by the controller.
 */
struct xhci_hccr {
    volatile uint32_t capbase;    /* 0x00: CAPLENGTH and HCIVERSION, read as one DWORD */
    volatile uint32_t hcsparams1; /* 0x04 */
    volatile uint32_t hcsparams2; /* 0x08 */
    volatile uint32_t hcsparams3; /* 0x0c */
    volatile uint32_t hccparams1; /* 0x10 */
    volatile uint32_t dboff;      /* 0x14 */
    volatile uint32_t rtsoff;     /* 0x18 */
    volatile uint32_t hccparams2; /* 0x1c */
    volatile uint32_t vtiosoff;   /* 0x20, only if VTC is set */
};

struct xhci_port_regs {
    volatile uint32_t portsc;
    volatile uint32_t portpmsc;
    volatile uint32_t portli;
    volatile uint32_t portexsc;
};

struct xhci_hcor {
    volatile uint32_t usbcmd;   /* 0x00 */
    volatile uint32_t usbsts;   /* 0x04 */
    volatile uint32_t pagesize; /* 0x08 */
    uint32_t reserved0[2];
    volatile uint32_t dnctrl;  /* 0x14 */
    volatile uint32_t crcr_lo; /* 0x18 */
    volatile uint32_t crcr_hi;
    uint32_t reserved1[4];
    volatile uint32_t dcbaap_lo; /* 0x30 */
    volatile uint32_t dcbaap_hi;
    volatile uint32_t config; /* 0x38 */
    uint32_t reserved2[(0x400 - 0x3c) / 4];
    struct xhci_port_regs port[XHCI_MAX_PORTS]; /* 0x400, index = port ID - 1 */
};

struct xhci_intr_regs {
    volatile uint32_t iman;   /* 0x00 */
    volatile uint32_t imod;   /* 0x04 */
    volatile uint32_t erstsz; /* 0x08 */
    uint32_t reserved;
    volatile uint32_t erstba_lo; /* 0x10 */
    volatile uint32_t erstba_hi;
    volatile uint32_t erdp_lo; /* 0x18 */
    volatile uint32_t erdp_hi;
};

struct xhci_runtime_regs {
    volatile uint32_t mfindex;
    uint32_t reserved[7];
    struct xhci_intr_regs intr[XHCI_MAX_INTRS]; /* 0x20 */
};

struct xhci_doorbell_regs {
    volatile uint32_t db[XHCI_MAX_SLOTS + 1]; /* DB[0] is the command doorbell */
};

struct xhci_vtio_regs {
    volatile uint32_t vtiocap;
    volatile uint32_t vtioca1;
    volatile uint32_t vtioda[8]; /* 0x08 */
    uint32_t reserved0[2];
    volatile uint32_t vtioia[32]; /* 0x30 */
    uint32_t reserved1[20];
    volatile uint32_t vtioea[XHCI_MAX_SLOTS]; /* 0x100 */
};

/* Extended Capabilities (7). Next is a relative DWORD offset, zero terminates the list. */

#define XHCI_EXT_CAP_ID_SHIFT   0
#define XHCI_EXT_CAP_ID_MASK    (0xffU << XHCI_EXT_CAP_ID_SHIFT)
#define XHCI_EXT_CAP_NEXT_SHIFT 8
#define XHCI_EXT_CAP_NEXT_MASK  (0xffU << XHCI_EXT_CAP_NEXT_SHIFT)

#define XHCI_USBLEGSUP_BIOS_OWNED (1U << 16)
#define XHCI_USBLEGSUP_OS_OWNED   (1U << 24)

#define XHCI_USBLEGCTLSTS_SMI_EN (1U << 0)
#define XHCI_USBLEGCTLSTS_HSE_EN (1U << 4)
#define XHCI_USBLEGCTLSTS_OS_EN  (1U << 13)
#define XHCI_USBLEGCTLSTS_PCI_EN (1U << 14)
#define XHCI_USBLEGCTLSTS_BAR_EN (1U << 15)
#define XHCI_USBLEGCTLSTS_EINT   (1U << 16)
#define XHCI_USBLEGCTLSTS_HSE    (1U << 20)
#define XHCI_USBLEGCTLSTS_OS     (1U << 29)
#define XHCI_USBLEGCTLSTS_PCI    (1U << 30)
#define XHCI_USBLEGCTLSTS_BAR    (1U << 31)

#define XHCI_PROTOCOL_MINOR_SHIFT 16
#define XHCI_PROTOCOL_MINOR_MASK  (0xffU << XHCI_PROTOCOL_MINOR_SHIFT)
#define XHCI_PROTOCOL_MAJOR_SHIFT 24
#define XHCI_PROTOCOL_MAJOR_MASK  (0xffU << XHCI_PROTOCOL_MAJOR_SHIFT)

#define XHCI_PROTOCOL_PORT_OFFSET_SHIFT 0
#define XHCI_PROTOCOL_PORT_OFFSET_MASK  (0xffU << XHCI_PROTOCOL_PORT_OFFSET_SHIFT)
#define XHCI_PROTOCOL_PORT_COUNT_SHIFT  8
#define XHCI_PROTOCOL_PORT_COUNT_MASK   (0xffU << XHCI_PROTOCOL_PORT_COUNT_SHIFT)
#define XHCI_PROTOCOL_HSO               (1U << 17)
#define XHCI_PROTOCOL_IHI               (1U << 18)
#define XHCI_PROTOCOL_HLC               (1U << 19)
#define XHCI_PROTOCOL_BLC               (1U << 20)
#define XHCI_PROTOCOL_LSECC             (1U << 24)
#define XHCI_PROTOCOL_MHD_SHIFT         25
#define XHCI_PROTOCOL_MHD_MASK          (0x7U << XHCI_PROTOCOL_MHD_SHIFT)
#define XHCI_PROTOCOL_PSIC_SHIFT        28
#define XHCI_PROTOCOL_PSIC_MASK         (0xfU << XHCI_PROTOCOL_PSIC_SHIFT)

#define XHCI_PROTOCOL_SLOT_TYPE_SHIFT 0
#define XHCI_PROTOCOL_SLOT_TYPE_MASK  (0x1fU << XHCI_PROTOCOL_SLOT_TYPE_SHIFT)

#define XHCI_PSI_PSIV_SHIFT 0
#define XHCI_PSI_PSIV_MASK  (0xfU << XHCI_PSI_PSIV_SHIFT)
#define XHCI_PSI_PSIE_SHIFT 4
#define XHCI_PSI_PSIE_MASK  (0x3U << XHCI_PSI_PSIE_SHIFT)
#define XHCI_PSI_PLT_SHIFT  6
#define XHCI_PSI_PLT_MASK   (0x3U << XHCI_PSI_PLT_SHIFT)
#define XHCI_PSI_PFD        (1U << 8)
#define XHCI_PSI_LP_SHIFT   14
#define XHCI_PSI_LP_MASK    (0x3U << XHCI_PSI_LP_SHIFT)
#define XHCI_PSI_PSIM_SHIFT 16
#define XHCI_PSI_PSIM_MASK  (0xffffU << XHCI_PSI_PSIM_SHIFT)

#define XHCI_EXT_CAP_LEGACY              1U
#define XHCI_EXT_CAP_PROTOCOL            2U
#define XHCI_EXT_CAP_POWER               3U
#define XHCI_EXT_CAP_IOV                 4U
#define XHCI_EXT_CAP_MSI                 5U
#define XHCI_EXT_CAP_LOCAL_MEMORY        6U
#define XHCI_EXT_CAP_DEBUG               10U
#define XHCI_EXT_CAP_MSIX                17U
#define XHCI_EXT_CAP_USB3_TUNNELING      18U
#define XHCI_EXT_CAP_NEXT_OFFSET(header) ((((header)&XHCI_EXT_CAP_NEXT_MASK) >> XHCI_EXT_CAP_NEXT_SHIFT) * 4U)
#define XHCI_PROTOCOL_NAME_USB           0x20425355U /* "USB " */

struct xhci_legacy_cap {
    volatile uint32_t usblegsup;
    volatile uint32_t usblegctlsts;
};

struct xhci_protocol_cap {
    volatile uint32_t revision;
    volatile uint32_t name;
    volatile uint32_t ports;
    volatile uint32_t slot_type;
    /* PSIC Protocol Speed ID DWORDs follow at 0x10. */
};

/* Power management, MSI and MSI-X use PCI layouts with relative Next pointers. */

#define XHCI_POWER_PMC_SHIFT 16
#define XHCI_POWER_PMC_MASK  (0xffffU << XHCI_POWER_PMC_SHIFT)

#define XHCI_MSI_ENABLE    (1U << 16)
#define XHCI_MSI_MMC_SHIFT 17
#define XHCI_MSI_MMC_MASK  (0x7U << XHCI_MSI_MMC_SHIFT)
#define XHCI_MSI_MME_SHIFT 20
#define XHCI_MSI_MME_MASK  (0x7U << XHCI_MSI_MME_SHIFT)
#define XHCI_MSI_AC64      (1U << 23)
#define XHCI_MSI_PVM       (1U << 24)

#define XHCI_MSIX_TABLE_SIZE_SHIFT 16
#define XHCI_MSIX_TABLE_SIZE_MASK  (0x7ffU << XHCI_MSIX_TABLE_SIZE_SHIFT)
#define XHCI_MSIX_FUNCTION_MASK    (1U << 30)
#define XHCI_MSIX_ENABLE           (1U << 31)

#define XHCI_MSIX_BIR_SHIFT    0
#define XHCI_MSIX_BIR_MASK     (0x7U << XHCI_MSIX_BIR_SHIFT)
#define XHCI_MSIX_OFFSET_SHIFT 3
#define XHCI_MSIX_OFFSET_MASK  (0x1fffffffU << XHCI_MSIX_OFFSET_SHIFT)

/* I/O Virtualization, Local Memory and USB3 Tunneling */

#define XHCI_IOV_IRROFF_SHIFT 0
#define XHCI_IOV_IRROFF_MASK  (0x3ffU << XHCI_IOV_IRROFF_SHIFT)
#define XHCI_IOV_IRRCNT_SHIFT 10
#define XHCI_IOV_IRRCNT_MASK  (0x3ffU << XHCI_IOV_IRRCNT_SHIFT)
#define XHCI_IOV_VFR          (1U << 20)
#define XHCI_IOV_VFH          (1U << 21)

#define XHCI_IOV_DSAVFID_SHIFT 0
#define XHCI_IOV_DSAVFID_MASK  (0x3fU << XHCI_IOV_DSAVFID_SHIFT)
#define XHCI_IOV_DSASE         (1U << 6)

#define XHCI_LOCAL_MEMORY_LME (1U << 16)

#define XHCI_TUNNELING_TM_SUPPORTED (1U << 16)

#define XHCI_IOV_INTR_OFFSET(vfid)               (4U * (vfid))
#define XHCI_IOV_SLOT_OFFSET(total_vfs, slot_id) (4U * (1U + (total_vfs) + (slot_id)))

struct xhci_power_cap {
    volatile uint32_t header;
    volatile uint32_t pmcsr;
};

struct xhci_msix_cap {
    volatile uint32_t header;
    volatile uint32_t table;
    volatile uint32_t pba;
};

struct xhci_local_memory_cap {
    volatile uint32_t header;
    volatile uint32_t size_kb;
    /* Local memory starts at offset 0x08. */
};

/* USB Debug Capability (7.6) */

#define XHCI_DCID_ERSTMAX_SHIFT 16
#define XHCI_DCID_ERSTMAX_MASK  (0x1fU << XHCI_DCID_ERSTMAX_SHIFT)

#define XHCI_DCDB_TARGET_SHIFT 8
#define XHCI_DCDB_TARGET_MASK  (0xffU << XHCI_DCDB_TARGET_SHIFT)

#define XHCI_DCCTRL_DCR             (1U << 0)
#define XHCI_DCCTRL_LSE             (1U << 1)
#define XHCI_DCCTRL_HOT             (1U << 2)
#define XHCI_DCCTRL_HIT             (1U << 3)
#define XHCI_DCCTRL_DRC             (1U << 4)
#define XHCI_DCCTRL_MAX_BURST_SHIFT 16
#define XHCI_DCCTRL_MAX_BURST_MASK  (0xffU << XHCI_DCCTRL_MAX_BURST_SHIFT)
#define XHCI_DCCTRL_ADDRESS_SHIFT   24
#define XHCI_DCCTRL_ADDRESS_MASK    (0x7fU << XHCI_DCCTRL_ADDRESS_SHIFT)
#define XHCI_DCCTRL_DCE             (1U << 31)

#define XHCI_DCST_ER         (1U << 0)
#define XHCI_DCST_SBR        (1U << 1)
#define XHCI_DCST_PORT_SHIFT 24
#define XHCI_DCST_PORT_MASK  (0xffU << XHCI_DCST_PORT_SHIFT)

#define XHCI_DCDDI1_PROTOCOL_SHIFT 0
#define XHCI_DCDDI1_PROTOCOL_MASK  (0xffU << XHCI_DCDDI1_PROTOCOL_SHIFT)
#define XHCI_DCDDI1_VID_SHIFT      16
#define XHCI_DCDDI1_VID_MASK       (0xffffU << XHCI_DCDDI1_VID_SHIFT)

#define XHCI_DCDDI2_PID_SHIFT      0
#define XHCI_DCDDI2_PID_MASK       (0xffffU << XHCI_DCDDI2_PID_SHIFT)
#define XHCI_DCDDI2_REVISION_SHIFT 16
#define XHCI_DCDDI2_REVISION_MASK  (0xffffU << XHCI_DCDDI2_REVISION_SHIFT)

struct xhci_debug_cap {
    volatile uint32_t dcid;
    volatile uint32_t dcdb;
    volatile uint32_t dcerstsz;
    uint32_t reserved0;
    volatile uint32_t dcerstba_lo;
    volatile uint32_t dcerstba_hi;
    volatile uint32_t dcerdp_lo;
    volatile uint32_t dcerdp_hi;
    volatile uint32_t dcctrl; /* 0x20 */
    volatile uint32_t dcst;
    volatile uint32_t dcportsc;
    uint32_t reserved1;
    volatile uint32_t dccp_lo; /* 0x30 */
    volatile uint32_t dccp_hi;
    volatile uint32_t dcddi1;
    volatile uint32_t dcddi2;
};

#define XHCI_DCERSTBA_PTR_LO_MASK 0xfffffff0U
#define XHCI_DCCP_PTR_LO_MASK     0xfffffff0U

/* DMA objects (6.1-6.6). Align the allocation, not individual array entries.
 * Ring segments must not cross a 64 KiB boundary.
 */
#define XHCI_DCBAA_ALIGN            64U
#define XHCI_DEVICE_CTX_ALIGN       64U
#define XHCI_INPUT_CTX_ALIGN        64U
#define XHCI_STREAM_CTX_ALIGN       16U
#define XHCI_SCRATCHPAD_ARRAY_ALIGN 64U
#define XHCI_ERST_ALIGN             64U
#define XHCI_COMMAND_RING_ALIGN     64U
#define XHCI_EVENT_RING_ALIGN       64U
#define XHCI_TRANSFER_RING_ALIGN    16U
#define XHCI_RING_SEGMENT_BOUNDARY  65536U
#define XHCI_MAX_TRB_LENGTH         65536U
#define XHCI_ERST_MIN_TRBS          16U
#define XHCI_ERST_MAX_TRBS          4096U

struct xhci_dcbaa {
    uint64_t entry[XHCI_MAX_SLOTS + 1]; /* Entry 0 points to the scratchpad buffer array */
};

struct xhci_scratchpad_array {
    uint64_t buffer[XHCI_MAX_SCRATCHPADS];
};

struct xhci_erst_entry {
    uint64_t seg_addr;
    uint32_t seg_size;
    uint32_t rsvd;
};

#define XHCI_ERST_SEG_ADDR_MASK 0xffffffffffffffc0ULL
#define XHCI_ERST_SEG_SIZE_MASK 0xffffU

struct xhci_port_bandwidth_ctx {
    uint8_t reserved;
    uint8_t bandwidth[XHCI_MAX_PORTS];
};

/* Slot Context (6.2.2). Speed is reserved on xHCI 1.2. */
struct xhci_slot_ctx {
    uint32_t dev_info;
    uint32_t dev_info2;
    uint32_t tt_info;
    uint32_t dev_state;
    uint32_t reserved[4];
};

#define XHCI_SLOT_DEV_INFO_ROUTE_SHIFT   0
#define XHCI_SLOT_DEV_INFO_ROUTE_MASK    (0xfffffU << XHCI_SLOT_DEV_INFO_ROUTE_SHIFT)
#define XHCI_SLOT_DEV_INFO_SPEED_SHIFT   20
#define XHCI_SLOT_DEV_INFO_SPEED_MASK    (0xfU << XHCI_SLOT_DEV_INFO_SPEED_SHIFT)
#define XHCI_SLOT_DEV_INFO_MTT           (1U << 25)
#define XHCI_SLOT_DEV_INFO_HUB           (1U << 26)
#define XHCI_SLOT_DEV_INFO_ENTRIES_SHIFT 27
#define XHCI_SLOT_DEV_INFO_ENTRIES_MASK  (0x1fU << XHCI_SLOT_DEV_INFO_ENTRIES_SHIFT)

#define XHCI_SLOT_DEV_INFO2_MAX_EXIT_LATENCY_SHIFT 0
#define XHCI_SLOT_DEV_INFO2_MAX_EXIT_LATENCY_MASK  (0xffffU << XHCI_SLOT_DEV_INFO2_MAX_EXIT_LATENCY_SHIFT)
#define XHCI_SLOT_DEV_INFO2_ROOT_PORT_SHIFT        16
#define XHCI_SLOT_DEV_INFO2_ROOT_PORT_MASK         (0xffU << XHCI_SLOT_DEV_INFO2_ROOT_PORT_SHIFT)
#define XHCI_SLOT_DEV_INFO2_NUM_PORTS_SHIFT        24
#define XHCI_SLOT_DEV_INFO2_NUM_PORTS_MASK         (0xffU << XHCI_SLOT_DEV_INFO2_NUM_PORTS_SHIFT)

#define XHCI_SLOT_TT_INFO_HUB_SLOT_SHIFT    0
#define XHCI_SLOT_TT_INFO_HUB_SLOT_MASK     (0xffU << XHCI_SLOT_TT_INFO_HUB_SLOT_SHIFT)
#define XHCI_SLOT_TT_INFO_PORT_SHIFT        8
#define XHCI_SLOT_TT_INFO_PORT_MASK         (0xffU << XHCI_SLOT_TT_INFO_PORT_SHIFT)
#define XHCI_SLOT_TT_INFO_TTT_SHIFT         16
#define XHCI_SLOT_TT_INFO_TTT_MASK          (0x3U << XHCI_SLOT_TT_INFO_TTT_SHIFT)
#define XHCI_SLOT_TT_INFO_INTR_TARGET_SHIFT 22
#define XHCI_SLOT_TT_INFO_INTR_TARGET_MASK  (0x3ffU << XHCI_SLOT_TT_INFO_INTR_TARGET_SHIFT)

#define XHCI_SLOT_DEV_STATE_ADDRESS_SHIFT    0
#define XHCI_SLOT_DEV_STATE_ADDRESS_MASK     (0xffU << XHCI_SLOT_DEV_STATE_ADDRESS_SHIFT)
#define XHCI_SLOT_DEV_STATE_SLOT_STATE_SHIFT 27
#define XHCI_SLOT_DEV_STATE_SLOT_STATE_MASK  (0x1fU << XHCI_SLOT_DEV_STATE_SLOT_STATE_SHIFT)

#define XHCI_SLOT_DEV_STATE_DISABLED   0U
#define XHCI_SLOT_DEV_STATE_DEFAULT    1U
#define XHCI_SLOT_DEV_STATE_ADDRESSED  2U
#define XHCI_SLOT_DEV_STATE_CONFIGURED 3U

/* Endpoint Context (6.2.3) */
struct xhci_ep_ctx {
    uint32_t ep_info;
    uint32_t ep_info2;
    uint64_t deq;
    uint32_t tx_info;
    uint32_t reserved[3];
};

#define XHCI_EP_INFO_STATE_SHIFT               0
#define XHCI_EP_INFO_STATE_MASK                (0x7U << XHCI_EP_INFO_STATE_SHIFT)
#define XHCI_EP_INFO_MULT_SHIFT                8
#define XHCI_EP_INFO_MULT_MASK                 (0x3U << XHCI_EP_INFO_MULT_SHIFT)
#define XHCI_EP_INFO_MAX_PSTREAMS_SHIFT        10
#define XHCI_EP_INFO_MAX_PSTREAMS_MASK         (0x1fU << XHCI_EP_INFO_MAX_PSTREAMS_SHIFT)
#define XHCI_EP_INFO_LSA                       (1U << 15)
#define XHCI_EP_INFO_INTERVAL_SHIFT            16
#define XHCI_EP_INFO_INTERVAL_MASK             (0xffU << XHCI_EP_INFO_INTERVAL_SHIFT)
#define XHCI_EP_INFO_MAX_ESIT_PAYLOAD_HI_SHIFT 24
#define XHCI_EP_INFO_MAX_ESIT_PAYLOAD_HI_MASK  (0xffU << XHCI_EP_INFO_MAX_ESIT_PAYLOAD_HI_SHIFT)

#define XHCI_EP_INFO_STATE_DISABLED 0U
#define XHCI_EP_INFO_STATE_RUNNING  1U
#define XHCI_EP_INFO_STATE_HALTED   2U
#define XHCI_EP_INFO_STATE_STOPPED  3U
#define XHCI_EP_INFO_STATE_ERROR    4U

#define XHCI_EP_INFO2_CERR_SHIFT            1
#define XHCI_EP_INFO2_CERR_MASK             (0x3U << XHCI_EP_INFO2_CERR_SHIFT)
#define XHCI_EP_INFO2_TYPE_SHIFT            3
#define XHCI_EP_INFO2_TYPE_MASK             (0x7U << XHCI_EP_INFO2_TYPE_SHIFT)
#define XHCI_EP_INFO2_HID                   (1U << 7)
#define XHCI_EP_INFO2_MAX_BURST_SHIFT       8
#define XHCI_EP_INFO2_MAX_BURST_MASK        (0xffU << XHCI_EP_INFO2_MAX_BURST_SHIFT)
#define XHCI_EP_INFO2_MAX_PACKET_SIZE_SHIFT 16
#define XHCI_EP_INFO2_MAX_PACKET_SIZE_MASK  (0xffffU << XHCI_EP_INFO2_MAX_PACKET_SIZE_SHIFT)

#define XHCI_EP_INFO2_TYPE_INVALID  0U
#define XHCI_EP_INFO2_TYPE_ISO_OUT  1U
#define XHCI_EP_INFO2_TYPE_BULK_OUT 2U
#define XHCI_EP_INFO2_TYPE_INTR_OUT 3U
#define XHCI_EP_INFO2_TYPE_CONTROL  4U
#define XHCI_EP_INFO2_TYPE_ISO_IN   5U
#define XHCI_EP_INFO2_TYPE_BULK_IN  6U
#define XHCI_EP_INFO2_TYPE_INTR_IN  7U

#define XHCI_EP_DEQ_DCS      (1ULL << 0)
#define XHCI_EP_DEQ_PTR_MASK 0xfffffffffffffff0ULL

#define XHCI_EP_TX_INFO_AVG_TRB_LEN_SHIFT         0
#define XHCI_EP_TX_INFO_AVG_TRB_LEN_MASK          (0xffffU << XHCI_EP_TX_INFO_AVG_TRB_LEN_SHIFT)
#define XHCI_EP_TX_INFO_MAX_ESIT_PAYLOAD_LO_SHIFT 16
#define XHCI_EP_TX_INFO_MAX_ESIT_PAYLOAD_LO_MASK  (0xffffU << XHCI_EP_TX_INFO_MAX_ESIT_PAYLOAD_LO_SHIFT)

/* Stream Context (6.2.4) */
struct xhci_stream_ctx {
    uint64_t stream_ring;
    uint32_t stopped_edtla;
    uint32_t reserved;
};

#define XHCI_STREAM_RING_DCS       (1ULL << 0)
#define XHCI_STREAM_RING_SCT_SHIFT 1
#define XHCI_STREAM_RING_SCT_MASK  (0x7ULL << XHCI_STREAM_RING_SCT_SHIFT)
#define XHCI_STREAM_RING_PTR_MASK  0xfffffffffffffff0ULL

#define XHCI_STREAM_RING_SCT_SECONDARY_RING 0U
#define XHCI_STREAM_RING_SCT_PRIMARY_RING   1U
#define XHCI_STREAM_RING_SCT_SSA_8          2U
#define XHCI_STREAM_RING_SCT_SSA_16         3U
#define XHCI_STREAM_RING_SCT_SSA_32         4U
#define XHCI_STREAM_RING_SCT_SSA_64         5U
#define XHCI_STREAM_RING_SCT_SSA_128        6U
#define XHCI_STREAM_RING_SCT_SSA_256        7U

#define XHCI_STREAM_STOPPED_EDTLA_SHIFT 0
#define XHCI_STREAM_STOPPED_EDTLA_MASK  (0xffffffU << XHCI_STREAM_STOPPED_EDTLA_SHIFT)

/* Input Control Context (6.2.5.1). DWORD 7 is valid when CONFIG.CIE is set. */
struct xhci_input_control_ctx {
    uint32_t drop_flags;
    uint32_t add_flags;
    uint32_t reserved[5];
    uint32_t config;
};

#define XHCI_DCI_EP0        1U
#define XHCI_DCI_OUT(epnum) ((uint32_t)(epnum)*2U) /* EP1-15 */
#define XHCI_DCI_IN(epnum)  ((uint32_t)(epnum)*2U + 1U)

#define XHCI_INPUT_DROP_FLAGS_EP(dci) (1U << (dci)) /* DCI 2-31 */
#define XHCI_INPUT_ADD_FLAGS_SLOT     (1U << 0)
#define XHCI_INPUT_ADD_FLAGS_EP(dci)  (1U << (dci)) /* DCI 1-31 */

#define XHCI_INPUT_CONFIG_VALUE_SHIFT       0
#define XHCI_INPUT_CONFIG_VALUE_MASK        (0xffU << XHCI_INPUT_CONFIG_VALUE_SHIFT)
#define XHCI_INPUT_CONFIG_INTERFACE_SHIFT   8
#define XHCI_INPUT_CONFIG_INTERFACE_MASK    (0xffU << XHCI_INPUT_CONFIG_INTERFACE_SHIFT)
#define XHCI_INPUT_CONFIG_ALT_SETTING_SHIFT 16
#define XHCI_INPUT_CONFIG_ALT_SETTING_MASK  (0xffU << XHCI_INPUT_CONFIG_ALT_SETTING_SHIFT)

/* ctx_size is XHCI_CONTEXT_SIZE(hccparams1). DCI 1..31 starts with EP0. */
#define XHCI_DEVICE_CTX_SIZE(ctx_size) ((1U + XHCI_MAX_ENDPOINTS) * (ctx_size))
#define XHCI_INPUT_CTX_SIZE(ctx_size)  ((2U + XHCI_MAX_ENDPOINTS) * (ctx_size))

#define XHCI_SLOT_CTX(base)              ((struct xhci_slot_ctx *)(uintptr_t)(base))
#define XHCI_EP_CTX(base, dci, ctx_size) ((struct xhci_ep_ctx *)((uintptr_t)(base) + (dci) * (ctx_size)))

/* The Input Control Context precedes the Slot Context by one stride. */
#define XHCI_INPUT_CONTROL_CTX(base)           ((struct xhci_input_control_ctx *)(uintptr_t)(base))
#define XHCI_INPUT_SLOT_CTX(base, ctx_size)    XHCI_SLOT_CTX((uintptr_t)(base) + (ctx_size))
#define XHCI_INPUT_EP_CTX(base, dci, ctx_size) XHCI_EP_CTX(base, (dci) + 1U, ctx_size)

/* Debug Capability always uses 64-byte contexts, independent of CSZ. */
struct xhci_debug_ctx {
    uint64_t string0;
    uint64_t manufacturer;
    uint64_t product;
    uint64_t serial_number;
    uint32_t string_lengths;
    uint32_t reserved[7];
    struct xhci_ep_ctx out;
    uint32_t reserved_out[8];
    struct xhci_ep_ctx in;
    uint32_t reserved_in[8];
};

/* Transfer Request Blocks (6.4). Write the control DWORD last to publish Cycle. */
struct xhci_generic_trb {
    uint32_t field[4];
};

struct xhci_transfer_trb {
    uint64_t buffer;
    uint32_t status;
    uint32_t control;
};

struct xhci_setup_trb {
    uint32_t request;
    uint32_t data;
    uint32_t status;
    uint32_t control;
};

struct xhci_link_trb {
    uint64_t segment_ptr;
    uint32_t intr_target;
    uint32_t control;
};

struct xhci_command_trb {
    uint64_t parameter;
    uint32_t status;
    uint32_t control;
};

struct xhci_transfer_event {
    uint64_t buffer;
    uint32_t transfer_len;
    uint32_t flags;
};

struct xhci_event_cmd {
    uint64_t cmd_trb;
    uint32_t status;
    uint32_t flags;
};

struct xhci_event_trb {
    uint64_t parameter;
    uint32_t status;
    uint32_t flags;
};

union xhci_trb {
    struct xhci_generic_trb generic;
    struct xhci_transfer_trb transfer;
    struct xhci_setup_trb setup;
    struct xhci_link_trb link;
    struct xhci_command_trb command;
    struct xhci_transfer_event trans_event;
    struct xhci_event_cmd event_cmd;
    struct xhci_event_trb event;
};

/* setup.request and setup.data */

#define XHCI_TRB_SETUP_REQUEST_BMREQUESTTYPE_SHIFT 0
#define XHCI_TRB_SETUP_REQUEST_BMREQUESTTYPE_MASK  (0xffU << XHCI_TRB_SETUP_REQUEST_BMREQUESTTYPE_SHIFT)
#define XHCI_TRB_SETUP_REQUEST_BREQUEST_SHIFT      8
#define XHCI_TRB_SETUP_REQUEST_BREQUEST_MASK       (0xffU << XHCI_TRB_SETUP_REQUEST_BREQUEST_SHIFT)
#define XHCI_TRB_SETUP_REQUEST_WVALUE_SHIFT        16
#define XHCI_TRB_SETUP_REQUEST_WVALUE_MASK         (0xffffU << XHCI_TRB_SETUP_REQUEST_WVALUE_SHIFT)

#define XHCI_TRB_SETUP_DATA_WINDEX_SHIFT  0
#define XHCI_TRB_SETUP_DATA_WINDEX_MASK   (0xffffU << XHCI_TRB_SETUP_DATA_WINDEX_SHIFT)
#define XHCI_TRB_SETUP_DATA_WLENGTH_SHIFT 16
#define XHCI_TRB_SETUP_DATA_WLENGTH_MASK  (0xffffU << XHCI_TRB_SETUP_DATA_WLENGTH_SHIFT)

/* transfer.status and setup.status. TD Size carries extended TBC when ETE is enabled. */

#define XHCI_TRB_STATUS_TRANSFER_LEN_SHIFT 0
#define XHCI_TRB_STATUS_TRANSFER_LEN_MASK  (0x1ffffU << XHCI_TRB_STATUS_TRANSFER_LEN_SHIFT)
#define XHCI_TRB_STATUS_TD_SIZE_SHIFT      17
#define XHCI_TRB_STATUS_TD_SIZE_MASK       (0x1fU << XHCI_TRB_STATUS_TD_SIZE_SHIFT)
#define XHCI_TRB_STATUS_INTR_TARGET_SHIFT  22
#define XHCI_TRB_STATUS_INTR_TARGET_MASK   (0x3ffU << XHCI_TRB_STATUS_INTR_TARGET_SHIFT)

/* link.segment_ptr and link.intr_target */

#define XHCI_TRB_LINK_SEGMENT_PTR_MASK  0xfffffffffffffff0ULL
#define XHCI_TRB_LINK_INTR_TARGET_SHIFT 22
#define XHCI_TRB_LINK_INTR_TARGET_MASK  (0x3ffU << XHCI_TRB_LINK_INTR_TARGET_SHIFT)

/* transfer.control, setup.control, link.control and command.control */

#define XHCI_TRB_CONTROL_C          (1U << 0)
#define XHCI_TRB_CONTROL_ENT        (1U << 1)
#define XHCI_TRB_CONTROL_TC         (1U << 1)
#define XHCI_TRB_CONTROL_ISP        (1U << 2)
#define XHCI_TRB_CONTROL_NS         (1U << 3)
#define XHCI_TRB_CONTROL_CH         (1U << 4)
#define XHCI_TRB_CONTROL_IOC        (1U << 5)
#define XHCI_TRB_CONTROL_IDT        (1U << 6)
#define XHCI_TRB_CONTROL_TBC_SHIFT  7
#define XHCI_TRB_CONTROL_TBC_MASK   (0x3U << XHCI_TRB_CONTROL_TBC_SHIFT)
#define XHCI_TRB_CONTROL_BEI        (1U << 9)
#define XHCI_TRB_CONTROL_TYPE_SHIFT 10
#define XHCI_TRB_CONTROL_TYPE_MASK  (0x3fU << XHCI_TRB_CONTROL_TYPE_SHIFT)

#define XHCI_TRB_CONTROL_TRT_SHIFT 16
#define XHCI_TRB_CONTROL_TRT_MASK  (0x3U << XHCI_TRB_CONTROL_TRT_SHIFT)
#define XHCI_TRB_CONTROL_DIR_IN    (1U << 16)

#define XHCI_TRB_CONTROL_TRT_NO_DATA 0U
#define XHCI_TRB_CONTROL_TRT_OUT     2U
#define XHCI_TRB_CONTROL_TRT_IN      3U

#define XHCI_TRB_CONTROL_TLBPC_SHIFT    16
#define XHCI_TRB_CONTROL_TLBPC_MASK     (0xfU << XHCI_TRB_CONTROL_TLBPC_SHIFT)
#define XHCI_TRB_CONTROL_FRAME_ID_SHIFT 20
#define XHCI_TRB_CONTROL_FRAME_ID_MASK  (0x7ffU << XHCI_TRB_CONTROL_FRAME_ID_SHIFT)
#define XHCI_TRB_CONTROL_SIA            (1U << 31)

/* command.parameter */
#define XHCI_TRB_COMMAND_PARAMETER_DCS               (1ULL << 0)
#define XHCI_TRB_COMMAND_PARAMETER_SCT_SHIFT         1
#define XHCI_TRB_COMMAND_PARAMETER_SCT_MASK          (0x7ULL << XHCI_TRB_COMMAND_PARAMETER_SCT_SHIFT)
#define XHCI_TRB_COMMAND_PARAMETER_PTR_MASK          0xfffffffffffffff0ULL
#define XHCI_TRB_COMMAND_PARAMETER_PACKET_TYPE_SHIFT 0
#define XHCI_TRB_COMMAND_PARAMETER_PACKET_TYPE_MASK  0x1fULL

/* command.status */

#define XHCI_TRB_COMMAND_STATUS_STREAM_ID_SHIFT 16
#define XHCI_TRB_COMMAND_STATUS_STREAM_ID_MASK  (0xffffU << XHCI_TRB_COMMAND_STATUS_STREAM_ID_SHIFT)

#define XHCI_TRB_COMMAND_STATUS_ECI_SHIFT       0
#define XHCI_TRB_COMMAND_STATUS_ECI_MASK        (0xffffU << XHCI_TRB_COMMAND_STATUS_ECI_SHIFT)
#define XHCI_TRB_COMMAND_STATUS_CAP_PARAM_SHIFT 16
#define XHCI_TRB_COMMAND_STATUS_CAP_PARAM_MASK  (0xffU << XHCI_TRB_COMMAND_STATUS_CAP_PARAM_SHIFT)

/* command.control */

#define XHCI_TRB_COMMAND_CONTROL_BSR (1U << 9)
#define XHCI_TRB_COMMAND_CONTROL_DC  (1U << 9)
#define XHCI_TRB_COMMAND_CONTROL_TSP (1U << 9)
#define XHCI_TRB_COMMAND_CONTROL_SP  (1U << 23)

#define XHCI_TRB_COMMAND_CONTROL_SLOT_TYPE_SHIFT 16
#define XHCI_TRB_COMMAND_CONTROL_SLOT_TYPE_MASK  (0x1fU << XHCI_TRB_COMMAND_CONTROL_SLOT_TYPE_SHIFT)

#define XHCI_TRB_COMMAND_CONTROL_EP_ID_SHIFT   16
#define XHCI_TRB_COMMAND_CONTROL_EP_ID_MASK    (0x1fU << XHCI_TRB_COMMAND_CONTROL_EP_ID_SHIFT)
#define XHCI_TRB_COMMAND_CONTROL_SLOT_ID_SHIFT 24
#define XHCI_TRB_COMMAND_CONTROL_SLOT_ID_MASK  (0xffU << XHCI_TRB_COMMAND_CONTROL_SLOT_ID_SHIFT)

#define XHCI_TRB_COMMAND_CONTROL_VF_ID_SHIFT 16
#define XHCI_TRB_COMMAND_CONTROL_VF_ID_MASK  (0xffU << XHCI_TRB_COMMAND_CONTROL_VF_ID_SHIFT)

#define XHCI_TRB_COMMAND_CONTROL_BELT_SHIFT 16
#define XHCI_TRB_COMMAND_CONTROL_BELT_MASK  (0xfffU << XHCI_TRB_COMMAND_CONTROL_BELT_SHIFT)

#define XHCI_TRB_COMMAND_CONTROL_DEV_SPEED_SHIFT 16
#define XHCI_TRB_COMMAND_CONTROL_DEV_SPEED_MASK  (0xfU << XHCI_TRB_COMMAND_CONTROL_DEV_SPEED_SHIFT)

#define XHCI_TRB_COMMAND_CONTROL_CMD_SUBTYPE_SHIFT    16
#define XHCI_TRB_COMMAND_CONTROL_CMD_SUBTYPE_MASK     (0x7U << XHCI_TRB_COMMAND_CONTROL_CMD_SUBTYPE_SHIFT)
#define XHCI_TRB_COMMAND_CONTROL_PROPERTY_EP_ID_SHIFT 19
#define XHCI_TRB_COMMAND_CONTROL_PROPERTY_EP_ID_MASK  (0x1fU << XHCI_TRB_COMMAND_CONTROL_PROPERTY_EP_ID_SHIFT)

/* trans_event.buffer is event data when flags.ED is set. */

#define XHCI_TRANS_EVENT_TRANSFER_LEN_RESIDUE_SHIFT 0
#define XHCI_TRANS_EVENT_TRANSFER_LEN_RESIDUE_MASK  (0xffffffU << XHCI_TRANS_EVENT_TRANSFER_LEN_RESIDUE_SHIFT)
#define XHCI_TRANS_EVENT_TRANSFER_LEN_CC_SHIFT      24
#define XHCI_TRANS_EVENT_TRANSFER_LEN_CC_MASK       (0xffU << XHCI_TRANS_EVENT_TRANSFER_LEN_CC_SHIFT)

#define XHCI_TRANS_EVENT_FLAGS_ED          (1U << 2)
#define XHCI_TRANS_EVENT_FLAGS_EP_ID_SHIFT 16
#define XHCI_TRANS_EVENT_FLAGS_EP_ID_MASK  (0x1fU << XHCI_TRANS_EVENT_FLAGS_EP_ID_SHIFT)

/* event_cmd.cmd_trb, event_cmd.status and event_cmd.flags */

#define XHCI_EVENT_CMD_TRB_MASK           0xfffffffffffffff0ULL
#define XHCI_EVENT_CMD_STATUS_PARAM_SHIFT 0
#define XHCI_EVENT_CMD_STATUS_PARAM_MASK  (0xffffffU << XHCI_EVENT_CMD_STATUS_PARAM_SHIFT)
#define XHCI_EVENT_CMD_STATUS_CC_SHIFT    24
#define XHCI_EVENT_CMD_STATUS_CC_MASK     (0xffU << XHCI_EVENT_CMD_STATUS_CC_SHIFT)

/* event.parameter and event.status */

#define XHCI_EVENT_PARAMETER_PORT_ID_SHIFT 24
#define XHCI_EVENT_PARAMETER_PORT_ID_MASK  (0xffULL << XHCI_EVENT_PARAMETER_PORT_ID_SHIFT)

#define XHCI_EVENT_PARAMETER_DB_REASON_SHIFT 0
#define XHCI_EVENT_PARAMETER_DB_REASON_MASK  (0x1fULL << XHCI_EVENT_PARAMETER_DB_REASON_SHIFT)

#define XHCI_EVENT_PARAMETER_NOTIFICATION_TYPE_SHIFT 4
#define XHCI_EVENT_PARAMETER_NOTIFICATION_TYPE_MASK  (0xfULL << XHCI_EVENT_PARAMETER_NOTIFICATION_TYPE_SHIFT)

#define XHCI_EVENT_PARAMETER_NOTIFICATION_DATA_MASK 0xffffffffffffff00ULL
#define XHCI_EVENT_STATUS_CC_SHIFT                  24
#define XHCI_EVENT_STATUS_CC_MASK                   (0xffU << XHCI_EVENT_STATUS_CC_SHIFT)

/* flags is DWORD 3 of every event TRB. VF ID is used by Command Completion and Doorbell Events. */

#define XHCI_EVENT_FLAGS_C             (1U << 0)
#define XHCI_EVENT_FLAGS_TYPE_SHIFT    10
#define XHCI_EVENT_FLAGS_TYPE_MASK     (0x3fU << XHCI_EVENT_FLAGS_TYPE_SHIFT)
#define XHCI_EVENT_FLAGS_VF_ID_SHIFT   16
#define XHCI_EVENT_FLAGS_VF_ID_MASK    (0xffU << XHCI_EVENT_FLAGS_VF_ID_SHIFT)
#define XHCI_EVENT_FLAGS_SLOT_ID_SHIFT 24
#define XHCI_EVENT_FLAGS_SLOT_ID_MASK  (0xffU << XHCI_EVENT_FLAGS_SLOT_ID_SHIFT)

/* Unshifted TRB type IDs (Table 6-91). */
#define XHCI_TRB_TYPE_RESERVED     0U
#define XHCI_TRB_TYPE_NORMAL       1U
#define XHCI_TRB_TYPE_SETUP_STAGE  2U
#define XHCI_TRB_TYPE_DATA_STAGE   3U
#define XHCI_TRB_TYPE_STATUS_STAGE 4U
#define XHCI_TRB_TYPE_ISOCH        5U
#define XHCI_TRB_TYPE_LINK         6U
#define XHCI_TRB_TYPE_EVENT_DATA   7U
#define XHCI_TRB_TYPE_NOOP         8U

#define XHCI_TRB_TYPE_ENABLE_SLOT           9U
#define XHCI_TRB_TYPE_DISABLE_SLOT          10U
#define XHCI_TRB_TYPE_ADDRESS_DEVICE        11U
#define XHCI_TRB_TYPE_CONFIGURE_ENDPOINT    12U
#define XHCI_TRB_TYPE_EVALUATE_CONTEXT      13U
#define XHCI_TRB_TYPE_RESET_ENDPOINT        14U
#define XHCI_TRB_TYPE_STOP_ENDPOINT         15U
#define XHCI_TRB_TYPE_SET_TR_DEQUEUE        16U
#define XHCI_TRB_TYPE_RESET_DEVICE          17U
#define XHCI_TRB_TYPE_FORCE_EVENT           18U
#define XHCI_TRB_TYPE_NEGOTIATE_BANDWIDTH   19U
#define XHCI_TRB_TYPE_SET_LATENCY_TOLERANCE 20U
#define XHCI_TRB_TYPE_GET_PORT_BANDWIDTH    21U
#define XHCI_TRB_TYPE_FORCE_HEADER          22U
#define XHCI_TRB_TYPE_NOOP_CMD              23U
#define XHCI_TRB_TYPE_GET_EXT_PROPERTY      24U
#define XHCI_TRB_TYPE_SET_EXT_PROPERTY      25U

#define XHCI_TRB_TYPE_TRANSFER_EVENT            32U
#define XHCI_TRB_TYPE_COMMAND_COMPLETION_EVENT  33U
#define XHCI_TRB_TYPE_PORT_STATUS_CHANGE_EVENT  34U
#define XHCI_TRB_TYPE_BANDWIDTH_REQUEST_EVENT   35U
#define XHCI_TRB_TYPE_DOORBELL_EVENT            36U
#define XHCI_TRB_TYPE_HOST_CONTROLLER_EVENT     37U
#define XHCI_TRB_TYPE_DEVICE_NOTIFICATION_EVENT 38U
#define XHCI_TRB_TYPE_MFINDEX_WRAP_EVENT        39U

/* Unshifted completion codes (Table 6-90). Code 30 is reserved. */
#define XHCI_CC_INVALID                    0U
#define XHCI_CC_SUCCESS                    1U
#define XHCI_CC_DATA_BUFFER_ERROR          2U
#define XHCI_CC_BABBLE_DETECTED            3U
#define XHCI_CC_USB_TRANSACTION_ERROR      4U
#define XHCI_CC_TRB_ERROR                  5U
#define XHCI_CC_STALL_ERROR                6U
#define XHCI_CC_RESOURCE_ERROR             7U
#define XHCI_CC_BANDWIDTH_ERROR            8U
#define XHCI_CC_NO_SLOTS_AVAILABLE         9U
#define XHCI_CC_INVALID_STREAM_TYPE        10U
#define XHCI_CC_SLOT_NOT_ENABLED           11U
#define XHCI_CC_ENDPOINT_NOT_ENABLED       12U
#define XHCI_CC_SHORT_PACKET               13U
#define XHCI_CC_RING_UNDERRUN              14U
#define XHCI_CC_RING_OVERRUN               15U
#define XHCI_CC_VF_EVENT_RING_FULL         16U
#define XHCI_CC_PARAMETER_ERROR            17U
#define XHCI_CC_BANDWIDTH_OVERRUN          18U
#define XHCI_CC_CONTEXT_STATE_ERROR        19U
#define XHCI_CC_NO_PING_RESPONSE           20U
#define XHCI_CC_EVENT_RING_FULL            21U
#define XHCI_CC_INCOMPATIBLE_DEVICE        22U
#define XHCI_CC_MISSED_SERVICE             23U
#define XHCI_CC_COMMAND_RING_STOPPED       24U
#define XHCI_CC_COMMAND_ABORTED            25U
#define XHCI_CC_STOPPED                    26U
#define XHCI_CC_STOPPED_LENGTH_INVALID     27U
#define XHCI_CC_STOPPED_SHORT_PACKET       28U
#define XHCI_CC_MAX_EXIT_LATENCY_TOO_LARGE 29U
#define XHCI_CC_ISOCH_BUFFER_OVERRUN       31U
#define XHCI_CC_EVENT_LOST                 32U
#define XHCI_CC_UNDEFINED_ERROR            33U
#define XHCI_CC_INVALID_STREAM_ID          34U
#define XHCI_CC_SECONDARY_BANDWIDTH_ERROR  35U
#define XHCI_CC_SPLIT_TRANSACTION_ERROR    36U

#define XHCI_CC_VENDOR_ERROR_MIN 192U
#define XHCI_CC_VENDOR_INFO_MIN  224U

#endif /* __USB_XHCI_REG_H__ */
