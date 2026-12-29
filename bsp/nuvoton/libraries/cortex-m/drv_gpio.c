/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.gpio"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define PORT_OFFSET 0x40
#define IRQ_MAX_NUM 16 //Max support 32

#define DEFINE_GPIO_IRQ_HANDLER(_port)                                       \
    void GP##_port##_IRQHandler(void)                                        \
    {                                                                        \
        GPIO_T *port = (GPIO_T *)(GPIOA_BASE + (NU_P##_port * PORT_OFFSET)); \
        rt_uint32_t int_status;                                              \
        rt_interrupt_enter();                                                \
        int_status = GPIO_GET_INT_FLAG(port, 0xFFFFUL);                      \
        pin_irq_hdr(int_status, NU_P##_port);                                \
        GPIO_CLR_INT_FLAG(port, int_status);                                 \
        rt_interrupt_leave();                                                \
    }

#if !defined(GPIO_PIN_DATA)
#define GPIO_PIN_DATA GPIO_PIN_DATA_S
#endif

/* Types / Structures ---------------------------------------------------------*/

/* Static Function Prototypes ------------------------------------------------*/
static void nu_gpio_mode(struct rt_device *device, rt_base_t pin, rt_uint8_t mode);
static void nu_gpio_write(struct rt_device *device, rt_base_t pin, rt_uint8_t value);
static rt_ssize_t nu_gpio_read(struct rt_device *device, rt_base_t pin);
static rt_err_t nu_gpio_attach_irq(struct rt_device *device, rt_base_t pin, rt_uint8_t mode, void (*hdr)(void *args), void *args);
static rt_err_t nu_gpio_detach_irq(struct rt_device *device, rt_base_t pin);
static rt_err_t nu_gpio_irq_enable(struct rt_device *device, rt_base_t pin, rt_uint8_t enabled);
static rt_base_t nu_gpio_pin_get(const char *name);
static rt_err_t nu_port_check(rt_int32_t pin);
static rt_int32_t nu_find_irqindex(rt_uint32_t pin_index);
static void pin_irq_hdr(rt_uint32_t irq_status, rt_uint32_t port_index);
static int rt_hw_gpio_init(void);

/* Static Variables ----------------------------------------------------------*/
static struct rt_pin_irq_hdr pin_irq_hdr_tab[IRQ_MAX_NUM];

static struct rt_pin_ops nu_gpio_ops = {
    nu_gpio_mode,
    nu_gpio_write,
    nu_gpio_read,
    nu_gpio_attach_irq,
    nu_gpio_detach_irq,
    nu_gpio_irq_enable,
    nu_gpio_pin_get,
};

static IRQn_Type au32GPIRQ[NU_PORT_CNT] = {
    GPA_IRQn,
    GPB_IRQn,
    GPC_IRQn,
    GPD_IRQn,
    GPE_IRQn,
    GPF_IRQn,
    GPG_IRQn,
#if defined(GPIOH_BASE)
    GPH_IRQn,
#endif
#if defined(GPIOI_BASE)
    GPI_IRQn,
#endif
#if defined(GPIOJ_BASE)
    GPJ_IRQn,
#endif
#if defined(GPIOK_BASE)
    GPK_IRQn,
#endif
#if defined(GPIOL_BASE)
    GPL_IRQn,
#endif
#if defined(GPIOM_BASE)
    GPM_IRQn,
#endif
#if defined(GPION_BASE)
    GPN_IRQn,
#endif
};

static rt_uint32_t g_u32PinIrqMask = 0x0;

/* Functions Implementation --------------------------------------------------*/

DEFINE_GPIO_IRQ_HANDLER(A)
DEFINE_GPIO_IRQ_HANDLER(B)
DEFINE_GPIO_IRQ_HANDLER(C)
DEFINE_GPIO_IRQ_HANDLER(D)
DEFINE_GPIO_IRQ_HANDLER(E)
DEFINE_GPIO_IRQ_HANDLER(F)
DEFINE_GPIO_IRQ_HANDLER(G)
#if defined(GPIOH_BASE)
DEFINE_GPIO_IRQ_HANDLER(H)
#endif
#if defined(GPIOI_BASE)
DEFINE_GPIO_IRQ_HANDLER(I)
#endif
#if defined(GPIOJ_BASE)
DEFINE_GPIO_IRQ_HANDLER(J)
#endif
#if defined(GPIOK_BASE)
DEFINE_GPIO_IRQ_HANDLER(K)
#endif
#if defined(GPIOL_BASE)
DEFINE_GPIO_IRQ_HANDLER(L)
#endif
#if defined(GPIOM_BASE)
DEFINE_GPIO_IRQ_HANDLER(M)
#endif
#if defined(GPION_BASE)
DEFINE_GPIO_IRQ_HANDLER(N)
#endif

static rt_err_t nu_port_check(rt_int32_t pin)
{
    if ((pin < 0) || (pin >= (NU_PORT_CNT * GPIO_PIN_MAX)))
    {
        LOG_E("Invalid pin %d, out of range.", pin);
        return -RT_EINVAL;
    }

    return RT_EOK;
}

static rt_int32_t nu_find_irqindex(rt_uint32_t pin_index)
{
    rt_int32_t irqindex;
    rt_int32_t u32PinIrqStatus = g_u32PinIrqMask;

    /* Find the index where the pin is attached in the pool. */
    while ((irqindex = nu_ctz(u32PinIrqStatus)) < IRQ_MAX_NUM) /* Count Trailing Zeros -> Find First One */
    {
        if (pin_irq_hdr_tab[irqindex].pin == pin_index)
        {
            return irqindex;
        }

        u32PinIrqStatus &= ~(1 << irqindex);
    }

    return -(RT_ERROR);
}

static void pin_irq_hdr(rt_uint32_t irq_status, rt_uint32_t port_index)
{
    rt_int32_t irqindex, i;
    rt_int32_t pinindex = port_index * GPIO_PIN_MAX;

    while ((i = nu_ctz(irq_status)) < GPIO_PIN_MAX) /* Count Trailing Zeros -> Find First One */
    {
        int pin_mask = (1 << i);
        irqindex = nu_find_irqindex(pinindex + i);
        if (irqindex != -(RT_ERROR))
        {
            if (pin_irq_hdr_tab[irqindex].hdr)
            {
                pin_irq_hdr_tab[irqindex].hdr(pin_irq_hdr_tab[irqindex].args);
            }
        }
        irq_status &= ~pin_mask;
    }
}

static rt_base_t nu_gpio_pin_get(const char *name)
{
    char port;
    rt_base_t port_index;
    rt_base_t index = 2;
    rt_base_t number = 0;

    /* Get pin number by name */
    if ((name == RT_NULL) || (name[0] != 'P' && name[0] != 'p'))
    {
        return -(RT_EINVAL);
    }

    port = name[1];
    if ((port >= 'a') && (port <= 'z'))
    {
        port -= ('a' - 'A');
    }

    port_index = port - 'A';
    if ((port_index < 0) || (port_index >= NU_PORT_CNT))
    {
        return -(RT_EINVAL);
    }

    if (name[index] == '.')
    {
        index++;
    }

    if (name[index] == '\0')
    {
        return -(RT_EINVAL);
    }

    do
    {
        if ((name[index] < '0') || (name[index] > '9'))
        {
            return -(RT_EINVAL);
        }

        number = (number * 10) + (name[index] - '0');
        if (number > 15)
        {
            return -(RT_EINVAL);
        }

        index++;
    } while (name[index] != '\0');

    return (port_index << 4) + number;
}

static void nu_gpio_mode(struct rt_device *device, rt_base_t pin, rt_uint8_t mode)
{
    GPIO_T *PORT;

    if (nu_port_check(pin))
    {
        return;
    }

    PORT = (GPIO_T *)(GPIOA_BASE + (NU_GET_PORT(pin) * PORT_OFFSET));

    if (mode == PIN_MODE_INPUT_PULLUP)
    {
        GPIO_SetMode(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_MODE_INPUT);
        GPIO_SetPullCtl(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_PUSEL_PULL_UP);
    }
    else if (mode == PIN_MODE_INPUT_PULLDOWN)
    {
        GPIO_SetMode(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_MODE_INPUT);
        GPIO_SetPullCtl(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_PUSEL_PULL_DOWN);
    }
    else if (mode == PIN_MODE_OUTPUT)
    {
        GPIO_SetMode(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_MODE_OUTPUT);
    }
    else if (mode == PIN_MODE_INPUT)
    {
        GPIO_SetMode(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_MODE_INPUT);
        GPIO_SetPullCtl(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_PUSEL_DISABLE);
    }
    else if (mode == PIN_MODE_OUTPUT_OD)
    {
        GPIO_SetMode(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_MODE_OPEN_DRAIN);
        GPIO_SetPullCtl(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)), GPIO_PUSEL_DISABLE);
    }
}

static void nu_gpio_write(struct rt_device *device, rt_base_t pin, rt_uint8_t value)
{
    if (nu_port_check(pin))
    {
        return;
    }

    GPIO_PIN_DATA(NU_GET_PORT(pin), NU_GET_PINS(pin)) = value;
}

static rt_ssize_t nu_gpio_read(struct rt_device *device, rt_base_t pin)
{
    if (nu_port_check(pin))
    {
        return -RT_EINVAL;
    }

    return GPIO_PIN_DATA(NU_GET_PORT(pin), NU_GET_PINS(pin));
}

static rt_err_t nu_gpio_attach_irq(struct rt_device *device, rt_base_t pin, rt_uint8_t mode, void (*hdr)(void *args), void *args)
{
    rt_base_t level;
    rt_int32_t irqindex;

    if (nu_port_check(pin))
    {
        return -(RT_ERROR);
    }

    level = rt_hw_interrupt_disable();

    /* Find the index where the pin is already attached in the pool. */
    if ((irqindex = nu_find_irqindex(pin)) >= 0)
    {
        goto exit_nu_gpio_attach_irq;
    }

    /* Find an available index in the pool. */
    if ((irqindex = nu_cto(g_u32PinIrqMask)) < IRQ_MAX_NUM) /* Count Trailing Ones -> Find First Zero */
    {
        goto exit_nu_gpio_attach_irq;
    }

    rt_hw_interrupt_enable(level);

    return -(RT_EBUSY);

exit_nu_gpio_attach_irq:

    pin_irq_hdr_tab[irqindex].pin = pin;
    pin_irq_hdr_tab[irqindex].hdr = hdr;
    pin_irq_hdr_tab[irqindex].mode = mode;
    pin_irq_hdr_tab[irqindex].args = args;

    g_u32PinIrqMask |= (1 << irqindex);
    rt_hw_interrupt_enable(level);

    return RT_EOK;
}

static rt_err_t nu_gpio_detach_irq(struct rt_device *device, rt_base_t pin)
{
    rt_base_t level;
    rt_int32_t irqindex;
    rt_int32_t u32PinIrqStatus;

    if (nu_port_check(pin))
    {
        return -(RT_ERROR);
    }

    level = rt_hw_interrupt_disable();

    u32PinIrqStatus = g_u32PinIrqMask;

    /* Find the index where the pin is attached in the pool. */
    while ((irqindex = nu_ctz(u32PinIrqStatus)) < IRQ_MAX_NUM) /* Count Trailing Zeros -> Find First One */
    {
        if (pin_irq_hdr_tab[irqindex].pin == pin)
        {
            GPIO_T *PORT = (GPIO_T *)(GPIOA_BASE + (NU_GET_PORT(pin) * PORT_OFFSET));
            GPIO_DisableInt(PORT, NU_GET_PINS(pin));
            GPIO_CLR_INT_FLAG(PORT, NU_GET_PIN_MASK(NU_GET_PINS(pin)));

            pin_irq_hdr_tab[irqindex].pin = PIN_IRQ_PIN_NONE;
            pin_irq_hdr_tab[irqindex].hdr = RT_NULL;
            pin_irq_hdr_tab[irqindex].mode = PIN_IRQ_MODE_RISING;
            pin_irq_hdr_tab[irqindex].args = RT_NULL;
            g_u32PinIrqMask &= ~(1 << irqindex);
            break;
        }
        u32PinIrqStatus &= ~(1 << irqindex);
    }

    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t nu_gpio_irq_enable(struct rt_device *device, rt_base_t pin, rt_uint8_t enabled)
{
    GPIO_T *PORT;
    rt_base_t level;
    rt_uint32_t u32IntAttribs;
    rt_int32_t irqindex;
    rt_err_t ret = RT_EOK;

    if (nu_port_check(pin))
    {
        return -(RT_ERROR);
    }

    level = rt_hw_interrupt_disable();

    irqindex = nu_find_irqindex(pin);
    if (irqindex == -(RT_ERROR))
    {
        ret = -RT_ERROR;
        goto exit_nu_gpio_irq_enable;
    }

    PORT = (GPIO_T *)(GPIOA_BASE + (NU_GET_PORT(pin) * PORT_OFFSET));

    if (enabled == PIN_IRQ_ENABLE)
    {
        if (pin_irq_hdr_tab[irqindex].mode == PIN_IRQ_MODE_RISING)
        {
            u32IntAttribs = GPIO_INT_RISING;
        }
        else if (pin_irq_hdr_tab[irqindex].mode == PIN_IRQ_MODE_FALLING)
        {
            u32IntAttribs = GPIO_INT_FALLING;
        }
        else if (pin_irq_hdr_tab[irqindex].mode == PIN_IRQ_MODE_RISING_FALLING)
        {
            u32IntAttribs = GPIO_INT_BOTH_EDGE;
        }
        else if (pin_irq_hdr_tab[irqindex].mode == PIN_IRQ_MODE_HIGH_LEVEL)
        {
            u32IntAttribs = GPIO_INT_HIGH;
        }
        else if (pin_irq_hdr_tab[irqindex].mode == PIN_IRQ_MODE_LOW_LEVEL)
        {
            u32IntAttribs = GPIO_INT_LOW;
        }
        else
        {
            ret = -RT_ERROR;
            goto exit_nu_gpio_irq_enable;
        }

        GPIO_EnableInt(PORT, NU_GET_PINS(pin), u32IntAttribs);

        NVIC_EnableIRQ(au32GPIRQ[NU_GET_PORT(pin)]);
    }
    else
    {
        GPIO_DisableInt(PORT, NU_GET_PINS(pin));
    }

exit_nu_gpio_irq_enable:

    rt_hw_interrupt_enable(level);
    return ret;
}

static int rt_hw_gpio_init(void)
{
    rt_int32_t irqindex;
    for (irqindex = 0; irqindex < IRQ_MAX_NUM; irqindex++)
    {
        pin_irq_hdr_tab[irqindex].pin = PIN_IRQ_PIN_NONE;
        pin_irq_hdr_tab[irqindex].hdr = RT_NULL;
        pin_irq_hdr_tab[irqindex].mode = PIN_IRQ_MODE_RISING;
        pin_irq_hdr_tab[irqindex].args = RT_NULL;
    }

    return rt_device_pin_register("gpio", &nu_gpio_ops, RT_NULL);
}

INIT_BOARD_EXPORT(rt_hw_gpio_init);
