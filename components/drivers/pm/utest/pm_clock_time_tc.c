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
 * - Validate framework-level single-owner event exclusivity (rejecting claim
 *   and default-event switch while hrtimer queue is non-empty, succeeding
 *   once drained, and hrtimer coexistence under PM LightSleep).
 * - Validate that PM LightSleep tickless compensation keeps OS tick time
 *   aligned with the continuous clock_time source across repeated short
 *   non-integral millisecond sleeps above the active LIGHT threshold
 *   (verifying sub-tick remainder, active-window accumulation, and actual
 *   LightSleep compensation execution).
 *
 * Test Scenarios:
 * - Read clock_time counter and boottime across a 50 ms sleep and verify
 *   forward progress and conversion consistency.
 * - Verify event claim/release exclusivity and busy rejection while an active
 *   hrtimer is queued on the default event device.
 * - Enter PM_SLEEP_MODE_LIGHT (skipping LightSleep tests whenever any PM
 *   NONE/IDLE request is active; test environment must explicitly release
 *   the boot-default NONE request, e.g. via 'pm_release 0') and run
 *   RT_PM_TC_DRIFT_LOOPS iterations of rt_thread_mdelay() for three
 *   non-integral delays meeting the effective LIGHT threshold.
 * - Release only the test's own PM_SLEEP_MODE_LIGHT request during cleanup.
 *
 * Verification Metrics:
 * - rt_clock_time_get_freq() must be greater than zero.
 * - clock_time counter and boottime deltas must agree within 2 ms.
 * - Claiming or switching the default event while an hrtimer is queued must
 *   be rejected (-RT_EBUSY / unchanged default) without cancelling hardware.
 * - For each drift duration, at least one PM_SLEEP_MODE_LIGHT tickless
 *   compensation must occur and |tick_ms - rtc_ms| must be <= RT_PM_TC_DRIFT_MAX_MS.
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

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>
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

#ifdef PM_ENABLE_THRESHOLD_SLEEP_MODE
#ifndef PM_LIGHT_THRESHOLD_TIME
#define PM_LIGHT_THRESHOLD_TIME 5
#endif
#define PM_TC_LIGHT_MIN_TICKS                               \
    ((PM_LIGHT_THRESHOLD_TIME > PM_TICKLESS_THRESHOLD_TIME) \
         ? PM_LIGHT_THRESHOLD_TIME                          \
         : PM_TICKLESS_THRESHOLD_TIME)
#else
#define PM_TC_LIGHT_MIN_TICKS PM_TICKLESS_THRESHOLD_TIME
#endif

#define PM_TC_NS_PER_SEC          1000000000ULL
#define PM_TC_BOOT_CONSIST_MAX_NS 2000000ULL
#define PM_TC_TIMEOUT_SEC \
    ((((RT_PM_TC_DRIFT_LOOPS * (PM_TC_LIGHT_MIN_TICKS + 2)) * 3) / RT_TICK_PER_SECOND) + 60)

static rt_bool_t _light_requested;
static rt_bool_t _skip_lightsleep_tests;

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

static rt_tick_t _pm_tc_min_light_ticks(void)
{
    rt_tick_t min_ticks = (rt_tick_t)PM_TC_LIGHT_MIN_TICKS;

    if (min_ticks < 2)
    {
        min_ticks = 2;
    }

    return min_ticks;
}

