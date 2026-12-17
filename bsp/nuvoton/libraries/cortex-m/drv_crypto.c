/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "board.h"

#if defined(BSP_USING_TRNG)
#include "drv_trng.h"
#endif

#if defined(BSP_USING_CRC)
#include "drv_crc.h"
#endif

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.crypto"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

/* Types / Structures ---------------------------------------------------------*/
#if defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2)
typedef struct
{
    rt_uint8_t *pu8SHATempBuf;
    rt_uint32_t u32SHATempBufLen;
    rt_uint32_t u32DMAMode;
    rt_uint32_t u32BlockSize;
} S_SHA_CONTEXT;
#endif

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_hwcrypto_create(struct rt_hwcrypto_ctx *ctx);
static void nu_hwcrypto_destroy(struct rt_hwcrypto_ctx *ctx);
static rt_err_t nu_hwcrypto_clone(struct rt_hwcrypto_ctx *des, const struct rt_hwcrypto_ctx *src);
static void nu_hwcrypto_reset(struct rt_hwcrypto_ctx *ctx);

/* Static Variables ----------------------------------------------------------*/
static const struct rt_hwcrypto_ops nu_hwcrypto_ops = {
    .create = nu_hwcrypto_create,
    .destroy = nu_hwcrypto_destroy,
    .copy = nu_hwcrypto_clone,
    .reset = nu_hwcrypto_reset,
};

/* Crypto engine operation ------------------------------------------------------------*/
#if defined(BSP_USING_CRYPTO)

#define NU_HWCRYPTO_AES_NAME  "nu_aes"
#define NU_HWCRYPTO_SHA_NAME  "nu_sha"
#define NU_HWCRYPTO_PRNG_NAME "nu_prng"

#if defined(RT_HWCRYPTO_USING_AES)
static struct rt_mutex s_AES_mutex;
#endif

#if defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2)
static struct rt_mutex s_SHA_mutex;
#endif

#if defined(RT_HWCRYPTO_USING_RNG)
static struct rt_mutex s_PRNG_mutex;
#endif

static rt_bool_t nu_buffer_in_sram(const void *buffer, rt_size_t length)
{
    rt_ubase_t address;
    rt_ubase_t sram_start = (rt_ubase_t)SRAM_START;
    rt_ubase_t sram_end = (rt_ubase_t)SRAM_END;

    if (buffer == RT_NULL)
    {
        return RT_FALSE;
    }

    address = (rt_ubase_t)buffer;

    if ((address < sram_start) || (address >= sram_end))
    {
        return RT_FALSE;
    }

    return length <= (rt_size_t)(sram_end - address);
}

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_crypto_init(void)
{
    rt_err_t result = RT_EOK;

    /* init cipher mutex */
#if defined(RT_HWCRYPTO_USING_AES)
    result = rt_mutex_init(&s_AES_mutex, NU_HWCRYPTO_AES_NAME, RT_IPC_FLAG_PRIO);
    RT_ASSERT(result == RT_EOK);
    AES_ENABLE_INT(CRYPTO);
#endif

#if defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2)
    result = rt_mutex_init(&s_SHA_mutex, NU_HWCRYPTO_SHA_NAME, RT_IPC_FLAG_PRIO);
    RT_ASSERT(result == RT_EOK);
    SHA_ENABLE_INT(CRYPTO);
#endif

    return result;
}

