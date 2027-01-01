/*
 * 单核调度/缓存诊断：
 *   cache  —— 打印 SCTLR（M/C/I/Z/B）与 CTR
 *   lat    —— 用 CNTPCT 测：GPIO 写开销、信号量唤醒延迟、mdelay(1) 实际时长
 *
 * 说明：lat 的 B 线程优先级 10，高于 shell(20)，release 后应立即抢占。
 */
#include <rtthread.h>
#include <rthw.h>
#include <rtdevice.h>
#include "drv_gpio.h"

#if defined(BSP_USING_GPIO)

static rt_uint32_t diag_sctlr(void)
{
    rt_uint32_t v;
    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r"(v));
    return v;
}

static rt_uint32_t diag_ctr(void)
{
    rt_uint32_t v;
    __asm__ volatile ("mrc p15, 0, %0, c0, c0, 1" : "=r"(v));
    return v;
}

static int cache(int argc, char **argv)
{
    rt_uint32_t s = diag_sctlr();
    rt_uint32_t c = diag_ctr();

    (void)argc; (void)argv;
    rt_kprintf("SCTLR=0x%08x\n", s);
    rt_kprintf("  M(MMU)=%d  C(D-cache)=%d  I(I-cache)=%d  Z(branch)=%d  B=%d\n",
               (s >> 0) & 1, (s >> 2) & 1, (s >> 12) & 1, (s >> 11) & 1, (s >> 7) & 1);
    rt_kprintf("CTR=0x%08x  I-line=%u B  D-line=%u B\n", c,
               4u << (c & 0xF), 4u << ((c >> 16) & 0xF));

    {
        rt_uint32_t ttbr, actlr, base, addr[4], i;
        volatile rt_uint32_t *pt;
        addr[0] = 0x00100000;   /* 代码 */
        addr[1] = 0x0016D000;   /* 堆/栈附近 */
        addr[2] = 0x0F000000;   /* DMA 池（Device） */
        addr[3] = 0xE0003000;   /* GPIO（Device） */

        __asm__ volatile ("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttbr));
        __asm__ volatile ("mrc p15, 0, %0, c1, c0, 1" : "=r"(actlr));
        base = ttbr & ~0x3FFFu;
        pt = (volatile rt_uint32_t *)base;

        rt_kprintf("TTBR0=0x%08x ACTLR=0x%08x (SMP=%u)\n", ttbr, actlr, (actlr >> 6) & 1);
        for (i = 0; i < 4; i++)
        {
            rt_uint32_t pte = pt[addr[i] >> 20];
            rt_kprintf("  %08x: PTE=%08x TEX=%u C=%u B=%u S=%u XN=%u AP=%u dom=%u\n",
                       addr[i], pte,
                       (pte >> 12) & 7, (pte >> 3) & 1, (pte >> 2) & 1,
                       (pte >> 16) & 1, (pte >> 4) & 1,
                       (pte >> 10) & 3, (pte >> 5) & 0xF);
        }
    }
    return 0;
}
MSH_CMD_EXPORT(cache, show SCTLR/CTR cache state);

static int smp(int argc, char **argv)
{
    rt_uint32_t actlr;

    (void)argc; (void)argv;

    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 1" : "=r"(actlr));
    rt_kprintf("ACTLR before = 0x%08x (SMP=%u)\n", actlr, (actlr >> 6) & 1);

    actlr |= (1u << 6);      /* ACTLR.SMP = 1 */
    __asm__ volatile ("mcr p15, 0, %0, c1, c0, 1" :: "r"(actlr));
    __asm__ volatile ("isb" ::: "memory");

    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 1" : "=r"(actlr));
    rt_kprintf("ACTLR after  = 0x%08x (SMP=%u)\n", actlr, (actlr >> 6) & 1);
    rt_kprintf("now run: lat\n");
    return 0;
}
MSH_CMD_EXPORT(smp, set ACTLR.SMP for Cortex-A7 shareable cache);


static rt_sem_t lat_sem;
static volatile rt_uint32_t lat_t0, lat_t1;
static volatile rt_bool_t lat_done;

static void lat_b_thread(void *p)
{
    (void)p;
    while (1)
    {
        if (rt_sem_take(lat_sem, RT_WAITING_FOREVER) == RT_EOK)
        {
            {
                rt_uint32_t lo, hi;
                __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
                lat_t1 = lo;
            }
            fmql20_gpio_write(5, 0);
            lat_done = RT_TRUE;
        }
    }
}

static rt_uint32_t diag_freq(void)
{
    rt_uint32_t f;
    __asm__ volatile ("mrc p15, 0, %0, c14, c0, 0" : "=r"(f));
    return f ? f : 25000000u;
}

static int lat(int argc, char **argv)
{
    rt_thread_t tid;
    rt_uint32_t freq = diag_freq();
    rt_uint32_t i, min = 0xFFFFFFFF, max = 0;
    rt_uint64_t sum = 0;
    rt_uint32_t gmin = 0xFFFFFFFF, gmax = 0;
    rt_uint64_t gsum = 0;

    (void)argc; (void)argv;

    if (lat_sem == RT_NULL)
    {
        lat_sem = rt_sem_create("lat", 0, RT_IPC_FLAG_PRIO);
        tid = rt_thread_create("latb", lat_b_thread, RT_NULL, 1024, 10, 10);
        if (lat_sem == RT_NULL || tid == RT_NULL)
        {
            rt_kprintf("lat init failed\n");
            return -1;
        }
        rt_thread_startup(tid);
        rt_thread_mdelay(10);
    }

    /* 1. 同一线程内 GPIO 高->低 */
    for (i = 0; i < 1000; i++)
    {
        {
            rt_uint32_t lo, hi, lo2, hi2, d;
            __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
            fmql20_gpio_write(5, 1);
            fmql20_gpio_write(5, 0);
            __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo2), "=r"(hi2));
            d = lo2 - lo;
            if (d < gmin) gmin = d;
            if (d > gmax) gmax = d;
            gsum += d;
        }
    }

    /* 2. 信号量唤醒延迟：当前线程 release -> latb 记录时间并拉低 */
    for (i = 0; i < 1000; i++)
    {
        rt_uint32_t lo, hi, d;

        lat_done = RT_FALSE;
        fmql20_gpio_write(5, 1);
        __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
        lat_t0 = lo;
        rt_sem_release(lat_sem);
        while (!lat_done)
        {
            __asm__ volatile ("nop");
        }
        d = lat_t1 - lat_t0;
        if (d < min) min = d;
        if (d > max) max = d;
        sum += d;
        rt_thread_mdelay(1);
    }

    {
        rt_uint32_t gavg = (rt_uint32_t)(gsum / 1000);
        rt_uint32_t savg = (rt_uint32_t)(sum / 1000);
        rt_uint32_t gus100 = (rt_uint32_t)((rt_uint64_t)gavg * 100000000ULL / freq);
        rt_uint32_t sus100 = (rt_uint32_t)((rt_uint64_t)savg * 100000000ULL / freq);

        rt_kprintf("freq=%u Hz\n", freq);
        rt_kprintf("GPIO pair : min=%u avg=%u max=%u cycles (%u.%02u us avg)\n",
                   gmin, gavg, gmax, gus100 / 100, gus100 % 100);
        rt_kprintf("sem wake  : min=%u avg=%u max=%u cycles (%u.%02u us avg)\n",
                   min, savg, max, sus100 / 100, sus100 % 100);
    }

    /* 3. mdelay(1) 实际时长 */
    {
        rt_uint32_t lo, hi;
        __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
        rt_thread_mdelay(1);
        {
            rt_uint32_t lo2, hi2;
            __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo2), "=r"(hi2));
            {
                rt_uint32_t us100 = (rt_uint32_t)((rt_uint64_t)(lo2 - lo) * 100000000ULL / freq);
                rt_kprintf("mdelay(1) : %u cycles (%u.%02u us)\n",
                           lo2 - lo, us100 / 100, us100 % 100);
            }
        }
    }

    return 0;
}
MSH_CMD_EXPORT(lat, measure GPIO/semaphore latency);

