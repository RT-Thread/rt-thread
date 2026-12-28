/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.canfd"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

/* Helper macro to declare a Nuvoton CANFD peripheral instance descriptor */
#define DEFINE_NU_CANFD(_idx, _rstidx, _irqn0, _irqn1) \
    {                                                  \
        .m_module = {                                  \
            .name = "canfd" #_idx,                     \
            .base = CANFD##_idx,                       \
            .RstId = _rstidx,                          \
            .ModId = CANFD##_idx##_MODULE,             \
            .eIRQn = _irqn0,                           \
            .eIRQn1 = _irqn1,                          \
        },                                             \
    }

/* Helper macro to generate CANFD interrupt line handlers */
#define DEFINE_CANFD_IRQ_HANDLER(_irq, _idx)            \
    void CANFD##_irq##_IRQHandler(void)                 \
    {                                                   \
        rt_interrupt_enter();                           \
        nu_canfd_isr(&nu_canfd_arr[CANFD##_idx##_IDX]); \
        rt_interrupt_leave();                           \
    }

/* Message RAM allocation limits per CANFD controller instance */
#define NU_CANFD_SID_FILTER_NUM (8U)
#define NU_CANFD_XID_FILTER_NUM (8U)
#define NU_CANFD_MAX_HDR_NUM    (NU_CANFD_SID_FILTER_NUM + NU_CANFD_XID_FILTER_NUM)
#define NU_CANFD_RX_FIFO0_NUM   ((CANFD_SRAM_SIZE <= 1024U) ? 4U : 8U)
#define NU_CANFD_MIN_TX_BUF_NUM (4U)

/* Default config for can_configure structure */
#define NU_CANFD_CONFIG_DEFAULT                        \
    {                                                  \
        CAN1MBaud,          /* 1M bits/s       */      \
        RT_CANMSG_BOX_SZ,   /* message box max size */ \
        RT_CANSND_BOX_NUM,  /* message box number   */ \
        RT_CAN_MODE_NORMAL, /* Normal mode     */      \
        0,                  /* privmode        */      \
        0,                  /* reserved        */      \
        100,                /* Timeout Tick    */      \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    CANFD_START = -1,
#if defined(BSP_USING_CANFD0)
    CANFD0_IDX,
#endif
#if defined(BSP_USING_CANFD1)
    CANFD1_IDX,
#endif
#if defined(BSP_USING_CANFD2)
    CANFD2_IDX,
#endif
#if defined(BSP_USING_CANFD3)
    CANFD3_IDX,
#endif
    CANFD_CNT
};

/**
 * @brief Per-instance Nuvoton CANFD device context.
 */
struct nu_canfd
{
    struct rt_can_device dev;        /* RT-Thread CAN device base object */
    const struct nu_module m_module; /* Hardware base address, clock, reset, and IRQ lines */
    rt_uint32_t int_flag;            /* Active RT_DEVICE_FLAG_INT_* / RT_DEVICE_CAN_INT_ERR mask */
    rt_uint32_t tx_pending_mask;     /* Bitmask of dedicated TX buffers awaiting completion */
#if defined(RT_CAN_USING_HDR)
    rt_int8_t sid_hdr_map[NU_CANFD_SID_FILTER_NUM]; /* Maps SID filter index -> RT-Thread hdr_bank */
    rt_int8_t xid_hdr_map[NU_CANFD_XID_FILTER_NUM]; /* Maps XID filter index -> RT-Thread hdr_bank */
    rt_uint32_t sid_data_mask;                      /* Bitmask of SID filter slots accepting data frames */
    rt_uint32_t sid_rmt_mask;                       /* Bitmask of SID filter slots accepting remote frames */
    rt_uint32_t xid_data_mask;                      /* Bitmask of XID filter slots accepting data frames */
    rt_uint32_t xid_rmt_mask;                       /* Bitmask of XID filter slots accepting remote frames */
#endif
    CANFD_FD_T sCANFD_Config; /* Nuvoton StdDriver CANFD configuration & RAM layout */
};
typedef struct nu_canfd *nu_canfd_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_canfd_configure(struct rt_can_device *can, struct can_configure *cfg);
static rt_err_t nu_canfd_control(struct rt_can_device *can, int cmd, void *arg);
static rt_ssize_t nu_canfd_sendmsg(struct rt_can_device *can, const void *buf, rt_uint32_t boxno);
static rt_ssize_t nu_canfd_sendmsg_nonblocking(struct rt_can_device *can, const void *buf);
static rt_ssize_t nu_canfd_recvmsg(struct rt_can_device *can, void *buf, rt_uint32_t boxno);
static void nu_canfd_isr(nu_canfd_t psNuCANFD);
static void nu_canfd_kick_nb_tx(nu_canfd_t psNuCANFD);

/* Static Variables ----------------------------------------------------------*/
static struct nu_canfd nu_canfd_arr[] = {
#if defined(BSP_USING_CANFD0)
    DEFINE_NU_CANFD(0, CANFD0_RST, CANFD00_IRQn, CANFD01_IRQn),
#endif
#if defined(BSP_USING_CANFD1)
    DEFINE_NU_CANFD(1, CANFD1_RST, CANFD10_IRQn, CANFD11_IRQn),
#endif
#if defined(BSP_USING_CANFD2)
    DEFINE_NU_CANFD(2, CANFD2_RST, CANFD20_IRQn, CANFD21_IRQn),
#endif
#if defined(BSP_USING_CANFD3)
    DEFINE_NU_CANFD(3, CANFD3_RST, CANFD30_IRQn, CANFD31_IRQn),
#endif
};

static const struct rt_can_ops nu_canfd_ops = {
    .configure = nu_canfd_configure,
    .control = nu_canfd_control,
    .sendmsg = nu_canfd_sendmsg,
    .recvmsg = nu_canfd_recvmsg,
    .sendmsg_nonblocking = nu_canfd_sendmsg_nonblocking,
};

static const struct can_configure nu_canfd_default_config = NU_CANFD_CONFIG_DEFAULT;

/* Functions Implementation --------------------------------------------------*/
#if defined(BSP_USING_CANFD0)
DEFINE_CANFD_IRQ_HANDLER(00, 0)
DEFINE_CANFD_IRQ_HANDLER(01, 0)
#endif

#if defined(BSP_USING_CANFD1)
DEFINE_CANFD_IRQ_HANDLER(10, 1)
DEFINE_CANFD_IRQ_HANDLER(11, 1)
#endif

#if defined(BSP_USING_CANFD2)
DEFINE_CANFD_IRQ_HANDLER(20, 2)
DEFINE_CANFD_IRQ_HANDLER(21, 2)
#endif

#if defined(BSP_USING_CANFD3)
DEFINE_CANFD_IRQ_HANDLER(30, 3)
DEFINE_CANFD_IRQ_HANDLER(31, 3)
#endif

/**
 * @brief Update RT-Thread CAN protocol error counters from M_CAN Last Error Code (LEC/DLEC).
 */
static void nu_canfd_update_lec_stats(struct rt_can_device *can, rt_uint32_t lec)
{
    switch (lec)
    {
    case RT_CAN_BUS_BIT_PAD_ERR:
        can->status.bitpaderrcnt++;
        break;
    case RT_CAN_BUS_FORMAT_ERR:
        can->status.formaterrcnt++;
        break;
    case RT_CAN_BUS_ACK_ERR:
        can->status.ackerrcnt++;
        break;
    case RT_CAN_BUS_IMPLICIT_BIT_ERR:
    case RT_CAN_BUS_EXPLICIT_BIT_ERR:
        can->status.biterrcnt++;
        break;
    case RT_CAN_BUS_CRC_ERR:
        can->status.crcerrcnt++;
        break;
    default:
        break;
    }

    if (lec <= RT_CAN_BUS_CRC_ERR)
    {
        can->status.lasterrtype = lec;
    }
}

/**
 * @brief Notify RT-Thread CAN framework for each set TX mailbox bit in mask using CTZ scan.
 */
static void nu_canfd_notify_tx_mask(nu_canfd_t psNuCANFD, rt_uint32_t mask, rt_uint32_t event_type)
{
    while (mask != 0U)
    {
        rt_uint32_t boxno = (rt_uint32_t)nu_ctz(mask);
        mask &= (mask - 1U);
        rt_hw_can_isr(&psNuCANFD->dev, (int)(event_type | (boxno << 8)));
    }
}

/**
 * @brief Shared M_CAN interrupt service routine handling TX, RX FIFO0, and bus error events.
 */
static void nu_canfd_isr(nu_canfd_t psNuCANFD)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_uint32_t u32Status = base->IR;

    if (u32Status == 0U)
    {
        return;
    }

    /* Acknowledge captured interrupt flags immediately */
    CANFD_ClearStatusFlag(base, u32Status);

    /* Transmission completed: notify every pending dedicated TX buffer that finished */
    if ((u32Status & CANFD_IR_TC_Msk) != 0U)
    {
        rt_uint32_t tx_done = psNuCANFD->tx_pending_mask & base->TXBTO;
        psNuCANFD->tx_pending_mask &= ~tx_done;
        if ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) != 0U)
        {
            nu_canfd_notify_tx_mask(psNuCANFD, tx_done, RT_CAN_EVENT_TX_DONE);
        }
    }

    /* RX FIFO0 new message or message lost: drain all queued frames into software FIFO */
    if (((u32Status & (CANFD_IR_RF0N_Msk | CANFD_IR_RF0L_Msk)) != 0U) &&
        ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_RX) != 0U))
    {
        rt_bool_t rx_overflow = ((u32Status & CANFD_IR_RF0L_Msk) != 0U) ? RT_TRUE : RT_FALSE;
        rt_uint32_t rx_fill = (base->RXF0S & CANFD_RXF0S_F0FL_Msk) >> CANFD_RXF0S_F0FL_Pos;

        if (rx_fill > psNuCANFD->sCANFD_Config.sElemSize.u32RxFifo0)
        {
            rx_fill = psNuCANFD->sCANFD_Config.sElemSize.u32RxFifo0;
        }

        /* RT_CAN_EVENT_RXOF_IND increments drop count and also reads one frame in rt_hw_can_isr */
        if (rx_overflow)
        {
            rt_hw_can_isr(&psNuCANFD->dev, RT_CAN_EVENT_RXOF_IND | (CAN_RX_FIFO0 << 8));
            if (rx_fill > 0U)
            {
                rx_fill--;
            }
        }

        while (rx_fill > 0U)
        {
            rt_hw_can_isr(&psNuCANFD->dev, RT_CAN_EVENT_RX_IND | (CAN_RX_FIFO0 << 8));
            rx_fill--;
        }
    }

    /* Transmission cancellation finished: report failed TX mailboxes */
    if ((u32Status & CANFD_IR_TCF_Msk) != 0U)
    {
        rt_uint32_t tx_fail = psNuCANFD->tx_pending_mask & base->TXBCF;
        psNuCANFD->tx_pending_mask &= ~tx_fail;
        if ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) != 0U)
        {
            nu_canfd_notify_tx_mask(psNuCANFD, tx_fail, RT_CAN_EVENT_TX_FAIL);
        }
    }

    /* Protocol error (arbitration / data phase) and Bus-Off handling */
    if ((u32Status & (CANFD_IR_PEA_Msk | CANFD_IR_PED_Msk | CANFD_IR_BO_Msk)) != 0U)
    {
        rt_uint32_t u32Psr = base->PSR;

        if ((u32Status & CANFD_IR_PEA_Msk) != 0U)
        {
            nu_canfd_update_lec_stats(&psNuCANFD->dev, (u32Psr & CANFD_PSR_LEC_Msk) >> CANFD_PSR_LEC_Pos);
        }
        if ((u32Status & CANFD_IR_PED_Msk) != 0U)
        {
            nu_canfd_update_lec_stats(&psNuCANFD->dev, (u32Psr & CANFD_PSR_DLEC_Msk) >> CANFD_PSR_DLEC_Pos);
        }

        /* Non-blocking Bus-Off recovery: clear INIT/CCE so M_CAN waits 129x11 recessive bits */
        if (((u32Status & CANFD_IR_BO_Msk) != 0U) && ((u32Psr & CANFD_PSR_BO_Msk) != 0U))
        {
            rt_uint32_t tx_aborted = psNuCANFD->tx_pending_mask & (~base->TXBRP);
            psNuCANFD->tx_pending_mask &= ~tx_aborted;
            if ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) != 0U)
            {
                nu_canfd_notify_tx_mask(psNuCANFD, tx_aborted, RT_CAN_EVENT_TX_FAIL);
            }
            base->CCCR &= ~(CANFD_CCCR_CCE_Msk | CANFD_CCCR_INIT_Msk);
        }
    }
}

