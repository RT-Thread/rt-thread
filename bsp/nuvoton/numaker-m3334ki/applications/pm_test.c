/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rtconfig.h>

#if defined(RT_USING_PM)

#include "drv_sys.h"
#include <rtthread.h>
#include <rtdevice.h>
#include <sys/time.h>

#if defined(RT_USING_PIN)

/* defined the BTN0 pin: PB.0 */
#define BTN0   NU_GET_PININDEX(NU_PB, 0)

/* defined the BTN1 pin: PB.1 */
#define BTN1   NU_GET_PININDEX(NU_PB, 1)

static volatile rt_int32_t s_btn_press_count = 0;

static void nu_btn0_event_cb(void *args)
{
    RT_UNUSED(args);

    if (++s_btn_press_count > 4)
    {
        /* Request normal mode */
        rt_pm_request(PM_SLEEP_MODE_NONE);
        s_btn_press_count = 0;
    }
}

static int pm_cko_enable(void)
{
    rt_kprintf("Enable CLKO function to observe HCLK/4 waveform.\n");

    CLK_EnableCKO(CLK_CLKSEL1_CLKOSEL_HCLK, 1, 0);
    SYS->GPC_MFP3 = (SYS->GPC_MFP3 & ~SYS_GPC_MFP3_PC13MFP_Msk) | SYS_GPC_MFP3_PC13MFP_CLKO;

    return RT_EOK;
}
MSH_CMD_EXPORT(pm_cko_enable, enable CLKO HCLK/4 output);

#if defined(BOARD_USING_NUFUN_BUTTON)
static int pm_test_pin_init(void)
{
    rt_err_t ret;

    /* Configure BTN0/BTN1 as input mode with falling-edge interrupt */
    rt_pin_mode(BTN0, PIN_MODE_INPUT);
    ret = rt_pin_attach_irq(BTN0, PIN_IRQ_MODE_FALLING, nu_btn0_event_cb, (void *)BTN0);
    if (ret == RT_EOK)
    {
        ret = rt_pin_irq_enable(BTN0, PIN_IRQ_ENABLE);
    }
    if (ret != RT_EOK)
    {
        return ret;
    }

    rt_pin_mode(BTN1, PIN_MODE_INPUT);
    ret = rt_pin_attach_irq(BTN1, PIN_IRQ_MODE_FALLING, nu_btn0_event_cb, (void *)BTN1);
    if (ret == RT_EOK)
    {
        ret = rt_pin_irq_enable(BTN1, PIN_IRQ_ENABLE);
    }
    if (ret != RT_EOK)
    {
        return ret;
    }

    /* Enable interrupt debounce (1024 LIRC clocks) on PB.0 / PB.1 */
    GPIO_SET_DEBOUNCE_TIME(PB, GPIO_DBCTL_DBCLKSRC_LIRC, GPIO_DBCTL_DBCLKSEL_1024);
    GPIO_ENABLE_DEBOUNCE(PB, BIT0 | BIT1);

    return RT_EOK;
}
MSH_CMD_EXPORT(pm_test_pin_init, init PM test wakeup buttons);
#endif
#endif /* RT_USING_PIN */

#if defined(RT_USING_ALARM)

#define ENCODE_TM(tm, year, mon, mday, hour, min, sec)      \
do                                                          \
{                                                           \
    rt_memset(&(tm), 0, sizeof(tm));                        \
    (tm).tm_year = (year) - 1900;                           \
    (tm).tm_mon  = (mon) - 1;                               \
    (tm).tm_mday = (mday);                                  \
    (tm).tm_hour = (hour);                                  \
    (tm).tm_min  = (min);                                   \
    (tm).tm_sec  = (sec);                                   \
} while (0)

static struct rt_semaphore s_alarm_sem;
static rt_bool_t s_alarm_sem_inited = RT_FALSE;

static void rt_alarm_cb(rt_alarm_t alarm, time_t timestamp)
{
    rt_pm_request(PM_SLEEP_MODE_NONE);

    if (s_alarm_sem_inited)
    {
        rt_sem_release(&s_alarm_sem);
    }

    rt_kprintf("[%s/%u] alarm=%p, ts=%lu\n", __func__, (unsigned int)rt_tick_get(), alarm, (unsigned long)timestamp);
}

static int pm_test_rtc_alarm(void)
{
    struct rt_alarm_setup alarm_setup;
    struct rt_alarm *alarm = RT_NULL;
    rt_device_t rtc_dev;
    struct tm tm;
    time_t tw = 0;
    rt_err_t ret = -RT_ERROR;

    rtc_dev = rt_device_find("rtc");
    if (rtc_dev == RT_NULL)
    {
        rt_kprintf("Can't find rtc device!\n");
        return -RT_ENOSYS;
    }

    if (rt_device_open(rtc_dev, RT_DEVICE_OFLAG_RDWR) != RT_EOK)
    {
        rt_kprintf("Can't open rtc device!\n");
        return -RT_ERROR;
    }

    if (!s_alarm_sem_inited)
    {
        if (rt_sem_init(&s_alarm_sem, "pm_alm", 0, RT_IPC_FLAG_FIFO) != RT_EOK)
        {
            rt_device_close(rtc_dev);
            return -RT_ERROR;
        }
        s_alarm_sem_inited = RT_TRUE;
    }

    rt_memset(&alarm_setup.wktime, RT_ALARM_TM_NOW, sizeof(struct tm));
    ENCODE_TM(tm, 2024, 5, 28, 15, 15, 0);
    ENCODE_TM(alarm_setup.wktime, 2024, 5, 28, 15, 15, 10);

    tw = timegm(&tm);
    if (rt_device_control(rtc_dev, RT_DEVICE_CTRL_RTC_SET_TIME, &tw) != RT_EOK)
    {
        rt_device_close(rtc_dev);
        return -RT_ERROR;
    }

    alarm_setup.flag = RT_ALARM_ONESHOT;
    alarm = rt_alarm_create(rt_alarm_cb, &alarm_setup);
    if (alarm == RT_NULL)
    {
        rt_device_close(rtc_dev);
        return -RT_ENOMEM;
    }

    if (rt_alarm_start(alarm) == RT_EOK)
    {
        rt_uint8_t mode = PM_SLEEP_MODE_STANDBY;
        rt_kprintf("Sleep 10 seconds waiting for RTC alarm.\n");

        rt_pm_request(mode);
        for (int i = (mode - 1); i >= 0; i--)
        {
            rt_pm_release_all(i);
        }

        ret = rt_sem_take(&s_alarm_sem, rt_tick_from_millisecond(15000));
        rt_pm_release(mode);
        rt_alarm_stop(alarm);
    }

    rt_alarm_delete(alarm);
    rt_device_close(rtc_dev);

    return ret;
}
MSH_CMD_EXPORT(pm_test_rtc_alarm, test rtc alarm);
#endif /* RT_USING_ALARM */

#endif /* RT_USING_PM */

