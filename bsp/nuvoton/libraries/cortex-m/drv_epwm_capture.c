/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.epwmcap"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define STR(x)                       #x
#define XSTR(x)                      STR(x)
#define CONCAT3(a, b, c)             a##b##c
#define XCONCAT3(a, b, c)            CONCAT3(a, b, c)
#define MAKE_EPWM_CAPTURE_NAME(x, y) XSTR(XCONCAT3(epwm, x, y))

#define MAKE_EPWM_CAPTURE_INSTANCE(x, y, z)       \
    {                                             \
        .m_module = {                             \
            .name = MAKE_EPWM_CAPTURE_NAME(x, y), \
            .base = EPWM##x,                      \
            .eIRQn = EPWM##x##P##z##_IRQn,        \
            .RstId = EPWM##x##_RST,               \
            .ModId = EPWM##x##_MODULE,            \
        },                                        \
    },

#define FOR_EACH_EPWM_CHANNEL(x)         \
    MAKE_EPWM_CAPTURE_INSTANCE(x, i0, 0) \
    MAKE_EPWM_CAPTURE_INSTANCE(x, i1, 0) \
    MAKE_EPWM_CAPTURE_INSTANCE(x, i2, 1) \
    MAKE_EPWM_CAPTURE_INSTANCE(x, i3, 1) \
    MAKE_EPWM_CAPTURE_INSTANCE(x, i4, 2) \
    MAKE_EPWM_CAPTURE_INSTANCE(x, i5, 2)

