/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.bpwmcap"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define NU_NO_EDGE      0
#define NU_RISING_EDGE  1
#define NU_FALLING_EDGE 2
#define NU_BOTH_EDGE    3

#define STR(x)                       #x
#define XSTR(x)                      STR(x)
#define CONCAT3(a, b, c)             a##b##c
#define XCONCAT3(a, b, c)            CONCAT3(a, b, c)
#define MAKE_BPWM_CAPTURE_NAME(x, y) XSTR(XCONCAT3(bpwm, x, y))

#define MAKE_BPWM_CAPTURE_INSTANCE(x, y)          \
    {                                             \
        .m_module = {                             \
            .name = MAKE_BPWM_CAPTURE_NAME(x, y), \
            .base = BPWM##x,                      \
            .RstId = BPWM##x##_RST,               \
            .ModId = BPWM##x##_MODULE,            \
            .eIRQn = BPWM##x##_IRQn,              \
        },                                        \
    },

#define FOR_EACH_BPWM_CHANNEL(x)      \
    MAKE_BPWM_CAPTURE_INSTANCE(x, i0) \
    MAKE_BPWM_CAPTURE_INSTANCE(x, i1) \
    MAKE_BPWM_CAPTURE_INSTANCE(x, i2) \
    MAKE_BPWM_CAPTURE_INSTANCE(x, i3) \
    MAKE_BPWM_CAPTURE_INSTANCE(x, i4) \
    MAKE_BPWM_CAPTURE_INSTANCE(x, i5)

