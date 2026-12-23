/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-23     flespark     first version
 */

/**
 * Test Case Name: PM clock_time Tickless Consistency Test
 *
 * Test Objectives:
 * - Validate that the registered continuous clock_time source advances
 *   monotonically and agrees with rt_clock_boottime_get_ns().
 * - Validate that PM LightSleep tickless compensation keeps OS tick time
 *   aligned with the continuous clock_time source across repeated short
 *   non-integral millisecond sleeps (verifying sub-tick remainder and
 *   active-window accumulation).
 *
 * Test Scenarios:
 * - Read clock_time counter and boottime across a 50 ms sleep and verify
 *   forward progress and conversion consistency.
 * - Enter PM_SLEEP_MODE_LIGHT and run RT_PM_TC_DRIFT_LOOPS iterations of
 *   rt_thread_mdelay() for each configured duration (13 ms, 17 ms, 23 ms).
 * - Restore the original PM sleep mode request counts during cleanup.
 *
 * Verification Metrics:
 * - rt_clock_time_get_freq() must be greater than zero.
 * - clock_time counter and boottime deltas must agree within 2 ms.
 * - For each drift duration, |tick_ms - rtc_ms| must be <= RT_PM_TC_DRIFT_MAX_MS.
 *
 * Dependencies:
 * - Hardware/BSP with a continuous clock_time source/event registered with PM
 *   (sleep_alive_mask and wakeup_mask covering PM_SLEEP_MODE_LIGHT).
 * - Software configuration:
 *     - RT_USING_UTESTCASES, RT_USING_PM, RT_USING_CLOCK_TIME, PM_USING_CLOCK_TIME
 *     - RT_UTEST_PM_CLOCK_TIME
 *
 * Expected Results:
 * - Console will output:
 *   "[ PASSED ] [ result ] testcase (components.drivers.pm.clock_time_tickless)".
 */

#include <rtthread.h>
#include <rtdevice.h>
#include <stdlib.h>
#include <drivers/clock_time.h>
#include <drivers/pm.h>
#include "utest.h"

#ifdef RT_UTEST_PM_CLOCK_TIME

#ifndef RT_PM_TC_DRIFT_LOOPS
#define RT_PM_TC_DRIFT_LOOPS 1000
#endif

#ifndef RT_PM_TC_DRIFT_MAX_MS
#define RT_PM_TC_DRIFT_MAX_MS 25
#endif

#ifndef PM_TICKLESS_THRESHOLD_TIME
#define PM_TICKLESS_THRESHOLD_TIME 2
#endif

#define PM_TC_NS_PER_SEC          1000000000ULL
#define PM_TC_BOOT_CONSIST_MAX_NS 2000000ULL
#define PM_TC_TIMEOUT_SEC         ((RT_PM_TC_DRIFT_LOOPS / 10) + 60)

static int _none_release_cnt;
static rt_bool_t _light_requested;

static rt_uint64_t _timespec_diff_ns(const struct timespec *start,
                                     const struct timespec *end)
{
    rt_uint64_t diff_ns;

    if (end->tv_sec < start->tv_sec)
    {
        return 0;
    }

    diff_ns = (rt_uint64_t)(end->tv_sec - start->tv_sec) * PM_TC_NS_PER_SEC;
    if (end->tv_nsec >= start->tv_nsec)
    {
        diff_ns += (rt_uint64_t)(end->tv_nsec - start->tv_nsec);
    }
    else
    {
        rt_uint64_t borrow = (rt_uint64_t)(start->tv_nsec - end->tv_nsec);
        diff_ns = (diff_ns >= borrow) ? (diff_ns - borrow) : 0;
    }

    return diff_ns;
}

static rt_uint64_t _abs_diff_u64(rt_uint64_t a, rt_uint64_t b)
{
    return (a >= b) ? (a - b) : (b - a);
}

static void _print_u64(rt_uint64_t val)
{
    char buf[24];
    int i = 0;

    if (val == 0)
    {
        rt_kprintf("0");
        return;
    }

    while (val > 0 && i < (int)sizeof(buf) - 1)
    {
        buf[i++] = (char)('0' + (val % 10ULL));
        val /= 10ULL;
    }

    while (i > 0)
    {
        rt_kprintf("%c", buf[--i]);
    }
}

static void test_clock_time_monotonic_and_boottime(void)
{
    rt_uint64_t freq;
    rt_uint64_t cnt_start, cnt_end;
    struct timespec ts_start, ts_end;
    rt_uint64_t rtc_ns, boot_ns, diff_ns;

    freq = rt_clock_time_get_freq();
    uassert_true(freq > 0);
    if (freq == 0)
    {
        return;
    }

    cnt_start = rt_clock_time_get_counter();
    uassert_int_equal(rt_clock_boottime_get_ns(&ts_start), RT_EOK);

    rt_thread_mdelay(50);

    cnt_end = rt_clock_time_get_counter();
    uassert_int_equal(rt_clock_boottime_get_ns(&ts_end), RT_EOK);

    uassert_true(cnt_end > cnt_start);
    rtc_ns = rt_clock_time_cycles_to_ns(cnt_end - cnt_start, freq);
    boot_ns = _timespec_diff_ns(&ts_start, &ts_end);
    diff_ns = _abs_diff_u64(rtc_ns, boot_ns);

    uassert_true(boot_ns > 0);
    uassert_true(diff_ns <= PM_TC_BOOT_CONSIST_MAX_NS);
}

