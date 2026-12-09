/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2018-05-07     aozima       the first version
 * 2018-11-16     Ernest Chen  add finsh command and update adc function
 * 2022-05-11     Stanley Lwin add finsh voltage conversion command
 */

#ifndef __ADC_H__
#define __ADC_H__

#include <rtthread.h>
/**
 * @defgroup    group_drivers_adc ADC
 * @brief       ADC driver api
 * @ingroup     group_device_driver
 *
 *
 * <b>Example</b>
 * @code {.c}
 * #define ADC_DEV_NAME        "adc1"
 * #define ADC_DEV_CHANNEL     5
 * #define REFER_VOLTAGE       330
 * #define CONVERT_BITS        (1 << 12)
 *
 * static int adc_vol_sample(int argc, char *argv[])
 * {
 *     rt_adc_device_t adc_dev;
 *     rt_uint32_t value, vol;
 *
 *     rt_err_t ret = RT_EOK;
 *
 *     adc_dev = (rt_adc_device_t)rt_device_find(ADC_DEV_NAME);
 *     if (adc_dev == RT_NULL)
 *     {
 *         rt_kprintf("adc sample run failed! can't find %s device!\n", ADC_DEV_NAME);
 *         return -RT_ERROR;
 *     }
 *
 *     ret = rt_adc_enable(adc_dev, ADC_DEV_CHANNEL);
 *
 *     value = rt_adc_read(adc_dev, ADC_DEV_CHANNEL);
 *     rt_kprintf("the value is :%d \n", value);
 *
 *     vol = value * REFER_VOLTAGE / CONVERT_BITS;
 *     rt_kprintf("the voltage is :%d.%02d \n", vol / 100, vol % 100);
 *
 *     ret = rt_adc_disable(adc_dev, ADC_DEV_CHANNEL);
 *
 *     return ret;
 * }
 * MSH_CMD_EXPORT(adc_vol_sample, adc voltage convert sample);
 *
 * @endcode
 */


/*!
 * @addtogroup group_drivers_adc
 * @{
 */
#define RT_ADC_INTERN_CH_TEMPER     (-1)
#define RT_ADC_INTERN_CH_VREF       (-2)
#define RT_ADC_INTERN_CH_VBAT       (-3)

struct rt_adc_device;
/**
 * @brief Operation table of an adc device
 */
struct rt_adc_ops
{
    /**
     * @brief Enable or disable one adc channel.
     * @param device adc device
     * @param channel channel number; a negative value selects an internal channel
     *                such as @c RT_ADC_INTERN_CH_TEMPER
     * @param enabled RT_TRUE to enable the channel, RT_FALSE to disable it
     * @return `RT_EOK` on success, or a negative error code on failure
     * @note Optional for rt_adc_enable() / rt_adc_disable(): when it is RT_NULL
     *       those return `-RT_ENOSYS`. rt_adc_voltage() also requires it and
     *       returns 0 when it is RT_NULL.
     */
    rt_err_t (*enabled)(struct rt_adc_device *device, rt_int8_t channel, rt_bool_t enabled);

    /**
     * @brief Read one sample from the given channel and convert it.
     * @param device adc device
     * @param channel channel number
     * @param value  destination of the converted sample
     * @return `RT_EOK` on success, or a negative error code on failure
     * @note Mandatory. rt_hw_adc_register() rejects an operation table whose
     *       convert member is RT_NULL.
     */
    rt_err_t (*convert)(struct rt_adc_device *device, rt_int8_t channel, rt_uint32_t *value);

    /**
     * @brief Get the resolution of the adc device.
     * @param device adc device
     * @return resolution in bits
     * @note Required by rt_adc_voltage(), which returns 0 when this member is
     *       RT_NULL or when the returned resolution is outside 1 to 32 bits.
     *       RT_ADC_CMD_GET_RESOLUTION and rt_adc_voltage() are the only users.
     */
    rt_uint8_t (*get_resolution)(struct rt_adc_device *device);

    /**
     * @brief Get the reference voltage of the adc device.
     * @param device adc device
     * @return reference voltage in millivolts
     * @note Required by rt_adc_voltage(), which returns 0 when this member is
     *       RT_NULL or when the returned reference voltage is not greater than 0.
     */
    rt_int16_t (*get_vref) (struct rt_adc_device *device);
};
/**
 * @brief adc device
 */
struct rt_adc_device
{
    struct rt_device parent;
    const struct rt_adc_ops *ops;
};
typedef struct rt_adc_device *rt_adc_device_t;

typedef enum
{
    RT_ADC_CMD_ENABLE = RT_DEVICE_CTRL_BASE(ADC) + 1,
    RT_ADC_CMD_DISABLE = RT_DEVICE_CTRL_BASE(ADC) + 2,
    RT_ADC_CMD_GET_RESOLUTION = RT_DEVICE_CTRL_BASE(ADC) + 3, /* get the resolution in bits */
    RT_ADC_CMD_GET_VREF = RT_DEVICE_CTRL_BASE(ADC) + 4, /* get reference voltage */
} rt_adc_cmd_t;

/**
 * @brief register the adc device
 * @param adc adc device
 * @param name device name
 * @param ops device ops
 * @param user_data device private data
 * @return rt_err_t        error code
 * @ingroup group_drivers_adc
 */
rt_err_t rt_hw_adc_register(rt_adc_device_t adc,const char *name, const struct rt_adc_ops *ops, const void *user_data);

/**
 * @brief read the adc value
 * @param dev adc device
 * @param channel adc channel
 * @return rt_uint32_t adc value
 * @ingroup group_drivers_adc
 */
rt_uint32_t rt_adc_read(rt_adc_device_t dev, rt_int8_t channel);

/**
 * @brief enable the adc channel
 * @param dev adc device
 * @param channel adc channel
 * @return rt_err_t error code
 * @ingroup group_drivers_adc
 */
rt_err_t rt_adc_enable(rt_adc_device_t dev, rt_int8_t channel);

/**
 * @brief disable the adc channel
 * @param dev adc device
 * @param channel adc channel
 * @return rt_err_t error code
 * @ingroup group_drivers_adc
 */
rt_err_t rt_adc_disable(rt_adc_device_t dev, rt_int8_t channel);

/**
 * @brief get the converted voltage value from an ADC channel
 * @param dev adc device
 * @param channel adc channel
 * @return rt_int16_t voltage value (implementation-defined unit, typically mV)
 * @ingroup group_drivers_adc
 */
rt_int16_t rt_adc_voltage(rt_adc_device_t dev, rt_int8_t channel);

/*! @}*/

#endif /* __ADC_H__ */
