/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <interrupt.h>
#include <sys/time.h>
#include "aic_soc.h"

/* D21x User Manual 10.3. The always-on domain stores each byte in
 * the low bits of a separate register. TCNT is a single 32-bit read. */
#define RTC_BASE      0x19030000UL
#define RTC_CTL       (RTC_BASE + 0x00)
#define RTC_INIT      (RTC_BASE + 0x04)
#define RTC_IRQ_EN    (RTC_BASE + 0x08)
#define RTC_IRQ_STA   (RTC_BASE + 0x0c)
#define RTC_TIME      (RTC_BASE + 0x20)
#define RTC_ALARM     (RTC_BASE + 0x30)
#define RTC_KEY       (RTC_BASE + 0xfc)
#define RTC_TCNT      (RTC_BASE + 0x800)
#define RTC_UNLOCK    0xacU
#define RTC_COUNT_EN  (1U << 0)
#define RTC_ALARM_EN  (1U << 2)
#define RTC_ALARM_IRQ (1U << 0)
#define RTC_IRQ       50

static rt_rtc_dev_t rtc;

static void rtc_write_seconds(rt_ubase_t reg, rt_uint32_t seconds)
{
    for (int i = 0; i < 4; i++)
    {
        aic_write32(reg + 4 * i, seconds & 0xff);
        seconds >>= 8;
    }
}

static rt_err_t rtc_get_secs(time_t *seconds)
{
    if (!seconds)
    {
        return -RT_EINVAL;
    }
    *seconds = aic_read32(RTC_TCNT);
    return RT_EOK;
}

