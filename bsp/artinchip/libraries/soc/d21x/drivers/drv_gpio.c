/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Native RT-Thread pin driver for the D21x GPIO controller.
 */

#include <rtdevice.h>
#include <rthw.h>
#include <interrupt.h>
#include <drivers/misc.h>

#include "aic_gpio_reg.h"
#include "aic_soc.h"

#define AIC_GPIO_PIN_COUNT (AIC_GPIO_GROUP_COUNT * AIC_GPIO_PINS_PER_GROUP)

/* The D21x pin controller has no open-drain control bit. Track open-drain
 * pins and emulate them by driving low or releasing the pin as an input. */
static rt_uint32_t aic_gpio_od[AIC_GPIO_GROUP_COUNT];

static rt_bool_t aic_gpio_valid_pin(rt_base_t pin)
{
    return pin >= 0 && pin < AIC_GPIO_PIN_COUNT;
}

static rt_ubase_t aic_gpio_pin_cfg(rt_base_t pin)
{
    rt_uint32_t group = (rt_uint32_t)pin / AIC_GPIO_PINS_PER_GROUP;
    rt_uint32_t number = (rt_uint32_t)pin % AIC_GPIO_PINS_PER_GROUP;

    return AIC_GPIO_BASE + group * AIC_GPIO_GROUP_STRIDE +
           AIC_GPIO_PIN_CFG_OFFSET + number * sizeof(rt_uint32_t);
}

static rt_ubase_t aic_gpio_group_reg(rt_base_t pin, rt_uint32_t offset)
{
    rt_uint32_t group = (rt_uint32_t)pin / AIC_GPIO_PINS_PER_GROUP;

    return AIC_GPIO_BASE + group * AIC_GPIO_GROUP_STRIDE + offset;
}

static void aic_gpio_set_direction(rt_base_t pin, rt_uint32_t direction)
{
    rt_uint32_t value;

    value = aic_read32(aic_gpio_pin_cfg(pin));
    value &= ~AIC_GPIO_PIN_DIR_MASK;
    value |= direction << AIC_GPIO_PIN_DIR_SHIFT;
    aic_write32(aic_gpio_pin_cfg(pin), value);
}

static void aic_gpio_mode(struct rt_device *device, rt_base_t pin,
                          rt_uint8_t mode)
{
    rt_uint32_t value;
    rt_uint32_t pull;
    rt_uint32_t direction;
    rt_uint32_t group;
    rt_uint32_t bit;
    rt_base_t level;

    (void)device;
    if (!aic_gpio_valid_pin(pin))
    {
        return;
    }

    switch (mode)
    {
    case PIN_MODE_INPUT:
        pull = AIC_GPIO_PIN_PULL_NONE;
        direction = AIC_GPIO_PIN_DIR_INPUT;
        break;
    case PIN_MODE_INPUT_PULLUP:
        pull = AIC_GPIO_PIN_PULL_UP;
        direction = AIC_GPIO_PIN_DIR_INPUT;
        break;
    case PIN_MODE_INPUT_PULLDOWN:
        pull = AIC_GPIO_PIN_PULL_DOWN;
        direction = AIC_GPIO_PIN_DIR_INPUT;
        break;
    case PIN_MODE_OUTPUT:
        pull = AIC_GPIO_PIN_PULL_NONE;
        direction = AIC_GPIO_PIN_DIR_OUTPUT;
        break;
    case PIN_MODE_OUTPUT_OD:
        pull = AIC_GPIO_PIN_PULL_NONE;
        direction = AIC_GPIO_PIN_DIR_INPUT;
        break;
    default:
        return;
    }

    group = (rt_uint32_t)pin / AIC_GPIO_PINS_PER_GROUP;
    bit = 1U << ((rt_uint32_t)pin % AIC_GPIO_PINS_PER_GROUP);

    level = rt_hw_interrupt_disable();
    value = aic_read32(aic_gpio_pin_cfg(pin));
    value &= ~(AIC_GPIO_PIN_FUNC_MASK | AIC_GPIO_PIN_DRIVE_MASK |
               AIC_GPIO_PIN_PULL_MASK |
               AIC_GPIO_PIN_DIR_MASK);
    value |= 1U | (3U << AIC_GPIO_PIN_DRIVE_SHIFT) |
             (pull << AIC_GPIO_PIN_PULL_SHIFT) |
             (direction << AIC_GPIO_PIN_DIR_SHIFT);
    aic_write32(aic_gpio_pin_cfg(pin), value);
    if (mode == PIN_MODE_OUTPUT_OD)
    {
        aic_gpio_od[group] |= bit;
    }
    else
    {
        aic_gpio_od[group] &= ~bit;
    }
    rt_hw_interrupt_enable(level);
}