/**
 * @brief Program M_CAN interrupt enable registers and NVIC lines according to psNuCANFD->int_flag.
 */
static void nu_canfd_ie(nu_canfd_t psNuCANFD)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_uint32_t u32CanFDIE = 0;

    if ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_RX) != 0U)
    {
        /* RX FIFO0 new message and message lost interrupts */
        u32CanFDIE |= (CANFD_IE_RF0NE_Msk | CANFD_IE_RF0LE_Msk);
    }

    if ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) != 0U)
    {
        /* Dedicated TX buffer completion and cancellation finished interrupts */
        u32CanFDIE |= (CANFD_IE_TCE_Msk | CANFD_IE_TCFE_Msk);
    }

    if ((psNuCANFD->int_flag & RT_DEVICE_CAN_INT_ERR) != 0U)
    {
        /* Bus-Off, Warning, Error Passive, Logging Overflow, and Protocol Error interrupts */
        u32CanFDIE |= (CANFD_IE_BOE_Msk | CANFD_IE_EPE_Msk | CANFD_IE_EWE_Msk |
                       CANFD_IE_ELOE_Msk | CANFD_IE_PEAE_Msk | CANFD_IE_PEDE_Msk);
    }

    CANFD_DisableInt(base, 0xFFFFFFFFUL, 0, CANFD_TXBTIE_TIEn_Msk, CANFD_TXBCIE_CFIEn_Msk);
    if (u32CanFDIE != 0U)
    {
        rt_uint32_t tx_ie = ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) != 0U) ? CANFD_TXBTIE_TIEn_Msk : 0U;
        rt_uint32_t txc_ie = ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) != 0U) ? CANFD_TXBCIE_CFIEn_Msk : 0U;
        CANFD_EnableInt(base, u32CanFDIE, 0, tx_ie, txc_ie);
        NVIC_EnableIRQ(psNuCANFD->m_module.eIRQn);
        NVIC_EnableIRQ(psNuCANFD->m_module.eIRQn1);
    }
    else
    {
        NVIC_DisableIRQ(psNuCANFD->m_module.eIRQn);
        NVIC_DisableIRQ(psNuCANFD->m_module.eIRQn1);
    }
}

#if defined(RT_CAN_USING_HDR)
/**
 * @brief Detach any unread RX FIFO messages linked to @p hdr_slot before resetting or disabling it.
 * @note  Caller must hold interrupt disable lock while mutating hdrlist and owner links.
 */
static void nu_canfd_detach_hdr_slot(struct rt_can_hdr *hdr_slot, rt_bool_t clear_connected)
{
    while (!rt_list_isempty(&hdr_slot->list))
    {
        struct rt_can_msg_list *listmsg = rt_list_entry(hdr_slot->list.next, struct rt_can_msg_list, hdrlist);
        rt_list_remove(&listmsg->hdrlist);
        listmsg->owner = RT_NULL;
    }
    hdr_slot->msgs = 0U;
    if (clear_connected)
    {
        hdr_slot->connected = 0U;
    }
}

/**
 * @brief Clear all SID/XID filter elements in Message RAM and reset hdr_bank mappings.
 */
static void nu_canfd_clear_hw_filters(nu_canfd_t psNuCANFD)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    CANFD_SID_FILTER_T sStdDis = { 0 };
    CANFD_XID_FILTER_T sXidDis = { 0 };
    rt_uint32_t idx;

    sStdDis.SFEC = eCANFD_FLTR_ELEM_DIS;
    sXidDis.EFEC = eCANFD_FLTR_ELEM_DIS;
    psNuCANFD->sid_data_mask = 0U;
    psNuCANFD->sid_rmt_mask = 0U;
    psNuCANFD->xid_data_mask = 0U;
    psNuCANFD->xid_rmt_mask = 0U;

    for (idx = 0U; idx < NU_CANFD_SID_FILTER_NUM; idx++)
    {
        psNuCANFD->sid_hdr_map[idx] = -1;
        CANFD_Transfer(base, eCANFD_MSG_SID, &sStdDis, idx);
    }

    for (idx = 0U; idx < NU_CANFD_XID_FILTER_NUM; idx++)
    {
        psNuCANFD->xid_hdr_map[idx] = -1;
        CANFD_Transfer(base, eCANFD_MSG_XID, &sXidDis, idx);
    }
}

/**
 * @brief Program one RT-Thread filter item into the next SID or XID slot in Message RAM.
 */
