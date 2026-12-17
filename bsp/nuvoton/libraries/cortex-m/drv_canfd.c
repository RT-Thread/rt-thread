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

#define DEFINE_CANFD_IRQ_HANDLER(_irq, _idx)            \
    void CANFD##_irq##_IRQHandler(void)                 \
    {                                                   \
        rt_interrupt_enter();                           \
                                                        \
        nu_canfd_isr(&nu_canfd_arr[CANFD##_idx##_IDX]); \
                                                        \
        rt_interrupt_leave();                           \
    }

/* Default config for serial_configure structure */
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

struct nu_canfd
{
    struct rt_can_device dev;
    const struct nu_module m_module;
    rt_uint32_t int_flag;
    CANFD_FD_T sCANFD_Config;
};
typedef struct nu_canfd *nu_canfd_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_canfd_configure(struct rt_can_device *can, struct can_configure *cfg);
static rt_err_t nu_canfd_control(struct rt_can_device *can, int cmd, void *arg);
static rt_ssize_t nu_canfd_sendmsg(struct rt_can_device *can, const void *buf, rt_uint32_t boxno);
static rt_ssize_t nu_canfd_recvmsg(struct rt_can_device *can, void *buf, rt_uint32_t boxno);
static void nu_canfd_isr(nu_canfd_t can);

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
}; /* struct nu_can */

static const struct rt_can_ops nu_canfd_ops = {
    .configure = nu_canfd_configure,
    .control = nu_canfd_control,
    .sendmsg = nu_canfd_sendmsg,
    .recvmsg = nu_canfd_recvmsg,
};

static const struct can_configure nu_canfd_default_config = NU_CANFD_CONFIG_DEFAULT;

/* Functions Implementation --------------------------------------------------*/
#if defined(BSP_USING_CANFD0)
/* CAN0 interrupt entry */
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
static void nu_canfd_isr(nu_canfd_t psNuCANFD)
{
    /* Get base address of CAN register */
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;

    /* Get interrupt status */
    rt_uint32_t u32Status = base->IR;
    CANFD_ClearStatusFlag(base, u32Status);

    /* Check Status Interrupt Flag (Error status Int and Status change Int) */
    /**************************/
    /* Status Change interrupt*/
    /**************************/

    if (u32Status & CANFD_IR_TC_Msk)
    {
        if (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX)
        {
            rt_hw_can_isr(&psNuCANFD->dev, RT_CAN_EVENT_TX_DONE);
        }
    }

    if (u32Status & (CANFD_IR_RF0N_Msk | CANFD_IR_RF1N_Msk))
    {
        if (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_RX)
        {
            rt_hw_can_isr(&psNuCANFD->dev, RT_CAN_EVENT_RX_IND);
        }
    }

    if (u32Status & (CANFD_IR_RF0L_Msk | CANFD_IR_RF1L_Msk))
    {
        if (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_RX)
        {
            rt_hw_can_isr(&psNuCANFD->dev, RT_CAN_EVENT_RXOF_IND);
        }
    }

    if (u32Status & (CANFD_IR_TEFF_Msk | CANFD_IR_TOO_Msk))
    {
        if (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX)
        {
            rt_hw_can_isr(&psNuCANFD->dev, RT_CAN_EVENT_TX_FAIL);
        }
    }
}

static void nu_canfd_ie(nu_canfd_t psNuCANFD)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_uint32_t u32CanFDIE = 0;

    if (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_RX)
    {
        /* Rx FIFO 0 New Message Interrupt */
        u32CanFDIE |= (CANFD_IE_RF0NE_Msk | CANFD_IE_RF0LE_Msk);
    }

    if (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX)
    {
        /* Transmission Completed Interrupt */
        u32CanFDIE |= (CANFD_IE_TCE_Msk | CANFD_IE_TEFNE_Msk);
    }

    if (psNuCANFD->int_flag & RT_DEVICE_CAN_INT_ERR)
    {
        /* Bus_Off / Warning / Error Passive / Logging Overflow / Protocol Error */
        u32CanFDIE |= (CANFD_IE_BOE_Msk | CANFD_IE_EPE_Msk | CANFD_IE_EWE_Msk | CANFD_IE_ELOE_Msk | CANFD_IE_TOOE_Msk | CANFD_IE_PEDE_Msk);
    }

    CANFD_DisableInt(base, 0xFFFFFFFFUL, 0, CANFD_TXBTIE_TIEn_Msk, CANFD_TXBCIE_CFIEn_Msk);
    if (u32CanFDIE != 0)
    {
        CANFD_EnableInt(base, u32CanFDIE, 0,
                        (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) ? CANFD_TXBTIE_TIEn_Msk : 0,
                        (psNuCANFD->int_flag & RT_DEVICE_FLAG_INT_TX) ? CANFD_TXBCIE_CFIEn_Msk : 0);
        NVIC_EnableIRQ(psNuCANFD->m_module.eIRQn);
        NVIC_EnableIRQ(psNuCANFD->m_module.eIRQn1);
    }
    else
    {
        NVIC_DisableIRQ(psNuCANFD->m_module.eIRQn);
        NVIC_DisableIRQ(psNuCANFD->m_module.eIRQn1);
    }
}

