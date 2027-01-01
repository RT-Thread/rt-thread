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

#define BANK(name) ((name) - 'A')

/* the pins that exist in each bank, from the pin table of the T113-S3 datasheet */
#define PINS(first, last) ((0xffffffffU >> (31 - (last))) & (0xffffffffU << (first)))

static const rt_uint32_t t113_bank_pins[] = {
    [BANK('B')] = PINS(2, 7),
    [BANK('C')] = PINS(2, 7),
    [BANK('D')] = PINS(0, 22),
    [BANK('E')] = PINS(0, 13),
    [BANK('F')] = PINS(0, 6),
    [BANK('G')] = PINS(0, 15),
};

#define T113_PIN_MAX (sizeof(t113_bank_pins) / sizeof(t113_bank_pins[0]) * PINS_PER_BANK)

static rt_uint32_t pin_od[T113_PIN_MAX / PINS_PER_BANK];

#define PIN_OD_MASK(pin) (1U << ((pin) % 32))
#define PIN_OD_SET(pin)  (pin_od[(pin) / 32] |= PIN_OD_MASK(pin))
#define PIN_OD_CLR(pin)  (pin_od[(pin) / 32] &= ~PIN_OD_MASK(pin))
#define PIN_OD_TEST(pin) (pin_od[(pin) / 32] & PIN_OD_MASK(pin))

static rt_bool_t t113_pin_valid(rt_base_t pin)
{
    if (pin < 0 || pin >= (rt_base_t)T113_PIN_MAX)
    {
        return RT_FALSE;
    }

    return (t113_bank_pins[pin / PINS_PER_BANK] >> (pin % PINS_PER_BANK)) & 1;
}

static void t113_pin_mode(struct rt_device *device, rt_base_t pin, rt_uint8_t mode)
{
    if (!t113_pin_valid(pin))
    {
        return;
    }

    if (mode == PIN_MODE_OUTPUT_OD)
    {
        PIN_OD_SET(pin);
    }
    else
    {
        PIN_OD_CLR(pin);
    }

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
        hal_gpio_set_pull(pin, GPIO_PULL_DOWN_DISABLED);
        hal_gpio_set_direction(pin, GPIO_DIRECTION_INPUT);
        break;
    default:
        break;
    }
}

static void t113_pin_write(struct rt_device *device, rt_base_t pin, rt_uint8_t value)
{
    if (!t113_pin_valid(pin))
    {
        return;
    }

    if (PIN_OD_TEST(pin))
    {
        if (value)
        {
            hal_gpio_set_direction(pin, GPIO_DIRECTION_INPUT);
        }
        else
        {
            hal_gpio_set_data(pin, GPIO_DATA_LOW);
            hal_gpio_set_direction(pin, GPIO_DIRECTION_OUTPUT);
        }
        return;
    }

    hal_gpio_set_data(pin, value ? GPIO_DATA_HIGH : GPIO_DATA_LOW);
}

static rt_ssize_t t113_pin_read(struct rt_device *device, rt_base_t pin)
{
    gpio_data_t value = GPIO_DATA_LOW;

    if (!t113_pin_valid(pin))
    {
        return -RT_EINVAL;
    }

    hal_gpio_get_data(pin, &value);

    return (rt_ssize_t)value;
}

static rt_base_t t113_pin_get(const char *name)
{
    rt_base_t bank, num, pin;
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

    /* one or two digits */
    num = *p++ - '0';
    if (*p >= '0' && *p <= '9')
    {
        num = num * 10 + (*p++ - '0');
    }
    if (*p != '\0' || num >= PINS_PER_BANK)
    {
        return -RT_EINVAL;
    }

    pin = bank * PINS_PER_BANK + num;

    return t113_pin_valid(pin) ? pin : -RT_EINVAL;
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
