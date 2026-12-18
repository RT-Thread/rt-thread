/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.epwm"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define MAKE_EPWM_NAME(x) #x
#define MAKE_EPWM_INSTANCE(x)                \
    {                                        \
        .m_module = {                        \
            .name = MAKE_EPWM_NAME(epwm##x), \
            .base = EPWM##x,                 \
            .RstId = EPWM##x##_RST,          \
            .ModId = EPWM##x##_MODULE,       \
        },                                   \
    },

/* Types / Structures ---------------------------------------------------------*/
enum
{
    EPWM_START = -1,
#if defined(BSP_USING_EPWM0)
    EPWM0_IDX,
#endif
#if defined(BSP_USING_EPWM1)
    EPWM1_IDX,
#endif
    EPWM_CNT
};

struct nu_epwm
{
    struct rt_device_pwm dev;
    const struct nu_module m_module;
};
typedef struct nu_epwm *nu_epwm_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_epwm_control(struct rt_device_pwm *device, int cmd, void *arg);
static int rt_hw_epwm_init(void);

/* Static Variables ----------------------------------------------------------*/

static struct nu_epwm nu_epwm_arr[] = {
#if defined(BSP_USING_EPWM0)
    MAKE_EPWM_INSTANCE(0)
#endif
#if defined(BSP_USING_EPWM1)
        MAKE_EPWM_INSTANCE(1)
#endif
}; /* epwm nu_epwm */

static struct rt_pwm_ops nu_epwm_ops = {
    .control = nu_epwm_control
};

/* Functions Implementation --------------------------------------------------*/

static rt_err_t nu_epwm_enable(struct rt_device_pwm *device, struct rt_pwm_configuration *configuration, rt_bool_t enable)
{
    rt_err_t result = RT_EOK;

    EPWM_T *pwm_base = (EPWM_T *)((nu_epwm_t)device)->m_module.base;
    rt_uint32_t pwm_channel = ((struct rt_pwm_configuration *)configuration)->channel;

    if (enable == RT_TRUE)
    {
        EPWM_EnableOutput(pwm_base, 1 << pwm_channel);
        EPWM_Start(pwm_base, 1 << pwm_channel);
    }
    else
    {
        EPWM_DisableOutput(pwm_base, 1 << pwm_channel);
        EPWM_ForceStop(pwm_base, 1 << pwm_channel);
    }

    return result;
}

static rt_err_t nu_epwm_set(struct rt_device_pwm *device, struct rt_pwm_configuration *configuration)
{
    rt_uint8_t pwm_channel_pair;
    rt_uint32_t pwm_freq, pwm_dutycycle;
    EPWM_T *pwm_base = (EPWM_T *)((nu_epwm_t)device)->m_module.base;
    rt_uint8_t pwm_channel = (rt_uint8_t)configuration->channel;
    rt_uint32_t pwm_period = configuration->period;
    rt_uint32_t pwm_pulse = configuration->pulse;
    rt_uint32_t pre_pwm_prescaler = EPWM_GET_PRESCALER(pwm_base, pwm_channel);

    if (pwm_period == 0U || pwm_period > 1000000000U || pwm_pulse > pwm_period)
    {
        return -RT_EINVAL;
    }

    if ((pwm_channel % 2) == 0)
    {
        pwm_channel_pair = pwm_channel + 1;
    }
    else
    {
        pwm_channel_pair = pwm_channel - 1;
    }

    pwm_freq = 1000000000U / pwm_period;
    pwm_dutycycle = (rt_uint32_t)(((rt_uint64_t)pwm_pulse * 100ULL) / pwm_period);

    EPWM_ConfigOutputChannel(pwm_base, pwm_channel, pwm_freq, pwm_dutycycle);

    if ((pre_pwm_prescaler != 0) || (EPWM_GET_CNR(pwm_base, pwm_channel_pair) != 0) || (EPWM_GET_CMR(pwm_base, pwm_channel_pair) != 0))
    {
        rt_uint32_t new_prescaler = EPWM_GET_PRESCALER(pwm_base, pwm_channel);

        if (pre_pwm_prescaler < new_prescaler)
        {
            rt_uint64_t cnr = (((rt_uint64_t)EPWM_GET_CNR(pwm_base, pwm_channel_pair) + 1ULL) * (pre_pwm_prescaler + 1ULL)) / (new_prescaler + 1ULL);
            rt_uint64_t cmr = ((rt_uint64_t)EPWM_GET_CMR(pwm_base, pwm_channel_pair) * (pre_pwm_prescaler + 1ULL)) / (new_prescaler + 1ULL);

            EPWM_SET_CNR(pwm_base, pwm_channel_pair, (cnr > 0ULL) ? (rt_uint32_t)(cnr - 1ULL) : 0U);
            EPWM_SET_CMR(pwm_base, pwm_channel_pair, (rt_uint32_t)cmr);
        }
        else if (pre_pwm_prescaler > new_prescaler)
        {
            rt_uint64_t cnr = (((rt_uint64_t)EPWM_GET_CNR(pwm_base, pwm_channel) + 1ULL) * (new_prescaler + 1ULL)) / (pre_pwm_prescaler + 1ULL);
            rt_uint64_t cmr = ((rt_uint64_t)EPWM_GET_CMR(pwm_base, pwm_channel) * (new_prescaler + 1ULL)) / (pre_pwm_prescaler + 1ULL);

            EPWM_SET_PRESCALER(pwm_base, pwm_channel, pre_pwm_prescaler);
            EPWM_SET_CNR(pwm_base, pwm_channel, (cnr > 0ULL) ? (rt_uint32_t)(cnr - 1ULL) : 0U);
            EPWM_SET_CMR(pwm_base, pwm_channel, (rt_uint32_t)cmr);
        }
    }
    return RT_EOK;
}

static rt_uint32_t nu_epwm_clksr(struct rt_device_pwm *device)
{
#if defined(EPWM1)
    if ((EPWM_T *)((nu_epwm_t)device)->m_module.base == EPWM1)
    {
        return CLK_GetPCLK1Freq();
    }
#endif
    return CLK_GetPCLK0Freq();
}

static rt_err_t nu_epwm_get(struct rt_device_pwm *device, struct rt_pwm_configuration *configuration)
{
    rt_uint32_t u32EPWMClockSrc;

    EPWM_T *pwm_base = (EPWM_T *)((nu_epwm_t)device)->m_module.base;
    rt_uint32_t pwm_channel = configuration->channel;
    rt_uint32_t pwm_prescale = EPWM_GET_PRESCALER(pwm_base, pwm_channel);
    rt_uint32_t pwm_period = EPWM_GET_CNR(pwm_base, pwm_channel);
    rt_uint32_t pwm_pulse = EPWM_GET_CMR(pwm_base, pwm_channel);

    u32EPWMClockSrc = nu_epwm_clksr(device);
    if (u32EPWMClockSrc == 0U)
    {
        return -RT_ERROR;
    }

    configuration->period = (rt_uint32_t)(((rt_uint64_t)(pwm_prescale + 1U) * (rt_uint64_t)(pwm_period + 1U) * 1000000000ULL) / u32EPWMClockSrc);
    configuration->pulse = (rt_uint32_t)(((rt_uint64_t)(pwm_prescale + 1U) * (rt_uint64_t)pwm_pulse * 1000000000ULL) / u32EPWMClockSrc);

    LOG_I("%s %d %d %d", ((nu_epwm_t)device)->m_module.name, configuration->channel, configuration->period, configuration->pulse);

    return RT_EOK;
}

static rt_err_t nu_epwm_control(struct rt_device_pwm *device, int cmd, void *arg)
{
    struct rt_pwm_configuration *configuration = (struct rt_pwm_configuration *)arg;

    RT_ASSERT(device);
    RT_ASSERT(configuration);

    if ((rt_uint32_t)configuration->channel >= EPWM_CHANNEL_NUM)
    {
        return -RT_EINVAL;
    }

    switch (cmd)
    {
    case PWM_CMD_ENABLE:
        return nu_epwm_enable(device, configuration, RT_TRUE);
    case PWM_CMD_DISABLE:
        return nu_epwm_enable(device, configuration, RT_FALSE);
    case PWM_CMD_SET:
        return nu_epwm_set(device, configuration);
    case PWM_CMD_GET:
        return nu_epwm_get(device, configuration);
    }
    return -(RT_EINVAL);
}

static int rt_hw_epwm_init(void)
{
    rt_err_t ret;
    int i;

    for (i = (EPWM_START + 1); i < EPWM_CNT; i++)
    {
        CLK_EnableModuleClock(nu_epwm_arr[i].m_module.ModId);

        SYS_ResetModule(nu_epwm_arr[i].m_module.RstId);

        ret = rt_device_pwm_register(&nu_epwm_arr[i].dev, nu_epwm_arr[i].m_module.name, &nu_epwm_ops, &nu_epwm_arr[i]);
        RT_ASSERT(ret == RT_EOK);
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_epwm_init);