#if defined(RT_HWCRYPTO_USING_AES)
static rt_err_t nu_aes_crypt_run(
    rt_bool_t bEncrypt,
    rt_uint32_t u32OpMode,
    rt_uint8_t *pu8Key,
    rt_uint32_t u32KeySize,
    rt_uint8_t *pu8IV,
    rt_uint8_t *pu8InData,
    rt_uint8_t *pu8OutData,
    rt_uint32_t u32DataLen)
{
    rt_uint32_t au32SwapKey[8];
    rt_uint32_t au32SwapIV[4];
    rt_err_t result;

    au32SwapKey[0] = nu_get32_be(&pu8Key[0]);
    au32SwapKey[1] = nu_get32_be(&pu8Key[4]);
    au32SwapKey[2] = nu_get32_be(&pu8Key[8]);
    au32SwapKey[3] = nu_get32_be(&pu8Key[12]);

    if ((u32KeySize == AES_KEY_SIZE_192) || (u32KeySize == AES_KEY_SIZE_256))
    {
        au32SwapKey[4] = nu_get32_be(&pu8Key[16]);
        au32SwapKey[5] = nu_get32_be(&pu8Key[20]);
    }

    if (u32KeySize == AES_KEY_SIZE_256)
    {
        au32SwapKey[6] = nu_get32_be(&pu8Key[24]);
        au32SwapKey[7] = nu_get32_be(&pu8Key[28]);
    }

    au32SwapIV[0] = nu_get32_be(&pu8IV[0]);
    au32SwapIV[1] = nu_get32_be(&pu8IV[4]);
    au32SwapIV[2] = nu_get32_be(&pu8IV[8]);
    au32SwapIV[3] = nu_get32_be(&pu8IV[12]);

    result = rt_mutex_take(&s_AES_mutex, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

    //Using Channel 0
    AES_Open(CRYPTO, 0, bEncrypt, u32OpMode, u32KeySize, AES_IN_OUT_SWAP);
    AES_SetKey(CRYPTO, 0, (rt_uint32_t *)&au32SwapKey[0], u32KeySize);
    AES_SetInitVect(CRYPTO, 0, (rt_uint32_t *)au32SwapIV);

    //Setup AES DMA
    AES_SetDMATransfer(CRYPTO, 0, (rt_uint32_t)pu8InData, (rt_uint32_t)pu8OutData, u32DataLen);

#if defined(RT_USING_CACHE)
    /* Writeback data in dcache to memory before transferring. */
    {
        /* Flush Src buffer into memory. */
        if (pu8InData)
        {
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)pu8InData, (rt_int32_t)u32DataLen);
        }

        /* Flush Dst buffer into memory. */
        if (pu8OutData)
        {
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)pu8OutData, (rt_int32_t)u32DataLen);
        }
    }
#endif

    /* Clear AES interrupt status */
    AES_CLR_INT_FLAG(CRYPTO);

    /* Start AES encryption/decryption */
    AES_Start(CRYPTO, 0, CRYPTO_DMA_ONE_SHOT);

    /* Wait done with timeout */
    {
        rt_tick_t start_tick = rt_tick_get();
        while (!(CRYPTO->INTSTS & (CRYPTO_INTSTS_AESIF_Msk | CRYPTO_INTSTS_AESEIF_Msk)))
        {
            if ((rt_tick_get() - start_tick) > rt_tick_from_millisecond(1000))
            {
                LOG_E("AES timeout");
                AES_CLR_INT_FLAG(CRYPTO);
                rt_mutex_release(&s_AES_mutex);
                return -RT_ETIMEOUT;
            }
        }
    }

#if defined(RT_USING_CACHE)
    if (pu8OutData)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, (void *)pu8OutData, (rt_int32_t)u32DataLen);
    }
#endif

    rt_err_t aes_ret = RT_EOK;
    if ((u32DataLen % 16) && (CRYPTO->AES_STS & (CRYPTO_AES_STS_OUTBUFEMPTY_Msk | CRYPTO_AES_STS_INBUFEMPTY_Msk)))
    {
        LOG_W("AES WARNING - AES Data length(%d) is not enough. -> %d ", u32DataLen, RT_ALIGN(u32DataLen, 16));
    }
    else if ((CRYPTO->INTSTS & CRYPTO_INTSTS_AESEIF_Msk) || (CRYPTO->AES_STS & (CRYPTO_AES_STS_BUSERR_Msk | CRYPTO_AES_STS_CNTERR_Msk)))
    {
        LOG_E("AES ERROR - CRYPTO->INTSTS-%08x, CRYPTO->AES_STS-%08x", CRYPTO->INTSTS, CRYPTO->AES_STS);
        aes_ret = -RT_EIO;
    }

    /* Clear AES interrupt status */
    AES_CLR_INT_FLAG(CRYPTO);

    result = rt_mutex_release(&s_AES_mutex);
    RT_ASSERT(result == RT_EOK);

    return aes_ret;
}

