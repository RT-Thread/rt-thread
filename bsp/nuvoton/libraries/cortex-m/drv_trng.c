/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "drv_trng.h"
#if defined(__has_include) && __has_include("nu_trng.h")
#define NU_USE_TRNG_API         1
#include "nu_trng.h"
#else
#include "nu_rng.h"
#endif

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG                 "drv.trng"
#define DBG_TAG                 LOG_TAG
#include "drv_log.h"

#define NU_CRYPTO_TRNG_NAME     "nu_trng"

/* Types / Structures ---------------------------------------------------------*/

/* Static Function Prototypes ------------------------------------------------*/

/* Static Variables ----------------------------------------------------------*/
static struct rt_mutex s_trng_mutex;
static rt_bool_t s_trng_inited = RT_FALSE;

/* Functions Implementation --------------------------------------------------*/
rt_err_t nu_trng_init(void)
{
    rt_err_t ret;

    CLK_EnableModuleClock(TRNG_MODULE);
    SYS_ResetModule(TRNG_RST);

#if defined(NU_USE_TRNG_API)
    if (TRNG_Open() != 0)
    {
        LOG_E("TRNG_Open failed");
        return -RT_ERROR;
    }
#else
    if (RNG_Open() != 0)
    {
        LOG_E("RNG_Open failed");
        return -RT_ERROR;
    }
#endif

    if (!s_trng_inited)
    {
        ret = rt_mutex_init(&s_trng_mutex, NU_CRYPTO_TRNG_NAME, RT_IPC_FLAG_PRIO);
        if (ret != RT_EOK)
        {
            return ret;
        }
        s_trng_inited = RT_TRUE;
    }

    return RT_EOK;
}

rt_uint32_t nu_trng_rand(struct hwcrypto_rng *ctx)
{
    rt_uint32_t u32RNGValue = 0;

    RT_UNUSED(ctx);

    if (s_trng_inited)
    {
        rt_mutex_take(&s_trng_mutex, RT_WAITING_FOREVER);
    }

#if defined(NU_USE_TRNG_API)
    if (TRNG_GenWord(&u32RNGValue) != 0)
    {
        LOG_E("TRNG_GenWord failed");
    }
#else
    if (RNG_Random(&u32RNGValue, 1) <= 0)
    {
        LOG_E("RNG_Random failed");
    }
#endif

    if (s_trng_inited)
    {
        rt_mutex_release(&s_trng_mutex);
    }

    return u32RNGValue;
}
