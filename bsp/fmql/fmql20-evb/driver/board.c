/*
 * FMQL20 board initialization for upstream RT-Thread.
 *
 * Master's Cortex-A startup builds the kernel mapping from platform_mem_desc
 * in rt_hw_board_init(); start_gcc.S only installs its temporary early map.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rthw.h>
#include <rtthread.h>

#include "board.h"
#include <mmu.h>
#include <mm_aspace.h>

extern size_t MMUTable[];

/* Keep the console default in case an older .config is loaded. */
#ifndef RT_CONSOLE_DEVICE_NAME
#define RT_CONSOLE_DEVICE_NAME "axiuart"
#endif

/*
 * Section descriptors.  Master rt_hw_mmu_setmtt() programs both ends
 * inclusively, while rt_aspace uses a half-open range.  The end of each
 * cacheable range therefore leaves one non-overlapping section for the next
 * descriptor: never end a descriptor on the first section of another one.
 *
 * DDR is identity mapped WBWA except for the 1MB DMA pool, which is mapped
 * DEVICE so that GMAC DMA does not need cache maintenance on packet buffers.
 */
struct mem_desc platform_mem_desc[] =
{
    { 0x00100000, 0x0EF00000, 0x00100000, NORMAL_MEM },   /* DDR below DMA pool */
    { 0x0F000000, 0x0F100000, 0x0F000000, DEVICE_MEM },   /* DMA non-cacheable pool */
    { 0x0F200000, 0x40000000, 0x0F200000, NORMAL_MEM },   /* DDR above DMA pool */
    { 0x40000000, 0xC0000000, 0x40000000, DEVICE_MEM },   /* PL AXI0/AXI1 */
    { 0xE0000000, 0xEA000000, 0xE0000000, DEVICE_MEM },   /* PS peripherals + NOR/QSPI */
    { 0xF8900000, 0xF8F00000, 0xF8900000, DEVICE_MEM }    /* CPU private: SCU/GIC/L2 */
};

const rt_uint32_t platform_mem_desc_size =
    sizeof(platform_mem_desc) / sizeof(platform_mem_desc[0]);

/* ---------------- System tick: Cortex-A7 CNTP (PPI 29/30) ---------------- */
/*
 * TTC0 is not clocked by the supplied FSBL, so use the CPU physical timer.
 * PPI 29 is the secure physical timer and PPI 30 the non-secure physical timer;
 * install both and let the current security state select the active one.
 */
#define CNTP_PPI_SECURE             29
#define CNTP_PPI_NONSECURE          30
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

    if (freq == 0 || freq > 1000000000UL)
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
    fmql_cntp_ctl_write(1);             /* enable, interrupt unmasked */
}

static void idle_wfi(void)
{
    __asm volatile ("wfi");
}

void rt_hw_board_init(void)
{
    /*
     * Master RT-Thread owns the page-table bookkeeping.  Build the final
     * identity map and enable the MMU/caches before using heap or devices.
     */
    rt_hw_mmu_map_init(&rt_kernel_space, (void *)0x00100000, 0xF8F00000UL,
                       (size_t *)MMUTable, 0);
    rt_hw_init_mmu_table(platform_mem_desc, platform_mem_desc_size);
    rt_hw_mmu_init();

#ifdef RT_USING_HEAP
    rt_system_heap_init(RT_HW_HEAP_BEGIN, RT_HW_HEAP_END);
#endif

    /* GIC and exception vectors are initialized by the common Cortex-A port. */
    rt_hw_interrupt_init();

    /* Console must be usable before the banner and drivers log anything. */
#if defined(BSP_USING_AXIUART)
    rt_hw_axiuart_init();
#elif defined(BSP_USING_UART0)
    rt_hw_uart_init();
#endif
#ifdef RT_USING_CONSOLE
    rt_console_set_device(RT_CONSOLE_DEVICE_NAME);
    rt_kprintf("\n[FMQL20] console=%s\n", RT_CONSOLE_DEVICE_NAME);
#endif

    rt_hw_timer_init();
    rt_thread_idle_sethook(idle_wfi);

#ifdef RT_USING_COMPONENTS_INIT
    rt_components_board_init();
#endif
}