static rt_err_t nu_canfd_configure(struct rt_can_device *can, struct can_configure *cfg)
{
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;
    CANFD_FD_T *psCANFDConf;
    CANFD_ELEM_SIZE_T *psCANFDElemSize;
    rt_uint32_t u32UsedRamSize;

    RT_ASSERT(can);
    RT_ASSERT(cfg);

    /* Get base address of CAN register */
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;

    psCANFDConf = &psNuCANFD->sCANFD_Config;

    psCANFDElemSize = &psCANFDConf->sElemSize;

    /* CAN FD Standard message ID elements as 8 elements */
    psCANFDElemSize->u32SIDFC = 8;
    /* CAN FD Extended message ID elements as 8 elements */
    psCANFDElemSize->u32XIDFC = 8;
    /* CAN FD TX Buffer elements as 4 elements */
    psCANFDElemSize->u32TxBuf = 4;
    /* CAN FD Tx FIFO/Queue elements as 4 elements */
    //psCANFDElemSize->u32TxFifoQueue = 4;
    /* CAN FD RX Buffer elements as 3 elements */
    psCANFDElemSize->u32RxBuf = 4;
    /* CAN FD RX FIFO0 elements as 3 elements */
    psCANFDElemSize->u32RxFifo0 = 4;
    /* CAN FD RX FIFO1 elements as 3 elements */
    psCANFDElemSize->u32RxFifo1 = 0;
    /* CAN FD TX Event FIFO elements as 3 elements */
    psCANFDElemSize->u32TxEventFifo = 4;
    /* User-defined element size. */
    psCANFDElemSize->u32UserDef = 1;

    /*Calculates the CAN FD RAM buffer address*/
    u32UsedRamSize = CANFD_GetDefaultConfig(psCANFDConf, CANFD_OP_CAN_MODE);

    LOG_I("Message Ram Size: %d @%08x ~ %08x, Used: %d Bytes",
          psCANFDConf->u32MRamSize,
          CANFD_SRAM_BASE_ADDR(base),
          psCANFDConf->u32MRamSize + CANFD_SRAM_BASE_ADDR(base),
          u32UsedRamSize);

    LOG_I("SIDFC(%d): %d @%08x Size: %dB",
          sizeof(CANFD_SID_FILTER_T),
          psCANFDConf->sElemSize.u32SIDFC,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32SIDFC_FLSSA,
          psCANFDConf->sElemSize.u32SIDFC * sizeof(CANFD_SID_FILTER_T));

    LOG_I("XIDFC(%d): %d @%08x Size: %dB",
          sizeof(CANFD_XID_FILTER_T),
          psCANFDConf->sElemSize.u32XIDFC,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32XIDFC_FLESA,
          psCANFDConf->sElemSize.u32XIDFC * sizeof(CANFD_XID_FILTER_T));

    LOG_I("RxFifo0(%d): %d @%08x Size: %dB",
          sizeof(CANFD_RX_BUF_T),
          psCANFDConf->sElemSize.u32RxFifo0,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32RXF0C_F0SA,
          psCANFDConf->sElemSize.u32RxFifo0 * sizeof(CANFD_RX_BUF_T));

    LOG_I("RxFifo1(%d): %d @%08x Size: %dB",
          sizeof(CANFD_RX_BUF_T),
          psCANFDConf->sElemSize.u32RxFifo1,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32RXF1C_F1SA,
          psCANFDConf->sElemSize.u32RxFifo1 * sizeof(CANFD_RX_BUF_T));

    LOG_I("RxBuf(%d): %d @%08x Size: %dB",
          sizeof(CANFD_RX_BUF_T),
          psCANFDConf->sElemSize.u32RxBuf,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32RXBC_RBSA,
          psCANFDConf->sElemSize.u32RxBuf * sizeof(CANFD_RX_BUF_T));

    LOG_I("TxEventFifo(%d): %d @%08x Size: %dB",
          sizeof(CANFD_TX_EVENT_T),
          psCANFDConf->sElemSize.u32TxEventFifo,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32TXEFC_EFSA,
          psCANFDConf->sElemSize.u32TxEventFifo * sizeof(CANFD_TX_EVENT_T));

    LOG_I("TxBuf(%d): %d @%08x Size: %dB",
          sizeof(CANFD_TX_BUF_T),
          psCANFDConf->sElemSize.u32TxBuf,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32TXBC_TBSA,
          psCANFDConf->sElemSize.u32TxBuf * sizeof(CANFD_TX_BUF_T));

    LOG_I("TxFifoQueue(%d): %d @%08x Size: %dB",
          sizeof(CANFD_TX_BUF_T),
          psCANFDConf->sElemSize.u32TxFifoQueue,
          CANFD_SRAM_BASE_ADDR(base) + psCANFDConf->sMRamStartAddr.u32TXBC_TBSA + psCANFDElemSize->u32TxBuf * sizeof(CANFD_TX_BUF_T),
          psCANFDConf->sElemSize.u32TxFifoQueue * sizeof(CANFD_TX_BUF_T));

    RT_ASSERT(u32UsedRamSize <= psCANFDConf->u32MRamSize);

    psCANFDConf->sBtConfig.sNormBitRate.u32BitRate = cfg->baud_rate;
    psCANFDConf->sBtConfig.sDataBitRate.u32BitRate = 0;

    LOG_I("CAN Baud rate: %d bps", cfg->baud_rate);

    switch (cfg->mode)
    {
    case RT_CAN_MODE_NORMAL: // Normal
        psCANFDConf->sBtConfig.evTestMode = eCANFD_NORMAL;
        break;

    case RT_CAN_MODE_LISTEN: // Bus monitor Mode, can't start a transmission
        psCANFDConf->sBtConfig.evTestMode = eCANFD_BUS_MONITOR;
        break;

    case RT_CAN_MODE_LOOPBACK: // Test - Internal loopback
        psCANFDConf->sBtConfig.evTestMode = eCANFD_LOOPBACK_INTERNAL;
        break;

    case RT_CAN_MODE_LOOPBACKANLISTEN:
    default:
        LOG_W("Unsupported Operating mode");
        goto exit_nu_canfd_configure;
    }
    CANFD_Open(base, psCANFDConf);

    /* Set FIFO policy */
#if defined(RT_CAN_USING_HDR)
    /* Whitelist filtering */
    CANFD_SetGFC(base, eCANFD_REJ_NON_MATCH_FRM, eCANFD_REJ_NON_MATCH_FRM, 0, 0);
#else
    /* Blacklist filtering. */
    CANFD_SetGFC(base, eCANFD_ACC_NON_MATCH_FRM_RX_FIFO0, eCANFD_ACC_NON_MATCH_FRM_RX_FIFO0, 0, 0);
#endif

    /* Enable interrupt */
    nu_canfd_ie(psNuCANFD);

    //LOG_HEX("canfd", 16, (void *)base, sizeof(CANFD_T));

    /* Lock protected registers & Run */
    CANFD_RunToNormal(base, TRUE);

    return RT_EOK;

exit_nu_canfd_configure:

    CANFD_Close(base);

    return -RT_ERROR;
}

