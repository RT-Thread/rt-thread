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
#include <hal/nrf_rtc.h>
#include <drivers/clock_time.h>
#ifdef PM_USING_CLOCK_TIME
#include <drivers/pm.h>
#endif

#if NRFX_CHECK(NRFX_RTC_ENABLED) && NRFX_CHECK(NRFX_RTC1_ENABLED)
#error "drv_clock_time owns RTC1_IRQHandler; disable NRFX_RTC1_ENABLED when BSP_USING_CLOCK_TIME is enabled."
#endif

#define CLOCK_TIME_RTC_REG  NRF_RTC1
#define CLOCK_TIME_RTC_IRQn RTC1_IRQn
#ifndef CLOCK_TIME_RTC_IRQ_PRIORITY
#ifdef NRFX_RTC_DEFAULT_CONFIG_IRQ_PRIORITY
#define CLOCK_TIME_RTC_IRQ_PRIORITY NRFX_RTC_DEFAULT_CONFIG_IRQ_PRIORITY
#else
#define CLOCK_TIME_RTC_IRQ_PRIORITY (6)
#endif
#endif
#define CLOCK_TIME_RTC_CC_CHANNEL              (0)
#define CLOCK_TIME_RTC_CC_EVENT                NRF_RTC_EVENT_COMPARE_0
#define CLOCK_TIME_RTC_CC_INT_MASK             NRF_RTC_INT_COMPARE0_MASK
#define CLOCK_TIME_RTC_FREQUENCE_HZ            (32768)
#define CLOCK_TIME_RTC_COUNTER_BITS            (24)
#define CLOCK_TIME_RTC_COUNTER_MASK            (0xFFFFFFU)
#define CLOCK_TIME_RTC_COUNTER_DELTA_DEAD_ZONE (2)

static struct rt_clock_time_device _rtc1_dev;
static rt_uint64_t _rtc_ovf_cnt;
static RT_DEFINE_SPINLOCK(_rtc_lock);

static rt_uint64_t nrf5x_rtc_read_u64(void)
{
    rt_base_t level;
    uint32_t raw;
    rt_uint64_t ovf;

    level = rt_spin_lock_irqsave(&_rtc_lock);
    /*
     * Sample COUNTER before testing EVENTS_OVRFLW:
     * - If EVENTS_OVRFLW is clear, raw is strictly pre-wrap and any subsequent
     *   wrap remains latched for the next read or overflow IRQ.
     * - If EVENTS_OVRFLW is set, clear it atomically inside _rtc_lock, increment
     *   _rtc_ovf_cnt, and re-read COUNTER post-wrap so idle full wraps, masked-IRQ
     *   PM wake-ups, and higher-priority ISR reads neither miss nor double-count.
     */
    raw = nrf_rtc_counter_get(CLOCK_TIME_RTC_REG);
    if (nrf_rtc_event_check(CLOCK_TIME_RTC_REG, NRF_RTC_EVENT_OVERFLOW))
    {
        nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, NRF_RTC_EVENT_OVERFLOW);
        _rtc_ovf_cnt++;
        raw = nrf_rtc_counter_get(CLOCK_TIME_RTC_REG);
    }
    ovf = _rtc_ovf_cnt;
    rt_spin_unlock_irqrestore(&_rtc_lock, level);

    return (ovf << CLOCK_TIME_RTC_COUNTER_BITS) | (raw & CLOCK_TIME_RTC_COUNTER_MASK);
}

void RTC1_IRQHandler(void)
{
    rt_interrupt_enter();

    if (nrf_rtc_int_enable_check(CLOCK_TIME_RTC_REG, NRF_RTC_INT_OVERFLOW_MASK) &&
        nrf_rtc_event_check(CLOCK_TIME_RTC_REG, NRF_RTC_EVENT_OVERFLOW))
    {
        (void)nrf5x_rtc_read_u64();
    }

    if (nrf_rtc_int_enable_check(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK) &&
        nrf_rtc_event_check(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_EVENT))
    {
        nrf_rtc_event_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
        nrf_rtc_int_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
        nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_EVENT);

        if (rt_clock_time_get_default_event() == &_rtc1_dev)
        {
            rt_clock_time_event_isr();
        }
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

    return nrf5x_rtc_read_u64();
}

