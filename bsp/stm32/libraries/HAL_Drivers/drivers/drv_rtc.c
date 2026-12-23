/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date         Author        Notes
 * 2018-12-04   balanceTWK    first version
 * 2020-10-14   PeakRacing Porting for stm32wbxx
 * 2021-02-05   Meco Man      fix the problem of mixing local time and UTC time
 * 2021-07-05   iysheng       implement RTC framework V2.0
 * 2025-06-05   RCSN          add local time conversion for get timeval and set stamp
 * 0206-02-03   wdfk_prog     compute tv_usec from SecondFraction/SubSeconds
 */

#include "board.h"
#include <sys/time.h>
#include <rtdevice.h>
#include <drv_common.h>

#ifdef BSP_USING_ONCHIP_RTC

#ifndef RTC_BKP_DR1
#define RTC_BKP_DR1 RT_NULL
#endif

/* #define DRV_DEBUG*/
#define LOG_TAG             "drv.rtc"
#include <drv_log.h>

#define BKUP_REG_DATA 0xA5A5

struct rtc_device_object
{
    rt_rtc_dev_t  rtc_dev;
#ifdef RT_USING_ALARM
    struct rt_rtc_wkalarm   wkalarm;
    struct rt_mutex alarm_lock;
    rt_bool_t wkalarm_invalid;
#endif
};

#ifdef RT_USING_ALARM
static rt_err_t rtc_alarm_time_set(const struct rt_rtc_wkalarm *wkalarm);
static int rt_rtc_alarm_init(void);
static RTC_AlarmTypeDef Alarm_InitStruct = { 0 };
#endif

static struct rtc_device_object rtc_device;
static RTC_HandleTypeDef RTC_Handler;

#ifdef SOC_SERIES_STM32H7
rt_weak uint32_t HAL_RTCEx_BKUPRead(const RTC_HandleTypeDef *hrtc, uint32_t BackupRegister)
#else
rt_weak uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *hrtc, uint32_t BackupRegister)
#endif
{
    return (~BKUP_REG_DATA);
}

#ifdef SOC_SERIES_STM32H7
rt_weak void HAL_RTCEx_BKUPWrite(const RTC_HandleTypeDef *hrtc, uint32_t BackupRegister, uint32_t Data)
#else
rt_weak void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *hrtc, uint32_t BackupRegister, uint32_t Data)
#endif
{
    return;
}

static rt_err_t stm32_rtc_get_timeval(struct timeval *tv)
{
    RTC_TimeTypeDef RTC_TimeStruct = {0};
    RTC_DateTypeDef RTC_DateStruct = {0};
    struct tm tm_new = {0};

    if (tv == RT_NULL)
    {
        return -RT_EINVAL;
    }

    if (HAL_RTC_GetTime(&RTC_Handler, &RTC_TimeStruct, RTC_FORMAT_BIN) != HAL_OK)
    {
        return -RT_ERROR;
    }
    if (HAL_RTC_GetDate(&RTC_Handler, &RTC_DateStruct, RTC_FORMAT_BIN) != HAL_OK)
    {
        return -RT_ERROR;
    }

    tm_new.tm_sec  = RTC_TimeStruct.Seconds;
    tm_new.tm_min  = RTC_TimeStruct.Minutes;
    tm_new.tm_hour = RTC_TimeStruct.Hours;
    tm_new.tm_mday = RTC_DateStruct.Date;
    tm_new.tm_mon  = RTC_DateStruct.Month - 1;
    tm_new.tm_year = RTC_DateStruct.Year + 100;

#ifdef RT_ALARM_USING_LOCAL_TIME
    tv->tv_sec = mktime(&tm_new);
#else
    tv->tv_sec = timegm(&tm_new);
#endif
    tv->tv_usec = 0U;
/* F1 RTC does not have SSR/PRER */
#if defined(RTC_SSR_SS) && defined(RTC_PRER_PREDIV_S)
    /*
    * You can use SubSeconds and SecondFraction (sTime structure fields
    * returned) to convert SubSeconds value in second fraction ratio with
    * time unit following generic formula:
    * Second fraction ratio * time_unit =
    *    [(SecondFraction - SubSeconds) / (SecondFraction + 1)] * time_unit
    * This conversion can be performed only if no shift operation is pending
    * (ie. SHFP=0) when PREDIV_S >= SS
    */
#if defined(RTC_ISR_SHPF)
    if (READ_BIT(RTC->ISR, RTC_ISR_SHPF) == 0U)
#endif /* RTC_ISR_SHPF */
    {
        uint32_t sf = RTC_TimeStruct.SecondFraction;
        uint32_t ss = RTC_TimeStruct.SubSeconds;
        if ((sf != 0U) && (ss <= sf))
        {
            tv->tv_usec = (uint32_t)(((sf - ss) * 1000000ULL) / (sf + 1U));
        }
    }
#endif /* defined(RTC_SSR_SS) && defined(RTC_PRER_PREDIV_S) */
    return RT_EOK;
}

