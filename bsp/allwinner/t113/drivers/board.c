/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version
 */

#include <rthw.h>
#include <rtthread.h>

#include "board.h"

#ifdef BSP_USING_SUNXI_HAL
#include <hal_clk.h>
#endif

#ifdef DRIVERS_DMA
#include <hal_dma.h>
#endif

#include "mm_aspace.h"
#include <mmu.h>

#ifdef RT_USING_SMART
#error "RT-Smart is not supported by this BSP yet"
#endif

extern size_t MMUTable[];

struct mem_desc platform_mem_desc[] = {
    { 0x00000000, T113_DRAM_BASE, 0x00000000, DEVICE_MEM },
    { T113_DRAM_BASE, T113_DRAM_BASE + T113_DRAM_SIZE, T113_DRAM_BASE, NORMAL_MEM }
};

const rt_uint32_t platform_mem_desc_size = sizeof(platform_mem_desc) / sizeof(platform_mem_desc[0]);

#ifdef RT_USING_IDLE_HOOK
void idle_wfi(void)
{
    asm volatile("wfi");
}
#endif

void rt_hw_board_init(void)
{
    rt_hw_mmu_map_init(&rt_kernel_space, (void *)0x80000000, 0x10000000, MMUTable, 0);
    rt_hw_init_mmu_table(platform_mem_desc, platform_mem_desc_size);
    rt_hw_mmu_init();
    rt_hw_mmu_ioremap_init(&rt_kernel_space, (void *)0x80000000, 0x10000000);

    rt_system_heap_init(HEAP_BEGIN, HEAP_END);

    rt_hw_interrupt_init();

#ifdef BSP_USING_SUNXI_HAL
    hal_clock_init();
#endif

#ifdef DRIVERS_DMA
    hal_dma_init();
#endif

    rt_components_board_init();
#if defined(RT_USING_CONSOLE) && defined(RT_USING_DEVICE)
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
#endif

#ifdef RT_USING_IDLE_HOOK
    rt_thread_idle_sethook(idle_wfi);
#endif
}