static void test_pm_lightsleep_drift(void)
{
    static const rt_int32_t delays_ms[] = { 13, 17, 23 };
    rt_uint64_t freq;
    rt_size_t d;
    int tested = 0;

    freq = rt_clock_time_get_freq();
    uassert_true(freq > 0);
    if (freq == 0)
    {
        return;
    }

    for (d = 0; d < sizeof(delays_ms) / sizeof(delays_ms[0]); d++)
    {
        rt_int32_t delay_ms = delays_ms[d];
        rt_tick_t req_ticks = rt_tick_from_millisecond(delay_ms);
        rt_uint64_t cnt_start, cnt_end, cnt_delta;
        rt_tick_t tick_start, tick_end;
        rt_uint64_t tick_delta;
        struct timespec ts_start, ts_end;
        rt_uint64_t rtc_ns, rtc_ms, boot_ns, tick_ms, abs_drift_ms;
        rt_int64_t drift_ms;
        int i;

        if (req_ticks < PM_TICKLESS_THRESHOLD_TIME)
        {
            continue;
        }
        tested++;

        /* Align near a tick boundary before taking baseline snapshot. */
        rt_thread_delay(1);

        cnt_start = rt_clock_time_get_counter();
        tick_start = rt_tick_get();
        uassert_int_equal(rt_clock_boottime_get_ns(&ts_start), RT_EOK);

        for (i = 0; i < RT_PM_TC_DRIFT_LOOPS; i++)
        {
            rt_thread_mdelay(delay_ms);
        }

        tick_end = rt_tick_get();
        cnt_end = rt_clock_time_get_counter();
        uassert_int_equal(rt_clock_boottime_get_ns(&ts_end), RT_EOK);

        uassert_true(cnt_end > cnt_start);
        cnt_delta = cnt_end - cnt_start;
        rtc_ns = rt_clock_time_cycles_to_ns(cnt_delta, freq);
        rtc_ms = rtc_ns / 1000000ULL;
        boot_ns = _timespec_diff_ns(&ts_start, &ts_end);

        tick_delta = (rt_uint64_t)(rt_tick_t)(tick_end - tick_start);
        tick_ms = (tick_delta * 1000ULL) / RT_TICK_PER_SECOND;
        abs_drift_ms = _abs_diff_u64(tick_ms, rtc_ms);
        drift_ms = (rt_int64_t)tick_ms - (rt_int64_t)rtc_ms;

        rt_kprintf("[pm_tc] loops=%d delay_ms=%d req_ticks=%u cnt_delta=",
                   RT_PM_TC_DRIFT_LOOPS, (int)delay_ms, (unsigned int)req_ticks);
        _print_u64(cnt_delta);
        rt_kprintf(" rtc_ms=%u tick_ms=%u drift_ms=%d\n",
                   (unsigned int)rtc_ms, (unsigned int)tick_ms, (int)drift_ms);

        uassert_true(_abs_diff_u64(rtc_ns, boot_ns) <= PM_TC_BOOT_CONSIST_MAX_NS);
        uassert_true(abs_drift_ms <= (rt_uint64_t)RT_PM_TC_DRIFT_MAX_MS);
    }

    uassert_true(tested > 0);
}

static rt_err_t utest_tc_init(void)
{
    rt_device_t pm_dev;
    char buf[8] = { 0 };
    rt_ssize_t len;
    int i;

    _none_release_cnt = 0;
    _light_requested = RT_FALSE;

    pm_dev = rt_device_find("pm");
    if (pm_dev == RT_NULL)
    {
        LOG_E("PM device 'pm' not found");
        return -RT_ERROR;
    }

    if (rt_device_open(pm_dev, RT_DEVICE_OFLAG_RDONLY) != RT_EOK)
    {
        LOG_E("Failed to open PM device 'pm'");
        return -RT_ERROR;
    }

    len = rt_device_read(pm_dev, PM_SLEEP_MODE_NONE, buf, sizeof(buf) - 1);
    rt_device_close(pm_dev);

    if (rt_pm_request(PM_SLEEP_MODE_LIGHT) != RT_EOK)
    {
        return -RT_ERROR;
    }
    _light_requested = RT_TRUE;

    if (len > 0)
    {
        _none_release_cnt = atoi(buf);
        for (i = 0; i < _none_release_cnt; i++)
        {
            rt_pm_release(PM_SLEEP_MODE_NONE);
        }
    }

    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    int i;

    for (i = 0; i < _none_release_cnt; i++)
    {
        rt_pm_request(PM_SLEEP_MODE_NONE);
    }
    _none_release_cnt = 0;

    if (_light_requested)
    {
        rt_pm_release(PM_SLEEP_MODE_LIGHT);
        _light_requested = RT_FALSE;
    }

    return RT_EOK;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_clock_time_monotonic_and_boottime);
    UTEST_UNIT_RUN(test_pm_lightsleep_drift);
}
UTEST_TC_EXPORT(testcase, "components.drivers.pm.clock_time_tickless",
                utest_tc_init, utest_tc_cleanup, PM_TC_TIMEOUT_SEC);

#endif /* RT_UTEST_PM_CLOCK_TIME */