static rt_err_t set_rtc_time_stamp(time_t time_stamp)
{
    RTC_TimeTypeDef RTC_TimeStruct = {0};
    RTC_DateTypeDef RTC_DateStruct = {0};
    struct tm tm = {0};
#ifdef RT_ALARM_USING_LOCAL_TIME
    if (localtime_r(&time_stamp, &tm) == RT_NULL)
#else
    if (gmtime_r(&time_stamp, &tm) == RT_NULL)
#endif
    {
        return -RT_ERROR;
    }
    if (tm.tm_year < 100 || tm.tm_year > 199)
    {
        return -RT_ERROR;
    }

    RTC_TimeStruct.Seconds = tm.tm_sec ;
    RTC_TimeStruct.Minutes = tm.tm_min ;
    RTC_TimeStruct.Hours   = tm.tm_hour;
    RTC_DateStruct.Date    = tm.tm_mday;
    RTC_DateStruct.Month   = tm.tm_mon + 1 ;
    RTC_DateStruct.Year    = tm.tm_year - 100;
    RTC_DateStruct.WeekDay = (tm.tm_wday == 0) ? RTC_WEEKDAY_SUNDAY : (uint8_t)tm.tm_wday;

    if (HAL_RTC_SetTime(&RTC_Handler, &RTC_TimeStruct, RTC_FORMAT_BIN) != HAL_OK)
    {
        return -RT_ERROR;
    }
    if (HAL_RTC_SetDate(&RTC_Handler, &RTC_DateStruct, RTC_FORMAT_BIN) != HAL_OK)
    {
        return -RT_ERROR;
    }

    LOG_D("set rtc time.");
    HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR1, BKUP_REG_DATA);

#ifdef SOC_SERIES_STM32F1
    /* F1 series does't save year/month/date datas. so keep those datas to bkp reg */
    HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR2, RTC_DateStruct.Year);
    HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR3, RTC_DateStruct.Month);
    HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR4, RTC_DateStruct.Date);
    HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR5, RTC_DateStruct.WeekDay);
#endif

    return RT_EOK;
}

#ifdef SOC_SERIES_STM32F1
/* update RTC_BKP_DRx*/
static void rt_rtc_f1_bkp_update(void)
{
    RTC_DateTypeDef RTC_DateStruct = {0};

    HAL_PWR_EnableBkUpAccess();

    RTC_DateStruct.Year    = HAL_RTCEx_BKUPRead(&RTC_Handler, RTC_BKP_DR2);
    RTC_DateStruct.Month   = HAL_RTCEx_BKUPRead(&RTC_Handler, RTC_BKP_DR3);
    RTC_DateStruct.Date    = HAL_RTCEx_BKUPRead(&RTC_Handler, RTC_BKP_DR4);
    RTC_DateStruct.WeekDay = HAL_RTCEx_BKUPRead(&RTC_Handler, RTC_BKP_DR5);
    if (HAL_RTC_SetDate(&RTC_Handler, &RTC_DateStruct, RTC_FORMAT_BIN) != HAL_OK)
    {
        Error_Handler();
    }

    HAL_RTC_GetDate(&RTC_Handler, &RTC_DateStruct, RTC_FORMAT_BIN);
    if (HAL_RTCEx_BKUPRead(&RTC_Handler, RTC_BKP_DR4) != RTC_DateStruct.Date)
    {
        HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR1, BKUP_REG_DATA);
        HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR2, RTC_DateStruct.Year);
        HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR3, RTC_DateStruct.Month);
        HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR4, RTC_DateStruct.Date);
        HAL_RTCEx_BKUPWrite(&RTC_Handler, RTC_BKP_DR5, RTC_DateStruct.WeekDay);
    }
}
#endif

static rt_err_t rt_rtc_config(void)
{
    RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};

    HAL_PWR_EnableBkUpAccess();
    PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_RTC;