#if defined(RT_CAN_USING_HDR)
static rt_err_t nu_canfd_set_filter(nu_canfd_t psNuCANFD, struct rt_can_filter_config *filter_cfg)
{
    rt_uint32_t sid_idx = 0;
    rt_uint32_t xid_idx = 0;
    rt_uint32_t i;

    if ((filter_cfg == RT_NULL) || ((filter_cfg->count > 0) && (filter_cfg->items == RT_NULL)))
    {
        return -RT_EINVAL;
    }

    for (i = 0; i < filter_cfg->count; i++)
    {
        rt_uint32_t u32FEC = (filter_cfg->items[i].mode == RT_CAN_MODE_PRIV)
                                 ? eCANFD_FLTR_ELEM_SET_PRI_STO_FIFO0
                                 : eCANFD_FLTR_ELEM_STO_FIFO0;

        if (filter_cfg->items[i].ide == RT_CAN_STDID)
        {
            CANFD_SID_FILTER_T sStdFilter;

            if (sid_idx >= psNuCANFD->sCANFD_Config.sElemSize.u32SIDFC)
            {
                return -RT_EINVAL;
            }
            sStdFilter.SFID2 = filter_cfg->items[i].mask;
            sStdFilter.SFID1 = filter_cfg->items[i].id;
            sStdFilter.SFEC = u32FEC;
            sStdFilter.SFT = eCANFD_SID_FLTR_TYPE_CLASSIC;
            CANFD_Transfer((CANFD_T *)psNuCANFD->m_module.base, eCANFD_MSG_SID, &sStdFilter, sid_idx++);
        }
        else
        {
            CANFD_XID_FILTER_T sXidFilter;

            if (xid_idx >= psNuCANFD->sCANFD_Config.sElemSize.u32XIDFC)
            {
                return -RT_EINVAL;
            }
            sXidFilter.EFID1 = filter_cfg->items[i].id;
            sXidFilter.EFID2 = filter_cfg->items[i].mask;
            sXidFilter.EFEC = u32FEC;
            sXidFilter.EFT = eCANFD_XID_FLTR_TYPE_CLASSIC;
            CANFD_Transfer((CANFD_T *)psNuCANFD->m_module.base, eCANFD_MSG_XID, &sXidFilter, xid_idx++);
        }
    }

    return RT_EOK;
}
#endif