static void nu_canfd_write_filter_item(nu_canfd_t psNuCANFD,
                                       const struct rt_can_filter_item *item,
                                       rt_uint32_t *sid_idx,
                                       rt_uint32_t *xid_idx)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_bool_t accepts_data = ((item->mode != RT_CAN_MODE_MASK) || (item->rtr == RT_CAN_DTR)) ? RT_TRUE : RT_FALSE;
    rt_bool_t accepts_rmt = ((item->mode != RT_CAN_MODE_MASK) || (item->rtr == RT_CAN_RTR)) ? RT_TRUE : RT_FALSE;

    if (item->ide == RT_CAN_STDID)
    {
        CANFD_SID_FILTER_T sStdFilter = { 0 };
        rt_uint32_t idx = (*sid_idx)++;

        sStdFilter.SFID1 = item->id & RT_CAN_STD_ID_MASK;
        sStdFilter.SFID2 = (item->mode == RT_CAN_MODE_LIST)
                               ? RT_CAN_STD_ID_MASK
                               : (item->mask & RT_CAN_STD_ID_MASK);
        sStdFilter.SFEC = eCANFD_FLTR_ELEM_STO_FIFO0;
        sStdFilter.SFT = eCANFD_SID_FLTR_TYPE_CLASSIC;
        psNuCANFD->sid_hdr_map[idx] = (rt_int8_t)item->hdr_bank;
        if (accepts_data)
        {
            psNuCANFD->sid_data_mask |= (1UL << idx);
        }
        else
        {
            psNuCANFD->sid_data_mask &= ~(1UL << idx);
        }
        if (accepts_rmt)
        {
            psNuCANFD->sid_rmt_mask |= (1UL << idx);
        }
        else
        {
            psNuCANFD->sid_rmt_mask &= ~(1UL << idx);
        }
        CANFD_Transfer(base, eCANFD_MSG_SID, &sStdFilter, idx);
    }
    else
    {
        CANFD_XID_FILTER_T sXidFilter = { 0 };
        rt_uint32_t idx = (*xid_idx)++;

        sXidFilter.EFID1 = item->id & RT_CAN_EXT_ID_MASK;
        sXidFilter.EFID2 = (item->mode == RT_CAN_MODE_LIST)
                               ? RT_CAN_EXT_ID_MASK
                               : (item->mask & RT_CAN_EXT_ID_MASK);
        sXidFilter.EFEC = eCANFD_FLTR_ELEM_STO_FIFO0;
        sXidFilter.EFT = eCANFD_XID_FLTR_TYPE_CLASSIC;
        psNuCANFD->xid_hdr_map[idx] = (rt_int8_t)item->hdr_bank;
        if (accepts_data)
        {
            psNuCANFD->xid_data_mask |= (1UL << idx);
        }
        else
        {
            psNuCANFD->xid_data_mask &= ~(1UL << idx);
        }
        if (accepts_rmt)
        {
            psNuCANFD->xid_rmt_mask |= (1UL << idx);
        }
        else
        {
            psNuCANFD->xid_rmt_mask &= ~(1UL << idx);
        }
        CANFD_Transfer(base, eCANFD_MSG_XID, &sXidFilter, idx);
    }
}

/**
 * @brief Validate received frame type (data vs remote) against SID/XID filter slots and resolve hdr_bank.
 * @return Matched hdr_bank index (>= 0), or -1 if the frame must be dropped.
 */
static rt_int32_t nu_canfd_match_rx_hdr(nu_canfd_t psNuCANFD, const CANFD_RX_BUF_T *psRxMsg)
{
    struct rt_can_device *can = &psNuCANFD->dev;
    const rt_int8_t *hdr_map;
    rt_uint32_t accept_mask;
    rt_uint32_t filter_num;
    rt_uint32_t id_mask;
    rt_uint32_t rx_id;
    rt_uint32_t idx;

    /* Non-matching pass-all frames (ANMF == 1) default to bank 0 (unconnected) */
    if (psRxMsg->ANMF != 0U)
    {
        return 0;
    }

    if (psRxMsg->XTD == 0U)
    {
        hdr_map = psNuCANFD->sid_hdr_map;
        accept_mask = (psRxMsg->RTR != 0U) ? psNuCANFD->sid_rmt_mask : psNuCANFD->sid_data_mask;
        filter_num = NU_CANFD_SID_FILTER_NUM;
        id_mask = RT_CAN_STD_ID_MASK;
        rx_id = CANFD_GET_SID(psRxMsg->ID);
    }
    else
    {
        hdr_map = psNuCANFD->xid_hdr_map;
        accept_mask = (psRxMsg->RTR != 0U) ? psNuCANFD->xid_rmt_mask : psNuCANFD->xid_data_mask;
        filter_num = NU_CANFD_XID_FILTER_NUM;
        id_mask = RT_CAN_EXT_ID_MASK;
        rx_id = psRxMsg->ID;
    }

    if (psRxMsg->FIDX >= filter_num)
    {
        return -1;
    }

    /* Fast path: hardware-matched slot FIDX accepts this frame type */
    if ((accept_mask & (1UL << psRxMsg->FIDX)) != 0U)
    {
        rt_int32_t hdr_idx = hdr_map[psRxMsg->FIDX];
        if ((hdr_idx >= 0) && (hdr_idx < (rt_int32_t)can->config.maxhdr))
        {
            return hdr_idx;
        }
        return -1;
    }

    /* Fallback scan: handle same-ID data & remote filters installed in separate slots */
    if (can->hdr != RT_NULL)
    {
        for (idx = psRxMsg->FIDX + 1U; idx < filter_num; idx++)
        {
            rt_int32_t hdr_idx = hdr_map[idx];
            if ((hdr_idx >= 0) && (hdr_idx < (rt_int32_t)can->config.maxhdr) &&
                (can->hdr[hdr_idx].connected != 0U) &&
                ((accept_mask & (1UL << idx)) != 0U))
            {
                const struct rt_can_filter_item *item = &can->hdr[hdr_idx].filter;
                rt_uint32_t eff_mask = (item->mode == RT_CAN_MODE_LIST) ? id_mask : (item->mask & id_mask);
                if ((rx_id & eff_mask) == (item->id & eff_mask))
                {
                    return hdr_idx;
                }
            }
        }
    }

    return -1;
}

/**
 * @brief Program Global Filter Configuration (GFC) according to active SID/XID filter items.
 * @note  Caller must ensure M_CAN is in INIT + CCE state before invoking CANFD_SetGFC.
 */
static void nu_canfd_apply_gfc(nu_canfd_t psNuCANFD,
                               rt_bool_t has_std,
                               rt_bool_t has_ext,
                               rt_bool_t allow_rmt_std,
                               rt_bool_t allow_rmt_ext)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;

    if (has_std || has_ext)
    {
        /* Whitelist mode: reject non-matching IDs and reject unwanted remote frames */
        CANFD_SetGFC(base,
                     eCANFD_REJ_NON_MATCH_FRM,
                     eCANFD_REJ_NON_MATCH_FRM,
                     (!has_std || !allow_rmt_std) ? 1U : 0U,
                     (!has_ext || !allow_rmt_ext) ? 1U : 0U);
    }
    else
    {
        /* Default pass-all mode when no hardware filter is active */
        CANFD_SetGFC(base, eCANFD_ACC_NON_MATCH_FRM_RX_FIFO0, eCANFD_ACC_NON_MATCH_FRM_RX_FIFO0, 0, 0);
    }
}

/**
 * @brief Restore active hardware filters from RT-Thread's can->hdr table during (re)configuration.
 */
static void nu_canfd_restore_hdr_filters(nu_canfd_t psNuCANFD)
{
    struct rt_can_device *can = &psNuCANFD->dev;
    rt_uint32_t sid_idx = 0;
    rt_uint32_t xid_idx = 0;

    nu_canfd_clear_hw_filters(psNuCANFD);

    if (can->hdr != RT_NULL)
    {
        rt_uint32_t bank;
        for (bank = 0U; bank < can->config.maxhdr; bank++)
        {
            if (can->hdr[bank].connected != 0U)
            {
                const struct rt_can_filter_item *item = &can->hdr[bank].filter;

                if ((item->ide == RT_CAN_STDID) && (sid_idx < psNuCANFD->sCANFD_Config.sElemSize.u32SIDFC))
                {
                    nu_canfd_write_filter_item(psNuCANFD, item, &sid_idx, &xid_idx);
                }
                else if ((item->ide != RT_CAN_STDID) && (xid_idx < psNuCANFD->sCANFD_Config.sElemSize.u32XIDFC))
                {
                    nu_canfd_write_filter_item(psNuCANFD, item, &sid_idx, &xid_idx);
                }
            }
        }
    }

    nu_canfd_apply_gfc(psNuCANFD,
                       (sid_idx > 0U) ? RT_TRUE : RT_FALSE,
                       (xid_idx > 0U) ? RT_TRUE : RT_FALSE,
                       (psNuCANFD->sid_rmt_mask != 0U) ? RT_TRUE : RT_FALSE,
                       (psNuCANFD->xid_rmt_mask != 0U) ? RT_TRUE : RT_FALSE);
}
#endif