#define MAKE_EPWM_ISR(x, y, z)                                    \
    void EPWM##x##P##y##_IRQHandler(void)                         \
    {                                                             \
        rt_interrupt_enter();                                     \
        nu_epwmcap_isr(&nu_epwmcap_arr[EPWM##x##I##z##_IDX]);     \
        nu_epwmcap_isr(&nu_epwmcap_arr[EPWM##x##I##z##_IDX + 1]); \
        rt_interrupt_leave();                                     \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    EPWM_IDX_START = -1,
#if defined(BSP_USING_EPWM0_CAPTURE)
    EPWM0I0_IDX,
    EPWM0I1_IDX,
    EPWM0I2_IDX,
    EPWM0I3_IDX,
    EPWM0I4_IDX,
    EPWM0I5_IDX,
#endif
#if defined(BSP_USING_EPWM1_CAPTURE)
    EPWM1I0_IDX,
    EPWM1I1_IDX,
    EPWM1I2_IDX,
    EPWM1I3_IDX,
    EPWM1I4_IDX,
    EPWM1I5_IDX,
#endif
    EPWM_IDX_CNT
};

struct nu_epwmcap
{
    struct rt_inputcapture_device parent;
    const struct nu_module m_module;

    rt_uint8_t u8Channel;
    rt_uint32_t u32CurrentRisingCnt;
    rt_uint32_t u32CurrentFallingCnt;
    rt_bool_t bRisingCaptured;
    rt_bool_t bFallingCaptured;
    rt_bool_t input_data_level;
};
typedef struct nu_epwmcap *nu_epwmcap_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_epwmcap_init(struct rt_inputcapture_device *inputcapture);
static rt_err_t nu_epwmcap_open(struct rt_inputcapture_device *inputcapture);
static rt_err_t nu_epwmcap_close(struct rt_inputcapture_device *inputcapture);
static rt_err_t nu_epwmcap_get_pulsewidth(struct rt_inputcapture_device *inputcapture, rt_uint32_t *pulsewidth_us);
static rt_err_t CalPulseWidth(nu_epwmcap_t psNuEpwmCap);
static void nu_epwmcap_isr(nu_epwmcap_t psNuEpwmCap);
static int rt_hw_epwmcap_init(void);

/* Static Variables ----------------------------------------------------------*/
static struct nu_epwmcap nu_epwmcap_arr[] = {
#if defined(BSP_USING_EPWM0_CAPTURE)
    FOR_EACH_EPWM_CHANNEL(0)
#endif
#if defined(BSP_USING_EPWM1_CAPTURE)
        FOR_EACH_EPWM_CHANNEL(1)
#endif
};

static struct rt_inputcapture_ops nu_epwmcap_ops = {
    .init = nu_epwmcap_init,
    .open = nu_epwmcap_open,
    .close = nu_epwmcap_close,
    .get_pulsewidth = nu_epwmcap_get_pulsewidth,
};

/* Functions Implementation --------------------------------------------------*/
static void nu_epwmcap_isr(nu_epwmcap_t psNuEpwmCap)
{
    if (EPWM_GetCaptureIntFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel) != 0)
    {
        /* Calculate pulse width */
        if (CalPulseWidth(psNuEpwmCap) == RT_EOK && psNuEpwmCap->parent.ringbuff != RT_NULL)
        {
            rt_hw_inputcapture_isr(&psNuEpwmCap->parent, psNuEpwmCap->input_data_level);
        }
    }
}

#if defined(BSP_USING_EPWM0_CAPTURE)
MAKE_EPWM_ISR(0, 0, 0);
MAKE_EPWM_ISR(0, 1, 2);
MAKE_EPWM_ISR(0, 2, 4);
#endif

#if defined(BSP_USING_EPWM1_CAPTURE)
MAKE_EPWM_ISR(1, 0, 0);
MAKE_EPWM_ISR(1, 1, 2);
MAKE_EPWM_ISR(1, 2, 4);
#endif

static rt_err_t CalPulseWidth(nu_epwmcap_t psNuEpwmCap)
{
    rt_bool_t bWrapAroundFlag = RT_FALSE;
    rt_uint32_t u32IntFlag;

    /* Check rising/falling capture counter is overflow or not */
    if (EPWM_GetWrapAroundFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel))
    {
        EPWM_ClearWrapAroundFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel);
        bWrapAroundFlag = RT_TRUE;
    }

    u32IntFlag = EPWM_GetCaptureIntFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel);
    if (u32IntFlag == 1U) /* Rising edge */
    {
        EPWM_ClearCaptureIntFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, EPWM_CAPTURE_INT_RISING_LATCH);

        psNuEpwmCap->u32CurrentRisingCnt = (bWrapAroundFlag ? 0x10000U : 0U) +
                                           EPWM_GET_CAPTURE_RISING_DATA((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel);
        psNuEpwmCap->bRisingCaptured = RT_TRUE;
        psNuEpwmCap->input_data_level = RT_TRUE;
    }
    else if (u32IntFlag == 2U) /* Falling edge */
    {
        EPWM_ClearCaptureIntFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, EPWM_CAPTURE_INT_FALLING_LATCH);

        psNuEpwmCap->u32CurrentFallingCnt = (bWrapAroundFlag ? 0x10000U : 0U) +
                                            EPWM_GET_CAPTURE_FALLING_DATA((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel);
        psNuEpwmCap->bFallingCaptured = RT_TRUE;
        psNuEpwmCap->input_data_level = RT_FALSE;
    }
    else /* Rising & Falling edge or spurious */
    {
        EPWM_ClearCaptureIntFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, EPWM_CAPTURE_INT_RISING_LATCH);
        EPWM_ClearCaptureIntFlag((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, EPWM_CAPTURE_INT_FALLING_LATCH);

        return -RT_ERROR;
    }

    return RT_EOK;
}

static rt_err_t nu_epwmcap_get_pulsewidth(struct rt_inputcapture_device *inputcapture, rt_uint32_t *pulsewidth_us)
{
    rt_err_t ret = RT_EOK;
    nu_epwmcap_t psNuEpwmCap = (nu_epwmcap_t)inputcapture;

    RT_ASSERT(psNuEpwmCap != RT_NULL);

    if (psNuEpwmCap->bFallingCaptured)
    {
        *pulsewidth_us = psNuEpwmCap->u32CurrentFallingCnt;
        psNuEpwmCap->u32CurrentFallingCnt = 0;
        psNuEpwmCap->bFallingCaptured = RT_FALSE;
    }
    else if (psNuEpwmCap->bRisingCaptured)
    {
        *pulsewidth_us = psNuEpwmCap->u32CurrentRisingCnt;
        psNuEpwmCap->u32CurrentRisingCnt = 0;
        psNuEpwmCap->bRisingCaptured = RT_FALSE;
    }
    else
    {
        ret = -RT_ERROR;
    }
    return ret;
}

static rt_err_t nu_epwmcap_init(struct rt_inputcapture_device *inputcapture)
{
    return RT_EOK;
}

