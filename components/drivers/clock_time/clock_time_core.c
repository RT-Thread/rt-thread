/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-01-01     RT-Thread    Clock time core
 * 2026-12-30     flespark     add event ownership, cancel_timeout, and overflow-safe conversions
 */

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>

#include <drivers/clock_time.h>

#define CLOCK_TIME_NSEC_PER_SEC (1000000000ULL)

static rt_uint64_t _clock_time_tick_get_freq(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return RT_TICK_PER_SECOND;
}

static rt_uint64_t _clock_time_tick_get_counter(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return (rt_uint64_t)rt_tick_get();
}

static rt_err_t _clock_time_tick_set_timeout(struct rt_clock_time_device *dev, rt_uint64_t delta)
{
    RT_UNUSED(dev);
    RT_UNUSED(delta);
    return -RT_ENOSYS;
}

static const struct rt_clock_time_ops _clock_time_tick_ops = {
    _clock_time_tick_get_freq,
    _clock_time_tick_get_counter,
    _clock_time_tick_set_timeout,
    RT_NULL,
};

static struct rt_clock_time_device _clock_time_tick_dev =
{
    .ops = &_clock_time_tick_ops,
    .res_scale = RT_CLOCK_TIME_RESMUL,
    .caps = RT_CLOCK_TIME_CAP_SOURCE,
};

static struct rt_clock_time_device *_clock_time_default_source = &_clock_time_tick_dev;
static struct rt_clock_time_device *_clock_time_default_event = RT_NULL;
/* Shared with clock_hrtimer.c so default-event transitions and timer enqueue are SMP-atomic. */
RT_DEFINE_SPINLOCK(rt_clock_time_lock);

extern rt_bool_t rt_clock_hrtimer_is_busy_locked(void);

rt_weak void rt_clock_time_source_init(void)
{
    return;
}

static rt_uint64_t _clock_time_get_res_scaled(struct rt_clock_time_device *dev)
{
    rt_uint64_t freq;
    rt_uint64_t scale;

    if (dev == RT_NULL || dev->ops == RT_NULL || dev->ops->get_freq == RT_NULL)
    {
        return 0;
    }

    freq = dev->ops->get_freq(dev);
    if (freq == 0)
    {
        return 0;
    }

    scale = dev->res_scale ? dev->res_scale : RT_CLOCK_TIME_RESMUL;

    return (CLOCK_TIME_NSEC_PER_SEC * scale) / freq;
}

rt_err_t rt_clock_time_device_register(struct rt_clock_time_device *dev, const char *name, rt_uint8_t caps)
{
    rt_err_t result = RT_EOK;
    rt_base_t level;

    RT_ASSERT(dev != RT_NULL);
    RT_ASSERT(dev->ops != RT_NULL);

    dev->caps = caps;
    if (dev->res_scale == 0)
    {
        dev->res_scale = RT_CLOCK_TIME_RESMUL;
    }

    if (name != RT_NULL)
    {
        dev->parent.type = RT_Device_Class_Timer;
        result = rt_device_register(&dev->parent, name,
                                    RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_STANDALONE);
    }

    level = rt_spin_lock_irqsave(&rt_clock_time_lock);
    if ((caps & RT_CLOCK_TIME_CAP_SOURCE) && _clock_time_default_source == &_clock_time_tick_dev)
    {
        _clock_time_default_source = dev;
    }

    if ((caps & RT_CLOCK_TIME_CAP_EVENT) && !dev->event_claimed &&
        _clock_time_default_event == RT_NULL && !rt_clock_hrtimer_is_busy_locked())
    {
        _clock_time_default_event = dev;
    }
    rt_spin_unlock_irqrestore(&rt_clock_time_lock, level);

    return result;
}

void rt_clock_time_set_default_source(struct rt_clock_time_device *dev)
{
    rt_base_t level;

    if (dev != RT_NULL)
    {
        level = rt_spin_lock_irqsave(&rt_clock_time_lock);
        _clock_time_default_source = dev;
        rt_spin_unlock_irqrestore(&rt_clock_time_lock, level);
    }
}

void rt_clock_time_set_default_event(struct rt_clock_time_device *dev)
{
    rt_base_t level;

    if (dev == RT_NULL)
    {
        return;
    }

    level = rt_spin_lock_irqsave(&rt_clock_time_lock);
    if (!dev->event_claimed && _clock_time_default_event != dev && !rt_clock_hrtimer_is_busy_locked())
    {
        if (_clock_time_default_event != RT_NULL &&
            _clock_time_default_event->ops != RT_NULL &&
            _clock_time_default_event->ops->cancel_timeout != RT_NULL)
        {
            _clock_time_default_event->ops->cancel_timeout(_clock_time_default_event);
        }
        _clock_time_default_event = dev;
    }
    rt_spin_unlock_irqrestore(&rt_clock_time_lock, level);
}

rt_err_t rt_clock_time_event_claim(struct rt_clock_time_device *dev)
{
    rt_base_t level;
    rt_err_t ret = RT_EOK;

    if (dev == RT_NULL || (dev->caps & RT_CLOCK_TIME_CAP_EVENT) == 0)
    {
        return -RT_EINVAL;
    }

    level = rt_spin_lock_irqsave(&rt_clock_time_lock);
    if (dev->event_claimed || (_clock_time_default_event == dev && rt_clock_hrtimer_is_busy_locked()))
    {
        ret = -RT_EBUSY;
    }
    else
    {
        dev->event_claimed = RT_TRUE;
        if (_clock_time_default_event == dev)
        {
            if (dev->ops != RT_NULL && dev->ops->cancel_timeout != RT_NULL)
            {
                dev->ops->cancel_timeout(dev);
            }
            _clock_time_default_event = RT_NULL;
        }
    }
    rt_spin_unlock_irqrestore(&rt_clock_time_lock, level);

    return ret;
}

