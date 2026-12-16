/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtconfig.h>
#include <rtthread.h>
#include <rtdevice.h>

/* defined the LEDR pin: PC.14 */
#define LEDR   "PC.14"

int main(void)
{
#if defined(RT_USING_PIN)
    rt_base_t pin_ledr = rt_pin_get(LEDR);

    if (pin_ledr < 0)
    {
        return -RT_EINVAL;
    }

    /* set LEDR pin mode to output */
    rt_pin_mode(pin_ledr, PIN_MODE_OUTPUT);

    while (1)
    {
        rt_pin_write(pin_ledr, PIN_HIGH);
        rt_thread_mdelay(500);
        rt_pin_write(pin_ledr, PIN_LOW);
        rt_thread_mdelay(500);
    }
#endif

    return 0;
}