#if defined(BSP_RTC_USING_LSI)
    PeriphClkInitStruct.RTCClockSelection = RCC_RTCCLKSOURCE_LSI;
#elif defined(BSP_RTC_USING_LSE)
    PeriphClkInitStruct.RTCClockSelection = RCC_RTCCLKSOURCE_LSE;
#else
    PeriphClkInitStruct.RTCClockSelection = RCC_RTCCLKSOURCE_HSE_DIV32;
#endif
    HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct);

#if defined(SOC_SERIES_STM32WL) || defined(SOC_SERIES_STM32G0)
    __HAL_RCC_RTCAPB_CLK_ENABLE();
#endif

    /* Enable RTC Clock */
    __HAL_RCC_RTC_ENABLE();

    RTC_Handler.Instance = RTC;
    if (HAL_RTCEx_BKUPRead(&RTC_Handler, RTC_BKP_DR1) != BKUP_REG_DATA)
    {
        LOG_I("RTC hasn't been configured, please use <date> command to config.");

#if defined(SOC_SERIES_STM32F1)
        RTC_Handler.Init.OutPut = RTC_OUTPUTSOURCE_NONE;
        RTC_Handler.Init.AsynchPrediv = RTC_AUTO_1_SECOND;
#elif defined(SOC_SERIES_STM32F0)

        /* set the frequency division */
#ifdef BSP_RTC_USING_LSI
        RTC_Handler.Init.AsynchPrediv = 0XA0;
        RTC_Handler.Init.SynchPrediv = 0xFA;
#else
        RTC_Handler.Init.AsynchPrediv = 0X7F;
        RTC_Handler.Init.SynchPrediv = 0x0130;
#endif /* BSP_RTC_USING_LSI */

        RTC_Handler.Init.HourFormat = RTC_HOURFORMAT_24;
        RTC_Handler.Init.OutPut = RTC_OUTPUT_DISABLE;
        RTC_Handler.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
        RTC_Handler.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
#elif defined(SOC_SERIES_STM32F2) || defined(SOC_SERIES_STM32F4) || defined(SOC_SERIES_STM32F7) || defined(SOC_SERIES_STM32L0) \
        || defined(SOC_SERIES_STM32L4) || defined(SOC_SERIES_STM32WL) || defined(SOC_SERIES_STM32H7) || defined (SOC_SERIES_STM32WB) \
        || defined(SOC_SERIES_STM32G0)

        /* set the frequency division */
#ifdef BSP_RTC_USING_LSI
        RTC_Handler.Init.AsynchPrediv = 0X7D;
#else
        RTC_Handler.Init.AsynchPrediv = 0X7F;
#endif /* BSP_RTC_USING_LSI */
        RTC_Handler.Init.SynchPrediv = 0XFF;

        RTC_Handler.Init.HourFormat = RTC_HOURFORMAT_24;
        RTC_Handler.Init.OutPut = RTC_OUTPUT_DISABLE;
        RTC_Handler.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
        RTC_Handler.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
#else
#warning "This series doesn't support yet!"
#endif

        if (HAL_RTC_Init(&RTC_Handler) != HAL_OK)
        {
            return -RT_ERROR;
        }
    }
#ifdef SOC_SERIES_STM32F1
    else
    {
        /* F1 series need update by bkp reg datas */
        rt_rtc_f1_bkp_update();
    }
#endif

    return RT_EOK;
}

static rt_err_t stm32_rtc_init(void)
{
#if !defined(SOC_SERIES_STM32H7) && !defined(SOC_SERIES_STM32WL) && !defined(SOC_SERIES_STM32WB)
    __HAL_RCC_PWR_CLK_ENABLE();
#ifdef SOC_SERIES_STM32F1
    __HAL_RCC_BKP_CLK_ENABLE();
#endif
#endif

#if defined(BSP_RTC_USING_LSI) || defined(BSP_RTC_USING_LSE)
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
#ifdef BSP_RTC_USING_LSI
#ifdef SOC_SERIES_STM32WB
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI1;
#else
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI;
#endif
    RCC_OscInitStruct.LSEState = RCC_LSE_OFF;
    RCC_OscInitStruct.LSIState = RCC_LSI_ON;
#else
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSE;
    RCC_OscInitStruct.LSEState = RCC_LSE_ON;
    RCC_OscInitStruct.LSIState = RCC_LSI_OFF;
#endif
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);
#endif

    if (rt_rtc_config() != RT_EOK)
    {
        LOG_E("rtc init failed.");
        return -RT_ERROR;
    }

    return RT_EOK;
}

