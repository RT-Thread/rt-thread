/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>

#ifdef BSP_USING_GPIO
#include <drv_gpio.h>

#define LD4_PIN GET_PIN(A, 5)
#endif

int main(void)
{
#ifdef BSP_USING_GPIO
    rt_pin_mode(LD4_PIN, PIN_MODE_OUTPUT);
    while (1)
    {
        rt_pin_write(LD4_PIN, PIN_HIGH);
        rt_thread_mdelay(500);
        rt_pin_write(LD4_PIN, PIN_LOW);
        rt_thread_mdelay(500);
    }
#else
    return 0;
#endif
}
