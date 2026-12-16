/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtconfig.h>
#include <rtthread.h>
#include <rtdevice.h>

#if defined(RT_USING_PIN)
/* defined the LEDR pin: PH.4 */
#define LEDR   "PH.4"

/* defined the LEDY pin: PD.6 */
#define LEDY   "PD.6"

/* defined the LEDG pin: PD.5 */
#define LEDG   "PD.5"

/* defined the BTN0 pin: PI.11 */
#define BTN0   "PI.11"

/* defined the BTN1 pin: PH.1 */
#define BTN1   "PH.1"

static rt_base_t pin_ledr;
static rt_base_t pin_btn0;
static rt_base_t pin_btn1;

static void nu_button_cb(void *args)
{
    rt_base_t key;

    if (args == RT_NULL)
    {
        return;
    }

    key = *((rt_base_t *)args);
    if (key == pin_btn0)
    {
        rt_pin_write(pin_ledr, PIN_HIGH);
    }
    else if (key == pin_btn1)
    {
        rt_pin_write(pin_ledr, PIN_LOW);
    }
}
#endif

int main(void)
{
#if defined(RT_USING_PIN)
    rt_base_t pin_ledy = rt_pin_get(LEDY);
    rt_base_t pin_ledg = rt_pin_get(LEDG);

    pin_ledr = rt_pin_get(LEDR);
    pin_btn0 = rt_pin_get(BTN0);
    pin_btn1 = rt_pin_get(BTN1);

    if ((pin_ledr < 0) || (pin_ledy < 0) || (pin_ledg < 0))
    {
        return -RT_EINVAL;
    }

    /* set pin mode to output */
    rt_pin_mode(pin_ledr, PIN_MODE_OUTPUT);
    rt_pin_mode(pin_ledy, PIN_MODE_OUTPUT);
    rt_pin_mode(pin_ledg, PIN_MODE_OUTPUT);

    /* set BTN0/BTN1 pin mode to input */
    if (pin_btn0 >= 0)
    {
        rt_pin_mode(pin_btn0, PIN_MODE_INPUT_PULLUP);
        if (rt_pin_attach_irq(pin_btn0, PIN_IRQ_MODE_FALLING, nu_button_cb, &pin_btn0) == RT_EOK)
        {
            rt_pin_irq_enable(pin_btn0, PIN_IRQ_ENABLE);
        }
    }

    if (pin_btn1 >= 0)
    {
        rt_pin_mode(pin_btn1, PIN_MODE_INPUT_PULLUP);
        if (rt_pin_attach_irq(pin_btn1, PIN_IRQ_MODE_FALLING, nu_button_cb, &pin_btn1) == RT_EOK)
        {
            rt_pin_irq_enable(pin_btn1, PIN_IRQ_ENABLE);
        }
    }

    while (1)
    {
        rt_pin_write(pin_ledg, PIN_LOW);
        rt_pin_write(pin_ledy, PIN_HIGH);
        rt_thread_mdelay(500);
        rt_pin_write(pin_ledg, PIN_HIGH);
        rt_pin_write(pin_ledy, PIN_LOW);
        rt_thread_mdelay(500);
    }
#endif

    return 0;
}
