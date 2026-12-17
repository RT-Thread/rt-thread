/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "drv_crc.h"
#include "drv_pdma.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.crc"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define NU_CRYPTO_CRC_NAME "nu_crc"
#define CRC_32_POLY        0x04C11DB7
#define CRC_CCITT_POLY     0x00001021
#define CRC_16_POLY        0x00008005
#define CRC_8_POLY         0x00000007

/* Types / Structures ---------------------------------------------------------*/

/* Static Function Prototypes ------------------------------------------------*/
static rt_uint32_t nu_crc_run(rt_uint32_t u32OpMode,
                              rt_uint32_t u32Seed,
                              rt_uint32_t u32Attr,
                              rt_uint8_t *pu8InData,
                              rt_uint32_t u32DataLen);

/* Static Variables ----------------------------------------------------------*/
static struct rt_mutex s_CRC_mutex;

/* Functions Implementation --------------------------------------------------*/
#if defined(NU_CRC_USE_DEDICATED_DMA)
void CRC_IRQHandler(void)
{
    rt_uint32_t u32CRCDMAStatus;

    /* enter interrupt */
    rt_interrupt_enter();

    u32CRCDMAStatus = CRC_GET_DMA_STATUS(CRC);
    CRC->DMASTS = u32CRCDMAStatus;

    /* leave interrupt */
    rt_interrupt_leave();
}
#endif

/**
 * @brief  Run CRC calculation on input data buffer.
 * @param  u32OpMode: CRC operation mode (CRC_32, CRC_CCITT, etc.)
 * @param  u32Seed:   Initial CRC seed value
 * @param  u32Attr:   CRC attribute flags (reverse, etc.)
 * @param  pu8InData: Pointer to input data buffer
 * @param  u32DataLen: Length of input data in bytes
 * @return Calculated CRC checksum
 */
static rt_int32_t nu_crc_feed_words(rt_uint8_t *pu8InTempData, rt_uint32_t u32Remain)
{
    CRC->CTL = (CRC->CTL & ~CRC_CTL_DATLEN_Msk) | CRC_CPU_WDATA_32;
#if defined(NU_CRC_USE_DEDICATED_DMA)
    rt_int32_t i32Remain_WordAligned = (rt_int32_t)(u32Remain & ~0x3U);
    rt_uint32_t u32CRCDMAStatus = 0;
    rt_tick_t start_tick = rt_tick_get();

#if defined(RT_USING_CACHE)
    rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)pu8InTempData, i32Remain_WordAligned);
#endif
    CRC_DISABLE_DMA_INT(CRC);
    CRC->DMASTS = CRC_GET_DMA_STATUS(CRC);
    CRC_SET_DMA_SADDR(CRC, (rt_uint32_t)pu8InTempData);
    CRC_SET_DMA_SIZE(CRC, i32Remain_WordAligned);
    CRC_DMA_START(CRC);

    while ((u32CRCDMAStatus = CRC_GET_DMA_STATUS(CRC)) == 0)
    {
        if ((rt_tick_get() - start_tick) > rt_tick_from_millisecond(1000))
        {
            LOG_E("CRC DMA timeout");
            break;
        }
    }
    if (u32CRCDMAStatus != 0)
    {
        CRC->DMASTS = u32CRCDMAStatus;
    }

    if (u32CRCDMAStatus != CRC_DMASTS_FINISH_Msk)
    {
        LOG_E("CRC DMA failed (status=0x%08X, addr=0x%08X, len=%d)",
              u32CRCDMAStatus, (rt_uint32_t)pu8InTempData, i32Remain_WordAligned);
        return -RT_EIO;
    }
    return i32Remain_WordAligned;
#elif defined(NU_CRC_USE_PDMA)
    rt_int32_t i32DMATransCnt = (rt_int32_t)(u32Remain / 4U);
    i32DMATransCnt = nu_pdma_mempush((void *)&CRC->DAT, pu8InTempData, 32, i32DMATransCnt);
    if (i32DMATransCnt <= 0)
    {
        LOG_E("CRC PDMA transfer failed");
        return -RT_EIO;
    }
    return (i32DMATransCnt * 4);