static rt_err_t nrf5x_rtc_set_timeout(struct rt_clock_time_device *dev, rt_uint64_t delta)
{
    uint32_t before_cnt;
    uint32_t after_cnt;
    uint32_t target;
    uint32_t remain;

    if (delta <= CLOCK_TIME_RTC_COUNTER_DELTA_DEAD_ZONE || delta > dev->max_delta)
    {
        return -RT_EINVAL;
    }

    nrf_rtc_event_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
    nrf_rtc_int_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);

    before_cnt = nrf_rtc_counter_get(CLOCK_TIME_RTC_REG);
    target = (before_cnt + (uint32_t)delta) & CLOCK_TIME_RTC_COUNTER_MASK;
    nrf_rtc_cc_set(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_CHANNEL, target);
    nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_EVENT);
    nrf_rtc_int_enable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
    nrf_rtc_event_enable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);

    after_cnt = nrf_rtc_counter_get(CLOCK_TIME_RTC_REG);
    remain = (target - after_cnt) & CLOCK_TIME_RTC_COUNTER_MASK;
    if (remain < CLOCK_TIME_RTC_COUNTER_DELTA_DEAD_ZONE || remain > dev->max_delta)
    {
        nrf_rtc_event_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
        nrf_rtc_int_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
        nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_EVENT);
        return -RT_ETIMEOUT;
    }

    return RT_EOK;
}

static rt_err_t nrf5x_rtc_cancel_timeout(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);

    nrf_rtc_event_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
    nrf_rtc_int_disable(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_INT_MASK);
    nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_EVENT);

    return RT_EOK;
}

static const struct rt_clock_time_ops dev_ops = {
    nrf5x_rtc_get_freq,
    nrf5x_rtc_get_counter,
    nrf5x_rtc_set_timeout,
    nrf5x_rtc_cancel_timeout
};

int rt_hw_clock_time_init(void)
{
    rt_uint8_t caps = RT_CLOCK_TIME_CAP_SOURCE |
                      RT_CLOCK_TIME_CAP_CONTINUOUS |
                      RT_CLOCK_TIME_CAP_EVENT;
    uint32_t all_int_mask = NRF_RTC_INT_TICK_MASK |
                            NRF_RTC_INT_OVERFLOW_MASK |
                            NRF_RTC_INT_COMPARE0_MASK |
                            NRF_RTC_INT_COMPARE1_MASK |
                            NRF_RTC_INT_COMPARE2_MASK |
                            NRF_RTC_INT_COMPARE3_MASK;

    nrf_rtc_task_trigger(CLOCK_TIME_RTC_REG, NRF_RTC_TASK_STOP);
    nrf_rtc_event_disable(CLOCK_TIME_RTC_REG, all_int_mask);
    nrf_rtc_int_disable(CLOCK_TIME_RTC_REG, all_int_mask);
    nrf_rtc_task_trigger(CLOCK_TIME_RTC_REG, NRF_RTC_TASK_CLEAR);
    /* (0 + 1) = 32768 Hz full speed freely running, COUPLED: CLOCK_TIME_RTC_FREQUENCE_HZ */
    nrf_rtc_prescaler_set(CLOCK_TIME_RTC_REG, 0);
    nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, NRF_RTC_EVENT_OVERFLOW);
    nrf_rtc_event_clear(CLOCK_TIME_RTC_REG, CLOCK_TIME_RTC_CC_EVENT);

    rt_spin_lock_init(&_rtc_lock);
    _rtc_ovf_cnt = 0;

    nrf_rtc_event_enable(CLOCK_TIME_RTC_REG, NRF_RTC_INT_OVERFLOW_MASK);
    nrf_rtc_int_enable(CLOCK_TIME_RTC_REG, NRF_RTC_INT_OVERFLOW_MASK);
    NVIC_SetPriority(CLOCK_TIME_RTC_IRQn, CLOCK_TIME_RTC_IRQ_PRIORITY);
    NVIC_ClearPendingIRQ(CLOCK_TIME_RTC_IRQn);
    NVIC_EnableIRQ(CLOCK_TIME_RTC_IRQn);
    nrf_rtc_task_trigger(CLOCK_TIME_RTC_REG, NRF_RTC_TASK_START);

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

    /* register and take over default source */
    rt_clock_time_device_register(&_rtc1_dev, "rtc1_clk", caps);
    rt_clock_time_set_default_source(&_rtc1_dev);

#ifdef PM_USING_CLOCK_TIME
    rt_pm_clock_time_register(&_rtc1_dev);
#endif
    return RT_EOK;
}
INIT_BOARD_EXPORT(rt_hw_clock_time_init);
