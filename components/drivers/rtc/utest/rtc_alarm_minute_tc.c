/*
 * Copyright (c) 2006-2026 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-09     Yunlk        first version, regression for #12108
 */

/**
 * Test Case Name: RTC Per-Minute Alarm Dispatch Test
 *
 * Test Objectives:
 * - Verify that a RT_ALARM_MINUTE alarm only fires at its own minute:second,
 *   not on every second that shares the same tm_sec value.
 * - Verify that updating another alarm does not dispatch a per-minute alarm
 *   that is not due yet.
 * - Verify that the per-minute alarm still fires once its own minute arrives.
 *
 * Dependencies:
 * - Requires RT_UTEST_RTC_ALARM_MINUTE, RT_USING_RTC, RT_USING_ALARM, and an RTC
 *   device registered as "rtc".
 * - The test moves the RTC time and restores it afterwards, so no other
 *   application should use the RTC while it runs.
 *
 * Expected Results:
 * - Stopping an unrelated alarm leaves a not-yet-due per-minute alarm silent.
 * - The per-minute alarm fires when its minute is reached.
 */

#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/dev_alarm.h>
#include <drivers/dev_rtc.h>
#include "utest.h"

#ifdef RT_UTEST_RTC_ALARM_MINUTE

#define RTC_MIN_TC_WAIT_SEC (RT_RTC_TC_MINUTE_WAIT_SEC)

/* the RTC is moved to this minute, so the alarm is due at the next minute */
#define RTC_MIN_TC_HOUR   12
#define RTC_MIN_TC_MINUTE 0
#define RTC_MIN_TC_YEAR   126 /* 2026 */

static rt_device_t rtc_min_tc_rtc;
static rt_bool_t rtc_min_tc_rtc_open;
static time_t rtc_min_tc_saved_time;
static rt_bool_t rtc_min_tc_time_saved;

static rt_alarm_t rtc_min_tc_other;
static rt_alarm_t rtc_min_tc_minute;
static volatile rt_uint32_t rtc_min_tc_minute_hits;
static volatile time_t rtc_min_tc_last_ts;

static void rtc_min_tc_other_cb(rt_alarm_t alarm, time_t timestamp)
{
    RT_UNUSED(alarm);
    RT_UNUSED(timestamp);
}

static void rtc_min_tc_minute_cb(rt_alarm_t alarm, time_t timestamp)
{
    RT_UNUSED(alarm);
    rtc_min_tc_minute_hits++;
    rtc_min_tc_last_ts = timestamp;
}

static time_t rtc_min_tc_make_time(int hour, int minute, int second)
{
    struct tm t;

    rt_memset(&t, 0, sizeof(t));
    t.tm_year = RTC_MIN_TC_YEAR;
    t.tm_mon = 0;
    t.tm_mday = 1;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;

    return timegm(&t);
}

static rt_err_t rtc_min_tc_set_time(time_t when)
{
    return rt_device_control(rtc_min_tc_rtc, RT_DEVICE_CTRL_RTC_SET_TIME, &when);
}

static rt_alarm_t rtc_min_tc_create_minute_alarm(void)
{
    struct rt_alarm_setup setup;

    rt_memset(&setup, 0, sizeof(setup));
    setup.flag = RT_ALARM_MINUTE;
    rt_memset(&setup.wktime, 0, sizeof(setup.wktime));
    setup.wktime.tm_sec = 0;

    return rt_alarm_create(rtc_min_tc_minute_cb, &setup);
}

/*
 * The scenario reported in #12108: an ONESHOT alarm is stopped while a
 * per-minute alarm configured for a later minute is still running. Stopping the
 * first alarm runs an alarm update, and that update used to dispatch the second
 * one because only tm_sec was compared and both happened to be 0.
 */
