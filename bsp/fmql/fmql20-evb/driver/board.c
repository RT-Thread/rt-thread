/*
 * FMQL20 board initialization for RT-Thread 4.1.1
 *
 * 注意：4.1.1 的 libcpu/arm/cortex-a/start_gcc.S 会在汇编阶段完成
 *   BSS 清零、栈设置、rt_hw_init_mmu_table() 与 rt_hw_mmu_init()，
 *   因此本文件只需提供 platform_mem_desc / platform_mem_desc_size 两个符号，
 *   并在 rt_hw_board_init() 中初始化 GIC、串口、堆与节拍。
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rthw.h>
#include <rtthread.h>

#include "board.h"
#include "mmu.h"

/* 单核场景：去掉 SHARED，改用 non-shareable 的 WBWA，确保 L1 cache 真正生效 */
#define NORMAL_MEM_NS   (NORMAL_MEM & ~SHARED)

/* console 设备名兜底（menuconfig 重生成 rtconfig.h 时可能丢失该宏） */
#ifndef RT_CONSOLE_DEVICE_NAME
#define RT_CONSOLE_DEVICE_NAME "axiuart"
#endif

/*
 * MMU 段描述（1MB 段）
 *  - BootROM / 外设 / GIC：DEVICE_MEM（强序、非缓存）
 *  - AXI SRAM / DDR：NORMAL_MEM（可缓存）
 *  - DMA 池：DEVICE_MEM，避免 GMAC 收发时的 cache 维护
 */
struct mem_desc platform_mem_desc[] =
{
    { 0x00000000, 0x00020000, 0x00000000, DEVICE_MEM },   /* BootROM */
    { 0x00020000, 0x00060000, 0x00020000, NORMAL_MEM_NS },   /* AXI SRAM */
    { 0x00100000, 0x0F000000, 0x00100000, NORMAL_MEM_NS },   /* DDR 主体 */
    { 0x0F000000, 0x0F100000, 0x0F000000, DEVICE_MEM },   /* DMA 非缓存池 */
    { 0x0F100000, 0x40000000, 0x0F100000, NORMAL_MEM_NS },   /* DDR 其余 */
    { 0x40000000, 0xC0000000, 0x40000000, DEVICE_MEM },   /* PL AXI0/AXI1 */
    { 0xE0000000, 0xE0060000, 0xE0000000, DEVICE_MEM },   /* PS 外设 */
    { 0xE2000000, 0xEA000000, 0xE2000000, DEVICE_MEM },   /* NOR / QSPI 线性区 */
    { 0xF8900000, 0xF8F03000, 0xF8900000, DEVICE_MEM }    /* CPU 私有（SCU/GIC/L2） */
};

const rt_uint32_t platform_mem_desc_size =
    sizeof(platform_mem_desc) / sizeof(platform_mem_desc[0]);

#define GIC_REG(base, off)  (*(volatile rt_uint32_t *)((base) + (off)))

/* ---------------- 系统 tick：Cortex-A7 通用定时器（CNTP，PPI 29/30） ---------------- */
/*
 * 为什么不继续用 TTC：
 *   实测 TTC0 的 Control 寄存器写入后读回 0，计数也不动 —— Procise 的 FSBL
 *   没有给 TTC 开时钟/解复位。而通用定时器属于 CPU 私有，不依赖 FSBL 的外设时钟。
 *
 * PPI 编号（与 Procise 的 GIC 头文件一致）：
 *   29 = secure physical timer（安全态下 CNTP_* 实际访问它）
 *   30 = non-secure physical timer
 * 两个都装同一个 ISR，哪个安全状态就由哪个 PPI 触发，不会重复计数。
 */
#define CNTP_PPI_SECURE             29
#define CNTP_PPI_NONSECURE          30
// #define CNTFRQ_DEFAULT              337500000UL   /* APU 675 MHz / 2 */
#define CNTFRQ_DEFAULT              25000000UL

static rt_uint32_t tick_reload;
static rt_uint32_t tick_freq;

rt_inline rt_uint32_t fmql_cntfrq_read(void)
{
    rt_uint32_t v;
    __asm volatile ("mrc p15, 0, %0, c14, c0, 0" : "=r"(v));
    return v;
}

rt_inline void fmql_cntp_tval_write(rt_uint32_t v)
{
    __asm volatile ("mcr p15, 0, %0, c14, c2, 0" :: "r"(v));
}

rt_inline void fmql_cntp_ctl_write(rt_uint32_t v)
{
    __asm volatile ("mcr p15, 0, %0, c14, c2, 1" :: "r"(v));
}

