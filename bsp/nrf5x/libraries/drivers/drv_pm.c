/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-21     flespark     first version
 */

#include <board.h>
#include <nrf_power.h>
#include <drivers/pm.h>

static void _pm_sleep(struct rt_pm *pm, uint8_t mode)
{
    RT_ASSERT(pm != RT_NULL);

    switch (mode)
    {
    case PM_SLEEP_MODE_IDLE:
        __DSB();
        __WFI();
        __ISB();
        break;
    case PM_SLEEP_MODE_LIGHT:
    case PM_SLEEP_MODE_DEEP:
        nrf_power_task_trigger(NRF_POWER, NRF_POWER_TASK_LOWPWR);
        SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
        SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
        __DSB();
        __WFI();
        __ISB();
        SysTick->VAL = 0;
        SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
        break;
    case PM_SLEEP_MODE_SHUTDOWN:
        nrf_power_system_off(NRF_POWER);
        while (1);
    default:
        break;
    };
}

int rt_hw_pm_init(void)
{
    static const struct rt_pm_ops _ops = {
        _pm_sleep,
        RT_NULL,
        RT_NULL,
        RT_NULL,
        RT_NULL,
    };

    /* initialize system pm module */
    rt_system_pm_init(&_ops, 0U, RT_NULL);
    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_pm_init);
