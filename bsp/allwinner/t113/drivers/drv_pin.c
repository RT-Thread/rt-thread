/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version, GPIO on top of the sunxi HAL
 */

#include <rtthread.h>

#ifdef BSP_USING_SUNXI_HAL

#include <rtdevice.h>
#include <hal_gpio.h>

static void t113_pin_mode(struct rt_device *device, rt_base_t pin, rt_uint8_t mode)
{
    switch (mode)
    {
    case PIN_MODE_OUTPUT:
        hal_gpio_set_pull(pin, GPIO_PULL_DOWN_DISABLED);
        hal_gpio_set_direction(pin, GPIO_DIRECTION_OUTPUT);
        break;
    case PIN_MODE_INPUT:
        hal_gpio_set_pull(pin, GPIO_PULL_DOWN_DISABLED);
        hal_gpio_set_direction(pin, GPIO_DIRECTION_INPUT);
        break;
    case PIN_MODE_INPUT_PULLUP:
        hal_gpio_set_pull(pin, GPIO_PULL_UP);
        hal_gpio_set_direction(pin, GPIO_DIRECTION_INPUT);
        break;
    case PIN_MODE_INPUT_PULLDOWN:
        hal_gpio_set_pull(pin, GPIO_PULL_DOWN);
        hal_gpio_set_direction(pin, GPIO_DIRECTION_INPUT);
        break;
    case PIN_MODE_OUTPUT_OD:
        hal_gpio_set_direction(pin, GPIO_DIRECTION_OUTPUT);
        break;
    default:
        break;
    }
}

static void t113_pin_write(struct rt_device *device, rt_base_t pin, rt_uint8_t value)
{
    hal_gpio_set_data(pin, value ? GPIO_DATA_HIGH : GPIO_DATA_LOW);
}

static rt_ssize_t t113_pin_read(struct rt_device *device, rt_base_t pin)
{
    gpio_data_t value = GPIO_DATA_LOW;

    hal_gpio_get_data(pin, &value);

    return (rt_ssize_t)value;
}

static rt_base_t t113_pin_get(const char *name)
{
    rt_base_t bank, num = 0;
    const char *p;

    if (name == RT_NULL || name[0] != 'P' || name[1] < 'A' || name[1] > 'Z')
    {
        return -RT_EINVAL;
    }

    bank = name[1] - 'A';
    p = name + 2;
    if (*p == '.')
    {
        p++;
    }
    if (*p < '0' || *p > '9')
    {
        return -RT_EINVAL;
    }
    for (; *p >= '0' && *p <= '9'; p++)
    {
        num = num * 10 + (*p - '0');
    }
    if (*p != '\0' || num > 31)
    {
        return -RT_EINVAL;
    }

    return bank * 32 + num;
}

static const struct rt_pin_ops t113_pin_ops = {
    t113_pin_mode,
    t113_pin_write,
    t113_pin_read,
    RT_NULL, /* attach irq */
    RT_NULL, /* detach irq */
    RT_NULL, /* irq enable */
    t113_pin_get,
};

int rt_hw_pin_init(void)
{
    if (hal_gpio_init() < 0)
    {
        rt_kprintf("t113 gpio: hal_gpio_init failed\n");
        return -RT_ERROR;
    }

    return rt_device_pin_register("pin", &t113_pin_ops, RT_NULL);
}
INIT_BOARD_EXPORT(rt_hw_pin_init);

#endif /* BSP_USING_SUNXI_HAL */