#define MAKE_BPWM_CAPTURE_ISR(x)                          \
    void BPWM##x##_IRQHandler(void)                       \
    {                                                     \
        rt_interrupt_enter();                             \
        nu_bpwmcap_isr(&nu_bpwmcap_arr[BPWM##x##I0_IDX]); \
        rt_interrupt_leave();                             \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    BPWM_IDX_START = -1,
#if defined(BSP_USING_BPWM0_CAPTURE)
    BPWM0I0_IDX,
    BPWM0I1_IDX,
    BPWM0I2_IDX,
    BPWM0I3_IDX,
    BPWM0I4_IDX,
    BPWM0I5_IDX,
#endif
#if defined(BSP_USING_BPWM1_CAPTURE)
    BPWM1I0_IDX,
    BPWM1I1_IDX,
    BPWM1I2_IDX,
    BPWM1I3_IDX,
    BPWM1I4_IDX,
    BPWM1I5_IDX,
#endif
    BPWM_IDX_CNT
};

struct nu_bpwmcap
{
    struct rt_inputcapture_device parent;
    const struct nu_module m_module;
    float fUsPerTick;
    rt_uint8_t u8Channel;
    rt_uint8_t u8DummyData;
    rt_uint32_t u32CurrentRisingCnt;
    rt_uint32_t u32CurrentFallingCnt;
    rt_uint32_t u32LastRisingCnt;
    rt_uint32_t u32LastFallingCnt;
    rt_bool_t bRisingCaptured;
    rt_bool_t bFallingCaptured;
    rt_bool_t input_data_level;
};
typedef struct nu_bpwmcap *nu_bpwmcap_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_bpwmcap_open(struct rt_inputcapture_device *inputcapture);
static rt_err_t nu_bpwmcap_close(struct rt_inputcapture_device *inputcapture);
static rt_err_t nu_bpwmcap_get_pulsewidth(struct rt_inputcapture_device *inputcapture, rt_uint32_t *pulsewidth_us);
static void nu_bpwmcap_isr(nu_bpwmcap_t psNuBpwmCapBase);
static void nu_bpwmcap_reset(nu_bpwmcap_t psNuBpwmCap);
static int rt_hw_bpwmcap_init(void);

/* Static Variables ----------------------------------------------------------*/
static struct nu_bpwmcap nu_bpwmcap_arr[] = {
#if defined(BSP_USING_BPWM0_CAPTURE)
    FOR_EACH_BPWM_CHANNEL(0)
#endif
#if defined(BSP_USING_BPWM1_CAPTURE)
        FOR_EACH_BPWM_CHANNEL(1)
#endif
};

static struct rt_inputcapture_ops nu_bpwmcap_ops = {
    .init = RT_NULL,
    .open = nu_bpwmcap_open,
    .close = nu_bpwmcap_close,
    .get_pulsewidth = nu_bpwmcap_get_pulsewidth,
};

/* Functions Implementation --------------------------------------------------*/
static void nu_bpwmcap_isr(nu_bpwmcap_t psNuBpwmCapBase)
{
    int i;
    rt_uint32_t u32Status;

    for (i = 0; i < BPWM_CHANNEL_NUM; i++)
    {
        nu_bpwmcap_t psNuBpwmCap = psNuBpwmCapBase + i;

        if ((((BPWM_T *)psNuBpwmCap->m_module.base)->CAPCTL & (0x1 << i)) == 0)
        {
            continue;
        }

        u32Status = BPWM_GetCaptureIntFlag((BPWM_T *)psNuBpwmCap->m_module.base, psNuBpwmCap->u8Channel);
        switch (u32Status)
        {
        case NU_NO_EDGE:
            break;

        case NU_RISING_EDGE:
            BPWM_ClearCaptureIntFlag((BPWM_T *)psNuBpwmCap->m_module.base,
                                     psNuBpwmCap->u8Channel,
                                     BPWM_CAPTURE_INT_RISING_LATCH);
            psNuBpwmCap->u32CurrentRisingCnt = BPWM_GET_CAPTURE_RISING_DATA((BPWM_T *)psNuBpwmCap->m_module.base, psNuBpwmCap->u8Channel);
            psNuBpwmCap->bRisingCaptured = RT_TRUE;
            psNuBpwmCap->input_data_level = RT_TRUE;

            if (psNuBpwmCap->parent.ringbuff != RT_NULL)
            {
                rt_hw_inputcapture_isr(&psNuBpwmCap->parent, psNuBpwmCap->input_data_level);
            }

            break;

        case NU_FALLING_EDGE:
            BPWM_ClearCaptureIntFlag((BPWM_T *)psNuBpwmCap->m_module.base,
                                     psNuBpwmCap->u8Channel,
                                     BPWM_CAPTURE_INT_FALLING_LATCH);
            psNuBpwmCap->u32CurrentFallingCnt = BPWM_GET_CAPTURE_FALLING_DATA((BPWM_T *)psNuBpwmCap->m_module.base, psNuBpwmCap->u8Channel);
            psNuBpwmCap->bFallingCaptured = RT_TRUE;
            psNuBpwmCap->input_data_level = RT_FALSE;

            if (psNuBpwmCap->parent.ringbuff != RT_NULL)
            {
                rt_hw_inputcapture_isr(&psNuBpwmCap->parent, psNuBpwmCap->input_data_level);
            }

            break;

        case NU_BOTH_EDGE:
            BPWM_ClearCaptureIntFlag((BPWM_T *)psNuBpwmCap->m_module.base,
                                     psNuBpwmCap->u8Channel,
                                     BPWM_CAPTURE_INT_RISING_LATCH | BPWM_CAPTURE_INT_FALLING_LATCH);
            BPWM_GET_CAPTURE_FALLING_DATA((BPWM_T *)psNuBpwmCap->m_module.base, psNuBpwmCap->u8Channel);
            BPWM_GET_CAPTURE_RISING_DATA((BPWM_T *)psNuBpwmCap->m_module.base, psNuBpwmCap->u8Channel);
            break;

        default:
            break;
        }
    }
}

#if defined(BSP_USING_BPWM0_CAPTURE)
MAKE_BPWM_CAPTURE_ISR(0);
#endif
#if defined(BSP_USING_BPWM1_CAPTURE)
MAKE_BPWM_CAPTURE_ISR(1);
#endif

static rt_err_t nu_bpwmcap_get_pulsewidth(struct rt_inputcapture_device *inputcapture, rt_uint32_t *pulsewidth_us)
{
    rt_err_t ret = RT_EOK;
    float fTempCnt;
    nu_bpwmcap_t psNuBpwmCap = (nu_bpwmcap_t)inputcapture;

    RT_ASSERT(inputcapture);

    if (psNuBpwmCap->bFallingCaptured)
    {
        if (psNuBpwmCap->u32CurrentFallingCnt >= psNuBpwmCap->u32LastRisingCnt)
        {
            fTempCnt = (float)(psNuBpwmCap->u32CurrentFallingCnt - psNuBpwmCap->u32LastRisingCnt);
        }
        else /* Overrun case */
        {
            fTempCnt = (float)(psNuBpwmCap->u32CurrentFallingCnt + (0x10000U - psNuBpwmCap->u32LastRisingCnt));
        }

        *pulsewidth_us = (rt_uint32_t)(fTempCnt * psNuBpwmCap->fUsPerTick);
        psNuBpwmCap->u32LastFallingCnt = psNuBpwmCap->u32CurrentFallingCnt;
        psNuBpwmCap->u32CurrentFallingCnt = 0;
        psNuBpwmCap->bFallingCaptured = RT_FALSE;
    }
    else if (psNuBpwmCap->bRisingCaptured)
    {
        if (psNuBpwmCap->u32CurrentRisingCnt >= psNuBpwmCap->u32LastFallingCnt)
        {
            fTempCnt = (float)(psNuBpwmCap->u32CurrentRisingCnt - psNuBpwmCap->u32LastFallingCnt);
        }
        else /* Overrun case */
        {
            fTempCnt = (float)(psNuBpwmCap->u32CurrentRisingCnt + (0x10000U - psNuBpwmCap->u32LastFallingCnt));
        }

        *pulsewidth_us = (rt_uint32_t)(fTempCnt * psNuBpwmCap->fUsPerTick);
        psNuBpwmCap->u32LastRisingCnt = psNuBpwmCap->u32CurrentRisingCnt;
        psNuBpwmCap->u32CurrentRisingCnt = 0;
        psNuBpwmCap->bRisingCaptured = RT_FALSE;
    }
    else
    {
        ret = -RT_ERROR;
    }
    return ret;
}

static void nu_bpwmcap_reset(nu_bpwmcap_t psNuBpwmCap)
{
    psNuBpwmCap->u8DummyData = 0;
    psNuBpwmCap->u32CurrentFallingCnt = 0;
    psNuBpwmCap->u32CurrentRisingCnt = 0;
    psNuBpwmCap->u32LastRisingCnt = 0;
    psNuBpwmCap->u32LastFallingCnt = 0;
    psNuBpwmCap->bRisingCaptured = RT_FALSE;
    psNuBpwmCap->bFallingCaptured = RT_FALSE;
}

static rt_err_t nu_bpwmcap_open(struct rt_inputcapture_device *inputcapture)
{
    nu_bpwmcap_t psNuBpwmCap = (nu_bpwmcap_t)inputcapture;

    RT_ASSERT(inputcapture);

    nu_bpwmcap_reset(psNuBpwmCap);

    /* Set capture time as 500 nano second */
    psNuBpwmCap->fUsPerTick = (float)BPWM_ConfigCaptureChannel((BPWM_T *)psNuBpwmCap->m_module.base, psNuBpwmCap->u8Channel, 500, 0) / 1000;

    /* Set counter type as up count */
    BPWM_SET_ALIGNED_TYPE((BPWM_T *)psNuBpwmCap->m_module.base, (0x1 << psNuBpwmCap->u8Channel), BPWM_UP_COUNTER);

    /* Enable BPWM Timer */
    BPWM_Start((BPWM_T *)psNuBpwmCap->m_module.base, (0x1 << psNuBpwmCap->u8Channel));

    /* Enable capture rising/falling edge interrupt */
    BPWM_EnableCaptureInt((BPWM_T *)psNuBpwmCap->m_module.base,
                          psNuBpwmCap->u8Channel,
                          BPWM_CAPTURE_INT_FALLING_LATCH | BPWM_CAPTURE_INT_RISING_LATCH);

    /* Enable Capture Function for BPWM */
    BPWM_EnableCapture((BPWM_T *)psNuBpwmCap->m_module.base, 0x1 << psNuBpwmCap->u8Channel);

    /* Enable BPWM NVIC interrupt */
    if ((((BPWM_T *)psNuBpwmCap->m_module.base)->CAPCTL & ((0x1 << BPWM_CHANNEL_NUM) - 1)) != 0u)
    {
        NVIC_EnableIRQ(psNuBpwmCap->m_module.eIRQn);
    }

    return RT_EOK;
}

static rt_err_t nu_bpwmcap_close(struct rt_inputcapture_device *inputcapture)
{
    nu_bpwmcap_t psNuBpwmCap = (nu_bpwmcap_t)inputcapture;

    RT_ASSERT(inputcapture);

    /* Disable capture rising/falling edge interrupt */
    BPWM_DisableCaptureInt((BPWM_T *)psNuBpwmCap->m_module.base,
                           psNuBpwmCap->u8Channel,
                           BPWM_CAPTURE_INT_FALLING_LATCH | BPWM_CAPTURE_INT_RISING_LATCH);

    /* Enable Capture Function for BPWM */
    BPWM_DisableCapture((BPWM_T *)psNuBpwmCap->m_module.base, 0x1 << psNuBpwmCap->u8Channel);

    /* Clear Capture Interrupt flag for BPWM */
    BPWM_ClearCaptureIntFlag((BPWM_T *)psNuBpwmCap->m_module.base,
                             psNuBpwmCap->u8Channel,
                             BPWM_CAPTURE_INT_RISING_LATCH | BPWM_CAPTURE_INT_FALLING_LATCH);

    /* Stop BPWM Timer & disable NVIC only when all capture channels are inactive */
    if ((((BPWM_T *)psNuBpwmCap->m_module.base)->CAPCTL & ((0x1U << BPWM_CHANNEL_NUM) - 1U)) == 0u)
    {
        BPWM_Stop((BPWM_T *)psNuBpwmCap->m_module.base, (0x1U << psNuBpwmCap->u8Channel));
        NVIC_DisableIRQ(psNuBpwmCap->m_module.eIRQn);
    }

    nu_bpwmcap_reset(psNuBpwmCap);

    return RT_EOK;
}

static int rt_hw_bpwmcap_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (BPWM_IDX_START + 1); i < BPWM_IDX_CNT; i++)
    {
        nu_bpwmcap_t psNuBpwmCap = &nu_bpwmcap_arr[i];

        psNuBpwmCap->u8Channel = i % BPWM_CHANNEL_NUM;
        psNuBpwmCap->parent.ops = &nu_bpwmcap_ops;
        nu_bpwmcap_reset(psNuBpwmCap);

        if ((psNuBpwmCap->u8Channel % BPWM_CHANNEL_NUM) == 0)
        {
            /* Enable bpwm module */
            CLK_EnableModuleClock(psNuBpwmCap->m_module.ModId);
            SYS_ResetModule(psNuBpwmCap->m_module.RstId);
        }
        ret = rt_device_inputcapture_register(&psNuBpwmCap->parent, psNuBpwmCap->m_module.name, psNuBpwmCap);
        RT_ASSERT(ret == RT_EOK);
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_bpwmcap_init);