static void rtc_minute_not_dispatched_by_other_update(void)
{
    struct rt_alarm_setup other_setup;
    time_t later;

    rtc_min_tc_minute_hits = 0;

    /* freeze the RTC at hh:00:00, so the per-minute alarm is a full minute away */
    uassert_int_equal(rtc_min_tc_set_time(
                          rtc_min_tc_make_time(RTC_MIN_TC_HOUR, RTC_MIN_TC_MINUTE, 0)),
                      RT_EOK);

    /* an ONESHOT alarm far in the future, only used to be stopped */
    later = rtc_min_tc_make_time(RTC_MIN_TC_HOUR + 1, 0, 0);
    rt_memset(&other_setup, 0, sizeof(other_setup));
    other_setup.flag = RT_ALARM_ONESHOT;
#ifdef RT_ALARM_USING_LOCAL_TIME
    localtime_r(&later, &other_setup.wktime);
#else
    gmtime_r(&later, &other_setup.wktime);
#endif
    rtc_min_tc_other = rt_alarm_create(rtc_min_tc_other_cb, &other_setup);
    uassert_not_null(rtc_min_tc_other);

    rtc_min_tc_minute = rtc_min_tc_create_minute_alarm();
    uassert_not_null(rtc_min_tc_minute);

    uassert_int_equal(rt_alarm_start(rtc_min_tc_other), RT_EOK);
    uassert_int_equal(rt_alarm_start(rtc_min_tc_minute), RT_EOK);

    /*
     * This update runs while the current second still equals the alarm's tm_sec,
     * which is exactly the condition the buggy comparison looked at.
     */
    uassert_int_equal(rt_alarm_stop(rtc_min_tc_other), RT_EOK);
    uassert_int_equal(rt_alarm_delete(rtc_min_tc_other), RT_EOK);
    rtc_min_tc_other = RT_NULL;

    LOG_I("per-minute hits right after stopping the other alarm: %u",
          (unsigned)rtc_min_tc_minute_hits);

    uassert_int_equal(rtc_min_tc_minute_hits, 0);
}

/* the alarm must still fire once its own minute is reached */
static void rtc_minute_fires_when_due(void)
{
    int waited = 0;

    rtc_min_tc_minute_hits = 0;

    if (rtc_min_tc_minute == RT_NULL)
    {
        rtc_min_tc_minute = rtc_min_tc_create_minute_alarm();
        uassert_not_null(rtc_min_tc_minute);
        uassert_int_equal(rt_alarm_start(rtc_min_tc_minute), RT_EOK);
    }

    /* one second before the alarm minute, so the wait stays short */
    uassert_int_equal(rtc_min_tc_set_time(
                          rtc_min_tc_make_time(RTC_MIN_TC_HOUR, RTC_MIN_TC_MINUTE, 59)),
                      RT_EOK);

    while ((rtc_min_tc_minute_hits == 0) && (waited < RTC_MIN_TC_WAIT_SEC))
    {
        rt_thread_mdelay(1000);
        waited++;
    }

    LOG_I("per-minute alarm fired after %d s, hits: %u", waited,
          (unsigned)rtc_min_tc_minute_hits);
    uassert_true(rtc_min_tc_minute_hits >= 1);
}

/*
 * A scan that arrives one second late must still fire the alarm and move
 * wktime to the next minute. Without the due check the trigger stayed at
 * 13:00:00 and the 13:01:00 period was missed because tm_min no longer matched.
 */