#if defined(RT_CAN_USING_CANFD)
/**
 * @brief Validate custom nominal (NBTP) and optional data-phase (DBTP/TDCR) bit-timing ranges.
 */
static rt_err_t nu_canfd_validate_bit_timing(const struct rt_can_bit_timing *nt,
                                             const struct rt_can_bit_timing *dt,
                                             rt_bool_t check_data)
{
    if ((nt->prescaler < 1U) || (nt->prescaler > 512U) ||
        (nt->num_seg1 < 1U) || (nt->num_seg1 > 256U) ||
        (nt->num_seg2 < 1U) || (nt->num_seg2 > 128U) ||
        (nt->num_sjw < 1U) || (nt->num_sjw > 128U))
    {
        return -RT_EINVAL;
    }

    if (check_data && (dt != RT_NULL) && (dt->prescaler != 0U))
    {
        if ((dt->prescaler > 32U) ||
            (dt->num_seg1 < 1U) || (dt->num_seg1 > 32U) ||
            (dt->num_seg2 < 1U) || (dt->num_seg2 > 16U) ||
            (dt->num_sjw < 1U) || (dt->num_sjw > 16U) ||
            (dt->num_sspoff > 127U))
        {
            return -RT_EINVAL;
        }
    }

    return RT_EOK;
}

/**
 * @brief Apply user-specified NBTP, DBTP, and Transceiver Delay Compensation (TDCR) registers.
 * @note  Sets module pre-divider to 1 so prescaler directly divides the selected CANFD clock source.
 */
static void nu_canfd_apply_custom_bit_timing(nu_canfd_t psNuCANFD, const struct can_configure *cfg)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    const struct rt_can_bit_timing *nt = &cfg->can_timing;
    rt_uint64_t mod_id = psNuCANFD->m_module.ModId;
    rt_uint32_t clk_src = CLK_GetModuleClockSource(mod_id) << (rt_uint32_t)MODULE_CLKSEL_Pos(mod_id);

    CLK_SetModuleClock(mod_id, clk_src, 0U);

    base->NBTP = (((rt_uint32_t)nt->num_sjw - 1U) << CANFD_NBTP_NSJW_Pos) |
                 (((rt_uint32_t)nt->prescaler - 1U) << CANFD_NBTP_NBRP_Pos) |
                 (((rt_uint32_t)nt->num_seg1 - 1U) << CANFD_NBTP_NTSEG1_Pos) |
                 (((rt_uint32_t)nt->num_seg2 - 1U) << CANFD_NBTP_NTSEG2_Pos);

    if ((cfg->enable_canfd != 0U) && (cfg->canfd_timing.prescaler != 0U))
    {
        const struct rt_can_bit_timing *dt = &cfg->canfd_timing;
        rt_uint32_t dbtp = (((rt_uint32_t)dt->prescaler - 1U) << CANFD_DBTP_DBRP_Pos) |
                           (((rt_uint32_t)dt->num_seg1 - 1U) << CANFD_DBTP_DTSEG1_Pos) |
                           (((rt_uint32_t)dt->num_seg2 - 1U) << CANFD_DBTP_DTSEG2_Pos) |
                           (((rt_uint32_t)dt->num_sjw - 1U) << CANFD_DBTP_DSJW_Pos);

        /* Enable Transceiver Delay Compensation when a non-zero SSP offset is requested */
        if (dt->num_sspoff > 0U)
        {
            dbtp |= CANFD_DBTP_TDC_Msk;
            base->TDCR = (base->TDCR & ~CANFD_TDCR_TDCO_Msk) |
                         (((rt_uint32_t)dt->num_sspoff << CANFD_TDCR_TDCO_Pos) & CANFD_TDCR_TDCO_Msk);
        }
        base->DBTP = dbtp;
    }
}
#endif

/**
 * @brief Initialize M_CAN Message RAM layout, bit timing, test mode, filters, and interrupts.
 */
static rt_err_t nu_canfd_configure(struct rt_can_device *can, struct can_configure *cfg)
{
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;
    CANFD_FD_T *psCANFDConf = &psNuCANFD->sCANFD_Config;
    CANFD_ELEM_SIZE_T *psCANFDElemSize = &psCANFDConf->sElemSize;
    rt_uint32_t u32UsedRamSize;
    rt_uint32_t tx_buf_cnt;

    RT_ASSERT(can);
    RT_ASSERT(cfg);

    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;

#if defined(RT_CAN_USING_CANFD)
    if (cfg->use_bit_timing != 0U)
    {
        rt_err_t bt_ret = nu_canfd_validate_bit_timing(&cfg->can_timing,
                                                       &cfg->canfd_timing,
                                                       (cfg->enable_canfd != 0U) ? RT_TRUE : RT_FALSE);
        if (bt_ret != RT_EOK)
        {
            return bt_ret;
        }
    }
#endif

    rt_memset(psCANFDConf, 0, sizeof(CANFD_FD_T));

    /* Partition TX buffers: [0 .. sndboxnumber-1] for blocking TX, remaining for non-blocking TX */
    tx_buf_cnt = cfg->sndboxnumber + 1U;
    if (tx_buf_cnt < NU_CANFD_MIN_TX_BUF_NUM)
    {
        tx_buf_cnt = NU_CANFD_MIN_TX_BUF_NUM;
    }
    if (tx_buf_cnt > CANFD_MAX_TX_BUF_ELEMS)
    {
        tx_buf_cnt = CANFD_MAX_TX_BUF_ELEMS;
    }

    psCANFDElemSize->u32SIDFC = NU_CANFD_SID_FILTER_NUM;
    psCANFDElemSize->u32XIDFC = NU_CANFD_XID_FILTER_NUM;
    psCANFDElemSize->u32TxBuf = tx_buf_cnt;
    psCANFDElemSize->u32RxFifo0 = NU_CANFD_RX_FIFO0_NUM;
    psCANFDElemSize->u32UserDef = 1;

    /* Calculate Message RAM layout and enable FDOE/BRSE when CAN-FD mode is selected */
#if defined(RT_CAN_USING_CANFD)
    u32UsedRamSize = CANFD_GetDefaultConfig(psCANFDConf,
                                            (cfg->enable_canfd != 0U) ? CANFD_OP_CAN_FD_MODE : CANFD_OP_CAN_MODE);
#else
    u32UsedRamSize = CANFD_GetDefaultConfig(psCANFDConf, CANFD_OP_CAN_MODE);
#endif

    LOG_D("Message RAM: %u @%08x, Used: %u B (SID:%u XID:%u RF0:%u TXB:%u)",
          psCANFDConf->u32MRamSize,
          CANFD_SRAM_BASE_ADDR(base),
          u32UsedRamSize,
          psCANFDElemSize->u32SIDFC,
          psCANFDElemSize->u32XIDFC,
          psCANFDElemSize->u32RxFifo0,
          psCANFDElemSize->u32TxBuf);

    if (u32UsedRamSize > psCANFDConf->u32MRamSize)
    {
        LOG_E("Message RAM overflow: used %u > %u", u32UsedRamSize, psCANFDConf->u32MRamSize);
        return -RT_ENOMEM;
    }

    /* Configure nominal and data-phase baud rates (guard against zero nominal baud) */
    psCANFDConf->sBtConfig.sNormBitRate.u32BitRate = (cfg->baud_rate > 0U) ? cfg->baud_rate : CAN1MBaud;
#if defined(RT_CAN_USING_CANFD)
    if (cfg->enable_canfd != 0U)
    {
        psCANFDConf->sBtConfig.sDataBitRate.u32BitRate = (cfg->baud_rate_fd > 0U)
                                                             ? cfg->baud_rate_fd
                                                             : psCANFDConf->sBtConfig.sNormBitRate.u32BitRate;
    }
    else
    {
        psCANFDConf->sBtConfig.sDataBitRate.u32BitRate = 0;
    }
#else
    psCANFDConf->sBtConfig.sDataBitRate.u32BitRate = 0;
#endif

    switch (cfg->mode)
    {
    case RT_CAN_MODE_NORMAL:
        psCANFDConf->sBtConfig.evTestMode = eCANFD_NORMAL;
        break;

    case RT_CAN_MODE_LISTEN:
        psCANFDConf->sBtConfig.evTestMode = eCANFD_BUS_MONITOR;
        break;

    case RT_CAN_MODE_LOOPBACK:
    case RT_CAN_MODE_LOOPBACKANLISTEN:
        /* M_CAN internal loopback keeps TX pin recessive while routing TX internally to RX */
        psCANFDConf->sBtConfig.evTestMode = eCANFD_LOOPBACK_INTERNAL;
        break;

    default:
        LOG_W("Unsupported operating mode: %u", cfg->mode);
        return -RT_ERROR;
    }

    psNuCANFD->tx_pending_mask = 0;

    /* Reset module, enter INIT+CCE mode, and initialize Message RAM & default timing */
    CANFD_Open(base, psCANFDConf);

#if defined(RT_CAN_USING_CANFD)
    if (cfg->use_bit_timing != 0U)
    {
        nu_canfd_apply_custom_bit_timing(psNuCANFD, cfg);
    }
#endif

    /* Restore active hardware filters and global filter policy while INIT & CCE are set */
#if defined(RT_CAN_USING_HDR)
    nu_canfd_restore_hdr_filters(psNuCANFD);
#else
    CANFD_SetGFC(base, eCANFD_ACC_NON_MATCH_FRM_RX_FIFO0, eCANFD_ACC_NON_MATCH_FRM_RX_FIFO0, 0, 0);
#endif

    /* Re-apply interrupt mask and NVIC state */
    nu_canfd_ie(psNuCANFD);

    /* Leave INIT mode and join CAN bus */
    if (CANFD_RunToNormal(base, TRUE) != CANFD_OK)
    {
        return -RT_ETIMEOUT;
    }

    return RT_EOK;
}