static rt_err_t rtc_set_secs(time_t *seconds)
{
    rt_base_t level;
    rt_uint32_t ctl;

    if (!seconds || (rt_uint64_t)*seconds > RT_UINT32_MAX)
    {
        return -RT_EINVAL;
    }
    level = rt_hw_interrupt_disable();
    ctl = aic_read32(RTC_CTL);
    aic_write32(RTC_KEY, RTC_UNLOCK);
    aic_write32(RTC_CTL, ctl & ~RTC_COUNT_EN);
    rtc_write_seconds(RTC_TIME, *seconds);
    aic_write32(RTC_INIT, 1);
    aic_write32(RTC_CTL, ctl | RTC_COUNT_EN);
    aic_write32(RTC_KEY, 0);
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

#ifdef RT_USING_ALARM
static void rtc_isr(int vector, void *param)
{
    if (aic_read32(RTC_IRQ_STA) & RTC_ALARM_IRQ)
    {
        aic_write32(RTC_KEY, RTC_UNLOCK);
        aic_write32(RTC_CTL, aic_read32(RTC_CTL) & ~RTC_ALARM_EN);
        aic_write32(RTC_IRQ_STA, RTC_ALARM_IRQ);
        aic_write32(RTC_KEY, 0);
        rt_alarm_update(&rtc.parent, 1);
    }
}

static rt_err_t rtc_set_alarm(struct rt_rtc_wkalarm *alarm)
{
    rt_base_t level;
    time_t target = 0;
    rt_uint32_t ctl;

    if (!alarm)
    {
        return -RT_EINVAL;
    }
    if (alarm->enable)
    {
        struct tm tm = { 0 };

        tm.tm_year = alarm->tm_year;
        tm.tm_mon = alarm->tm_mon;
        tm.tm_mday = alarm->tm_mday;
        tm.tm_hour = alarm->tm_hour;
        tm.tm_min = alarm->tm_min;
        tm.tm_sec = alarm->tm_sec;
#ifdef RT_ALARM_USING_LOCAL_TIME
        tm.tm_isdst = -1;
        target = mktime(&tm);
#else
        target = timegm(&tm);
#endif
        if ((rt_uint64_t)target > RT_UINT32_MAX)
        {
            return -RT_EINVAL;
        }
    }
    level = rt_hw_interrupt_disable();
    if (alarm->enable && target <= aic_read32(RTC_TCNT))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EINVAL;
    }
    ctl = aic_read32(RTC_CTL) & ~RTC_ALARM_EN;
    aic_write32(RTC_KEY, RTC_UNLOCK);
    aic_write32(RTC_CTL, ctl);
    aic_write32(RTC_IRQ_STA, RTC_ALARM_IRQ);
    if (alarm->enable)
    {
        rtc_write_seconds(RTC_ALARM, target);
        aic_write32(RTC_CTL, ctl | RTC_ALARM_EN);
        /* TCNT can advance while the four alarm bytes are written. */
        if (target <= aic_read32(RTC_TCNT))
        {
            aic_write32(RTC_CTL, ctl);
            aic_write32(RTC_IRQ_STA, RTC_ALARM_IRQ);
            aic_write32(RTC_KEY, 0);
            rt_hw_interrupt_enable(level);
            rt_alarm_update(&rtc.parent, 1);
            return RT_EOK;
        }
    }
    aic_write32(RTC_KEY, 0);
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t rtc_get_alarm(struct rt_rtc_wkalarm *alarm)
{
    struct tm tm;
    time_t seconds = 0;
    rt_base_t level;

    if (!alarm)
    {
        return -RT_EINVAL;
    }
    level = rt_hw_interrupt_disable();
    alarm->enable = !!(aic_read32(RTC_CTL) & RTC_ALARM_EN);
    for (int i = 3; i >= 0; i--)
    {
        seconds = (seconds << 8) | (aic_read32(RTC_ALARM + 4 * i) & 0xff);
    }
    rt_hw_interrupt_enable(level);
#ifdef RT_ALARM_USING_LOCAL_TIME
    localtime_r(&seconds, &tm);
#else
    gmtime_r(&seconds, &tm);
#endif
    alarm->tm_year = tm.tm_year;
    alarm->tm_mon = tm.tm_mon;
    alarm->tm_mday = tm.tm_mday;
    alarm->tm_hour = tm.tm_hour;
    alarm->tm_min = tm.tm_min;
    alarm->tm_sec = tm.tm_sec;
    return RT_EOK;
}
#endif

static rt_err_t rtc_init(void)
{
    rt_base_t level = rt_hw_interrupt_disable();

    aic_write32(RTC_KEY, RTC_UNLOCK);
    /* Preserve time across warm boots, but do not deliver a loader alarm
     * to a newly initialized alarm service. */
    aic_write32(RTC_IRQ_EN, 0);
    aic_write32(RTC_CTL, (aic_read32(RTC_CTL) & ~RTC_ALARM_EN) | RTC_COUNT_EN);
    aic_write32(RTC_IRQ_STA, RTC_ALARM_IRQ);
#ifdef RT_USING_ALARM
    aic_write32(RTC_IRQ_EN, RTC_ALARM_IRQ);
    rt_hw_interrupt_install(IRQ_PLIC(RTC_IRQ), rtc_isr, RT_NULL, "rtc");
    rt_hw_interrupt_umask(IRQ_PLIC(RTC_IRQ));
#endif
    aic_write32(RTC_KEY, 0);
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static const struct rt_rtc_ops rtc_ops = {
    .init = rtc_init,
    .get_secs = rtc_get_secs,
    .set_secs = rtc_set_secs,
#ifdef RT_USING_ALARM
    .get_alarm = rtc_get_alarm,
    .set_alarm = rtc_set_alarm,
#endif
};

static int aic_rtc_register(void)
{
    rt_err_t ret;

    rtc.ops = &rtc_ops;
    ret = rt_hw_rtc_register(&rtc, "rtc", RT_DEVICE_FLAG_RDWR, RT_NULL);
    if (ret != RT_EOK)
    {
        return ret;
    }

    /* Time and alarm clients may call control before opening the device. */
    return rt_device_init(&rtc.parent);
}
INIT_DEVICE_EXPORT(aic_rtc_register);