static rt_err_t nu_aes_crypt(struct hwcrypto_symmetric *symmetric_ctx, struct hwcrypto_symmetric_info *symmetric_info)
{
    rt_uint32_t u32AESOpMode;
    rt_uint32_t u32AESKeySize;
    unsigned char *in, *out;
    unsigned char in_align_flag = 0;
    unsigned char out_align_flag = 0;
    unsigned char iv_temp[16];
    RT_ASSERT(symmetric_ctx != RT_NULL);
    RT_ASSERT(symmetric_info != RT_NULL);

    if ((symmetric_info->length == 0) || ((symmetric_info->length % 4) != 0))
    {
        return -RT_EINVAL;
    }

    //Checking key length
    if (symmetric_ctx->key_bitlen == 128)
    {
        u32AESKeySize = AES_KEY_SIZE_128;
    }
    else if (symmetric_ctx->key_bitlen == 192)
    {
        u32AESKeySize = AES_KEY_SIZE_192;
    }
    else if (symmetric_ctx->key_bitlen == 256)
    {
        u32AESKeySize = AES_KEY_SIZE_256;
    }
    else
    {
        return -RT_EINVAL;
    }

    //Select AES operation mode
    switch (symmetric_ctx->parent.type & (HWCRYPTO_MAIN_TYPE_MASK | HWCRYPTO_SUB_TYPE_MASK))
    {
    case HWCRYPTO_TYPE_AES_ECB:
        u32AESOpMode = AES_MODE_ECB;
        break;
    case HWCRYPTO_TYPE_AES_CBC:
        if ((symmetric_info->length % 16) != 0)
        {
            return -RT_EINVAL;
        }
        u32AESOpMode = AES_MODE_CBC;
        break;
    case HWCRYPTO_TYPE_AES_CFB:
        u32AESOpMode = AES_MODE_CFB;
        break;
    case HWCRYPTO_TYPE_AES_OFB:
        u32AESOpMode = AES_MODE_OFB;
        break;
    case HWCRYPTO_TYPE_AES_CTR:
        u32AESOpMode = AES_MODE_CTR;
        break;
    default:
        return -RT_ERROR;
    }

    in = (unsigned char *)symmetric_info->in;
    out = (unsigned char *)symmetric_info->out;

    //Checking in/out data buffer address not alignment or out of SRAM
    if ((((rt_ubase_t)in % RT_ALIGN_SIZE) != 0) || !nu_buffer_in_sram(in, symmetric_info->length))
    {
        in = rt_malloc_align(RT_ALIGN(symmetric_info->length, RT_ALIGN_SIZE), RT_ALIGN_SIZE);
        if (in == RT_NULL)
        {
            LOG_E("fun[%s] memory allocate %d bytes failed!", __FUNCTION__, symmetric_info->length);
            return -RT_ENOMEM;
        }

        rt_memcpy(in, symmetric_info->in, symmetric_info->length);
        in_align_flag = 1;
    }

    if ((((rt_ubase_t)out % RT_ALIGN_SIZE) != 0) || !nu_buffer_in_sram(out, symmetric_info->length))
    {
        out = rt_malloc_align(RT_ALIGN(symmetric_info->length, RT_ALIGN_SIZE), RT_ALIGN_SIZE);
        if (out == RT_NULL)
        {
            if (in_align_flag)
            {
                rt_free_align(in);
            }
            LOG_E("fun[%s] memory allocate %d bytes failed!", __FUNCTION__, symmetric_info->length);
            return -RT_ENOMEM;
        }

        out_align_flag = 1;
    }

    if ((u32AESOpMode == AES_MODE_CBC) && (symmetric_info->mode == HWCRYPTO_MODE_DECRYPT))
    {
        rt_uint32_t loop;

        loop = (symmetric_info->length - 1) / 16;
        rt_memcpy(iv_temp, in + (loop * 16), 16);
    }

    rt_err_t run_ret = nu_aes_crypt_run(symmetric_info->mode == HWCRYPTO_MODE_ENCRYPT ? TRUE : FALSE, u32AESOpMode, symmetric_ctx->key, u32AESKeySize, symmetric_ctx->iv, in, out, symmetric_info->length);

    if ((run_ret == RT_EOK) && (u32AESOpMode == AES_MODE_CBC))
    {
        if (symmetric_info->mode == HWCRYPTO_MODE_DECRYPT)
        {
            rt_memcpy(symmetric_ctx->iv, iv_temp, 16);
        }
        else
        {
            rt_uint32_t loop;

            loop = (symmetric_info->length - 1) / 16;
            rt_memcpy(symmetric_ctx->iv, out + (loop * 16), 16);
        }
    }

    if (out_align_flag)
    {
        if (run_ret == RT_EOK)
        {
            rt_memcpy(symmetric_info->out, out, symmetric_info->length);
        }
        rt_free_align(out);
    }

    if (in_align_flag)
    {
        rt_free_align(in);
    }

    return run_ret;
}

