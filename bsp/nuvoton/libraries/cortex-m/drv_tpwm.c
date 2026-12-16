/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.tpwm"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define TPWM_CHANNEL_NUM        1
#define NU_TPWM_DEVICE(tpwm) (nu_tpwm_t)(tpwm)
#define DEFINE_NU_TPWM(_idx)            \
    {                                   \
        .m_module = {                   \
            .name = "tpwm" #_idx,      \
            .base = TIMER##_idx,        \
            .RstId = TMR##_idx##_RST,   \
            .ModId = TMR##_idx##_MODULE \
        }                               \
    }


/* Types / Structures ---------------------------------------------------------*/
enum
{
    TPWM_START = -1,
#if defined(BSP_USING_TPWM0)
    TPWM0_IDX,
#endif
#if defined(BSP_USING_TPWM1)
    TPWM1_IDX,
#endif
#if defined(BSP_USING_TPWM2)
    TPWM2_IDX,
#endif
#if defined(BSP_USING_TPWM3)
    TPWM3_IDX,
#endif
#if defined(BSP_USING_TPWM4)
    TPWM4_IDX,
#endif
#if defined(BSP_USING_TPWM5)
    TPWM5_IDX,
#endif
    TPWM_CNT
};

struct nu_tpwm
{
    struct rt_device_pwm  tpwm_dev;
    const struct nu_module m_module;
    rt_uint32_t           channel_mask;
} ;

typedef struct nu_tpwm *nu_tpwm_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_tpwm_enable(struct rt_device_pwm *tpwm_dev, struct rt_pwm_configuration *tpwm_config, rt_bool_t enable);
static rt_err_t nu_tpwm_set(struct rt_device_pwm *tpwm_dev, struct rt_pwm_configuration *tpwm_config);
static rt_err_t nu_tpwm_get(struct rt_device_pwm *tpwm_dev, struct rt_pwm_configuration *tpwm_config);
static rt_err_t nu_tpwm_control(struct rt_device_pwm *tpwm_dev, int cmd, void *arg);

/* Static Variables ----------------------------------------------------------*/
static struct nu_tpwm nu_tpwm_arr [] =
{
#if defined(BSP_USING_TPWM0)
    DEFINE_NU_TPWM(0),
#endif
#if defined(BSP_USING_TPWM1)
    DEFINE_NU_TPWM(1),
#endif
#if defined(BSP_USING_TPWM2)
    DEFINE_NU_TPWM(2),
#endif
#if defined(BSP_USING_TPWM3)
    DEFINE_NU_TPWM(3),
#endif
#if defined(BSP_USING_TPWM4)
    DEFINE_NU_TPWM(4),
#endif
#if defined(BSP_USING_TPWM5)
    DEFINE_NU_TPWM(5),
#endif
};

static struct rt_pwm_ops nu_tpwm_ops =
{
    nu_tpwm_control
};

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_tpwm_enable(struct rt_device_pwm *tpwm_dev, struct rt_pwm_configuration *tpwm_config, rt_bool_t enable)
{
    rt_err_t result = RT_EOK;
    rt_uint32_t tpwm_channel = tpwm_config->channel;
    nu_tpwm_t psNuTPWM = NU_TPWM_DEVICE(tpwm_dev->parent.user_data);

    if (enable == RT_TRUE)
    {
        if (psNuTPWM->channel_mask == 0)
        {
            TPWM_START_COUNTER((TIMER_T *)psNuTPWM->m_module.base);
        }
        psNuTPWM->channel_mask |= (1 << tpwm_channel);
        TPWM_ENABLE_OUTPUT((TIMER_T *)psNuTPWM->m_module.base, psNuTPWM->channel_mask);
    }
    else
    {
        psNuTPWM->channel_mask &= ~(1 << tpwm_channel);
        TPWM_ENABLE_OUTPUT((TIMER_T *)psNuTPWM->m_module.base, psNuTPWM->channel_mask);
        if (psNuTPWM->channel_mask == 0)
        {
            TPWM_STOP_COUNTER((TIMER_T *)psNuTPWM->m_module.base);
        }
    }

    return result;
}