rt_inline rt_uint64_t fmql_cntpct_read(void)
{
    rt_uint32_t l, h;
    __asm volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(l), "=r"(h));
    return ((rt_uint64_t)h << 32) | l;
}

void fmql_gtimer_get_count(rt_uint32_t *lo, rt_uint32_t *hi)
{
    rt_uint32_t l, h;
    __asm volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(l), "=r"(h));
    *lo = l;
    *hi = h;
}

rt_uint32_t fmql_gtimer_freq(void)
{
    return tick_freq;
}

static void rt_hw_timer_isr(int vector, void *param)
{
    (void)vector;
    (void)param;

    fmql_cntp_tval_write(tick_reload);
    rt_tick_increase();
}

void rt_hw_timer_init(void)
{
    rt_uint32_t freq = fmql_cntfrq_read();
    rt_uint64_t c1, c2;
    volatile rt_uint32_t i;

    if (freq == 0 || freq > 1000000000UL)    /* FSBL 不设置时给 APU/2 兜底 */
    {
        freq = CNTFRQ_DEFAULT;
    }
    tick_freq = freq;

    tick_reload = freq / RT_TICK_PER_SECOND;
    if (tick_reload == 0)
    {
        tick_reload = 1;
    }

    rt_hw_interrupt_install(CNTP_PPI_SECURE, rt_hw_timer_isr, RT_NULL, "tick");
    rt_hw_interrupt_install(CNTP_PPI_NONSECURE, rt_hw_timer_isr, RT_NULL, "tick");
    rt_hw_interrupt_umask(CNTP_PPI_SECURE);
    rt_hw_interrupt_umask(CNTP_PPI_NONSECURE);

    fmql_cntp_tval_write(tick_reload);
    fmql_cntp_ctl_write(1);             /* bit0 enable，bit1 imask=0 */

    /* 自检：用忙等观察 CNTPCT 是否在走；不走则定时器完全不可用 */
    c1 = fmql_cntpct_read();
    for (i = 0; i < 200000; i++)
    {
        __asm volatile ("nop");
    }
    c2 = fmql_cntpct_read();

    rt_kprintf("[tick] CNTFRQ=%u reload=%u CNTPCT %u -> %u\n",
               tick_freq, tick_reload, (rt_uint32_t)c1, (rt_uint32_t)c2);
    if (c1 == c2)
    {
        rt_kprintf("[tick] WARNING: generic timer not counting\n");
    }
}

static void idle_wfi(void)
{
    __asm volatile ("wfi");
}

void rt_hw_board_init(void)
{
    /* Cortex-A7 单核也置 ACTLR.SMP，保证 shareable/cache 语义正常 */
    {
        rt_uint32_t actlr;
        __asm volatile ("mrc p15, 0, %0, c1, c0, 1" : "=r"(actlr));
        actlr |= (1u << 6);
        __asm volatile ("mcr p15, 0, %0, c1, c0, 1" :: "r"(actlr));
        __asm volatile ("isb" ::: "memory");
    }
    /* 1. GIC + 异常向量（MMU 已由 start_gcc.S 建立） */
    rt_hw_interrupt_init();

    /* 与 Procise FreeRTOS 示例一致：Distributor/CPU 接口同时使能 Group0/Group1 */
    GIC_REG(FMQL20_GIC_DIST_BASE, 0x0000U) = 0x03U;
    GIC_REG(FMQL20_GIC_CPU_BASE,  0x0000U) = 0x03U;

    /* 2. 堆：必须在打开 console 之前初始化。
     *    rt_device_open(console) -> rt_serial_open() 会 rt_malloc 接收 FIFO，
     *    堆没就绪时 open 失败，msh 收不到输入，严重时 RX 中断访问空指针。 */
#ifdef RT_USING_HEAP
    rt_system_heap_init(RT_HW_HEAP_BEGIN, RT_HW_HEAP_END);
#endif

    /* 3. 控制台串口（PS UART 或 PL AXI UART，二选一，见 rtconfig.h） */
#if defined(BSP_USING_AXIUART)
    rt_hw_axiuart_init();
#elif defined(BSP_USING_UART0)
    rt_hw_uart_init();
#endif
#ifdef RT_USING_CONSOLE
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
    rt_kprintf("\n[FMQL20] console=%s, tick=TTC0 timer1 IRQ %d\n",
               RT_CONSOLE_DEVICE_NAME, FMQL20_TICK_IRQ);
#endif

    /* 4. 系统节拍 */
    rt_hw_timer_init();

    /* 5. 空闲进入 WFI */
    rt_thread_idle_sethook(idle_wfi);

#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
}
