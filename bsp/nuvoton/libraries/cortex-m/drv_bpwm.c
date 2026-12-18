/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.bpwm"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define MAKE_BPWM_NAME(x) #x
#define MAKE_BPWM_INSTANCE(x)                \
    {                                        \
        .m_module = {                        \
            .name = MAKE_BPWM_NAME(bpwm##x), \
            .base = BPWM##x,                 \
            .RstId = BPWM##x##_RST,          \
            .ModId = BPWM##x##_MODULE,       \
        },                                   \
    },

/* Types / Structures ---------------------------------------------------------*/
enum
{
    BPWM_START = -1,
#if defined(BSP_USING_BPWM0)
    BPWM0_IDX,
#endif
#if defined(BSP_USING_BPWM1)
    BPWM1_IDX,
#endif
    BPWM_CNT
};

struct nu_bpwm
{
    struct rt_device_pwm dev;
    const struct nu_module m_module;
    rt_int32_t pwm_period_time;
};
typedef struct nu_bpwm *nu_bpwm_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_bpwm_control(struct rt_device_pwm *device, int cmd, void *arg);

/* Static Variables ----------------------------------------------------------*/
static struct rt_pwm_ops nu_bpwm_ops = {
    .control = nu_bpwm_control
};

static struct nu_bpwm nu_bpwm_arr[] = {
#if defined(BSP_USING_BPWM0)
    MAKE_BPWM_INSTANCE(0)
#endif

#if defined(BSP_USING_BPWM1)
        MAKE_BPWM_INSTANCE(1)
#endif
}; /* bpwm nu_bpwm */

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_bpwm_enable(struct rt_device_pwm *device, struct rt_pwm_configuration *configuration, rt_bool_t enable)
{
    rt_err_t result = RT_EOK;

    BPWM_T *pwm_base = (BPWM_T *)((nu_bpwm_t)device)->m_module.base;
    rt_uint32_t pwm_channel = ((struct rt_pwm_configuration *)configuration)->channel;

    if (enable == RT_TRUE)
    {
        BPWM_EnableOutput(pwm_base, 1 << pwm_channel);
        BPWM_Start(pwm_base, 1 << pwm_channel);
    }
    else
    {
        BPWM_DisableOutput(pwm_base, 1 << pwm_channel);
        //BPWM_ForceStop(pwm_base, 1 << pwm_channel);
    }

    return result;
}

static rt_err_t nu_bpwm_set(struct rt_device_pwm *device, struct rt_pwm_configuration *configuration)
{
    rt_uint32_t pwm_freq, pwm_dutycycle;
    BPWM_T *pwm_base = (BPWM_T *)((nu_bpwm_t)device)->m_module.base;
    rt_uint8_t pwm_channel = (rt_uint8_t)configuration->channel;
    rt_uint32_t pwm_period = configuration->period;
    rt_uint32_t pwm_pulse = configuration->pulse;

    if (pwm_period == 0U || pwm_period > 1000000000U || pwm_pulse > pwm_period)
    {
        return -RT_EINVAL;
    }

    pwm_dutycycle = (rt_uint32_t)(((rt_uint64_t)pwm_pulse * 100ULL) / pwm_period);

    if (BPWM_GET_CNR(pwm_base, pwm_channel) != 0 && ((nu_bpwm_t)device)->pwm_period_time > 0)
    {
        pwm_period = (rt_uint32_t)((nu_bpwm_t)device)->pwm_period_time;
        LOG_I("%s output frequency is determined, user can only change the duty", ((nu_bpwm_t)device)->m_module.name);
    }
    else
    {
        ((nu_bpwm_t)device)->pwm_period_time = (rt_int32_t)pwm_period;
    }

    pwm_freq = 1000000000U / pwm_period;

    BPWM_ConfigOutputChannel(pwm_base, pwm_channel, pwm_freq, pwm_dutycycle);

    return RT_EOK;
}

static rt_uint32_t nu_bpwm_clksr(struct rt_device_pwm *device)
{
#if defined(BPWM1)
    if ((BPWM_T *)((nu_bpwm_t)device)->m_module.base == BPWM1)
    {
        return CLK_GetPCLK1Freq();
    }
#endif
    return CLK_GetPCLK0Freq();
}

static rt_err_t nu_bpwm_get(struct rt_device_pwm *device, struct rt_pwm_configuration *configuration)
{
    rt_uint32_t u32BPWMClockSrc;

    BPWM_T *pwm_base = (BPWM_T *)((nu_bpwm_t)device)->m_module.base;
    rt_uint32_t pwm_channel = configuration->channel;
    rt_uint32_t pwm_prescale = pwm_base->CLKPSC;
    rt_uint32_t pwm_period = BPWM_GET_CNR(pwm_base, pwm_channel);
    rt_uint32_t pwm_pulse = BPWM_GET_CMR(pwm_base, pwm_channel);

    u32BPWMClockSrc = nu_bpwm_clksr(device);
    if (u32BPWMClockSrc == 0U)
    {
        return -RT_ERROR;
    }

    configuration->period = (rt_uint32_t)(((rt_uint64_t)(pwm_prescale + 1U) * (rt_uint64_t)(pwm_period + 1U) * 1000000000ULL) / u32BPWMClockSrc);
    configuration->pulse = (rt_uint32_t)(((rt_uint64_t)(pwm_prescale + 1U) * (rt_uint64_t)pwm_pulse * 1000000000ULL) / u32BPWMClockSrc);

    LOG_I("%s %d %d %d", ((nu_bpwm_t)device)->m_module.name, configuration->channel, configuration->period, configuration->pulse);

    return RT_EOK;
}

static rt_err_t nu_bpwm_control(struct rt_device_pwm *device, int cmd, void *arg)
{
    struct rt_pwm_configuration *configuration = (struct rt_pwm_configuration *)arg;

    RT_ASSERT(device);
    RT_ASSERT(configuration);

    if ((rt_uint32_t)configuration->channel >= BPWM_CHANNEL_NUM)
    {
        return -RT_EINVAL;
    }

    switch (cmd)
    {
    case PWM_CMD_ENABLE:
        return nu_bpwm_enable(device, configuration, RT_TRUE);
    case PWM_CMD_DISABLE:
        return nu_bpwm_enable(device, configuration, RT_FALSE);
    case PWM_CMD_SET:
        return nu_bpwm_set(device, configuration);
    case PWM_CMD_GET:
        return nu_bpwm_get(device, configuration);
    }
    return -(RT_EINVAL);
}

static int rt_hw_bpwm_init(void)
{
    rt_err_t ret;
    int i;

    for (i = (BPWM_START + 1); i < BPWM_CNT; i++)
    {
        CLK_EnableModuleClock(nu_bpwm_arr[i].m_module.ModId);
        SYS_ResetModule(nu_bpwm_arr[i].m_module.RstId);

        ret = rt_device_pwm_register(&nu_bpwm_arr[i].dev, nu_bpwm_arr[i].m_module.name, &nu_bpwm_ops, RT_NULL);
        RT_ASSERT(ret == RT_EOK);
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_bpwm_init);