/**
 * @brief Apply a candidate configuration to hardware and commit can->config only on success.
 */
static rt_err_t nu_canfd_reconfigure(struct rt_can_device *can, struct can_configure *new_cfg)
{
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;
    rt_err_t ret = nu_canfd_configure(can, new_cfg);

    if (ret == RT_EOK)
    {
        can->config = *new_cfg;
        nu_canfd_kick_nb_tx(psNuCANFD);
    }

    return ret;
}

#if defined(RT_CAN_USING_HDR)
/**
 * @brief Handle RT_CAN_CMD_SET_FILTER: validate, map hdr_bank indices, and program SID/XID filters.
 */
static rt_err_t nu_canfd_set_filter(nu_canfd_t psNuCANFD, struct rt_can_filter_config *filter_cfg)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    struct rt_can_device *can = &psNuCANFD->dev;
    rt_int32_t max_hdr = (rt_int32_t)can->config.maxhdr;
    rt_uint32_t used_hdr_mask = 0;
    rt_uint32_t sid_cnt = 0;
    rt_uint32_t xid_cnt = 0;
    rt_uint32_t sid_idx = 0;
    rt_uint32_t xid_idx = 0;
    rt_bool_t was_running;
    rt_uint32_t i;
    rt_base_t level;

    if ((filter_cfg == RT_NULL) || ((filter_cfg->count > 0U) && (filter_cfg->items == RT_NULL)))
    {
        return -RT_EINVAL;
    }

    if (max_hdr > (rt_int32_t)NU_CANFD_MAX_HDR_NUM)
    {
        max_hdr = (rt_int32_t)NU_CANFD_MAX_HDR_NUM;
    }

    /* Deactivate all filters (count == 0) or selectively disable specified hdr_bank entries */
    if (filter_cfg->actived == 0U)
    {
        rt_bool_t has_std = RT_FALSE;
        rt_bool_t has_ext = RT_FALSE;

        level = rt_hw_interrupt_disable();
        was_running = ((base->CCCR & CANFD_CCCR_INIT_Msk) == 0U) ? RT_TRUE : RT_FALSE;
        if (was_running && (CANFD_RunToNormal(base, FALSE) != CANFD_OK))
        {
            rt_hw_interrupt_enable(level);
            return -RT_ETIMEOUT;
        }
        base->CCCR |= CANFD_CCCR_CCE_Msk;

        if (filter_cfg->count == 0U)
        {
            nu_canfd_clear_hw_filters(psNuCANFD);
            if (can->hdr != RT_NULL)
            {
                for (i = 0U; i < can->config.maxhdr; i++)
                {
                    nu_canfd_detach_hdr_slot(&can->hdr[i], RT_TRUE);
                    rt_memset(&can->hdr[i].filter, 0, sizeof(struct rt_can_filter_item));
                }
            }
        }
        else
        {
            CANFD_SID_FILTER_T sStdDis = { 0 };
            CANFD_XID_FILTER_T sXidDis = { 0 };

            sStdDis.SFEC = eCANFD_FLTR_ELEM_DIS;
            sXidDis.EFEC = eCANFD_FLTR_ELEM_DIS;

            for (i = 0U; i < filter_cfg->count; i++)
            {
                rt_int32_t hdr_bank = filter_cfg->items[i].hdr_bank;
                rt_uint32_t idx;

                if ((hdr_bank < 0) || (hdr_bank >= max_hdr))
                {
                    continue;
                }

                if ((can->hdr != RT_NULL) && ((rt_uint32_t)hdr_bank < can->config.maxhdr))
                {
                    nu_canfd_detach_hdr_slot(&can->hdr[hdr_bank], RT_FALSE);
                }

                for (idx = 0U; idx < NU_CANFD_SID_FILTER_NUM; idx++)
                {
                    if (psNuCANFD->sid_hdr_map[idx] == hdr_bank)
                    {
                        psNuCANFD->sid_hdr_map[idx] = -1;
                        psNuCANFD->sid_data_mask &= ~(1UL << idx);
                        psNuCANFD->sid_rmt_mask &= ~(1UL << idx);
                        CANFD_Transfer(base, eCANFD_MSG_SID, &sStdDis, idx);
                    }
                }
                for (idx = 0U; idx < NU_CANFD_XID_FILTER_NUM; idx++)
                {
                    if (psNuCANFD->xid_hdr_map[idx] == hdr_bank)
                    {
                        psNuCANFD->xid_hdr_map[idx] = -1;
                        psNuCANFD->xid_data_mask &= ~(1UL << idx);
                        psNuCANFD->xid_rmt_mask &= ~(1UL << idx);
                        CANFD_Transfer(base, eCANFD_MSG_XID, &sXidDis, idx);
                    }
                }
            }

            for (i = 0U; i < NU_CANFD_SID_FILTER_NUM; i++)
            {
                if (psNuCANFD->sid_hdr_map[i] >= 0)
                {
                    has_std = RT_TRUE;
                }
            }
            for (i = 0U; i < NU_CANFD_XID_FILTER_NUM; i++)
            {
                if (psNuCANFD->xid_hdr_map[i] >= 0)
                {
                    has_ext = RT_TRUE;
                }
            }
        }

        nu_canfd_apply_gfc(psNuCANFD,
                           has_std,
                           has_ext,
                           (psNuCANFD->sid_rmt_mask != 0U) ? RT_TRUE : RT_FALSE,
                           (psNuCANFD->xid_rmt_mask != 0U) ? RT_TRUE : RT_FALSE);

        if (was_running && (CANFD_RunToNormal(base, TRUE) != CANFD_OK))
        {
            rt_hw_interrupt_enable(level);
            return -RT_ETIMEOUT;
        }
        rt_hw_interrupt_enable(level);

        return RT_EOK;
    }

    /* Pre-validate SID/XID element counts and explicit hdr_bank bounds before mutating hardware */
    for (i = 0U; i < filter_cfg->count; i++)
    {
        rt_int32_t hdr_bank = filter_cfg->items[i].hdr_bank;

        if ((hdr_bank < -1) || (hdr_bank >= max_hdr))
        {
            return -RT_EINVAL;
        }
        if (hdr_bank >= 0)
        {
            if ((used_hdr_mask & (1UL << (rt_uint32_t)hdr_bank)) != 0U)
            {
                return -RT_EINVAL;
            }
            used_hdr_mask |= (1UL << (rt_uint32_t)hdr_bank);
        }

        if (filter_cfg->items[i].ide == RT_CAN_STDID)
        {
            sid_cnt++;
        }
        else
        {
            xid_cnt++;
        }
    }

    if ((sid_cnt > psNuCANFD->sCANFD_Config.sElemSize.u32SIDFC) ||
        (xid_cnt > psNuCANFD->sCANFD_Config.sElemSize.u32XIDFC))
    {
        return -RT_EINVAL;
    }

    /* Auto-assign free hdr_bank slots for items initialized with hdr_bank == -1 */
    for (i = 0U; i < filter_cfg->count; i++)
    {
        if (filter_cfg->items[i].hdr_bank < 0)
        {
            rt_int32_t cand;
            rt_int32_t assigned = -1;
            for (cand = 0; cand < max_hdr; cand++)
            {
                if ((used_hdr_mask & (1UL << (rt_uint32_t)cand)) == 0U)
                {
                    assigned = cand;
                    used_hdr_mask |= (1UL << (rt_uint32_t)cand);
                    break;
                }
            }
            if (assigned < 0)
            {
                return -RT_EINVAL;
            }
            filter_cfg->items[i].hdr_bank = assigned;
        }
    }

    /* Enter INIT+CCE, write SID/XID filter elements and GFC, then resume normal operation */
    level = rt_hw_interrupt_disable();
    was_running = ((base->CCCR & CANFD_CCCR_INIT_Msk) == 0U) ? RT_TRUE : RT_FALSE;
    if (was_running && (CANFD_RunToNormal(base, FALSE) != CANFD_OK))
    {
        rt_hw_interrupt_enable(level);
        return -RT_ETIMEOUT;
    }
    base->CCCR |= CANFD_CCCR_CCE_Msk;

    nu_canfd_clear_hw_filters(psNuCANFD);
    if (can->hdr != RT_NULL)
    {
        for (i = 0U; i < can->config.maxhdr; i++)
        {
            nu_canfd_detach_hdr_slot(&can->hdr[i], RT_TRUE);
        }
    }

    for (i = 0U; i < filter_cfg->count; i++)
    {
        nu_canfd_write_filter_item(psNuCANFD, &filter_cfg->items[i], &sid_idx, &xid_idx);
    }

    nu_canfd_apply_gfc(psNuCANFD,
                       (sid_idx > 0U) ? RT_TRUE : RT_FALSE,
                       (xid_idx > 0U) ? RT_TRUE : RT_FALSE,
                       (psNuCANFD->sid_rmt_mask != 0U) ? RT_TRUE : RT_FALSE,
                       (psNuCANFD->xid_rmt_mask != 0U) ? RT_TRUE : RT_FALSE);

    if (was_running && (CANFD_RunToNormal(base, TRUE) != CANFD_OK))
    {
        rt_hw_interrupt_enable(level);
        return -RT_ETIMEOUT;
    }
    rt_hw_interrupt_enable(level);

    return RT_EOK;
}
#endif