static int clk(int argc, char **argv)
{
    volatile rt_uint32_t *slcr = (volatile rt_uint32_t *)0xE0026000UL;
    rt_uint32_t ctrl = slcr[0x100 / 4];
    rt_uint32_t div  = slcr[0x104 / 4] & 0x7F;
    rt_uint32_t stat = slcr[0x170 / 4];
    rt_uint32_t fdiv = (ctrl >> 16) & 0x7F;
    rt_uint32_t bypass = (ctrl >> 3) & 1;
    rt_uint32_t reset = ctrl & 1;
    rt_uint32_t i, lo, hi, lo2, hi2;
    rt_uint32_t cnt;

    (void)argc; (void)argv;

    rt_kprintf("SLCR CPU PLL: CTRL=0x%08x DIV0=0x%08x STAT=0x%08x\n",
               ctrl, slcr[0x104 / 4], stat);
    rt_kprintf("SLCR CPU CLK: 621=0x%08x ctrl=0x%08x (src=%u div=%u)\n",
               slcr[0x20C / 4], slcr[0x210 / 4],
               slcr[0x210 / 4] & 3, (slcr[0x210 / 4] >> 2) & 0xF);
    {
        rt_uint32_t mhz100 = div ? (rt_uint32_t)((rt_uint64_t)50 * fdiv * 100 / div) : 0;
        rt_kprintf("  FDIV=%u DIV0=%u bypass=%u reset=%u  (50MHz*FDIV/DIV0=%u.%02u MHz)\n",
                   fdiv, div, bypass, reset, mhz100 / 100, mhz100 % 100);
    }

    /* 打开 PMU 周期计数器，直接数 CPU 周期 */
    {
        rt_uint32_t pmcr;
        __asm__ volatile ("mrc p15, 0, %0, c9, c12, 0" : "=r"(pmcr));
        pmcr |= 0x7;    /* E=1, P=1, C=1 */
        __asm__ volatile ("mcr p15, 0, %0, c9, c12, 0" :: "r"(pmcr));
        __asm__ volatile ("mov r0, #0x80000000\n\tmcr p15, 0, r0, c9, c12, 1" ::: "r0");
        __asm__ volatile ("mov r0, #0\n\tmcr p15, 0, r0, c9, c13, 0" ::: "r0");
    }

    /* 1M 条 nop 的 CNT 时间；按 1 cycle/nop 粗估主频 */
    __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
    for (i = 0; i < 1000000; i++)
    {
        __asm__ volatile ("nop");
    }
    __asm__ volatile ("mrrc p15, 0, %0, %1, c14" : "=r"(lo2), "=r"(hi2));
    cnt = lo2 - lo;

    {
        rt_uint32_t cyc;
        __asm__ volatile ("mrc p15, 0, %0, c9, c13, 0" : "=r"(cyc));
        rt_uint32_t ms1000 = (rt_uint32_t)((rt_uint64_t)cnt * 1000000ULL / 25000000ULL);
        rt_kprintf("1M nop: %u CNT cycles = %u.%03u ms, PMU=%u CPU cycles\n",
                   cnt, ms1000 / 1000, ms1000 % 1000, cyc);
        if (cnt)
        {
            rt_uint32_t mhz10 = (rt_uint32_t)((rt_uint64_t)cyc * 250ULL / cnt);
            rt_kprintf("  measured CPU MHz = %u.%u\n", mhz10 / 10, mhz10 % 10);
        }
    }
    if (cnt)
    {
        rt_uint32_t mhz10 = (rt_uint32_t)(250000000ULL / cnt);
        rt_kprintf("  rough CPU MHz (1 cycle/nop) = %u.%u\n", mhz10 / 10, mhz10 % 10);
    }
    return 0;
}
MSH_CMD_EXPORT(clk, read CPU PLL / estimate CPU clock);


#endif /* BSP_USING_GPIO */
