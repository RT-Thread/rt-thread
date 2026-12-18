/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_eqei.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.eqei"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define DEFINE_NU_EQEI(_idx)              \
    {                                     \
        .m_module = {                     \
            .name = "eqei" #_idx,         \
            .base = EQEI##_idx,           \
            .eIRQn = EQEI##_idx##_IRQn,   \
            .RstId = EQEI##_idx##_RST,    \
            .ModId = EQEI##_idx##_MODULE, \
        },                                \
        .max_cntval = 1000,               \
        .cmp_val = 100,                   \
    }

#define DEFINE_EQEI_IRQ_HANDLER(_idx)                        \
    void EQEI##_idx##_IRQHandler(void)                       \
    {                                                        \
        rt_interrupt_enter();                                \
                                                             \
        nu_eqei_isr((void *)&nu_eqei_arr[EQEI##_idx##_IDX]); \
                                                             \
        rt_interrupt_leave();                                \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    EQEI_START = -1,
#if defined(BSP_USING_EQEI0)
    EQEI0_IDX,
#endif
#if defined(BSP_USING_EQEI1)
    EQEI1_IDX,
#endif
#if defined(BSP_USING_EQEI2)
    EQEI2_IDX,
#endif
#if defined(BSP_USING_EQEI3)
    EQEI3_IDX,
#endif
    EQEI_CNT
};

struct nu_qei
{
    struct rt_pulse_encoder_device dev;
    const struct nu_module m_module;

    rt_uint32_t max_cntval;
    rt_uint32_t cmp_val;
    volatile rt_uint8_t qei_flag;
};
typedef struct nu_qei *nu_eqei_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_uint32_t nu_eqei_type(struct rt_pulse_encoder_device *pulse_encoder);
static rt_err_t nu_eqei_init(struct rt_pulse_encoder_device *pulse_encoder);
static rt_int32_t nu_eqei_get_count(struct rt_pulse_encoder_device *pulse_encoder);
static rt_err_t nu_eqei_clear_count(struct rt_pulse_encoder_device *pulse_encoder);
static rt_err_t nu_eqei_control(struct rt_pulse_encoder_device *pulse_encoder, rt_uint32_t cmd, void *args);
static void nu_eqei_isr(nu_eqei_t psNuEqei);
static int rt_hw_qei_init(void);

/* Static Variables ----------------------------------------------------------*/
static struct nu_qei nu_eqei_arr[] = {
#if defined(BSP_USING_EQEI0)
    DEFINE_NU_EQEI(0),
#endif

#if defined(BSP_USING_EQEI1)
    DEFINE_NU_EQEI(1),
#endif

#if defined(BSP_USING_EQEI2)
    DEFINE_NU_EQEI(2),
#endif

#if defined(BSP_USING_EQEI3)
    DEFINE_NU_EQEI(3),
#endif
};

static const struct rt_pulse_encoder_ops nu_eqei_ops = {
    .init = nu_eqei_init,
    .get_count = nu_eqei_get_count,
    .clear_count = nu_eqei_clear_count,
    .control = nu_eqei_control,
};

/* Functions Implementation --------------------------------------------------*/
#if defined(BSP_USING_EQEI0)
DEFINE_EQEI_IRQ_HANDLER(0)
#endif

#if defined(BSP_USING_EQEI1)
DEFINE_EQEI_IRQ_HANDLER(1)
#endif

#if defined(BSP_USING_EQEI2)
DEFINE_EQEI_IRQ_HANDLER(2)
#endif

#if defined(BSP_USING_EQEI3)
DEFINE_EQEI_IRQ_HANDLER(3)
#endif

static rt_uint32_t nu_eqei_type(struct rt_pulse_encoder_device *pulse_encoder)
{
    rt_uint32_t u32type;
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;

    RT_ASSERT(pulse_encoder != RT_NULL);

    switch (pulse_encoder->type)
    {
    case SINGLE_PHASE_PULSE_ENCODER:
        u32type = (psNuEqei->cmp_val) ? EQEI_CTL_X2_COMPARE_COUNTING_MODE : EQEI_CTL_X2_FREE_COUNTING_MODE;
        break;

    case UNKNOWN_PULSE_ENCODER_TYPE:
    case AB_PHASE_PULSE_ENCODER:
    default:
        u32type = (psNuEqei->cmp_val) ? EQEI_CTL_X4_COMPARE_COUNTING_MODE : EQEI_CTL_X4_FREE_COUNTING_MODE;
        break;
    }

    LOG_D("[%d %d %d]", pulse_encoder->type, psNuEqei->cmp_val, u32type);

    return u32type;
}

void nu_eqei_set_cmpval(rt_device_t pulse_encoder, rt_uint32_t u32val)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;

    RT_ASSERT(pulse_encoder != RT_NULL);

    psNuEqei->cmp_val = u32val;
    if (u32val > 0)
    {
        EQEI_DisableInt((EQEI_T *)psNuEqei->m_module.base, EQEI_CTL_CMPIEN_Msk);
        EQEI_SET_CNT_CMP((EQEI_T *)psNuEqei->m_module.base, u32val);
        EQEI_ENABLE_CNT_CMP((EQEI_T *)psNuEqei->m_module.base);
        EQEI_EnableInt((EQEI_T *)psNuEqei->m_module.base, EQEI_CTL_CMPIEN_Msk);
        NVIC_EnableIRQ(psNuEqei->m_module.eIRQn);
    }
    else
    {
        NVIC_DisableIRQ(psNuEqei->m_module.eIRQn);
        EQEI_DisableInt((EQEI_T *)psNuEqei->m_module.base, EQEI_CTL_CMPIEN_Msk);
        EQEI_DISABLE_CNT_CMP((EQEI_T *)psNuEqei->m_module.base);
        EQEI_SET_CNT_CMP((EQEI_T *)psNuEqei->m_module.base, 0);
    }
}

static rt_err_t nu_eqei_init(struct rt_pulse_encoder_device *pulse_encoder)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;

    RT_ASSERT(pulse_encoder != RT_NULL);

    /* enable noise filter */
    EQEI_ENABLE_NOISE_FILTER((EQEI_T *)psNuEqei->m_module.base, EQEI_CTL_NFCLKSEL_DIV2);

    /* set compare value and interrupt */
    nu_eqei_set_cmpval((rt_device_t)pulse_encoder, psNuEqei->cmp_val);

    /* set qei mode */
    EQEI_Open((EQEI_T *)psNuEqei->m_module.base, nu_eqei_type(pulse_encoder), psNuEqei->max_cntval);

    return RT_EOK;
}

