/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version
 */

#include <rtthread.h>

#ifdef BSP_USING_SUNXI_HAL

#include <cp15.h>

void rt_hw_cpu_dcache_clean_all(void)
{
    rt_cpu_dcache_clean_flush();
}

void rt_hw_cpu_dcache_invalidate_all(void)
{
    rt_cpu_dcache_clean_flush();
}

void rt_hw_cpu_icache_invalidate_all(void)
{
    rt_cpu_icache_flush();
}

#endif /* BSP_USING_SUNXI_HAL */