static void nu_canfd_get_status(struct rt_can_device *can, nu_canfd_t psNuCANFD, void *arg)
{
    CANFD_T *base = (CANFD_T *)psNuCANFD->m_module.base;
    rt_uint8_t tx_err = 0;
    rt_uint8_t rx_err = 0;
    rt_uint32_t u32ProtocolStatus = base->PSR;

    RT_ASSERT(arg);

    CANFD_GetBusErrCount(base, &tx_err, &rx_err);
    can->status.rcverrcnt = rx_err;
    can->status.snderrcnt = tx_err;
    can->status.lasterrtype = ((u32ProtocolStatus & CANFD_PSR_LEC_Msk) >> CANFD_PSR_LEC_Pos);
    can->status.errcode = (u32ProtocolStatus & CANFD_PSR_EW_Msk) ? 1 : (u32ProtocolStatus & CANFD_PSR_EP_Msk) ? 2
                                                                   : (u32ProtocolStatus & CANFD_PSR_BO_Msk)   ? 3
                                                                                                              : 0;

    rt_memcpy(arg, &can->status, sizeof(struct rt_can_status));
}

static rt_err_t nu_canfd_control(struct rt_can_device *can, int cmd, void *arg)
{
    rt_uint32_t argval = (rt_uint32_t)arg;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;

    RT_ASSERT(can);

    switch (cmd)
    {
    case RT_DEVICE_CTRL_SET_INT:
    {
        rt_base_t level = rt_hw_interrupt_disable();
        psNuCANFD->int_flag |= argval;
        nu_canfd_ie(psNuCANFD);
        rt_hw_interrupt_enable(level);
        break;
    }
    case RT_DEVICE_CTRL_CLR_INT:
    {
        rt_base_t level = rt_hw_interrupt_disable();
        psNuCANFD->int_flag &= ~argval;
        nu_canfd_ie(psNuCANFD);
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
            can->config.mode = argval;
            return nu_canfd_configure(can, &can->config);
        }
        break;

    case RT_CAN_CMD_SET_BAUD:
        if ((argval != CAN1MBaud) && (argval != CAN800kBaud) &&
            (argval != CAN500kBaud) && (argval != CAN250kBaud) &&
            (argval != CAN125kBaud) && (argval != CAN100kBaud) &&
            (argval != CAN50kBaud) && (argval != CAN20kBaud) &&
            (argval != CAN10kBaud))
        {
            return -RT_ERROR;
        }
        if (argval != can->config.baud_rate)
        {
            can->config.baud_rate = argval;
            return nu_canfd_configure(can, &can->config);
        }
        break;

    case RT_CAN_CMD_SET_PRIV:
        if ((argval != RT_CAN_MODE_PRIV) && (argval != RT_CAN_MODE_NOPRIV))
        {
            return -RT_ERROR;
        }
        if (argval != can->config.privmode)
        {
            can->config.privmode = argval;
            return nu_canfd_configure(can, &can->config);
        }
        break;

    case RT_CAN_CMD_START:
        if (argval)
        {
            CANFD_RunToNormal((CANFD_T *)psNuCANFD->m_module.base, TRUE);
        }
        else
        {
            CANFD_Close((CANFD_T *)psNuCANFD->m_module.base);
        }
        break;

    case RT_CAN_CMD_GET_STATUS:
        nu_canfd_get_status(can, psNuCANFD, arg);
        break;

    default:
        return -(RT_EINVAL);
    }

    return RT_EOK;
}