static const struct hwcrypto_symmetric_ops nu_aes_ops = {
    .crypt = nu_aes_crypt,
};
#endif /* RT_HWCRYPTO_USING_AES */

#if defined(RT_HWCRYPTO_USING_RNG)
static rt_err_t nu_prng_init(void)
{
    rt_uint32_t u32Seed;
    rt_err_t result;

    result = rt_mutex_init(&s_PRNG_mutex, NU_HWCRYPTO_PRNG_NAME, RT_IPC_FLAG_PRIO);
    if (result != RT_EOK)
    {
        return result;
    }

#if defined(NU_PRNG_USE_SEED)
    u32Seed = NU_PRNG_SEED_VALUE;
#else
    u32Seed = (rt_uint32_t)rt_tick_get();
#endif

    /* Open PRNG 128 bits. */
    PRNG_Open(CRYPTO, PRNG_KEY_SIZE_128, PRNG_SEED_RELOAD, u32Seed);

    return RT_EOK;
}

static rt_uint32_t nu_prng_rand(struct hwcrypto_rng *ctx)
{
    rt_uint32_t au32RNGValue[4] = { 0 };
    rt_err_t result;

    RT_UNUSED(ctx);

    result = rt_mutex_take(&s_PRNG_mutex, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

    PRNG_Start(CRYPTO);
    PRNG_Read(CRYPTO, &au32RNGValue[0]);

    result = rt_mutex_release(&s_PRNG_mutex);
    RT_ASSERT(result == RT_EOK);

    return au32RNGValue[0] ^ au32RNGValue[1] ^ au32RNGValue[2] ^ au32RNGValue[3];
}
#endif /* RT_HWCRYPTO_USING_RNG */

#if defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2)

static void SHABlockUpdate(rt_uint32_t u32OpMode, rt_uint32_t u32SrcAddr, rt_uint32_t u32Len, rt_uint32_t u32Mode)
{
    SHA_Open(CRYPTO, u32OpMode, SHA_IN_OUT_SWAP, 0);

    //Setup SHA DMA
    SHA_SetDMATransfer(CRYPTO, u32SrcAddr, u32Len);

    if (u32Mode == CRYPTO_DMA_FIRST)
    {
        u32Mode = CRYPTO_DMA_CONTINUE; // FIXME
        CRYPTO->HMAC_CTL |= CRYPTO_HMAC_CTL_DMAFIRST_Msk;
    }
    else
    {
        CRYPTO->HMAC_CTL &= ~CRYPTO_HMAC_CTL_DMAFIRST_Msk;
    }

#if defined(RT_USING_CACHE)
    /* Writeback data in dcache to memory before transferring. */
    /* Flush Src buffer into memory. */
    if (u32SrcAddr)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)u32SrcAddr, (rt_int32_t)u32Len);
    }
#endif

    //Start SHA
    SHA_CLR_INT_FLAG(CRYPTO);
    SHA_Start(CRYPTO, u32Mode);

    /* Wait done with timeout */
    {
        rt_tick_t start_tick = rt_tick_get();
        while (!(CRYPTO->INTSTS & (CRYPTO_INTSTS_HMACIF_Msk | CRYPTO_INTSTS_HMACEIF_Msk)))
        {
            if ((rt_tick_get() - start_tick) > rt_tick_from_millisecond(1000))
            {
                LOG_E("SHA timeout");
                break;
            }
        }
    }

    if (CRYPTO->INTSTS & (CRYPTO_INTSTS_HMACEIF_Msk) || (CRYPTO->HMAC_STS & (CRYPTO_HMAC_STS_DMAERR_Msk)))
    {
        LOG_E("SHA ERROR - CRYPTO->INTSTS-%08x, CRYPTO->HMAC_STS-%08x", CRYPTO->INTSTS, CRYPTO->HMAC_STS);
    }

    /* Clear SHA interrupt status */
    SHA_CLR_INT_FLAG(CRYPTO);
}