static void _pm_tc_build_drift_delays(rt_int32_t delays_ms[3], rt_tick_t min_ticks)
{
    rt_uint64_t prev_tick_ms = ((rt_uint64_t)(min_ticks - 1) * 1000ULL) / RT_TICK_PER_SECOND;
    rt_uint64_t min_tick_ms = ((rt_uint64_t)min_ticks * 1000ULL) / RT_TICK_PER_SECOND;
    rt_int32_t min_valid_ms = (rt_int32_t)(((rt_uint64_t)min_ticks * 1000ULL + RT_TICK_PER_SECOND - 1ULL) /
                                           RT_TICK_PER_SECOND);

    delays_ms[0] = (rt_int32_t)(prev_tick_ms + 3ULL);
    if (rt_tick_from_millisecond(delays_ms[0]) < min_ticks)
    {
        delays_ms[0] = min_valid_ms;
    }

    delays_ms[1] = (rt_int32_t)(prev_tick_ms + 7ULL);
    if (rt_tick_from_millisecond(delays_ms[1]) < min_ticks)
    {
        delays_ms[1] = delays_ms[0] + 1;
    }

    delays_ms[2] = (rt_int32_t)(min_tick_ms + 3ULL);
    if (rt_tick_from_millisecond(delays_ms[2]) < min_ticks)
    {
        delays_ms[2] = min_valid_ms + 1;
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
    struct rt_pm *pm;
    rt_int32_t delays_ms[3];
    rt_tick_t min_ticks;
    rt_uint64_t freq;
    rt_size_t d;

    if (_skip_lightsleep_tests)
    {
        LOG_W("[pm_tc] LightSleep drift test skipped due to external PM requests");
        return;
    }

    pm = rt_pm_get_handle();
    uassert_true(pm != RT_NULL);
    freq = rt_clock_time_get_freq();
    uassert_true(freq > 0);
    if (pm == RT_NULL || freq == 0)
    {
        return;
    }

    min_ticks = _pm_tc_min_light_ticks();
    _pm_tc_build_drift_delays(delays_ms, min_ticks);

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
        rt_uint64_t prev_comp_cnt;
        rt_uint32_t light_comp_cnt = 0;
        rt_base_t level;
        int i;

        uassert_true(req_ticks >= min_ticks);

        /* Align near a tick boundary before taking baseline snapshot. */
        rt_thread_delay(1);

        level = rt_hw_interrupt_disable();
        prev_comp_cnt = pm->clock_last_cnt;
        rt_hw_interrupt_enable(level);

        cnt_start = rt_clock_time_get_counter();
        tick_start = rt_tick_get();
        uassert_int_equal(rt_clock_boottime_get_ns(&ts_start), RT_EOK);

        for (i = 0; i < RT_PM_TC_DRIFT_LOOPS; i++)
        {
            rt_uint8_t last_mode;
            rt_bool_t last_valid;
            rt_uint64_t last_cnt;

            rt_thread_mdelay(delay_ms);

            level = rt_hw_interrupt_disable();
            last_mode = pm->sleep_mode;
            last_valid = pm->clock_last_valid;
            last_cnt = pm->clock_last_cnt;
            rt_hw_interrupt_enable(level);

            if (last_mode == PM_SLEEP_MODE_LIGHT && last_valid && last_cnt != prev_comp_cnt)
            {
                prev_comp_cnt = last_cnt;
                light_comp_cnt++;
            }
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

        rt_kprintf("[pm_tc] loops=%d delay_ms=%d req_ticks=%u light_comp=%u cnt_delta=",
                   RT_PM_TC_DRIFT_LOOPS, (int)delay_ms, (unsigned int)req_ticks,
                   (unsigned int)light_comp_cnt);
        _print_u64(cnt_delta);
        rt_kprintf(" rtc_ms=%u tick_ms=%u drift_ms=%d\n",
                   (unsigned int)rtc_ms, (unsigned int)tick_ms, (int)drift_ms);

        uassert_true(light_comp_cnt > 0);
        uassert_true(_abs_diff_u64(rtc_ns, boot_ns) <= PM_TC_BOOT_CONSIST_MAX_NS);
        uassert_true(abs_drift_ms <= (rt_uint64_t)RT_PM_TC_DRIFT_MAX_MS);
    }
}

static rt_err_t utest_tc_init(void)
{
    struct rt_pm *pm;
    rt_base_t level;
    rt_uint8_t none_cnt;
    rt_uint8_t idle_cnt;
    rt_bool_t has_blocker = RT_FALSE;
    int i;

    _light_requested = RT_FALSE;
    _skip_lightsleep_tests = RT_FALSE;

    if (rt_device_find("pm") == RT_NULL)
    {
        LOG_E("PM device 'pm' not found");
        return -RT_ERROR;
    }

    pm = rt_pm_get_handle();
    if (pm == RT_NULL)
    {
        LOG_E("PM handle is NULL");
        return -RT_ERROR;
    }

    level = rt_hw_interrupt_disable();
    none_cnt = pm->modes[PM_SLEEP_MODE_NONE];
    idle_cnt = pm->modes[PM_SLEEP_MODE_IDLE];

    if (none_cnt > 0 || idle_cnt > 0)
    {
        has_blocker = RT_TRUE;
    }

    for (i = 0; i < (PM_MODULE_MAX_ID + 31) / 32; i++)
    {
        if (pm->sleep_status[PM_SLEEP_MODE_NONE][i] != 0 ||
            pm->sleep_status[PM_SLEEP_MODE_IDLE][i] != 0)
        {
            has_blocker = RT_TRUE;
        }
    }
    rt_hw_interrupt_enable(level);

    if (has_blocker)
    {
        _skip_lightsleep_tests = RT_TRUE;
        LOG_W("[pm_tc] skipping LightSleep tests: PM NONE/IDLE request active (none=%u, idle=%u); release default NONE (e.g. 'pm_release 0') first",
              (unsigned int)none_cnt, (unsigned int)idle_cnt);
        return RT_EOK;
    }

    if (rt_pm_request(PM_SLEEP_MODE_LIGHT) != RT_EOK)
    {
        return -RT_ERROR;
    }
    _light_requested = RT_TRUE;

    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    if (_light_requested)
    {
        rt_pm_release(PM_SLEEP_MODE_LIGHT);
        _light_requested = RT_FALSE;
    }

    _skip_lightsleep_tests = RT_FALSE;
    return RT_EOK;
}

static int _mock_evt_cancel_cnt;

static rt_uint64_t _mock_evt_get_freq(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    return rt_clock_time_get_freq();
}

static rt_err_t _mock_evt_set_timeout(struct rt_clock_time_device *dev, rt_uint64_t delta)
{
    RT_UNUSED(dev);
    RT_UNUSED(delta);
    return RT_EOK;
}

static rt_err_t _mock_evt_cancel_timeout(struct rt_clock_time_device *dev)
{
    RT_UNUSED(dev);
    _mock_evt_cancel_cnt++;
    return RT_EOK;
}

static const struct rt_clock_time_ops _mock_evt_ops = {
    _mock_evt_get_freq,
    RT_NULL,
    _mock_evt_set_timeout,
    _mock_evt_cancel_timeout,
};

static void _mock_busy_timeout(void *param)
{
    RT_UNUSED(param);
}

static void test_clock_time_event_exclusivity(void)
{
    struct rt_clock_time_device *orig_evt;
    struct rt_clock_time_device mock_dev;
    struct rt_clock_time_device mock_dev2;
    struct rt_clock_hrtimer hrt;
    struct rt_clock_hrtimer busy_hrt;
    rt_uint64_t freq;
    rt_uint64_t cnt_start, cnt_end;
    rt_uint64_t elapsed_ms;
    unsigned long delay_cnt;

    /* Active default event must not be simultaneously claimed by another owner. */
    orig_evt = rt_clock_time_get_default_event();
    uassert_true(orig_evt == RT_NULL || !orig_evt->event_claimed);

    /* Verify framework claim/release and busy guard when hrtimer queue is non-empty. */
    rt_memset(&mock_dev, 0, sizeof(mock_dev));
    rt_memset(&mock_dev2, 0, sizeof(mock_dev2));
    mock_dev.ops = &_mock_evt_ops;
    mock_dev.caps = RT_CLOCK_TIME_CAP_EVENT;
    mock_dev2.ops = &_mock_evt_ops;
    mock_dev2.caps = RT_CLOCK_TIME_CAP_EVENT;
    _mock_evt_cancel_cnt = 0;

    uassert_true(rt_clock_hrtimer_is_busy() == RT_FALSE);
    rt_clock_time_set_default_event(&mock_dev);
    uassert_true(rt_clock_time_get_default_event() == &mock_dev);

    /* Arm an active hrtimer on mock_dev; claim and default switch must be refused. */
    rt_clock_hrtimer_init(&busy_hrt, "hrt_busy", RT_TIMER_FLAG_ONE_SHOT,
                          _mock_busy_timeout, RT_NULL);
    delay_cnt = (unsigned long)rt_clock_time_ns_to_counter(500ULL * 1000000ULL);
    if (delay_cnt == 0)
    {
        delay_cnt = 1;
    }
    uassert_int_equal(rt_clock_hrtimer_start(&busy_hrt, delay_cnt), RT_EOK);
    uassert_true(rt_clock_hrtimer_is_busy() == RT_TRUE);

    uassert_int_equal(rt_clock_time_event_claim(&mock_dev), -RT_EBUSY);
    uassert_true(mock_dev.event_claimed == RT_FALSE);
    uassert_int_equal(_mock_evt_cancel_cnt, 0);
    uassert_true(rt_clock_time_get_default_event() == &mock_dev);

    rt_clock_time_set_default_event(&mock_dev2);
    uassert_true(rt_clock_time_get_default_event() == &mock_dev);
    uassert_int_equal(_mock_evt_cancel_cnt, 0);

    /* Once the hrtimer queue is drained, claim must succeed and detach default_event. */
    uassert_int_equal(rt_clock_hrtimer_stop(&busy_hrt), RT_EOK);
    rt_clock_hrtimer_detach(&busy_hrt);
    uassert_true(rt_clock_hrtimer_is_busy() == RT_FALSE);

    uassert_int_equal(rt_clock_time_event_claim(&mock_dev), RT_EOK);
    uassert_true(mock_dev.event_claimed == RT_TRUE);
    uassert_int_equal(_mock_evt_cancel_cnt, 1);
    uassert_true(rt_clock_time_get_default_event() == RT_NULL);

    /* Second claim must fail with -RT_EBUSY; set_default_event must ignore claimed device. */
    uassert_int_equal(rt_clock_time_event_claim(&mock_dev), -RT_EBUSY);
    rt_clock_time_set_default_event(&mock_dev);
    uassert_true(rt_clock_time_get_default_event() == RT_NULL);

    /* Release clears ownership without leaving a dangling default event pointer. */
    rt_clock_time_event_release(&mock_dev);
    uassert_true(mock_dev.event_claimed == RT_FALSE);
    uassert_true(rt_clock_time_get_default_event() == RT_NULL);

    if (orig_evt != RT_NULL)
    {
        rt_clock_time_set_default_event(orig_evt);
    }

    /* Verify hrtimer delay coexists cleanly with PM LightSleep without lost wake-ups. */
    if (!_skip_lightsleep_tests)
    {
        freq = rt_clock_time_get_freq();
        uassert_true(freq > 0);
        if (freq > 0)
        {
            rt_clock_hrtimer_delay_init(&hrt);
            cnt_start = rt_clock_time_get_counter();
            uassert_int_equal(rt_clock_hrtimer_mdelay(&hrt, 30), RT_EOK);
            cnt_end = rt_clock_time_get_counter();
            rt_clock_hrtimer_delay_detach(&hrt);

            uassert_true(cnt_end > cnt_start);
            elapsed_ms = rt_clock_time_cycles_to_ns(cnt_end - cnt_start, freq) / 1000000ULL;
            uassert_true(elapsed_ms >= 20ULL && elapsed_ms <= 120ULL);
        }
    }
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_clock_time_monotonic_and_boottime);
    UTEST_UNIT_RUN(test_clock_time_event_exclusivity);
    UTEST_UNIT_RUN(test_pm_lightsleep_drift);
}
UTEST_TC_EXPORT(testcase, "components.drivers.pm.clock_time_tickless",
                utest_tc_init, utest_tc_cleanup, PM_TC_TIMEOUT_SEC);

#endif /* RT_UTEST_PM_CLOCK_TIME */
