/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-18     embedim      first version
 */

#include <rtthread.h>
#include <rthw.h>

#include "t113.h"

#define T113_WDT_CFG     (T113_WDT_BASE + 0x14)
#define T113_WDT_MODE    (T113_WDT_BASE + 0x18)
#define T113_WDT_KEY     0x16AA0000U
#define T113_WDT_CFG_RST 0x1U
#define T113_WDT_MODE_EN 0x1U

void rt_hw_cpu_reset(void)
{
    rt_hw_interrupt_disable();

    __REG32(T113_WDT_CFG) = T113_WDT_KEY | T113_WDT_CFG_RST;
    __REG32(T113_WDT_MODE) = T113_WDT_KEY | T113_WDT_MODE_EN;

    while (1)
    {
    }
}

#ifdef RT_USING_FINSH
#include <finsh.h>
MSH_CMD_EXPORT_ALIAS(rt_hw_cpu_reset, reboot, reset the board);
#endif