void rt_clock_time_event_release(struct rt_clock_time_device *dev)
{
    rt_base_t level;

    if (dev == RT_NULL)
    {
        return;
    }

    level = rt_spin_lock_irqsave(&rt_clock_time_lock);
    dev->event_claimed = RT_FALSE;
    rt_spin_unlock_irqrestore(&rt_clock_time_lock, level);
}

struct rt_clock_time_device *rt_clock_time_get_default_source(void)
{
    return _clock_time_default_source ? _clock_time_default_source : &_clock_time_tick_dev;
}

struct rt_clock_time_device *rt_clock_time_get_default_event(void)
{
    return _clock_time_default_event;
}

rt_uint64_t rt_clock_time_get_freq(void)
{
    struct rt_clock_time_device *src = rt_clock_time_get_default_source();

    if (src == RT_NULL || src->ops == RT_NULL || src->ops->get_freq == RT_NULL)
    {
        return 0;
    }

    return src->ops->get_freq(src);
}

rt_uint64_t rt_clock_time_get_counter(void)
{
    struct rt_clock_time_device *src = rt_clock_time_get_default_source();

    if (src == RT_NULL || src->ops == RT_NULL || src->ops->get_counter == RT_NULL)
    {
        return 0;
    }

    return src->ops->get_counter(src);
}

rt_uint64_t rt_clock_time_get_res_scaled(void)
{
    return _clock_time_get_res_scaled(rt_clock_time_get_default_source());
}

rt_uint64_t rt_clock_time_get_event_freq(void)
{
    struct rt_clock_time_device *event = rt_clock_time_get_default_event();

    if (event == RT_NULL)
    {
        return rt_clock_time_get_freq();
    }

    if (event->ops == RT_NULL || event->ops->get_freq == RT_NULL)
    {
        return 0;
    }

    return event->ops->get_freq(event);
}

rt_uint64_t rt_clock_time_get_event_res_scaled(void)
{
    struct rt_clock_time_device *event = rt_clock_time_get_default_event();

    if (event == RT_NULL)
    {
        return rt_clock_time_get_res_scaled();
    }

    return _clock_time_get_res_scaled(event);
}

rt_uint64_t rt_clock_time_cycles_to_ns(rt_uint64_t cycles, rt_uint64_t freq)
{
    if (freq == 0)
    {
        return 0;
    }

    rt_uint64_t sec = cycles / freq;
    rt_uint64_t rem = cycles % freq;

    if (sec > RT_UINT64_MAX / CLOCK_TIME_NSEC_PER_SEC)
    {
        return RT_UINT64_MAX;
    }

    rt_uint64_t sec_ns = sec * CLOCK_TIME_NSEC_PER_SEC;
    /* never overflow under freq <= 18.4 GHz */
    rt_uint64_t rem_ns = (rem * CLOCK_TIME_NSEC_PER_SEC) / freq;

    if (sec_ns > RT_UINT64_MAX - rem_ns)
    {
        return RT_UINT64_MAX;
    }

    return sec_ns + rem_ns;
}

rt_uint64_t rt_clock_time_ns_to_cycles(rt_uint64_t ns, rt_uint64_t freq)
{
    if (freq == 0)
    {
        return 0;
    }

    rt_uint64_t sec = ns / CLOCK_TIME_NSEC_PER_SEC;
    rt_uint64_t rem = ((ns % CLOCK_TIME_NSEC_PER_SEC) * freq) / CLOCK_TIME_NSEC_PER_SEC;

    if (sec > RT_UINT64_MAX / freq)
    {
        return RT_UINT64_MAX;
    }

    rt_uint64_t sec_cnt = sec * freq;
    if (sec_cnt > RT_UINT64_MAX - rem)
    {
        return RT_UINT64_MAX;
    }

    return sec_cnt + rem;
}

rt_uint64_t rt_clock_time_counter_to_ns(rt_uint64_t cnt)
{
    return rt_clock_time_cycles_to_ns(cnt, rt_clock_time_get_freq());
}

rt_uint64_t rt_clock_time_ns_to_counter(rt_uint64_t ns)
{
    return rt_clock_time_ns_to_cycles(ns, rt_clock_time_get_freq());
}

rt_err_t rt_clock_time_set_timeout(rt_uint64_t delta)
{
    struct rt_clock_time_device *event = rt_clock_time_get_default_event();

    if (event == RT_NULL || event->ops == RT_NULL || event->ops->set_timeout == RT_NULL)
    {
        return -RT_ENOSYS;
    }

    return event->ops->set_timeout(event, delta);
}

rt_err_t rt_clock_time_cancel_timeout(void)
{
    struct rt_clock_time_device *event = rt_clock_time_get_default_event();

    if (event == RT_NULL || event->ops == RT_NULL || event->ops->cancel_timeout == RT_NULL)
    {
        return -RT_ENOSYS;
    }

    return event->ops->cancel_timeout(event);
}