/**
 * @brief Query M_CAN ECR/PSR error counters and bus state into struct rt_can_status.
 */
static void nu_canfd_get_status(struct rt_can_device *can, nu_canfd_t psNuCANFD, void *arg)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_uint8_t tx_err = 0;
    rt_uint8_t rx_err = 0;
    rt_uint32_t u32ProtocolStatus = base->PSR;
    rt_uint32_t lec;

    RT_ASSERT(arg);

    CANFD_GetBusErrCount(base, &tx_err, &rx_err);
    can->status.rcverrcnt = rx_err;
    can->status.snderrcnt = tx_err;

    lec = (u32ProtocolStatus & CANFD_PSR_LEC_Msk) >> CANFD_PSR_LEC_Pos;
    if (lec <= RT_CAN_BUS_CRC_ERR)
    {
        can->status.lasterrtype = lec;
    }

    /* Report highest-severity bus state matching enum RT_CAN_STATUS_MODE */
    if ((u32ProtocolStatus & CANFD_PSR_BO_Msk) != 0U)
    {
        can->status.errcode = BUSOFF;
    }
    else if ((u32ProtocolStatus & CANFD_PSR_EP_Msk) != 0U)
    {
        can->status.errcode = ERRPASSIVE;
    }
    else if ((u32ProtocolStatus & CANFD_PSR_EW_Msk) != 0U)
    {
        can->status.errcode = ERRWARNING;
    }
    else
    {
        can->status.errcode = NORMAL;
    }

    rt_memcpy(arg, &can->status, sizeof(struct rt_can_status));
}

/**
 * @brief RT-Thread CAN device control dispatcher (interrupts, filters, timing, mode, start/stop).
 */
static rt_err_t nu_canfd_control(struct rt_can_device *can, int cmd, void *arg)
{
    rt_uint32_t argval = (rt_uint32_t)(rt_ubase_t)arg;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;

    RT_ASSERT(can);

    switch (cmd)
    {
    case RT_DEVICE_CTRL_SET_INT:
    {
        CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
        rt_base_t level = rt_hw_interrupt_disable();
        if ((argval & RT_DEVICE_FLAG_INT_TX) != 0U)
        {
            psNuCANFD->tx_pending_mask &= base->TXBRP;
        }
        psNuCANFD->int_flag |= argval;
        nu_canfd_ie(psNuCANFD);
        rt_hw_interrupt_enable(level);

        /* Resume bus operation on re-open after rt_can_close() issued RT_CAN_CMD_START(0) */
        if (((argval & (RT_DEVICE_FLAG_INT_RX | RT_DEVICE_FLAG_INT_TX)) != 0U) &&
            ((base->CCCR & CANFD_CCCR_INIT_Msk) != 0U))
        {
            if (CANFD_RunToNormal(base, TRUE) != CANFD_OK)
            {
                return -RT_ETIMEOUT;
            }
        }
        if ((argval & RT_DEVICE_FLAG_INT_TX) != 0U)
        {
            nu_canfd_kick_nb_tx(psNuCANFD);
        }
        break;
    }
    case RT_DEVICE_CTRL_CLR_INT:
    {
        CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
        rt_base_t level = rt_hw_interrupt_disable();
        psNuCANFD->int_flag &= ~argval;
        nu_canfd_ie(psNuCANFD);
        if ((argval & RT_DEVICE_FLAG_INT_TX) != 0U)
        {
            rt_uint32_t tx_buf_cnt = psNuCANFD->sCANFD_Config.sElemSize.u32TxBuf;
            rt_uint32_t start_box = (can->config.sndboxnumber < tx_buf_cnt) ? can->config.sndboxnumber : 0U;
            rt_uint32_t nb_mask = ((tx_buf_cnt >= 32U) ? 0xFFFFFFFFUL : ((1UL << tx_buf_cnt) - 1UL)) &
                                  (~((1UL << start_box) - 1UL));
            rt_uint32_t active_nb = nb_mask & base->TXBRP;

            if (active_nb != 0U)
            {
                base->TXBCR = active_nb;
            }
            psNuCANFD->tx_pending_mask &= ~nb_mask;
            if (can->nb_tx_rb.buffer_ptr != RT_NULL)
            {
                rt_size_t queued_bytes = rt_ringbuffer_data_len(&can->nb_tx_rb);
                can->status.dropedsndpkg += (rt_uint32_t)(queued_bytes / sizeof(struct rt_can_msg));
                rt_ringbuffer_reset(&can->nb_tx_rb);
            }
        }
        rt_hw_interrupt_enable(level);
        break;
    }

#if defined(RT_CAN_USING_HDR)
    case RT_CAN_CMD_SET_FILTER:
        return nu_canfd_set_filter(psNuCANFD, (struct rt_can_filter_config *)arg);
#endif

    case RT_CAN_CMD_SET_MODE:
        if ((argval != RT_CAN_MODE_NORMAL) &&
            (argval != RT_CAN_MODE_LISTEN) &&
            (argval != RT_CAN_MODE_LOOPBACK) &&
            (argval != RT_CAN_MODE_LOOPBACKANLISTEN))
        {
            return -RT_ERROR;
        }
        if (argval != can->config.mode)
        {
            struct can_configure tmp_cfg = can->config;
            tmp_cfg.mode = argval;
            return nu_canfd_reconfigure(can, &tmp_cfg);
        }
        break;

    case RT_CAN_CMD_SET_BAUD:
        if ((argval == 0U) || (argval > CAN1MBaud))
        {
            return -RT_EINVAL;
        }
        if ((argval != can->config.baud_rate)
#if defined(RT_CAN_USING_CANFD)
            || (can->config.use_bit_timing != 0U)
#endif
        )
        {
            struct can_configure tmp_cfg = can->config;
            tmp_cfg.baud_rate = argval;
#if defined(RT_CAN_USING_CANFD)
            tmp_cfg.use_bit_timing = 0U;
#endif
            return nu_canfd_reconfigure(can, &tmp_cfg);
        }
        break;

    case RT_CAN_CMD_SET_PRIV:
        /* Mailbox selection policy is handled in software by dev_can.c; no HW reset needed */
        if ((argval != RT_CAN_MODE_PRIV) && (argval != RT_CAN_MODE_NOPRIV))
        {
            return -RT_EINVAL;
        }
        can->config.privmode = argval;
        break;

    case RT_CAN_CMD_START:
    {
        CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;

        if (argval != 0U)
        {
            if (CANFD_RunToNormal(base, TRUE) != CANFD_OK)
            {
                return -RT_ETIMEOUT;
            }
        }
        else
        {
            /* Stop bus activity via M_CAN INIT mode without gating peripheral clock */
            rt_base_t level = rt_hw_interrupt_disable();
            if (base->TXBRP != 0U)
            {
                base->TXBCR = base->TXBRP;
            }
            psNuCANFD->tx_pending_mask = 0U;
            rt_hw_interrupt_enable(level);

            if (CANFD_RunToNormal(base, FALSE) != CANFD_OK)
            {
                return -RT_ETIMEOUT;
            }
#if defined(RT_CAN_USING_HDR)
            if (can->hdr == RT_NULL)
            {
                base->CCCR |= CANFD_CCCR_CCE_Msk;
                nu_canfd_clear_hw_filters(psNuCANFD);
                nu_canfd_apply_gfc(psNuCANFD, RT_FALSE, RT_FALSE, RT_FALSE, RT_FALSE);
            }
#endif
            CANFD_ClearStatusFlag(base, 0xFFFFFFFFUL);
        }
        break;
    }

    case RT_CAN_CMD_GET_STATUS:
        nu_canfd_get_status(can, psNuCANFD, arg);
        break;

#if defined(RT_CAN_USING_CANFD)
    case RT_CAN_CMD_SET_CANFD:
    {
        rt_uint32_t enable = (argval != 0U) ? 1U : 0U;
        if (enable != can->config.enable_canfd)
        {
            struct can_configure tmp_cfg = can->config;
            tmp_cfg.enable_canfd = enable;
            return nu_canfd_reconfigure(can, &tmp_cfg);
        }
        break;
    }
    case RT_CAN_CMD_SET_BAUD_FD:
        if (argval == 0U)
        {
            return -RT_EINVAL;
        }
        if ((argval != can->config.baud_rate_fd) || (can->config.use_bit_timing != 0U))
        {
            struct can_configure tmp_cfg = can->config;
            tmp_cfg.baud_rate_fd = argval;
            tmp_cfg.use_bit_timing = 0U;
            if (tmp_cfg.enable_canfd != 0U)
            {
                return nu_canfd_reconfigure(can, &tmp_cfg);
            }
            can->config = tmp_cfg;
        }
        break;

    case RT_CAN_CMD_SET_BITTIMING:
    {
        struct rt_can_bit_timing_config *timing_configs = (struct rt_can_bit_timing_config *)arg;
        struct can_configure tmp_cfg;

        if ((timing_configs == RT_NULL) || (timing_configs->items == RT_NULL) ||
            (timing_configs->count < 1U) || (timing_configs->count > 2U))
        {
            return -RT_EINVAL;
        }

        tmp_cfg = can->config;
        tmp_cfg.use_bit_timing = 1U;
        tmp_cfg.can_timing = timing_configs->items[0];
        if (timing_configs->count == 2U)
        {
            tmp_cfg.canfd_timing = timing_configs->items[1];
        }
        else
        {
            rt_memset(&tmp_cfg.canfd_timing, 0, sizeof(tmp_cfg.canfd_timing));
        }

        return nu_canfd_reconfigure(can, &tmp_cfg);
    }
#endif

    default:
        return -RT_EINVAL;
    }

    return RT_EOK;
}

