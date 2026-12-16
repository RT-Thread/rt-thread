/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __DRV_PDMA_H__
#define __DRV_PDMA_H__

#include "drv_sys.h"

#ifndef NU_PDMA_SGTBL_POOL_SIZE
    #define NU_PDMA_SGTBL_POOL_SIZE (16)
#endif

enum
{
    PDMA_START = -1,
#if defined(PDMA0)
    PDMA0_IDX,
#endif
#if defined(PDMA1)
    PDMA1_IDX,
#endif
#if defined(LPPDMA0) || defined(LPPDMA)
    LPPDMA_IDX,
#endif
    PDMA_CNT
};

#define NU_PDMA_CAP_NONE             (0 << 0)

#define NU_PDMA_EVENT_ABORT          (1 << 0)
#define NU_PDMA_EVENT_TRANSFER_DONE  (1 << 1)
#define NU_PDMA_EVENT_ALIGNMENT      (1 << 2)
#define NU_PDMA_EVENT_TIMEOUT        (1 << 3)
#define NU_PDMA_EVENT_ALL            (NU_PDMA_EVENT_ABORT | NU_PDMA_EVENT_TRANSFER_DONE | NU_PDMA_EVENT_TIMEOUT)
#define NU_PDMA_EVENT_MASK           NU_PDMA_EVENT_ALL
#define NU_PDMA_UNUSED               (-1)

#define NU_PDMA_SG_LIMITED_DISTANCE  ((PDMA_DSCT_NEXT_NEXT_Msk>>PDMA_DSCT_NEXT_NEXT_Pos) + 1)
#define NU_PDMA_MAX_TXCNT            ((PDMA_DSCT_CTL_TXCNT_Msk>>PDMA_DSCT_CTL_TXCNT_Pos) + 1)

typedef enum
{
    eMemCtl_SrcFix_DstFix,
    eMemCtl_SrcFix_DstInc,
    eMemCtl_SrcInc_DstFix,
    eMemCtl_SrcInc_DstInc,
    eMemCtl_Undefined = (-1)
} nu_pdma_memctrl_t;

typedef DSCT_T *nu_pdma_desc_t;

typedef void (*nu_pdma_cb_handler_t)(void *, rt_uint32_t);

typedef enum
{
    eCBType_Event,
    eCBType_Trigger,
    eCBType_Disable,
    eCBType_Undefined = (-1)
} nu_pdma_cbtype_t;

typedef struct
{
    union
    {
        rt_uint32_t u32ChID;
        struct
        {
            rt_uint32_t u16ChnIdx : 16;
            rt_uint32_t u16ModIdx : 16;

#define NU_PDMA_CHN_IDX_Pos    (0)
#define NU_PDMA_CHN_IDX_Msk    (0xFFFF<<NU_PDMA_CHN_IDX_Pos)
#define NU_PDMA_IDX_Pos        (16)
#define NU_PDMA_IDX_Msk        (0xFFFF<<NU_PDMA_IDX_Pos)

        };
    };
} pdma_chid_t;

#define NU_PDMA_SET_REQ_SRC_ID(idx, x)    ((((rt_uint32_t)(idx)) << NU_PDMA_IDX_Pos) | ((rt_uint32_t)(x)))
#define NU_PDMA_GET_REQ_SRC_ID(idx_x)     (((rt_uint32_t)(idx_x)) & 0xFFFFU)
#define NU_PDMA_GET_CHN_ID                NU_PDMA_GET_REQ_SRC_ID
#define NU_PDMA_GET_IDX(idx_x)            ((((rt_uint32_t)(idx_x)) & NU_PDMA_IDX_Msk) >> NU_PDMA_IDX_Pos)

struct nu_pdma_chn_cb
{
    nu_pdma_cbtype_t       m_eCBType;
    nu_pdma_cb_handler_t   m_pfnCBHandler;
    void                  *m_pvUserData;
    rt_uint32_t               m_u32Reserved;
};
typedef struct nu_pdma_chn_cb *nu_pdma_chn_cb_t;

int nu_pdma_channel_allocate(rt_int32_t i32PeripType);
rt_err_t nu_pdma_channel_free(int i32ChannID);
rt_err_t nu_pdma_callback_register(int i32ChannID, nu_pdma_chn_cb_t psChnCb);
rt_err_t nu_pdma_transfer(int i32ChannID, rt_uint32_t u32DataWidth, rt_uint32_t u32AddrSrc, rt_uint32_t u32AddrDst, rt_uint32_t i32TransferCnt, rt_uint32_t u32IdleTimeout_us);
int nu_pdma_transferred_byte_get(rt_int32_t i32ChannID, rt_int32_t i32TriggerByteLen);
void nu_pdma_channel_terminate(int i32ChannID);
nu_pdma_memctrl_t nu_pdma_channel_memctrl_get(int i32ChannID);
rt_err_t nu_pdma_channel_memctrl_set(int i32ChannID, nu_pdma_memctrl_t eMemCtrl);

nu_pdma_cb_handler_t nu_pdma_callback_hijack(int i32ChannID, nu_pdma_cbtype_t eCBType, nu_pdma_chn_cb_t psChnCb_Hijack);
rt_err_t nu_pdma_filtering_set(int i32ChannID, rt_uint32_t u32EventFilter);
rt_uint32_t nu_pdma_filtering_get(int i32ChannID);

// For scatter-gather DMA
rt_err_t nu_pdma_desc_setup(int i32ChannID, nu_pdma_desc_t dma_desc, rt_uint32_t u32DataWidth, rt_uint32_t u32AddrSrc, rt_uint32_t u32AddrDst, rt_int32_t TransferCnt, nu_pdma_desc_t next, rt_uint32_t u32BeSilent);
rt_err_t nu_pdma_sg_transfer(int i32ChannID, nu_pdma_desc_t head, rt_uint32_t u32IdleTimeout_us);
rt_err_t nu_pdma_sgtbls_allocate(int i32ChannID, nu_pdma_desc_t *ppsSgtbls, int num);
void nu_pdma_sgtbls_free(int i32ChannID, nu_pdma_desc_t *ppsSgtbls, int num);

// For memory actor
void *nu_pdma_memcpy(void *dest, void *src, unsigned int count);
rt_size_t nu_pdma_mempush(void *dest, void *src, rt_uint32_t data_width, unsigned int transfer_count);

#endif /* __DRV_PDMA_H__ */