static rt_err_t nu_sha_hash_run(
    S_SHA_CONTEXT *psSHACtx,
    rt_uint32_t u32OpMode,
    rt_uint8_t *pu8InData,
    rt_uint32_t u32DataLen)
{
    rt_err_t result;

    RT_ASSERT(psSHACtx != RT_NULL);
    RT_ASSERT(pu8InData != RT_NULL);

    result = rt_mutex_take(&s_SHA_mutex, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

    rt_uint8_t *pu8SrcAddr = (rt_uint8_t *)pu8InData;
    rt_uint32_t u32CopyLen = 0;

    while ((psSHACtx->u32SHATempBufLen + u32DataLen) > psSHACtx->u32BlockSize)
    {
        if (psSHACtx->pu8SHATempBuf)
        {
            if (psSHACtx->u32SHATempBufLen == psSHACtx->u32BlockSize)
            {
                //Trigger SHA block update
                SHABlockUpdate(u32OpMode, (rt_uint32_t)psSHACtx->pu8SHATempBuf, psSHACtx->u32BlockSize, psSHACtx->u32DMAMode);
                psSHACtx->u32DMAMode = CRYPTO_DMA_CONTINUE;
                //free SHATempBuff
                rt_free_align(psSHACtx->pu8SHATempBuf);
                psSHACtx->pu8SHATempBuf = RT_NULL;
                psSHACtx->u32SHATempBufLen = 0;
                continue;
            }
            else
            {
                u32CopyLen = psSHACtx->u32BlockSize - psSHACtx->u32SHATempBufLen;
                if (u32DataLen < u32CopyLen)
                {
                    u32CopyLen = u32DataLen;
                }
                rt_memcpy(psSHACtx->pu8SHATempBuf + psSHACtx->u32SHATempBufLen, pu8SrcAddr, u32CopyLen);
                psSHACtx->u32SHATempBufLen += u32CopyLen;
                pu8SrcAddr += u32CopyLen;
                u32DataLen -= u32CopyLen;
                continue;
            }
        }

        if ((rt_uint32_t)pu8SrcAddr & 3) //address not aligned 4
        {
            psSHACtx->pu8SHATempBuf = rt_malloc_align(psSHACtx->u32BlockSize, 32);

            if (psSHACtx->pu8SHATempBuf == RT_NULL)
            {
                LOG_E("fun[%s] memory allocate %d bytes failed!", __FUNCTION__, psSHACtx->u32BlockSize);
                result = rt_mutex_release(&s_SHA_mutex);
                RT_ASSERT(result == RT_EOK);
                return -RT_ENOMEM;
            }

            rt_memcpy(psSHACtx->pu8SHATempBuf, pu8SrcAddr, psSHACtx->u32BlockSize);
            psSHACtx->u32SHATempBufLen = psSHACtx->u32BlockSize;
            pu8SrcAddr += psSHACtx->u32BlockSize;
            u32DataLen -= psSHACtx->u32BlockSize;
            continue;
        }

        //Trigger SHA block update
        SHABlockUpdate(u32OpMode, (rt_uint32_t)pu8SrcAddr, psSHACtx->u32BlockSize, psSHACtx->u32DMAMode);
        psSHACtx->u32DMAMode = CRYPTO_DMA_CONTINUE;

        pu8SrcAddr += psSHACtx->u32BlockSize;
        u32DataLen -= psSHACtx->u32BlockSize;
    }

    if (u32DataLen)
    {
        if (psSHACtx->pu8SHATempBuf == RT_NULL)
        {
            psSHACtx->pu8SHATempBuf = rt_malloc_align(psSHACtx->u32BlockSize, 32);

            if (psSHACtx->pu8SHATempBuf == RT_NULL)
            {
                LOG_E("fun[%s] memory allocate %d bytes failed!", __FUNCTION__, psSHACtx->u32BlockSize);
                result = rt_mutex_release(&s_SHA_mutex);
                RT_ASSERT(result == RT_EOK);
                return -RT_ENOMEM;
            }

            psSHACtx->u32SHATempBufLen = 0;
        }

        rt_memcpy(psSHACtx->pu8SHATempBuf + psSHACtx->u32SHATempBufLen, pu8SrcAddr, u32DataLen);
        psSHACtx->u32SHATempBufLen += u32DataLen;
    }

    result = rt_mutex_release(&s_SHA_mutex);
    RT_ASSERT(result == RT_EOK);

    return RT_EOK;
}

static rt_err_t nu_sha_update(struct hwcrypto_hash *hash_ctx, const rt_uint8_t *in, rt_size_t length)
{
    rt_uint32_t u32SHAOpMode;
    unsigned char *nu_in;
    unsigned char in_align_flag = 0;
    RT_ASSERT(hash_ctx != RT_NULL);
    RT_ASSERT(in != RT_NULL);

    //Select SHA operation mode
    switch (hash_ctx->parent.type & (HWCRYPTO_MAIN_TYPE_MASK | HWCRYPTO_SUB_TYPE_MASK))
    {
    case HWCRYPTO_TYPE_SHA1:
        u32SHAOpMode = SHA_MODE_SHA1;
        break;
    case HWCRYPTO_TYPE_SHA224:
        u32SHAOpMode = SHA_MODE_SHA224;
        break;
    case HWCRYPTO_TYPE_SHA256:
        u32SHAOpMode = SHA_MODE_SHA256;
        break;
    case HWCRYPTO_TYPE_SHA384:
        u32SHAOpMode = SHA_MODE_SHA384;
        break;
    case HWCRYPTO_TYPE_SHA512:
        u32SHAOpMode = SHA_MODE_SHA512;
        break;
    default:
        return -RT_ERROR;
    }

    nu_in = (unsigned char *)in;

    //Checking in data buffer address not alignment or out of SRAM
    if ((((rt_ubase_t)nu_in % 4) != 0) || !nu_buffer_in_sram(nu_in, length))
    {
        nu_in = rt_malloc_align(length, 32);
        if (nu_in == RT_NULL)
        {
            LOG_E("fun[%s] memory allocate %d bytes failed!", __FUNCTION__, length);
            return -RT_ENOMEM;
        }

        rt_memcpy(nu_in, in, length);
        in_align_flag = 1;
    }

    rt_err_t run_ret = nu_sha_hash_run(hash_ctx->parent.contex, u32SHAOpMode, nu_in, length);

    if (in_align_flag)
    {
        rt_free_align(nu_in);
    }

    return run_ret;
}

static rt_err_t nu_sha_finish(struct hwcrypto_hash *hash_ctx, rt_uint8_t *out, rt_size_t length)
{
    unsigned char *nu_out;
    unsigned char out_align_flag = 0;
    rt_uint32_t u32SHAOpMode;
    S_SHA_CONTEXT *psSHACtx = RT_NULL;
    rt_err_t result;
    RT_ASSERT(hash_ctx != RT_NULL);
    RT_ASSERT(out != RT_NULL);

    psSHACtx = hash_ctx->parent.contex;
    if (psSHACtx == RT_NULL)
    {
        return -RT_EINVAL;
    }

    //Check SHA Hash value buffer length (in bytes)
    switch (hash_ctx->parent.type & (HWCRYPTO_MAIN_TYPE_MASK | HWCRYPTO_SUB_TYPE_MASK))
    {
    case HWCRYPTO_TYPE_SHA1:
        u32SHAOpMode = SHA_MODE_SHA1;
        if (length < 20UL)
        {
            return -RT_EINVAL;
        }
        break;
    case HWCRYPTO_TYPE_SHA224:
        u32SHAOpMode = SHA_MODE_SHA224;
        if (length < 28UL)
        {
            return -RT_EINVAL;
        }
        break;
    case HWCRYPTO_TYPE_SHA256:
        u32SHAOpMode = SHA_MODE_SHA256;
        if (length < 32UL)
        {
            return -RT_EINVAL;
        }
        break;
    case HWCRYPTO_TYPE_SHA384:
        u32SHAOpMode = SHA_MODE_SHA384;
        if (length < 48UL)
        {
            return -RT_EINVAL;
        }
        break;
    case HWCRYPTO_TYPE_SHA512:
        u32SHAOpMode = SHA_MODE_SHA512;
        if (length < 64UL)
        {
            return -RT_EINVAL;
        }
        break;
    default:
        return -RT_ERROR;
    }

    nu_out = (unsigned char *)out;

    //Checking out data buffer address alignment or not
    if (((rt_ubase_t)nu_out % 4) != 0)
    {
        nu_out = rt_malloc_align(length, 32);
        if (nu_out == RT_NULL)
        {
            LOG_E("fun[%s] memory allocate %d bytes failed!", __FUNCTION__, length);
            return -RT_ENOMEM;
        }

        out_align_flag = 1;
    }

    result = rt_mutex_take(&s_SHA_mutex, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

    if (psSHACtx->pu8SHATempBuf)
    {
        if (psSHACtx->u32DMAMode == CRYPTO_DMA_FIRST)
        {
            SHABlockUpdate(u32SHAOpMode, (rt_uint32_t)psSHACtx->pu8SHATempBuf, psSHACtx->u32SHATempBufLen, CRYPTO_DMA_ONE_SHOT);
        }
        else
        {
            SHABlockUpdate(u32SHAOpMode, (rt_uint32_t)psSHACtx->pu8SHATempBuf, psSHACtx->u32SHATempBufLen, CRYPTO_DMA_LAST);
        }

        //free SHATempBuf
        rt_free_align(psSHACtx->pu8SHATempBuf);
        psSHACtx->pu8SHATempBuf = RT_NULL;
        psSHACtx->u32SHATempBufLen = 0;
    }
    else
    {
        rt_uint32_t mode = (psSHACtx->u32DMAMode == CRYPTO_DMA_FIRST) ? CRYPTO_DMA_ONE_SHOT : CRYPTO_DMA_LAST;
        SHABlockUpdate(u32SHAOpMode, (rt_uint32_t)RT_NULL, 0, mode);
    }

    SHA_Read(CRYPTO, (rt_uint32_t *)nu_out);

    result = rt_mutex_release(&s_SHA_mutex);
    RT_ASSERT(result == RT_EOK);

    if (out_align_flag)
    {
        rt_memcpy(out, nu_out, length);
        rt_free_align(nu_out);
    }

    return RT_EOK;
}

static const struct hwcrypto_hash_ops nu_sha_ops = {
    .update = nu_sha_update,
    .finish = nu_sha_finish,
};

#endif

#endif /* defined(BSP_USING_CRYPTO) */

/* CRC operation ------------------------------------------------------------*/
#if defined(RT_HWCRYPTO_USING_CRC)
static const struct hwcrypto_crc_ops nu_crc_ops = {
    .update = nu_crc_update,
};
#endif /* defined(RT_HWCRYPTO_USING_CRC) */

#if defined(RT_HWCRYPTO_USING_RNG)
/* RNG operation ------------------------------------------------------------*/
static struct hwcrypto_rng_ops nu_rng_ops;
#endif

/* Register crypto interface ----------------------------------------------------------*/
static rt_err_t nu_hwcrypto_create(struct rt_hwcrypto_ctx *ctx)
{
    rt_err_t res = RT_EOK;
    RT_ASSERT(ctx != RT_NULL);

    switch (ctx->type & HWCRYPTO_MAIN_TYPE_MASK)
    {
#if defined(RT_HWCRYPTO_USING_RNG)
    case HWCRYPTO_TYPE_RNG:
    {
        ctx->contex = RT_NULL;
        //Setup RNG operation
        ((struct hwcrypto_rng *)ctx)->ops = &nu_rng_ops;
        break;
    }
#endif /* RT_HWCRYPTO_USING_RNG */

#if defined(RT_HWCRYPTO_USING_CRC)
    case HWCRYPTO_TYPE_CRC:
    {
        ctx->contex = RT_NULL;
        //Setup CRC operation
        ((struct hwcrypto_crc *)ctx)->ops = &nu_crc_ops;
        break;
    }
#endif

#if defined(RT_HWCRYPTO_USING_AES)
    case HWCRYPTO_TYPE_AES:
    {
        ctx->contex = RT_NULL;
        //Setup AES operation
        ((struct hwcrypto_symmetric *)ctx)->ops = &nu_aes_ops;
        break;
    }
#endif

#if defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2)

    case HWCRYPTO_TYPE_SHA1:
    case HWCRYPTO_TYPE_SHA2:
    {
        ctx->contex = rt_malloc_align(sizeof(S_SHA_CONTEXT), 32);

        if (ctx->contex == RT_NULL)
        {
            return -RT_ERROR;
        }

        rt_memset(ctx->contex, 0, sizeof(S_SHA_CONTEXT));
        //Setup operation
        ((struct hwcrypto_hash *)ctx)->ops = &nu_sha_ops;
        break;
    }
#endif

    default:
        res = -RT_ERROR;
        break;
    }

    if (res == RT_EOK)
    {
        nu_hwcrypto_reset(ctx);
    }

    return res;
}

static void nu_hwcrypto_destroy(struct rt_hwcrypto_ctx *ctx)
{
    RT_ASSERT(ctx != RT_NULL);

    nu_hwcrypto_reset(ctx);
    if (ctx->contex)
    {
        rt_free_align(ctx->contex);
        ctx->contex = RT_NULL;
    }
}

static rt_err_t nu_hwcrypto_clone(struct rt_hwcrypto_ctx *des, const struct rt_hwcrypto_ctx *src)
{
    rt_err_t res = RT_EOK;
    RT_ASSERT(des != RT_NULL);
    RT_ASSERT(src != RT_NULL);

#if defined(BSP_USING_CRYPTO) && (defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2))
    if (((src->type & HWCRYPTO_MAIN_TYPE_MASK) == HWCRYPTO_TYPE_SHA1) ||
        ((src->type & HWCRYPTO_MAIN_TYPE_MASK) == HWCRYPTO_TYPE_SHA2))
    {
        if (des->contex && src->contex)
        {
            S_SHA_CONTEXT *dst_sha = (S_SHA_CONTEXT *)des->contex;
            const S_SHA_CONTEXT *src_sha = (const S_SHA_CONTEXT *)src->contex;

            nu_hwcrypto_reset(des);
            rt_memcpy(dst_sha, src_sha, sizeof(S_SHA_CONTEXT));
            dst_sha->pu8SHATempBuf = RT_NULL;

            if ((src_sha->pu8SHATempBuf != RT_NULL) && (src_sha->u32BlockSize > 0))
            {
                dst_sha->pu8SHATempBuf = rt_malloc_align(src_sha->u32BlockSize, 32);
                if (dst_sha->pu8SHATempBuf == RT_NULL)
                {
                    dst_sha->u32SHATempBufLen = 0;
                    return -RT_ENOMEM;
                }
                rt_memcpy(dst_sha->pu8SHATempBuf, src_sha->pu8SHATempBuf, src_sha->u32SHATempBufLen);
            }
            return RT_EOK;
        }
        return -RT_EINVAL;
    }
#endif
    return res;
}

static void nu_hwcrypto_reset(struct rt_hwcrypto_ctx *ctx)
{
    switch (ctx->type & HWCRYPTO_MAIN_TYPE_MASK)
    {
#if defined(BSP_USING_CRYPTO) && (defined(RT_HWCRYPTO_USING_SHA1) || defined(RT_HWCRYPTO_USING_SHA2))
    case HWCRYPTO_TYPE_SHA1:
    case HWCRYPTO_TYPE_SHA2:
    {
        S_SHA_CONTEXT *psSHACtx = (S_SHA_CONTEXT *)ctx->contex;

        if (psSHACtx == RT_NULL)
        {
            break;
        }

        if (psSHACtx->pu8SHATempBuf)
        {
            rt_free_align(psSHACtx->pu8SHATempBuf);
        }

        psSHACtx->pu8SHATempBuf = RT_NULL;
        psSHACtx->u32SHATempBufLen = 0;
        psSHACtx->u32DMAMode = CRYPTO_DMA_FIRST;

        if ((ctx->type == HWCRYPTO_TYPE_SHA384) || (ctx->type == HWCRYPTO_TYPE_SHA512))
        {
            psSHACtx->u32BlockSize = 128;
        }
        else
        {
            psSHACtx->u32BlockSize = 64;
        }
        break;
    }
#endif

    default:
        break;
    }
}

/*
 * @brief  Initialize and register the Nuvoton hardware crypto device.
 * @return 0 on success
 */
int nu_hwcrypto_device_init(void)
{
    rt_err_t result;
    static struct rt_hwcrypto_device nu_hwcrypto_dev;

    nu_hwcrypto_dev.ops = &nu_hwcrypto_ops;
    nu_hwcrypto_dev.id = 0;
    nu_hwcrypto_dev.user_data = &nu_hwcrypto_dev;

#if defined(BSP_USING_CRYPTO)
    nu_crypto_init();
#endif

#if defined(RT_HWCRYPTO_USING_CRC)
    nu_crc_init();
#endif

#if defined(RT_HWCRYPTO_USING_RNG)
#if defined(BSP_USING_TRNG)
    result = nu_trng_init();
    if (result == RT_EOK)
    {
        LOG_I("TRNG is used as default RNG.");
        nu_rng_ops.update = nu_trng_rand;
    }
    else
#endif
#if defined(BSP_USING_CRYPTO)
    {
        result = nu_prng_init();
        RT_ASSERT(result == RT_EOK);

        LOG_I("PRNG is used as default RNG.");
        nu_rng_ops.update = nu_prng_rand;
    }
#else
    {
        LOG_W("No hardware RNG available.");
    }
#endif
#endif

    // Register hardware crypto device
    result = rt_hwcrypto_register(&nu_hwcrypto_dev, RT_HWCRYPTO_DEFAULT_NAME);
    RT_ASSERT(result == RT_EOK);

    return 0;
}
INIT_DEVICE_EXPORT(nu_hwcrypto_device_init);