static rt_err_t nu_epwmcap_open(struct rt_inputcapture_device *inputcapture)
{
    rt_err_t ret = RT_EOK;
    nu_epwmcap_t psNuEpwmCap = (nu_epwmcap_t)inputcapture;

    RT_ASSERT(psNuEpwmCap != RT_NULL);

    psNuEpwmCap->u32CurrentRisingCnt = 0;
    psNuEpwmCap->u32CurrentFallingCnt = 0;
    psNuEpwmCap->bRisingCaptured = RT_FALSE;
    psNuEpwmCap->bFallingCaptured = RT_FALSE;

    /* Set capture time as 1000 nanosecond */
    EPWM_ConfigCaptureChannel((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, 1000, 0);

    /* Enable capture rising/falling edge interrupt */
    EPWM_EnableCaptureInt((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, EPWM_CAPTURE_INT_FALLING_LATCH | EPWM_CAPTURE_INT_RISING_LATCH);

    /* Enable Capture Function for EPWM */
    EPWM_EnableCapture((EPWM_T *)psNuEpwmCap->m_module.base, 0x1 << psNuEpwmCap->u8Channel);

    /* Enable rising/falling capture reload */
    ((EPWM_T *)psNuEpwmCap->m_module.base)->CAPCTL |= (0x1 << (EPWM_CAPCTL_RCRLDEN0_Pos + psNuEpwmCap->u8Channel)) | (0x1 << (EPWM_CAPCTL_FCRLDEN0_Pos + psNuEpwmCap->u8Channel));

    /* Set counter type as down count */
    EPWM_SET_ALIGNED_TYPE((EPWM_T *)psNuEpwmCap->m_module.base, 0x1 << psNuEpwmCap->u8Channel, EPWM_UP_COUNTER);

    /* Enable EPWM Timer */
    EPWM_Start((EPWM_T *)psNuEpwmCap->m_module.base, 0x1 << psNuEpwmCap->u8Channel);

    /* Enable EPWMxPx interrupt. */
    NVIC_EnableIRQ(psNuEpwmCap->m_module.eIRQn);

    return ret;
}

static rt_err_t nu_epwmcap_close(struct rt_inputcapture_device *inputcapture)
{
    rt_err_t ret = RT_EOK;

    nu_epwmcap_t psNuEpwmCap = (nu_epwmcap_t)inputcapture;

    RT_ASSERT(psNuEpwmCap != RT_NULL);

    /* Disable capture rising/falling edge interrupt */
    EPWM_DisableCaptureInt((EPWM_T *)psNuEpwmCap->m_module.base, psNuEpwmCap->u8Channel, EPWM_CAPTURE_INT_FALLING_LATCH | EPWM_CAPTURE_INT_RISING_LATCH);

    /* Stop EPWM Timer */
    EPWM_ForceStop((EPWM_T *)psNuEpwmCap->m_module.base, 0x1 << psNuEpwmCap->u8Channel);

    /* Disable EPWMxPx interrupt */
    if ((((EPWM_T *)psNuEpwmCap->m_module.base)->CNTEN & (0x3 << (psNuEpwmCap->u8Channel / 2 * 2))) == 0u)
    {
        NVIC_DisableIRQ(psNuEpwmCap->m_module.eIRQn);
    }

    return ret;
}

static int rt_hw_epwmcap_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (EPWM_IDX_START + 1); i < EPWM_IDX_CNT; i++)
    {
        nu_epwmcap_t psNuEpwmCap = &nu_epwmcap_arr[i];

        psNuEpwmCap->u8Channel = i % EPWM_CHANNEL_NUM;
        psNuEpwmCap->u32CurrentRisingCnt = 0;
        psNuEpwmCap->u32CurrentFallingCnt = 0;
        psNuEpwmCap->parent.ops = &nu_epwmcap_ops;

        if ((psNuEpwmCap->u8Channel % EPWM_CHANNEL_NUM) == 0)
        {
            /* Enable epwm module */
            CLK_EnableModuleClock(psNuEpwmCap->m_module.ModId);
            SYS_ResetModule(psNuEpwmCap->m_module.RstId);
        }
        ret = rt_device_inputcapture_register(&psNuEpwmCap->parent, psNuEpwmCap->m_module.name, psNuEpwmCap);
        RT_ASSERT(ret == RT_EOK);
    }

    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_epwmcap_init);
