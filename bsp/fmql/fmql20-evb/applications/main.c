/*
 * FMQL20 + RT-Thread startup banner and command hints.
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rtthread.h>
#include <board.h>

int main(void)
{
    rt_kprintf("============================================\n");
    rt_kprintf(" FMQL20 (4x Cortex-A7) + RT-Thread\n");
    rt_kprintf(" build: %s %s\n", __DATE__, __TIME__);
    rt_kprintf(" tick : %d Hz, heap: 0x%08x\n",
               RT_TICK_PER_SECOND, (rt_uint32_t)RT_HW_HEAP_BEGIN);
    rt_kprintf("============================================\n");
    rt_kprintf(" help        : 命令列表\n");
    rt_kprintf(" ctrl start  : 启动 1kHz 控制回路\n");
    rt_kprintf(" netsrv start: 启动 TCP 服务 (5000)\n\n");

    return 0;
}