static void rtc_minute_late_scan(void)
{
    rt_alarm_t alarm;
    struct rt_alarm_setup setup;
    time_t target;

    if (rtc_min_tc_minute != RT_NULL)
    {
        rt_alarm_stop(rtc_min_tc_minute);
        rt_alarm_delete(rtc_min_tc_minute);
        rtc_min_tc_minute = RT_NULL;
    }
    rtc_min_tc_minute_hits = 0;

    /* freeze the RTC at 12:59:00, so the alarm target becomes 13:00:00 */
    uassert_int_equal(rtc_min_tc_set_time(
                          rtc_min_tc_make_time(RTC_MIN_TC_HOUR, 59, 0)),
                      RT_EOK);

    rt_memset(&setup, 0, sizeof(setup));
    setup.flag = RT_ALARM_MINUTE;
    setup.wktime.tm_sec = 0;

    alarm = rt_alarm_create(rtc_min_tc_minute_cb, &setup);
    uassert_not_null(alarm);
    if (alarm == RT_NULL)
    {
        return;
    }
    uassert_int_equal(rt_alarm_start(alarm), RT_EOK);

    uassert_int_equal(alarm->wktime.tm_hour, RTC_MIN_TC_HOUR + 1);
    uassert_int_equal(alarm->wktime.tm_min, 0);
    uassert_int_equal(alarm->wktime.tm_sec, 0);

    /* the first scan arrives one second late, at 13:00:01 */
    target = rtc_min_tc_make_time(RTC_MIN_TC_HOUR + 1, 0, 1);
    uassert_int_equal(rtc_min_tc_set_time(target), RT_EOK);
    rt_alarm_update(RT_NULL, 0);

    LOG_I("late scan at 13:00:01: hits=%u, next=%02d:%02d:%02d",
          (unsigned)rtc_min_tc_minute_hits,
          alarm->wktime.tm_hour, alarm->wktime.tm_min, alarm->wktime.tm_sec);
    uassert_int_equal(rtc_min_tc_minute_hits, 1);
    uassert_int_equal(alarm->wktime.tm_min, 1);

    /* the following period must not be missed */
    target = rtc_min_tc_make_time(RTC_MIN_TC_HOUR + 1, 1, 0);
    uassert_int_equal(rtc_min_tc_set_time(target), RT_EOK);
    rt_alarm_update(RT_NULL, 0);

    uassert_int_equal(rtc_min_tc_minute_hits, 2);
    uassert_int_equal(alarm->wktime.tm_min, 2);

    uassert_int_equal(rt_alarm_stop(alarm), RT_EOK);
    uassert_int_equal(rt_alarm_delete(alarm), RT_EOK);
}

static rt_err_t utest_tc_init(void)
{
    rtc_min_tc_rtc = rt_device_find("rtc");
    if (rtc_min_tc_rtc == RT_NULL)
    {
        LOG_E("RTC device rtc is not registered");
        return -RT_ERROR;
    }
    if (rtc_min_tc_rtc->type != RT_Device_Class_RTC)
    {
        LOG_E("Device rtc is not an RTC device");
        return -RT_ERROR;
    }
    if (rt_device_open(rtc_min_tc_rtc, RT_DEVICE_OFLAG_RDWR) != RT_EOK)
    {
        return -RT_ERROR;
    }
    rtc_min_tc_rtc_open = RT_TRUE;

    rtc_min_tc_saved_time = 0;
    rtc_min_tc_time_saved =
        (rt_device_control(rtc_min_tc_rtc, RT_DEVICE_CTRL_RTC_GET_TIME,
                           &rtc_min_tc_saved_time) == RT_EOK);

    rtc_min_tc_other = RT_NULL;
    rtc_min_tc_minute = RT_NULL;
    rtc_min_tc_minute_hits = 0;

    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    if (rtc_min_tc_minute != RT_NULL)
    {
        rt_alarm_stop(rtc_min_tc_minute);
        rt_alarm_delete(rtc_min_tc_minute);
        rtc_min_tc_minute = RT_NULL;
    }
    if (rtc_min_tc_other != RT_NULL)
    {
        rt_alarm_stop(rtc_min_tc_other);
        rt_alarm_delete(rtc_min_tc_other);
        rtc_min_tc_other = RT_NULL;
    }

    if (rtc_min_tc_rtc_open)
    {
        if (rtc_min_tc_time_saved)
        {
            rt_device_control(rtc_min_tc_rtc, RT_DEVICE_CTRL_RTC_SET_TIME,
                              &rtc_min_tc_saved_time);
        }
        rt_device_close(rtc_min_tc_rtc);
        rtc_min_tc_rtc = RT_NULL;
        rtc_min_tc_rtc_open = RT_FALSE;
    }

    return RT_EOK;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(rtc_minute_not_dispatched_by_other_update);
    UTEST_UNIT_RUN(rtc_minute_fires_when_due);
    UTEST_UNIT_RUN(rtc_minute_late_scan);
}

UTEST_TC_EXPORT(testcase,
                "components.drivers.rtc.alarm_minute",
                utest_tc_init,
                utest_tc_cleanup,
                RTC_MIN_TC_WAIT_SEC + 30);

#endif /* RT_UTEST_RTC_ALARM_MINUTE */