static rt_err_t stm32_rtc_get_secs(time_t *sec)
{
    struct timeval tv;
    rt_err_t result;

    if (sec == RT_NULL)
    {
        return -RT_EINVAL;
    }

    result = stm32_rtc_get_timeval(&tv);
    if (result != RT_EOK)
    {
        return result;
    }
    *(time_t *) sec = tv.tv_sec;
    LOG_D("RTC: get rtc_time %d", *sec);

    return RT_EOK;
}

static rt_err_t stm32_rtc_set_secs(time_t *sec)
{
    rt_err_t result = RT_EOK;

    if (sec == RT_NULL)
    {
        return -RT_EINVAL;
    }

    if (set_rtc_time_stamp(*sec))
    {
        result = -RT_ERROR;
    }
    LOG_D("RTC: set rtc_time %d", *sec);
#ifdef RT_USING_ALARM
    if (result == RT_EOK)
    {
        rt_alarm_update(&rtc_device.rtc_dev.parent, 1);
    }
#endif
    return result;
}

static rt_err_t stm32_rtc_get_alarm(struct rt_rtc_wkalarm *alarm)
{
#ifdef RT_USING_ALARM
    rt_err_t result;

    if (alarm == RT_NULL)
    {
        return -RT_EINVAL;
    }
    result = rt_mutex_take(&rtc_device.alarm_lock, RT_WAITING_FOREVER);
    if (result != RT_EOK)
    {
        return result;
    }
    if (rtc_device.wkalarm_invalid)
    {
        rt_mutex_release(&rtc_device.alarm_lock);
        return -RT_ERROR;
    }
    *alarm = rtc_device.wkalarm;
    rt_mutex_release(&rtc_device.alarm_lock);
    LOG_D("GET_ALARM %d:%d:%d", alarm->tm_hour,
          alarm->tm_min, alarm->tm_sec);
    return RT_EOK;
#else
    return -RT_ERROR;
#endif
}

static rt_err_t stm32_rtc_set_alarm(struct rt_rtc_wkalarm *alarm)
{
#ifdef RT_USING_ALARM
    rt_err_t result;

    LOG_D("RT_DEVICE_CTRL_RTC_SET_ALARM");
    if (alarm == RT_NULL)
    {
        LOG_E("RT_DEVICE_CTRL_RTC_SET_ALARM error!!");
        return -RT_ERROR;
    }
    result = rt_mutex_take(&rtc_device.alarm_lock, RT_WAITING_FOREVER);
    if (result != RT_EOK)
    {
        return result;
    }
    result = rtc_alarm_time_set(alarm);
    if (result != RT_EOK)
    {
        if (result != -RT_EBUSY)
        {
            rtc_device.wkalarm_invalid = RT_TRUE;
        }
        rt_mutex_release(&rtc_device.alarm_lock);
        return result;
    }
    rtc_device.wkalarm.enable = alarm->enable;
    rtc_device.wkalarm.tm_hour = alarm->tm_hour;
    rtc_device.wkalarm.tm_min = alarm->tm_min;
    rtc_device.wkalarm.tm_sec = alarm->tm_sec;
    /* must include the year, month, and day */
    /* as the alarm in RT_ALARM_ONESHOT mode compares the current timestamp with the alarm timestamp */
    rtc_device.wkalarm.tm_year = alarm->tm_year;
    rtc_device.wkalarm.tm_mon = alarm->tm_mon;
    rtc_device.wkalarm.tm_mday = alarm->tm_mday;
    rtc_device.wkalarm_invalid = RT_FALSE;
    rt_mutex_release(&rtc_device.alarm_lock);
    LOG_D("SET_ALARM %d:%d:%d", alarm->tm_hour,
          alarm->tm_min, alarm->tm_sec);
    return RT_EOK;
#else
    return -RT_ERROR;
#endif
}

static const struct rt_rtc_ops stm32_rtc_ops =
{
    stm32_rtc_init,
    stm32_rtc_get_secs,
    stm32_rtc_set_secs,
    stm32_rtc_get_alarm,
    stm32_rtc_set_alarm,
    stm32_rtc_get_timeval,
    RT_NULL,
};