static rt_int32_t nu_eqei_get_count(struct rt_pulse_encoder_device *pulse_encoder)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;
    RT_ASSERT(pulse_encoder != RT_NULL);
    return (rt_int32_t)EQEI_GET_CNT_VALUE((EQEI_T *)psNuEqei->m_module.base);
}

static rt_err_t nu_eqei_clear_count(struct rt_pulse_encoder_device *pulse_encoder)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;
    RT_ASSERT(pulse_encoder != RT_NULL);

    EQEI_Stop((EQEI_T *)psNuEqei->m_module.base);
    EQEI_SET_CNT_VALUE((EQEI_T *)psNuEqei->m_module.base, 0);
    EQEI_Start((EQEI_T *)psNuEqei->m_module.base);

    return RT_EOK;
}

static rt_err_t nu_eqei_control(struct rt_pulse_encoder_device *pulse_encoder, rt_uint32_t cmd, void *args)
{
    rt_err_t result = RT_EOK;
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;

    RT_ASSERT(pulse_encoder != RT_NULL);

    switch (cmd)
    {
    case PULSE_ENCODER_CMD_ENABLE:
        /* set compare value and interrupt */
        EQEI_Start((EQEI_T *)psNuEqei->m_module.base);
        nu_eqei_set_cmpval((rt_device_t)pulse_encoder, psNuEqei->cmp_val);
        break;
    case PULSE_ENCODER_CMD_DISABLE:
        EQEI_Stop((EQEI_T *)psNuEqei->m_module.base);
        NVIC_DisableIRQ(psNuEqei->m_module.eIRQn);
        EQEI_DisableInt((EQEI_T *)psNuEqei->m_module.base, EQEI_CTL_CMPIEN_Msk);
        EQEI_DISABLE_CNT_CMP((EQEI_T *)psNuEqei->m_module.base);
        break;
    default:
        result = -RT_ENOSYS;
        break;
    }

    return result;
}

static void nu_eqei_isr(nu_eqei_t psNuEqei)
{
    if (EQEI_GET_INT_FLAG((EQEI_T *)psNuEqei->m_module.base, EQEI_STATUS_CMPF_Msk))
    {
        psNuEqei->qei_flag = 1;
        EQEI_CLR_INT_FLAG((EQEI_T *)psNuEqei->m_module.base, EQEI_STATUS_CMPF_Msk);
    }
}

rt_int32_t nu_eqei_get_maxval(rt_device_t pulse_encoder)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;
    RT_ASSERT(pulse_encoder != RT_NULL);

    return psNuEqei->max_cntval;
}

rt_int32_t nu_eqei_get_cmpval(rt_device_t pulse_encoder)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;
    RT_ASSERT(pulse_encoder != RT_NULL);

    return psNuEqei->cmp_val;
}

rt_int32_t nu_eqei_get_type(rt_device_t pulse_encoder)
{
    RT_ASSERT(pulse_encoder != RT_NULL);
    return nu_eqei_type((struct rt_pulse_encoder_device *)pulse_encoder);
}

void nu_eqei_set_maxval_type(rt_device_t pulse_encoder, rt_uint32_t u32val, enum rt_pulse_encoder_type eType)
{
    nu_eqei_t psNuEqei = (nu_eqei_t)pulse_encoder;

    RT_ASSERT(pulse_encoder != RT_NULL);
    RT_ASSERT(eType <= AB_PHASE_PULSE_ENCODER);

    psNuEqei->dev.type = eType;
    psNuEqei->max_cntval = u32val;
    EQEI_Open((EQEI_T *)psNuEqei->m_module.base, nu_eqei_type(&psNuEqei->dev), u32val);
}

static int rt_hw_qei_init(void)
{
    int i;
    rt_err_t result = RT_EOK;

    for (i = (EQEI_START + 1); i < EQEI_CNT; i++)
    {
        nu_eqei_t psNuEqei = &nu_eqei_arr[i];

        psNuEqei->dev.type = AB_PHASE_PULSE_ENCODER;
        psNuEqei->dev.ops = &nu_eqei_ops;

        /* Enable QEI module */
        CLK_EnableModuleClock(psNuEqei->m_module.ModId);
        SYS_ResetModule(psNuEqei->m_module.RstId);

        result = rt_device_pulse_encoder_register((struct rt_pulse_encoder_device *)&nu_eqei_arr[i].dev, nu_eqei_arr[i].m_module.name, (void *)&psNuEqei->qei_flag);
        RT_ASSERT(result == RT_EOK);
    }

    return (int)result;
}

INIT_DEVICE_EXPORT(rt_hw_qei_init);
