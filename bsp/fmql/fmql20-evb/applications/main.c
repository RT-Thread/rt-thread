/*
 * @Author: LiChangDong lichangdong@new.com
 * @Date: 2026-11-19 00:13:54
 * @LastEditors: LiChangDong
 * @LastEditTime: 2026-11-24 20:25:53
 * @FilePath: \rt-thread\bsp\fmql\fmql20-evb\applications\main.c
 * @Description: 这是默认设置,请设置`customMade`, 打开koroFileHeader查看配置 进行设置: https://github.com/OBKoro1/koro1FileHeader/wiki/%E9%85%8D%E7%BD%AE
 */
/*
 * FMQL20 + RT-Thread 4.1.1 启动示例
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

int main(void)
{
    int i = 0;

    rt_kprintf("\n");
    rt_kprintf("============================================\n");
    rt_kprintf(" FMQL20 (4x Cortex-A7) + RT-Thread %s\n",
               RT_VERSION);
    rt_kprintf(" build: %s %s\n", __DATE__, __TIME__);
    rt_kprintf(" tick : %d Hz, heap: 0x%08x\n",
               RT_TICK_PER_SECOND, (rt_uint32_t)RT_HW_HEAP_BEGIN);
    rt_kprintf("============================================\n");
    rt_kprintf(" help        : 命令列表\n");
    rt_kprintf(" ctrl start  : 启动 1kHz 控制回路\n");
    rt_kprintf(" netsrv start: 启动 TCP 服务 (5000)\n\n");

    while (1)
    {
        //rt_kprintf("%d\r\n",i ++);
        rt_thread_mdelay(1000);/* code */
    }


    return 0;
}
