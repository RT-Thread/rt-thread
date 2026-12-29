/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <riscv_timer.h>
#include "aic_soc.h"

/* D21x User Manual 10.2. The watchdog counts XTAL24M / 750 cycles.
 * Thresholds are indexed by the active configuration in WDOG_CTL. */
#define WDT_BASE          0x19000000UL
#define WDT_CTL           (WDT_BASE + 0x00)
#define WDT_CNT           (WDT_BASE + 0x04)
#define WDT_IRQ_EN        (WDT_BASE + 0x08)
#define WDT_CLR_THD(n)    (WDT_BASE + 0x40 + (n) * 0x10)
#define WDT_IRQ_THD(n)    (WDT_BASE + 0x44 + (n) * 0x10)
#define WDT_RST_THD(n)    (WDT_BASE + 0x48 + (n) * 0x10)
#define WDT_OP            (WDT_BASE + 0xe8)
#define WDT_ENABLE        (1U << 0)
#define WDT_WRITE_PROTECT (3U << 28)
#define WDT_CONFIG_ID     ((aic_read32(WDT_CTL) >> 24) & 3U)
#define WDT_FREQ          32000U
#define WDT_SETTLE_TICKS  (BSP_CLINT_FREQ / 1000U)
#define WDT_SETTLE_COUNT  (WDT_FREQ / 1000U)

static rt_watchdog_t watchdog;
static volatile rt_uint64_t last_feed;

static void wdt_feed(void)
{
    /* The two operation keys must be consecutive writes. */
    aic_write32(WDT_OP, 0xa1c55555);
    aic_write32(WDT_OP, 0xa1caaaaa);
    last_feed = riscv_timer_rdtime();
}

static void wdt_set_ticks(rt_uint32_t ticks)
{
    rt_uint32_t id = WDT_CONFIG_ID;

    aic_write32(WDT_IRQ_EN, 0);
    aic_write32(WDT_CLR_THD(id), 0);
    wdt_feed();
    aic_write32(WDT_IRQ_THD(id), ticks / 2);
    aic_write32(WDT_RST_THD(id), ticks - 1);
}

static rt_err_t wdt_init(rt_watchdog_t *wdt)
{
    rt_base_t level = rt_hw_interrupt_disable();

    /* Protected watchdogs still accept OP_CNT_CLR. Allow status queries
     * and feeding without changing the bootloader's thresholds. */
    if (!(aic_read32(WDT_CTL) & (WDT_ENABLE | WDT_WRITE_PROTECT)))
    {
        wdt_set_ticks(10U * WDT_FREQ);
    }
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t wdt_control(rt_watchdog_t *wdt, int cmd, void *arg)
{
    rt_uint32_t *seconds = arg;
    rt_uint32_t count, limit;
    rt_err_t ret = RT_EOK;
    rt_base_t level;

    if ((cmd == RT_DEVICE_CTRL_WDT_SET_TIMEOUT || cmd == RT_DEVICE_CTRL_WDT_GET_TIMEOUT ||
         cmd == RT_DEVICE_CTRL_WDT_GET_TIMELEFT) &&
        !seconds)
    {
        return -RT_EINVAL;
    }
    if (cmd == RT_DEVICE_CTRL_WDT_GET_TIMELEFT)
    {
        rt_uint64_t feed = last_feed;

        /* D213 readback took up to 155 us after OP_CNT_CLR on the demo
         * board. Allow 1 ms for synchronization without masking interrupts.
         * A fresh count cannot exceed 32 during that interval. */
        while (riscv_timer_rdtime() - feed < WDT_SETTLE_TICKS &&
               aic_read32(WDT_CNT) > WDT_SETTLE_COUNT)
        {
        }
    }
    level = rt_hw_interrupt_disable();
    /* REG_WR_DIS leaves only the operation register writable. */
    if ((cmd == RT_DEVICE_CTRL_WDT_SET_TIMEOUT || cmd == RT_DEVICE_CTRL_WDT_START ||
         cmd == RT_DEVICE_CTRL_WDT_STOP) &&
        (aic_read32(WDT_CTL) & WDT_WRITE_PROTECT))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    switch (cmd)
    {
    case RT_DEVICE_CTRL_WDT_SET_TIMEOUT:
        if (!*seconds || *seconds > RT_UINT32_MAX / WDT_FREQ)
        {
            ret = -RT_EINVAL;
            break;
        }
        wdt_set_ticks(*seconds * WDT_FREQ);
        break;
    case RT_DEVICE_CTRL_WDT_GET_TIMEOUT:
    case RT_DEVICE_CTRL_WDT_GET_TIMELEFT:
        limit = aic_read32(WDT_RST_THD(WDT_CONFIG_ID));
        count = cmd == RT_DEVICE_CTRL_WDT_GET_TIMELEFT ? aic_read32(WDT_CNT) : 0;
        *seconds = count > limit ? 0 : (limit - count) / WDT_FREQ + 1;
        break;
    case RT_DEVICE_CTRL_WDT_START:
        wdt_feed();
        aic_write32(WDT_CTL, aic_read32(WDT_CTL) | WDT_ENABLE);
        break;
    case RT_DEVICE_CTRL_WDT_STOP:
        aic_write32(WDT_CTL, aic_read32(WDT_CTL) & ~WDT_ENABLE);
        break;
    case RT_DEVICE_CTRL_WDT_KEEPALIVE:
        /* The hardware ignores a clear inside the bootloader's window. */
        limit = aic_read32(WDT_CLR_THD(WDT_CONFIG_ID));
        if (limit && aic_read32(WDT_CNT) <= limit)
        {
            ret = -RT_EBUSY;
            break;
        }
        wdt_feed();
        break;
    default:
        ret = -RT_ENOSYS;
        break;
    }
    rt_hw_interrupt_enable(level);
    return ret;
}

static const struct rt_watchdog_ops wdt_ops = {
    .init = wdt_init,
    .control = wdt_control,
};

static int aic_wdt_register(void)
{
    watchdog.ops = &wdt_ops;
    return rt_hw_watchdog_register(&watchdog, "wdt", RT_DEVICE_FLAG_RDWR, RT_NULL);
}
INIT_DEVICE_EXPORT(aic_wdt_register);

void rt_hw_cpu_reset(void)
{
    rt_base_t level = rt_hw_interrupt_disable();
    rt_uint32_t protection = aic_read32(WDT_CTL) & WDT_WRITE_PROTECT;

    /* OP_WR_EN can release REG_WR_DIS modes 1 and 2 for reset only. */
    if (protection && protection != WDT_WRITE_PROTECT)
    {
        aic_write32(WDT_OP, 0xa1c99999);
        aic_write32(WDT_OP, 0xa1c66666);
    }
    if (aic_read32(WDT_CTL) & WDT_WRITE_PROTECT)
    {
        rt_hw_interrupt_enable(level);
        rt_kprintf("Watchdog reset unavailable: registers locked\n");
        return;
    }
    wdt_set_ticks(WDT_FREQ / 100);
    aic_write32(WDT_CTL, WDT_ENABLE);
    while (1)
    {
    }
}
#ifdef RT_USING_FINSH
MSH_CMD_EXPORT_ALIAS(rt_hw_cpu_reset, reboot, Reset the board);
#endif
