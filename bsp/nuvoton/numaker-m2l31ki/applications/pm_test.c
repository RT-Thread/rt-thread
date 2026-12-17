/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtconfig.h>

#if defined(RT_USING_PM)

#include "NuMicro.h"
#include <rtthread.h>
#include <rtdevice.h>
#include <sys/time.h>

#if defined(RT_USING_PIN)

/* defined the BTN0 pin: PB.2, BTN1 pin: PB.3 */
#define BTN0 "PB.2"
#define BTN1 "PB.3"

static volatile rt_uint32_t s_btn_press_count = 0;

static void nu_btn0_event_cb(void *args)
{
    RT_UNUSED(args);

    s_btn_press_count++;
    if (s_btn_press_count > 4U)
    {
        /* Request normal mode */
        rt_pm_request(PM_SLEEP_MODE_NONE);
        s_btn_press_count = 0U;
    }
}

static int pm_test_pin(void)
{
    rt_base_t btn0 = rt_pin_get(BTN0);
    rt_base_t btn1 = rt_pin_get(BTN1);

    if ((btn0 < 0) || (btn1 < 0))
    {
        return -RT_ERROR;
    }

    /* Configure BTN0/BTN1 as Input mode and enable interrupt by falling edge trigger */
    rt_pin_mode(btn0, PIN_MODE_INPUT);
    if (rt_pin_attach_irq(btn0, PIN_IRQ_MODE_FALLING, nu_btn0_event_cb, (void *)(rt_ubase_t)btn0) != RT_EOK)
    {
        return -RT_ERROR;
    }
    rt_pin_irq_enable(btn0, PIN_IRQ_ENABLE);

    rt_pin_mode(btn1, PIN_MODE_INPUT);
    if (rt_pin_attach_irq(btn1, PIN_IRQ_MODE_FALLING, nu_btn0_event_cb, (void *)(rt_ubase_t)btn1) != RT_EOK)
    {
        return -RT_ERROR;
    }
    rt_pin_irq_enable(btn1, PIN_IRQ_ENABLE);

    /* Enable interrupt de-bounce function (PB.2 / PB.3, 1024 LIRC clocks) */
    GPIO_SET_DEBOUNCE_TIME(PB, GPIO_DBCTL_DBCLKSRC_LIRC, GPIO_DBCTL_DBCLKSEL_1024);
    GPIO_ENABLE_DEBOUNCE(PB, BIT2 | BIT3);

    return RT_EOK;
}
MSH_CMD_EXPORT(pm_test_pin, enable PM wake - up buttons on PB2 and PB3);
#endif /* defined(RT_USING_PIN) */

void pm_sleep_before(rt_uint8_t mode)
{
    switch (mode)
    {
    case PM_SLEEP_MODE_STANDBY:
    /* FALLTHROUGH */
    case PM_SLEEP_MODE_SHUTDOWN:
        rt_kprintf("[%u]ZzZzZ\n", (unsigned int)mode);
        break;

    default:
        return;
    }
}

void pm_get_wksrc(void)
{
    rt_uint32_t rst_src;

    if ((rst_src = CLK_GetPMUWKSrc()) != 0U)
    {
        /* Release I/O hold status after wake-up from Standby Power-down Mode (SPD) */
        CLK->IOPDCTL = 1U;

        rt_kprintf("CLK_PMUSTS: 0x%08lX\n", (unsigned long)rst_src);

        if ((rst_src & CLK_PMUSTS_ACMPWK0_Msk) != 0U)
        {
            rt_kprintf("Wake-up source is ACMP.\n");
        }
        if ((rst_src & CLK_PMUSTS_RTCWK_Msk) != 0U)
        {
            rt_kprintf("Wake-up source is RTC.\n");
        }
        if ((rst_src & CLK_PMUSTS_TMRWK_Msk) != 0U)
        {
            rt_kprintf("Wake-up source is Wake-up Timer.\n");
        }
        if ((rst_src & CLK_PMUSTS_GPCWK0_Msk) != 0U)
        {
            rt_kprintf("Wake-up source is GPIO PortC.\n");
        }
        if ((rst_src & CLK_PMUSTS_LVRWK_Msk) != 0U)
        {
            rt_kprintf("Wake-up source is LVR.\n");
        }
        if ((rst_src & CLK_PMUSTS_BODWK_Msk) != 0U)
        {
            rt_kprintf("Wake-up source is BOD.\n");
        }

        /* Clear Power Manager Status register */
        CLK->PMUSTS = CLK_PMUSTS_CLRWK_Msk;
    }
}

