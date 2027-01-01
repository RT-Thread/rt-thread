/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2025-01-01     RT-Thread    Clock time boottime helpers
 * 2026-12-30     flespark     use overflow-safe counter_to_ns conversion
 */

#include <drivers/clock_time.h>

rt_err_t rt_clock_boottime_get_us(struct timeval *tv)
{
    rt_uint64_t cnt;
    rt_uint64_t ns;

    RT_ASSERT(tv != RT_NULL);

    if (rt_clock_time_get_freq() == 0)
    {
        return -RT_ERROR;
    }
    cnt = rt_clock_time_get_counter();
    ns = rt_clock_time_counter_to_ns(cnt);

    tv->tv_sec  = ns / (1000ULL * 1000 * 1000);
    tv->tv_usec = (ns % (1000ULL * 1000 * 1000)) / 1000;

    return RT_EOK;
}

rt_err_t rt_clock_boottime_get_s(time_t *t)
{
    rt_uint64_t cnt;
    rt_uint64_t ns;

    RT_ASSERT(t != RT_NULL);

    if (rt_clock_time_get_freq() == 0)
    {
        return -RT_ERROR;
    }
    cnt = rt_clock_time_get_counter();
    ns = rt_clock_time_counter_to_ns(cnt);

    *t = ns / (1000ULL * 1000 * 1000);

    return RT_EOK;
}

rt_err_t rt_clock_boottime_get_ns(struct timespec *ts)
{
    rt_uint64_t cnt;
    rt_uint64_t ns;

    RT_ASSERT(ts != RT_NULL);

    if (rt_clock_time_get_freq() == 0)
    {
        return -RT_ERROR;
    }

    cnt = rt_clock_time_get_counter();
    ns = rt_clock_time_counter_to_ns(cnt);

    ts->tv_sec  = ns / (1000ULL * 1000 * 1000);
    ts->tv_nsec = ns % (1000ULL * 1000 * 1000);

    return RT_EOK;
}