#else
    RT_UNUSED(u32Remain);
    CRC_WRITE_DATA(CRC, *(rt_uint32_t *)pu8InTempData);
    return 4;
#endif
}

static rt_uint32_t nu_crc_run(
    rt_uint32_t u32OpMode,
    rt_uint32_t u32Seed,
    rt_uint32_t u32Attr,
    rt_uint8_t *pu8InData,
    rt_uint32_t u32DataLen)
{
    rt_uint32_t u32CalChecksum = 0;
    rt_uint32_t i = 0;
    rt_uint8_t *pu8InTempData = pu8InData;
    rt_err_t result;

    /* Take mutex to ensure exclusive access to CRC hardware */
    result = rt_mutex_take(&s_CRC_mutex, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

    /* Configure CRC controller */
    CRC_Open(u32OpMode, u32Attr, u32Seed, CRC_CPU_WDATA_8);

    while (i < u32DataLen)
    {
        if ((((uintptr_t)pu8InTempData % 4U) != 0U) || ((u32DataLen - i) < 4U))
        {
            CRC->CTL &= ~CRC_CTL_DATLEN_Msk;
            CRC_WRITE_DATA(CRC, (*pu8InTempData) & 0xFFU);
            pu8InTempData++;
            i++;
        }
        else
        {
            rt_int32_t consumed = nu_crc_feed_words(pu8InTempData, u32DataLen - i);
            if (consumed <= 0)
            {
                break;
            }
            pu8InTempData += consumed;
            i += (rt_uint32_t)consumed;
        }
    }
    u32CalChecksum = CRC_GetChecksum();

    /* Release mutex */
    result = rt_mutex_release(&s_CRC_mutex);
    RT_ASSERT(result == RT_EOK);

    return u32CalChecksum;
}

/**
 * @brief  Initialize CRC hardware and mutex.
 * @return RT_EOK on success, error code otherwise.
 */
rt_err_t nu_crc_init(void)
{
    SYS_ResetModule(CRC_RST);
    return rt_mutex_init(&s_CRC_mutex, NU_CRYPTO_CRC_NAME, RT_IPC_FLAG_PRIO);
}

/**
 * @brief  Update CRC calculation with new data.
 * @param  ctx:    Pointer to CRC context/config structure
 * @param  in:     Pointer to input data buffer
 * @param  length: Length of input data in bytes
 * @return Calculated CRC checksum
 */
rt_uint32_t nu_crc_update(struct hwcrypto_crc *ctx, const rt_uint8_t *in, rt_size_t length)
{
    rt_uint32_t u32OpMode;
    rt_uint32_t u32CRCAttr = 0;
    rt_uint32_t crc_result = 0;

    // Select CRC operation mode based on polynomial
    switch (ctx->crc_cfg.poly)
    {
    case CRC_32_POLY:
        u32OpMode = CRC_32;
        break;
    case CRC_CCITT_POLY:
        u32OpMode = CRC_CCITT;
        break;
    case CRC_16_POLY:
        u32OpMode = CRC_16;
        break;
    case CRC_8_POLY:
        u32OpMode = CRC_8;
        break;
    default:
        LOG_E("Unsupported CRC polynomial: 0x%08X", ctx->crc_cfg.poly);
        return 0;
    }

    if (ctx->crc_cfg.flags & CRC_FLAG_REFOUT)
    {
        u32CRCAttr |= CRC_CHECKSUM_RVS; // CRC Checksum Reverse
    }

    if (ctx->crc_cfg.flags & CRC_FLAG_REFIN)
    {
        u32CRCAttr |= CRC_WDATA_RVS; // CRC Write Data Reverse
    }

    // Calculate CRC checksum, using config's last value as CRC seed
    crc_result = nu_crc_run(u32OpMode, ctx->crc_cfg.last_val, u32CRCAttr, (rt_uint8_t *)in, length);

    // Update CRC result to config's last value for possible chained calls
    ctx->crc_cfg.last_val = crc_result;

    // Apply xorout (final xor value)
    return crc_result ^ ctx->crc_cfg.xorout;
}