/**
 * @brief Validate struct rt_can_msg and encode M_CAN TX buffer header & payload words.
 */
static rt_err_t nu_canfd_prepare_tx_buf(const struct rt_can_device *can, const struct rt_can_msg *pmsg, CANFD_TX_BUF_T *psTxMsg)
{
    rt_uint32_t data_bytes;

    /* Clear only the 8-byte TX element header (T0 & T1) rather than the full 72-byte buffer */
    rt_memset(psTxMsg, 0, (rt_size_t)((rt_uint8_t *)psTxMsg->DB - (rt_uint8_t *)psTxMsg));

    psTxMsg->XTD = pmsg->ide;
    if (psTxMsg->XTD != 0U)
    {
        psTxMsg->ID = pmsg->id & RT_CAN_EXT_ID_MASK;
    }
    else
    {
        /* 11-bit standard identifier is stored in bits [28:18] of T0 */
        psTxMsg->ID = CANFD_SET_SID(pmsg->id & RT_CAN_STD_ID_MASK);
    }

    psTxMsg->RTR = pmsg->rtr;

#if defined(RT_CAN_USING_CANFD)
    /* Reject FD frames when CAN-FD mode is off, BRS on classic frames, or remote FD frames */
    if ((pmsg->fd_frame != 0U) && (can->config.enable_canfd == 0U))
    {
        return -RT_EINVAL;
    }
    if ((pmsg->fd_frame == 0U) && (pmsg->brs != 0U))
    {
        return -RT_EINVAL;
    }
    if ((pmsg->fd_frame != 0U) && (psTxMsg->RTR != 0U))
    {
        return -RT_EINVAL;
    }
    psTxMsg->FDF = (pmsg->fd_frame != 0U) ? 1U : 0U;
    psTxMsg->BRS = ((pmsg->fd_frame != 0U) && (pmsg->brs != 0U)) ? 1U : 0U;
    if (pmsg->len > ((psTxMsg->FDF != 0U) ? CAN_MSG_64BYTES : CAN_MSG_8BYTES))
    {
        return -RT_EINVAL;
    }
#else
    RT_UNUSED(can);
    psTxMsg->FDF = 0;
    psTxMsg->BRS = 0;
    if (pmsg->len > CAN_MSG_8BYTES)
    {
        return -RT_EINVAL;
    }
#endif

    /* Preserve raw DLC on frame header and decode actual byte count for payload copy */
    psTxMsg->DLC = pmsg->len;
    data_bytes = CANFD_DecodeDLC(psTxMsg->DLC);
    if ((data_bytes > sizeof(pmsg->data)) || (data_bytes > sizeof(psTxMsg->DB)))
    {
        return -RT_EINVAL;
    }

    if ((psTxMsg->RTR == 0U) && (data_bytes > 0U))
    {
        rt_uint32_t tail_rem = data_bytes & 3U;
        rt_memcpy(&psTxMsg->DB[0], &pmsg->data[0], data_bytes);
        /* Zero-pad remaining bytes of the final 32-bit Message RAM word */
        if (tail_rem != 0U)
        {
            rt_memset(&psTxMsg->DB[data_bytes], 0, 4U - tail_rem);
        }
    }

    return RT_EOK;
}

/**
 * @brief Submit a blocking CAN/CAN-FD message into dedicated TX mailbox @p boxno.
 */
static rt_ssize_t nu_canfd_sendmsg(struct rt_can_device *can, const void *buf, rt_uint32_t boxno)
{
    CANFD_TX_BUF_T sTxMsg;
    const struct rt_can_msg *pmsg = (const struct rt_can_msg *)buf;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;
    CANFD_T *base;
    rt_err_t prep_ret;
    rt_base_t level;

    RT_ASSERT(can);
    RT_ASSERT(buf);

    if (boxno >= psNuCANFD->sCANFD_Config.sElemSize.u32TxBuf)
    {
        return -RT_EINVAL;
    }

    prep_ret = nu_canfd_prepare_tx_buf(can, pmsg, &sTxMsg);
    if (prep_ret != RT_EOK)
    {
        return prep_ret;
    }

    base = (CANFD_T *)psNuCANFD->m_module.base;

    level = rt_hw_interrupt_disable();
    if ((base->TXBRP & (1UL << boxno)) != 0U)
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    psNuCANFD->tx_pending_mask |= (1UL << boxno);
    if (CANFD_Transfer(base, eCANFD_MSG_DTB, &sTxMsg, boxno) == RT_NULL)
    {
        psNuCANFD->tx_pending_mask &= ~(1UL << boxno);
        rt_hw_interrupt_enable(level);
        return -RT_ERROR;
    }
    rt_hw_interrupt_enable(level);

    return RT_EOK;
}

/**
 * @brief Compute bitmask of dedicated TX buffers reserved for non-blocking transmissions.
 */
static rt_uint32_t nu_canfd_nb_tx_mask(const struct rt_can_device *can, const nu_canfd_t psNuCANFD)
{
    rt_uint32_t tx_buf_cnt = psNuCANFD->sCANFD_Config.sElemSize.u32TxBuf;
    rt_uint32_t start_box = (can->config.sndboxnumber < tx_buf_cnt) ? can->config.sndboxnumber : 0U;

    return ((tx_buf_cnt >= 32U) ? 0xFFFFFFFFUL : ((1UL << tx_buf_cnt) - 1UL)) & (~((1UL << start_box) - 1UL));
}