static rt_ssize_t nu_canfd_sendmsg(struct rt_can_device *can, const void *buf, rt_uint32_t boxno)
{
    CANFD_TX_BUF_T sTxMsg = { 0 };

    struct rt_can_msg *pmsg = (struct rt_can_msg *)buf;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;

    RT_ASSERT(can);
    RT_ASSERT(buf);

    /* Extended ID */
    sTxMsg.XTD = pmsg->ide;

    /* Message ID */
    if (sTxMsg.XTD)
    {
        /* 29-bit ID */
        sTxMsg.ID = pmsg->id;
    }
    else
    {
        /* 11-bit ID */
        sTxMsg.ID = CANFD_SET_SID(pmsg->id);
    }
    sTxMsg.BRS = 0;

    /* Remote Transmission Request */
    sTxMsg.RTR = pmsg->rtr;

    /* Check the parameters */
    if ((pmsg->len > sizeof(pmsg->data)) || (pmsg->len > sizeof(sTxMsg.DB)))
    {
        return -RT_EINVAL;
    }

    if (pmsg->len > 0)
    {
        sTxMsg.DLC = CANFD_EncodeDLC(pmsg->len);
        rt_memcpy(&sTxMsg.DB[0], &pmsg->data[0], pmsg->len);
    }

    if (CANFD_Transfer((CANFD_T *)psNuCANFD->m_module.base, eCANFD_MSG_DTB, &sTxMsg, boxno) == RT_NULL)
    {
        goto exit_nu_canfd_sendmsg;
    }

    return RT_EOK;

exit_nu_canfd_sendmsg:

    return -(RT_ERROR);
}

static rt_ssize_t nu_canfd_recvmsg(struct rt_can_device *can, void *buf, rt_uint32_t boxno)
{
    CANFD_RX_BUF_T sRxMsg;
    struct rt_can_msg *pmsg;
    nu_canfd_t psNuCANFD = (nu_canfd_t)can;

    RT_ASSERT(can);
    RT_ASSERT(buf);

    /* get data */
    if (CANFD_Transfer((CANFD_T *)psNuCANFD->m_module.base, eCANFD_MSG_RF0, &sRxMsg, 0) == RT_NULL)
    {
        LOG_W("No available RX Msg.");
        return -(RT_ERROR);
    }

    pmsg = (struct rt_can_msg *)buf;
#if defined(RT_CAN_USING_HDR)
    /* Hardware filter messages are valid */
    pmsg->hdr_index = boxno;
    if ((can->hdr != RT_NULL) && (pmsg->hdr_index >= 0) && (pmsg->hdr_index < (rt_int32_t)can->config.maxhdr))
    {
        can->hdr[pmsg->hdr_index].connected = 1;
    }
#endif

    pmsg->ide = (sRxMsg.XTD) ? RT_CAN_EXTID : RT_CAN_STDID;
    if (pmsg->ide == RT_CAN_EXTID)
    {
        pmsg->id = sRxMsg.ID;
    }
    else
    {
        pmsg->id = CANFD_GET_SID(sRxMsg.ID);
    }

    pmsg->rtr = (sRxMsg.RTR) ? RT_CAN_RTR : RT_CAN_DTR;
    pmsg->len = CANFD_DecodeDLC(sRxMsg.DLC);
    if (pmsg->len > sizeof(pmsg->data))
    {
        pmsg->len = sizeof(pmsg->data);
    }

    if (pmsg->len > 0)
    {
        rt_memcpy(&pmsg->data[0], &sRxMsg.DB[0], pmsg->len);
    }

    return RT_EOK;
}

/**
 * Hardware CAN Initialization
 */
static int rt_hw_canfd_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (CANFD_START + 1); i < CANFD_CNT; i++)
    {
        nu_canfd_arr[i].dev.config = nu_canfd_default_config;
#if defined(RT_CAN_USING_HDR)
        nu_canfd_arr[i].dev.config.maxhdr = RT_CANMSG_BOX_SZ;
#endif
        /* Register can device */
        ret = rt_hw_can_register(&nu_canfd_arr[i].dev, nu_canfd_arr[i].m_module.name, &nu_canfd_ops, RT_NULL);
        RT_ASSERT(ret == RT_EOK);
    }

    return (int)ret;
}
INIT_DEVICE_EXPORT(rt_hw_canfd_init);