void pm_set_wksrc(rt_uint8_t mode)
{
    switch (mode)
    {
    case PM_SLEEP_MODE_STANDBY:
    /* FALLTHROUGH */
    case PM_SLEEP_MODE_SHUTDOWN:
        /* Enable RTC wake-up. */
        CLK_ENABLE_RTCWK();

        /* Configure PC.0 as input mode for SPD Power-down Wake-up Pin */
        GPIO_SetMode(PC, BIT0, GPIO_MODE_INPUT);
        CLK_EnableSPDWKPin(2, 0, CLK_SPDWKPIN_RISING, CLK_SPDWKPIN_DEBOUNCEDIS);
        break;
    default:
        return;
    }
}

static int pm_cko_init(void)
{
    rt_kprintf("Enable CLKO function to observe HCLK/4 waveform on PC.13.\n");

    /* HCLK / (2^(1+1)) = HCLK / 4 */
    CLK_EnableCKO(CLK_CLKSEL1_CLKOSEL_HCLK, 1, 0);
    SYS->GPC_MFP3 = (SYS->GPC_MFP3 & ~SYS_GPC_MFP3_PC13MFP_Msk) | SYS_GPC_MFP3_PC13MFP_CLKO;

    return RT_EOK;
}
MSH_CMD_EXPORT(pm_cko_init, enable CLKO HCLK / 4 output on PC.13);

#if defined(RT_USING_ALARM)

#define ENCODE_TM(tm, year, mon, mday, hour, min, sec) \
    do                                                 \
    {                                                  \
        (tm).tm_year = (year) - 1900;                  \
        (tm).tm_mon = (mon) - 1;                       \
        (tm).tm_mday = (mday);                         \
        (tm).tm_hour = (hour);                         \
        (tm).tm_min = (min);                           \
        (tm).tm_sec = (sec);                           \
    } while (0)

static struct rt_semaphore s_alarm_sem;
static rt_bool_t s_alarm_sem_inited = RT_FALSE;

static void rt_alarm_cb(rt_alarm_t alarm, time_t timestamp)
{
    /* Request normal mode */
    rt_pm_request(PM_SLEEP_MODE_NONE);

    if (s_alarm_sem_inited)
    {
        rt_sem_release(&s_alarm_sem);
    }

    rt_kprintf("[%s/%lu] alarm=%p, ts=%lu\n",
               __func__,
               (unsigned long)rt_tick_get(),
               (void *)alarm,
               (unsigned long)timestamp);
}

static int pm_test_rtc_alarm(void)
{
    struct rt_alarm_setup alarm_setup;
    struct rt_alarm *alarm = RT_NULL;
    rt_device_t rtc_dev;
    struct tm tm;
    time_t tw = 0;
    rt_err_t ret = RT_EOK;

    if (!s_alarm_sem_inited)
    {
        if (rt_sem_init(&s_alarm_sem, "pm_alm", 0, RT_IPC_FLAG_PRIO) != RT_EOK)
        {
            return -RT_ERROR;
        }
        s_alarm_sem_inited = RT_TRUE;
    }
    else
    {
        rt_sem_control(&s_alarm_sem, RT_IPC_CMD_RESET, RT_NULL);
    }

    rtc_dev = rt_device_find("rtc");
    if (rtc_dev == RT_NULL)
    {
        rt_kprintf("Can't find rtc device!\n");
        return -RT_ERROR;
    }

    if (rt_device_open(rtc_dev, RT_DEVICE_OFLAG_RDWR) != RT_EOK)
    {
        rt_kprintf("Can't open rtc device!\n");
        return -RT_ERROR;
    }

    rt_memset(&alarm_setup, 0, sizeof(alarm_setup));
    rt_memset(&tm, 0, sizeof(tm));

    /* Set the current date and time (2024-05-28 15:15:00) */
    ENCODE_TM(tm, 2024, 5, 28, 15, 15, 0);
    /* Set the wake-up date and time (2024-05-28 15:15:10) */
    ENCODE_TM(alarm_setup.wktime, 2024, 5, 28, 15, 15, 10);

    tw = timegm(&tm);
    rt_device_control(rtc_dev, RT_DEVICE_CTRL_RTC_SET_TIME, &tw);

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
        rt_int32_t i;

        rt_kprintf("Sleep 10 seconds waiting for alarm.\n");

        rt_pm_request(mode);
        for (i = (rt_int32_t)(mode - 1U); i >= 0; i--)
        {
            rt_pm_release_all((rt_uint8_t)i);
        }

        ret = rt_sem_take(&s_alarm_sem, rt_tick_from_millisecond(15000));
        if (ret != RT_EOK)
        {
            rt_kprintf("RTC alarm wait timeout (%d).\n", ret);
        }

        rt_pm_release(mode);
        rt_alarm_stop(alarm);
    }
    else
    {
        ret = -RT_ERROR;
    }

    rt_alarm_delete(alarm);
    rt_device_close(rtc_dev);

    return ret;
}
MSH_CMD_EXPORT(pm_test_rtc_alarm, test rtc alarm);
#endif /* defined(RT_USING_ALARM) */

#endif /* defined(RT_USING_PM) */