static void aic_gpio_write(struct rt_device *device, rt_base_t pin,
                           rt_uint8_t value)
{
    rt_uint32_t group;
    rt_uint32_t bit;
    rt_base_t level;

    (void)device;
    if (!aic_gpio_valid_pin(pin))
    {
        return;
    }

    group = (rt_uint32_t)pin / AIC_GPIO_PINS_PER_GROUP;
    bit = 1U << ((rt_uint32_t)pin % AIC_GPIO_PINS_PER_GROUP);

    level = rt_hw_interrupt_disable();
    if (aic_gpio_od[group] & bit)
    {
        if (value == PIN_LOW)
        {
            aic_write32(aic_gpio_group_reg(pin,
                                           AIC_GPIO_OUT_CLR_OFFSET),
                        bit);
            aic_gpio_set_direction(pin, AIC_GPIO_PIN_DIR_OUTPUT);
        }
        else
        {
            aic_gpio_set_direction(pin, AIC_GPIO_PIN_DIR_INPUT);
        }
    }
    else
    {
        aic_write32(aic_gpio_group_reg(pin,
                                       value == PIN_LOW ? AIC_GPIO_OUT_CLR_OFFSET : AIC_GPIO_OUT_SET_OFFSET),
                    bit);
    }
    rt_hw_interrupt_enable(level);
}

static rt_ssize_t aic_gpio_read(struct rt_device *device, rt_base_t pin)
{
    rt_uint32_t bit;

    (void)device;
    if (!aic_gpio_valid_pin(pin))
    {
        return -RT_EINVAL;
    }

    bit = 1U << ((rt_uint32_t)pin % AIC_GPIO_PINS_PER_GROUP);
    return (aic_read32(aic_gpio_group_reg(pin, AIC_GPIO_IN_STAT_OFFSET)) & bit) ? PIN_HIGH : PIN_LOW;
}

static rt_base_t aic_gpio_pin_get(const char *name)
{
    rt_base_t group;
    rt_base_t pin = 0;
    const char *cursor;

    if (name == RT_NULL || name[0] != 'P' || name[1] < 'A' ||
        name[1] >= 'A' + AIC_GPIO_GROUP_COUNT || name[2] != '.')
    {
        return -RT_EINVAL;
    }

    cursor = name + 3;
    if (*cursor < '0' || *cursor > '9')
    {
        return -RT_EINVAL;
    }
    while (*cursor >= '0' && *cursor <= '9')
    {
        pin = pin * 10 + (*cursor - '0');
        if (pin >= AIC_GPIO_PINS_PER_GROUP)
        {
            return -RT_EINVAL;
        }
        cursor++;
    }
    if (*cursor != '\0')
    {
        return -RT_EINVAL;
    }

    group = name[1] - 'A';
    return group * AIC_GPIO_PINS_PER_GROUP + pin;
}

/* D21x User Manual 11.9.5. IRQ mode is part of PIN_CFG, independent
 * of the group enable mask. Each group shares one level-sensitive IRQ. */
struct aic_gpio_irq
{
    void (*handler)(void *);
    void *args;
};

/* A callback may disable and reattach another pin from the same bank.
 * Cancel its captured event before the replacement handler can run. */
static rt_uint32_t dispatch_pending[AIC_GPIO_IRQ_GROUPS];
static struct aic_gpio_irq pin_irqs[AIC_GPIO_IRQ_GROUPS * AIC_GPIO_PINS_PER_GROUP];

