/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-21     flespark     first version
 */

#include <board.h>
#include <nrfx_rtc.h>
#include <nrfx_clock.h>
#include <drivers/clock_time.h>
#ifdef PM_USING_CLOCK_TIME
#include <drivers/pm.h>
#endif

#define CLOCK_TIME_RTC_INSTANCE_ID             1
#define CLOCK_TIME_RTC_CC_CHANNEL              (0)
#define CLOCK_TIME_RTC_FREQUENCE_HZ            (32768)
#define CLOCK_TIME_RTC_COUNTER_MASK            (0xFFFFFFU)
#define CLOCK_TIME_RTC_COUNTER_DELTA_DEAD_ZONE (2)

static const nrfx_rtc_t _rtc1_inst = NRFX_RTC_INSTANCE(CLOCK_TIME_RTC_INSTANCE_ID);

static struct rt_clock_time_device _rtc1_dev;
static struct rt_clock_time_counter_ext _rtc_cnt_ext;

static void rtc_handler(nrfx_rtc_int_type_t rtc_irq_type)
{
    rt_interrupt_enter();
    switch (rtc_irq_type)
    {
    case NRFX_RTC_INT_OVERFLOW:
        rt_clock_time_counter_ext_read(&_rtc_cnt_ext);
        break;
    /* COUPLED: CLOCK_TIME_RTC_CC_CHANNEL */
    case NRFX_RTC_INT_COMPARE0:
        if (rt_clock_time_get_default_event() == &_rtc1_dev)
        {
            rt_clock_time_event_isr();
        }
        break;
    default:
        break;
    }

    rt_interrupt_leave();
}

static rt_uint64_t nrf5x_rtc_get_freq(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);

    return CLOCK_TIME_RTC_FREQUENCE_HZ;
}

static rt_uint64_t nrf5x_rtc_get_counter(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);

    return rt_clock_time_counter_ext_read(&_rtc_cnt_ext);
}

static rt_err_t nrf5x_rtc_set_timeout(struct rt_clock_time_device *dev, rt_uint64_t delta)
{
    nrfx_err_t err;
    uint32_t before_cnt;
    uint32_t after_cnt;
    uint32_t target;
    uint32_t remain;

    if (delta <= CLOCK_TIME_RTC_COUNTER_DELTA_DEAD_ZONE || delta > dev->max_delta)
    {
        return -RT_EINVAL;
    }

    before_cnt = nrfx_rtc_counter_get(&_rtc1_inst);
    target = (before_cnt + delta) & CLOCK_TIME_RTC_COUNTER_MASK;
    err = nrfx_rtc_cc_set(&_rtc1_inst, CLOCK_TIME_RTC_CC_CHANNEL, target, true);
    if (err != NRFX_SUCCESS)
    {
        return -RT_ERROR;
    }
    after_cnt = nrfx_rtc_counter_get(&_rtc1_inst);
    remain = (target - after_cnt) & CLOCK_TIME_RTC_COUNTER_MASK;
    if (remain < CLOCK_TIME_RTC_COUNTER_DELTA_DEAD_ZONE || remain > dev->max_delta)
    {
        nrfx_rtc_cc_disable(&_rtc1_inst, CLOCK_TIME_RTC_CC_CHANNEL);
        return -RT_ETIMEOUT;
    }

    return RT_EOK;
}

static rt_err_t nrf5x_rtc_cancel_timeout(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);

    nrfx_err_t err = nrfx_rtc_cc_disable(&_rtc1_inst, CLOCK_TIME_RTC_CC_CHANNEL);
    if (err == NRFX_SUCCESS || err == NRFX_ERROR_TIMEOUT)
    {
        return RT_EOK;
    }
    else
    {
        return -RT_ERROR;
    }
}

static const struct rt_clock_time_ops dev_ops = {
    nrf5x_rtc_get_freq,
    nrf5x_rtc_get_counter,
    nrf5x_rtc_set_timeout,
    nrf5x_rtc_cancel_timeout
};

static rt_uint64_t nrf5x_rtc_read_raw(struct rt_clock_time_counter_ext *counter_ext)
{
    RT_UNUSED(counter_ext);

    return (rt_uint64_t)nrfx_rtc_counter_get(&_rtc1_inst);
}

int rt_hw_clock_time_init(void)
{
    rt_uint8_t caps = RT_CLOCK_TIME_CAP_SOURCE |
                      RT_CLOCK_TIME_CAP_CONTINUOUS |
                      RT_CLOCK_TIME_CAP_EVENT;
    nrfx_rtc_config_t cfg = NRFX_RTC_DEFAULT_CONFIG;

    /* (0 + 1) = 32768 Hz full speed freely running, COUPLED: CLOCK_TIME_RTC_FREQUENCE_HZ */
    cfg.prescaler = 0;
    /* handler 2-tick compare dead zone by self, see nrf5x_rtc_set_timeout */
    cfg.reliable = false;
    if (nrfx_rtc_init(&_rtc1_inst, &cfg, rtc_handler) != NRFX_SUCCESS)
    {
        return -RT_ERROR;
    }

    /* init 24-bit wrap around helper */
    if (rt_clock_time_counter_ext_init(&_rtc_cnt_ext, CLOCK_TIME_RTC_COUNTER_MASK,
                                       nrf5x_rtc_read_raw) != RT_EOK)
    {
        return -RT_ERROR;
    }
    nrfx_rtc_overflow_enable(&_rtc1_inst, true);
    nrfx_rtc_enable(&_rtc1_inst);

    /* fill rt_clock_time_device field */
    _rtc1_dev.ops = &dev_ops;
    _rtc1_dev.res_scale = RT_CLOCK_TIME_RESMUL;
    /* half cycle ≈ 256s */
    _rtc1_dev.max_delta = CLOCK_TIME_RTC_COUNTER_MASK >> 1;
    _rtc1_dev.caps = caps;
#ifdef PM_USING_CLOCK_TIME
    _rtc1_dev.sleep_alive_mask = (1U << PM_SLEEP_MODE_IDLE) |
                                 (1U << PM_SLEEP_MODE_LIGHT) |
                                 (1U << PM_SLEEP_MODE_DEEP);
    _rtc1_dev.wakeup_mask = (1U << PM_SLEEP_MODE_LIGHT) |
                            (1U << PM_SLEEP_MODE_DEEP);
#endif

    /* register and take over source & event */
    rt_clock_time_device_register(&_rtc1_dev, "rtc1_clk", caps);
    rt_clock_time_set_default_source(&_rtc1_dev);

#ifdef PM_USING_CLOCK_TIME
    rt_pm_clock_time_register(&_rtc1_dev);
#endif
    return RT_EOK;
}
INIT_BOARD_EXPORT(rt_hw_clock_time_init);