static rt_err_t nu_tpwm_set(struct rt_device_pwm *tpwm_dev, struct rt_pwm_configuration *tpwm_config)
{
    rt_uint32_t tpwm_freq, tpwm_dutycycle;
    rt_uint32_t tpwm_period = tpwm_config->period;
    rt_uint32_t tpwm_pulse = tpwm_config->pulse;
    nu_tpwm_t psNuTPWM = NU_TPWM_DEVICE(tpwm_dev->parent.user_data);

    if (tpwm_period == 0U || tpwm_period > 1000000000U || tpwm_pulse > tpwm_period)
    {
        return -RT_EINVAL;
    }

    tpwm_freq = 1000000000U / tpwm_period;
    tpwm_dutycycle = (rt_uint32_t)(((rt_uint64_t)tpwm_pulse * 100ULL) / tpwm_period);

    TPWM_ConfigOutputFreqAndDuty((TIMER_T *)psNuTPWM->m_module.base, tpwm_freq, tpwm_dutycycle);

    return RT_EOK;
}

static rt_err_t nu_tpwm_get(struct rt_device_pwm *tpwm_dev, struct rt_pwm_configuration *tpwm_config)
{
    rt_uint32_t u32TPWMClockFreq;

    nu_tpwm_t psNuTPWM = NU_TPWM_DEVICE(tpwm_dev->parent.user_data);
    rt_uint32_t tpwm_prescale = TPWM_GET_PRESCALER((TIMER_T *)psNuTPWM->m_module.base);
    rt_uint32_t tpwm_period = TPWM_GET_PERIOD((TIMER_T *)psNuTPWM->m_module.base);
    rt_uint32_t tpwm_pulse = TPWM_GET_CMPDAT((TIMER_T *)psNuTPWM->m_module.base);

    u32TPWMClockFreq = TIMER_GetModuleClock((TIMER_T *)psNuTPWM->m_module.base);
    if (u32TPWMClockFreq == 0U)
    {
        return -RT_ERROR;
    }

    tpwm_config->period = (rt_uint32_t)(((rt_uint64_t)(tpwm_prescale + 1U) * (rt_uint64_t)(tpwm_period + 1U) * 1000000000ULL) / u32TPWMClockFreq);
    tpwm_config->pulse = (rt_uint32_t)(((rt_uint64_t)(tpwm_prescale + 1U) * (rt_uint64_t)tpwm_pulse * 1000000000ULL) / u32TPWMClockFreq);

    LOG_I("%s %d %d %d", psNuTPWM->m_module.name, tpwm_config->channel, tpwm_config->period, tpwm_config->pulse);

    return RT_EOK;
}

static rt_err_t nu_tpwm_control(struct rt_device_pwm *tpwm_dev, int cmd, void *arg)
{
    struct rt_pwm_configuration *tpwm_config = (struct rt_pwm_configuration *)arg;

    RT_ASSERT(tpwm_dev != RT_NULL);
    RT_ASSERT(tpwm_config != RT_NULL);

    nu_tpwm_t psNuTPWM = NU_TPWM_DEVICE(tpwm_dev->parent.user_data);
    RT_ASSERT(psNuTPWM != RT_NULL);
    RT_ASSERT(psNuTPWM->m_module.base != RT_NULL);

    if ((rt_uint32_t)tpwm_config->channel >= TPWM_CHANNEL_NUM)
        return -RT_EINVAL;

    switch (cmd)
    {
    case PWM_CMD_ENABLE:
        return nu_tpwm_enable(tpwm_dev, tpwm_config, RT_TRUE);
    case PWM_CMD_DISABLE:
        return nu_tpwm_enable(tpwm_dev, tpwm_config, RT_FALSE);
    case PWM_CMD_SET:
        return nu_tpwm_set(tpwm_dev, tpwm_config);
    case PWM_CMD_GET:
        return nu_tpwm_get(tpwm_dev, tpwm_config);
    default:
        break;
    }
    return -(RT_EINVAL);
}

int rt_hw_tpwm_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;
    for (i = (TPWM_START + 1); i < TPWM_CNT; i++)
    {
        nu_tpwm_arr[i].channel_mask = 0;

        CLK_EnableModuleClock(nu_tpwm_arr[i].m_module.ModId);

        SYS_ResetModule(nu_tpwm_arr[i].m_module.RstId);

        TPWM_ENABLE_PWM_MODE((TIMER_T *)nu_tpwm_arr[i].m_module.base);

        /* Register RT PWM device. */
        ret = rt_device_pwm_register(&nu_tpwm_arr[i].tpwm_dev, nu_tpwm_arr[i].m_module.name, &nu_tpwm_ops, &nu_tpwm_arr[i]);
        RT_ASSERT(ret == RT_EOK);
    }
    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_tpwm_init);