static rt_err_t aic_gpio_attach(struct rt_device *device, rt_base_t pin, rt_uint8_t mode,
                                void (*handler)(void *), void *args)
{
    static const rt_uint8_t modes[] = {
        [PIN_IRQ_MODE_FALLING] = 0,
        [PIN_IRQ_MODE_RISING] = 1,
        [PIN_IRQ_MODE_LOW_LEVEL] = 2,
        [PIN_IRQ_MODE_HIGH_LEVEL] = 3,
        [PIN_IRQ_MODE_RISING_FALLING] = 4,
    };
    rt_base_t level;
    rt_uint32_t cfg;

    if ((rt_ubase_t)pin >= RT_ARRAY_SIZE(pin_irqs) || !handler || mode >= RT_ARRAY_SIZE(modes))
    {
        return -RT_EINVAL;
    }
    level = rt_hw_interrupt_disable();
    if (pin_irqs[pin].handler)
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    cfg = aic_read32(aic_gpio_pin_cfg(pin)) & ~AIC_GPIO_PIN_IRQ_MASK;
    aic_write32(aic_gpio_pin_cfg(pin), cfg | (modes[mode] << AIC_GPIO_PIN_IRQ_SHIFT));
    pin_irqs[pin].args = args;
    pin_irqs[pin].handler = handler;
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t aic_gpio_irq_enable(struct rt_device *device, rt_base_t pin, rt_uint8_t enabled)
{
    rt_ubase_t reg;
    rt_uint32_t bit, mask;
    rt_base_t level;

    if ((rt_ubase_t)pin >= RT_ARRAY_SIZE(pin_irqs) || enabled > PIN_IRQ_ENABLE)
    {
        return -RT_EINVAL;
    }
    level = rt_hw_interrupt_disable();
    if (enabled && !pin_irqs[pin].handler)
    {
        rt_hw_interrupt_enable(level);
        return -RT_EINVAL;
    }
    reg = aic_gpio_group_reg(pin, AIC_GPIO_IRQ_EN_OFFSET);
    bit = 1U << (pin % AIC_GPIO_PINS_PER_GROUP);
    mask = aic_read32(reg);
    if (enabled && !(mask & bit))
    {
        aic_write32(aic_gpio_group_reg(pin, AIC_GPIO_IRQ_STA_OFFSET), bit);
        aic_write32(reg, mask | bit);
    }
    else if (!enabled)
    {
        aic_write32(reg, mask & ~bit);
        dispatch_pending[pin / AIC_GPIO_PINS_PER_GROUP] &= ~bit;
    }
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t aic_gpio_detach(struct rt_device *device, rt_base_t pin)
{
    rt_base_t level;

    if ((rt_ubase_t)pin >= RT_ARRAY_SIZE(pin_irqs))
    {
        return -RT_EINVAL;
    }
    level = rt_hw_interrupt_disable();
    aic_gpio_irq_enable(device, pin, PIN_IRQ_DISABLE);
    pin_irqs[pin].handler = RT_NULL;
    pin_irqs[pin].args = RT_NULL;
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static void aic_gpio_isr(int vector, void *param)
{
    rt_ubase_t group = (rt_ubase_t)param;
    rt_ubase_t base = AIC_GPIO_BASE + group * AIC_GPIO_GROUP_STRIDE;
    rt_uint32_t *pending = &dispatch_pending[group];

    /* Clear the captured edges before callbacks can generate new ones. */
    *pending = aic_read32(base + AIC_GPIO_IRQ_STA_OFFSET);
    aic_write32(base + AIC_GPIO_IRQ_STA_OFFSET, *pending);
    while (*pending)
    {
        unsigned int offset = __builtin_ctz(*pending);
        struct aic_gpio_irq *irq = &pin_irqs[group * AIC_GPIO_PINS_PER_GROUP + offset];

        *pending &= *pending - 1;
        if (irq->handler && (aic_read32(base + AIC_GPIO_IRQ_EN_OFFSET) & (1U << offset)))
        {
            irq->handler(irq->args);
        }
    }
}

static const struct rt_pin_ops aic_gpio_ops = {
    .pin_attach_irq = aic_gpio_attach,
    .pin_detach_irq = aic_gpio_detach,
    .pin_irq_enable = aic_gpio_irq_enable,
    .pin_mode = aic_gpio_mode,
    .pin_write = aic_gpio_write,
    .pin_read = aic_gpio_read,
    .pin_get = aic_gpio_pin_get,
};

static int aic_gpio_init(void)
{
    rt_err_t err = rt_device_pin_register("gpio", &aic_gpio_ops, RT_NULL);

    if (err != RT_EOK)
    {
        return err;
    }
    for (rt_ubase_t group = 0; group < AIC_GPIO_IRQ_GROUPS; group++)
    {
        rt_ubase_t base = AIC_GPIO_BASE + group * AIC_GPIO_GROUP_STRIDE;
        int irq = IRQ_PLIC(AIC_GPIO_IRQ(group));

        aic_write32(base + AIC_GPIO_IRQ_EN_OFFSET, 0);
        aic_write32(base + AIC_GPIO_IRQ_STA_OFFSET, RT_UINT32_MAX);
        rt_hw_interrupt_install(irq, aic_gpio_isr, (void *)group, "gpio");
        rt_hw_interrupt_umask(irq);
    }
    return RT_EOK;
}
INIT_DEVICE_EXPORT(aic_gpio_init);
