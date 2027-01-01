/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * IDF runs its CORE init functions (init_heap at priority 100, then
 * init_flash at 130 among the later stages) before start_cpu0() calls
 * rt_system_heap_init().  init_flash creates a mutex through
 * xQueueCreateMutex() -> rt_malloc(), which asserts when the RT-Thread heap
 * has not been initialised yet.  Initialise the RT heap from a CORE init
 * function placed between init_heap and init_flash, and make the later weak
 * rt_system_heap_init() call a no-op.
 */
#include <rtthread.h>
#include <esp_err.h>
#include "soc/soc.h"
#include "esp_private/startup_internal.h"

extern int __heap_start__;
extern int __heap_end__;

static rt_bool_t rt_heap_ready;

void rt_system_heap_init(void *begin_addr, void *end_addr)
{
    (void)begin_addr;
    (void)end_addr;

    if (rt_heap_ready)
    {
        return;
    }

    rt_heap_ready = RT_TRUE;
    rt_system_heap_init_generic((void *)&__heap_start__, (void *)&__heap_end__);
}

ESP_SYSTEM_INIT_FN(bsp_rt_heap_init, CORE, BIT(0), 110)
{
    rt_system_heap_init((void *)&__heap_start__, (void *)&__heap_end__);
    return ESP_OK;
}