/**
 * @brief Submit a non-blocking CAN/CAN-FD message using dedicated TX buffers reserved above sndboxnumber.
 */
static rt_ssize_t nu_canfd_sendmsg_nonblocking(struct rt_can_device *can, const void *buf)
{
    CANFD_TX_BUF_T sTxMsg;
    const struct rt_can_msg *pmsg = (const struct rt_can_msg *)buf;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;
    CANFD_T *base;
    rt_uint32_t avail_mask;
    rt_uint32_t valid_mask;
    rt_err_t prep_ret;
    rt_base_t level;

    RT_ASSERT(can);
    RT_ASSERT(buf);

    /* Non-blocking TX relies on TX completion ISR to clear pending mask and drain nb_tx_rb */
    if (((can->parent.open_flag & RT_DEVICE_FLAG_INT_TX) == 0U) ||
        ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) == 0U))
    {
        return -RT_ENOSYS;
    }

    prep_ret = nu_canfd_prepare_tx_buf(can, pmsg, &sTxMsg);
    if (prep_ret != RT_EOK)
    {
        return prep_ret;
    }

    base = (CANFD_T *)psNuCANFD->m_module.base;

    level = rt_hw_interrupt_disable();
    if (((can->parent.open_flag & RT_DEVICE_FLAG_INT_TX) == 0U) ||
        ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) == 0U))
    {
        rt_hw_interrupt_enable(level);
        return -RT_ENOSYS;
    }
    valid_mask = nu_canfd_nb_tx_mask(can, psNuCANFD);
    avail_mask = valid_mask & (~(psNuCANFD->tx_pending_mask | base->TXBRP));
    if (avail_mask != 0U)
    {
        rt_uint32_t boxno = (rt_uint32_t)nu_ctz(avail_mask);
        psNuCANFD->tx_pending_mask |= (1UL << boxno);
        if (CANFD_Transfer(base, eCANFD_MSG_DTB, &sTxMsg, boxno) == RT_NULL)
        {
            psNuCANFD->tx_pending_mask &= ~(1UL << boxno);
            rt_hw_interrupt_enable(level);
            return -RT_ERROR;
        }
        rt_hw_interrupt_enable(level);
        return RT_EOK;
    }
    rt_hw_interrupt_enable(level);

    return -RT_EBUSY;
}

/**
 * @brief Reconcile completed TX buffer bits and kick any frames queued in can->nb_tx_rb.
 */
static void nu_canfd_kick_nb_tx(nu_canfd_t psNuCANFD)
{
    struct rt_can_device *can = &psNuCANFD->dev;
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_base_t level;

    if (can->nb_tx_rb.buffer_ptr == RT_NULL)
    {
        return;
    }

    level = rt_hw_interrupt_disable();
    psNuCANFD->tx_pending_mask &= base->TXBRP;
    rt_hw_interrupt_enable(level);

    while (RT_TRUE)
    {
        struct rt_can_msg msg_to_send;
        CANFD_TX_BUF_T sTxMsg;
        rt_uint32_t valid_mask;
        rt_uint32_t avail_mask;
        rt_uint32_t boxno;
        rt_err_t prep_ret;

        /* Confirm INT_TX, queued frame, and free HW mailbox in one critical section before dequeuing */
        level = rt_hw_interrupt_disable();
        if (((can->parent.open_flag & RT_DEVICE_FLAG_INT_TX) == 0U) ||
            ((psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) == 0U) ||
            (rt_ringbuffer_data_len(&can->nb_tx_rb) < sizeof(struct rt_can_msg)))
        {
            rt_hw_interrupt_enable(level);
            break;
        }

        valid_mask = nu_canfd_nb_tx_mask(can, psNuCANFD);
        avail_mask = valid_mask & (~(psNuCANFD->tx_pending_mask | base->TXBRP));
        if (avail_mask == 0U)
        {
            rt_hw_interrupt_enable(level);
            break;
        }

        rt_ringbuffer_get(&can->nb_tx_rb, (rt_uint8_t *)&msg_to_send, sizeof(struct rt_can_msg));
        prep_ret = nu_canfd_prepare_tx_buf(can, &msg_to_send, &sTxMsg);
        if (prep_ret != RT_EOK)
        {
            can->status.dropedsndpkg++;
            rt_hw_interrupt_enable(level);
            continue;
        }

        boxno = (rt_uint32_t)nu_ctz(avail_mask);
        psNuCANFD->tx_pending_mask |= (1UL << boxno);
        if (CANFD_Transfer(base, eCANFD_MSG_DTB, &sTxMsg, boxno) == RT_NULL)
        {
            psNuCANFD->tx_pending_mask &= ~(1UL << boxno);
            can->status.dropedsndpkg++;
        }
        rt_hw_interrupt_enable(level);
    }
}

/**
 * @brief Pop one received frame from M_CAN RX FIFO0 and decode into struct rt_can_msg.
 */
static rt_ssize_t nu_canfd_recvmsg(struct rt_can_device *can, void *buf, rt_uint32_t boxno)
{
    CANFD_RX_BUF_T sRxMsg;
    struct rt_can_msg *pmsg;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;
    rt_uint32_t data_bytes;

    RT_ASSERT(can);
    RT_ASSERT(buf);
    RT_UNUSED(boxno);

    if (CANFD_Transfer((CANFD_T *)psNuCANFD->m_module.base, eCANFD_MSG_RF0, &sRxMsg, 0) == RT_NULL)
    {
        /* rt_hw_can_isr() explicitly checks (ch == -1) to abort RX enqueue */
        return -1;
    }

    pmsg = (struct rt_can_msg *)buf;
    /* Clear only the 8-byte message metadata header before filling fields */
    rt_memset(pmsg, 0, (rt_size_t)((rt_uint8_t *)pmsg->data - (rt_uint8_t *)pmsg));
    pmsg->rxfifo = CAN_RX_FIFO0;

#if defined(RT_CAN_USING_HDR)
    {
        rt_int32_t hdr_idx = nu_canfd_match_rx_hdr(psNuCANFD, &sRxMsg);
        if (hdr_idx < 0)
        {
            return -1;
        }
        pmsg->hdr_index = hdr_idx;
    }
#else
    pmsg->hdr_index = -1;
#endif

    pmsg->ide = (sRxMsg.XTD != 0U) ? RT_CAN_EXTID : RT_CAN_STDID;
    if (pmsg->ide == RT_CAN_EXTID)
    {
        pmsg->id = sRxMsg.ID;
    }
    else
    {
        pmsg->id = CANFD_GET_SID(sRxMsg.ID);
    }

    pmsg->rtr = (sRxMsg.RTR != 0U) ? RT_CAN_RTR : RT_CAN_DTR;
#if defined(RT_CAN_USING_CANFD)
    pmsg->fd_frame = (sRxMsg.FDF != 0U) ? 1U : 0U;
    pmsg->brs = (sRxMsg.BRS != 0U) ? 1U : 0U;
#endif

    /* Preserve raw DLC and copy decoded payload bytes */
    pmsg->len = sRxMsg.DLC;
    data_bytes = CANFD_DecodeDLC(sRxMsg.DLC);
    if ((sRxMsg.FDF == 0U) && (data_bytes > 8U))
    {
        data_bytes = 8U;
    }
    if (data_bytes > sizeof(pmsg->data))
    {
        data_bytes = sizeof(pmsg->data);
    }

    if ((pmsg->rtr == RT_CAN_DTR) && (data_bytes > 0U))
    {
        rt_memcpy(&pmsg->data[0], &sRxMsg.DB[0], data_bytes);
    }

    return RT_EOK;
}

/**
 * @brief Register all enabled Nuvoton CANFD devices with the RT-Thread CAN framework.
 */
static int rt_hw_canfd_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (CANFD_START + 1); i < CANFD_CNT; i++)
    {
        nu_canfd_arr[i].dev.config = nu_canfd_default_config;
#if defined(RT_CAN_USING_HDR)
        nu_canfd_arr[i].dev.config.maxhdr = (RT_CANMSG_BOX_SZ > NU_CANFD_MAX_HDR_NUM) ? NU_CANFD_MAX_HDR_NUM : RT_CANMSG_BOX_SZ;
#endif
        ret = rt_hw_can_register(&nu_canfd_arr[i].dev, nu_canfd_arr[i].m_module.name, &nu_canfd_ops, RT_NULL);
        RT_ASSERT(ret == RT_EOK);
    }

    return (int)ret;
}
INIT_DEVICE_EXPORT(rt_hw_canfd_init);