#ifdef RT_USING_ALARM
rt_err_t rt_rtc_alarm_enable(void)
{
    HAL_StatusTypeDef status = HAL_RTC_SetAlarm_IT(&RTC_Handler, &Alarm_InitStruct, RTC_FORMAT_BIN);
    if (status == HAL_BUSY)
    {
        return -RT_EBUSY;
    }
    if (status != HAL_OK)
    {
        return -RT_ERROR;
    }
    HAL_RTC_GetAlarm(&RTC_Handler, &Alarm_InitStruct, RTC_ALARM_A, RTC_FORMAT_BIN);
    LOG_D("alarm read:%d:%d:%d", Alarm_InitStruct.AlarmTime.Hours,
          Alarm_InitStruct.AlarmTime.Minutes,
          Alarm_InitStruct.AlarmTime.Seconds);
    HAL_NVIC_SetPriority(RTC_Alarm_IRQn, 0x02, 0);
    HAL_NVIC_EnableIRQ(RTC_Alarm_IRQn);
    return RT_EOK;
}

rt_err_t rt_rtc_alarm_disable(void)
{
    HAL_StatusTypeDef status = HAL_RTC_DeactivateAlarm(&RTC_Handler, RTC_ALARM_A);
    if (status == HAL_BUSY)
    {
        return -RT_EBUSY;
    }
    if (status != HAL_OK)
    {
        return -RT_ERROR;
    }
    HAL_NVIC_DisableIRQ(RTC_Alarm_IRQn);
    return RT_EOK;
}

static int rt_rtc_alarm_init(void)
{
    return rt_mutex_init(&rtc_device.alarm_lock, "rtcalarm", RT_IPC_FLAG_PRIO);
}

static rt_err_t rtc_alarm_time_set(const struct rt_rtc_wkalarm *wkalarm)
{
    if (wkalarm->enable)
    {
        Alarm_InitStruct.Alarm = RTC_ALARM_A;
        Alarm_InitStruct.AlarmTime.Hours = wkalarm->tm_hour;
        Alarm_InitStruct.AlarmTime.Minutes = wkalarm->tm_min;
        Alarm_InitStruct.AlarmTime.Seconds = wkalarm->tm_sec;
#ifndef SOC_SERIES_STM32F1
        Alarm_InitStruct.AlarmDateWeekDay = RTC_WEEKDAY_MONDAY;
        Alarm_InitStruct.AlarmDateWeekDaySel = RTC_ALARMDATEWEEKDAYSEL_WEEKDAY;
        Alarm_InitStruct.AlarmMask = RTC_ALARMMASK_DATEWEEKDAY;
        Alarm_InitStruct.AlarmSubSecondMask = RTC_ALARMSUBSECONDMASK_NONE;
        Alarm_InitStruct.AlarmTime.TimeFormat = RTC_HOURFORMAT12_AM;
#endif /* SOC_SERIES_STM32F1 */
        LOG_D("alarm set:%d:%d:%d", Alarm_InitStruct.AlarmTime.Hours,
              Alarm_InitStruct.AlarmTime.Minutes,
              Alarm_InitStruct.AlarmTime.Seconds);
        return rt_rtc_alarm_enable();
    }
    else
    {
        return rt_rtc_alarm_disable();
    }
}

void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *hrtc)
{
    /*LOG_D("rtc alarm isr.\n");*/
    rt_alarm_update(&rtc_device.rtc_dev.parent, 1);
}

void RTC_Alarm_IRQHandler(void)
{
    rt_interrupt_enter();
    HAL_RTC_AlarmIRQHandler(&RTC_Handler);
    rt_interrupt_leave();
}
#endif

static int rt_hw_rtc_init(void)
{
    rt_err_t result;

#ifdef RT_USING_ALARM
    result = rt_rtc_alarm_init();
    if (result != RT_EOK)
    {
        LOG_E("rtc alarm init err code: %d", result);
        return result;
    }
#endif

    rtc_device.rtc_dev.ops = &stm32_rtc_ops;
    result = rt_hw_rtc_register(&rtc_device.rtc_dev, "rtc", RT_DEVICE_FLAG_RDWR, RT_NULL);
    if (result != RT_EOK)
    {
        LOG_E("rtc register err code: %d", result);
        return result;
    }
    LOG_D("rtc init success");

    return RT_EOK;
}
INIT_BOARD_EXPORT(rt_hw_rtc_init);
#endif /* BSP_USING_ONCHIP_RTC */
