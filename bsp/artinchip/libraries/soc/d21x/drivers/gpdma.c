/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <interrupt.h>
#include <riscv_timer.h>
#include "aic_soc.h"
#include "gpdma.h"

/* D21x User Manual 4.3. SPI0/1 and codec TX have dedicated channels
 * 0, 1 and 2. Each channel owns four bits in the shared IRQ registers. */
#define DMA_BASE      0x10000000UL
#define IRQ_ENABLE    (DMA_BASE + 0x00)
#define IRQ_STATUS    (DMA_BASE + 0x10)
#define ACTIVE        (DMA_BASE + 0x30)
#define CHANNEL(n)    (DMA_BASE + 0x100 + (n) * 0x40)
#define CH_ENABLE     0x00
#define CH_PAUSE      0x04
#define CH_TASK       0x08
#define CH_MODE       0x28
#define CH_PACKAGES   0x30
#define TASK_DONE     (1U << 1)
#define CHAIN_DONE    (1U << 2)
#define ADDRESS_ERROR (1U << 3)
#define IRQ_MASK(i)   (0xfU << (4 * (i)))

#define DMA_CHANNEL_COUNT 3

static aic_dma_callback_t callbacks[DMA_CHANNEL_COUNT];

static void dma_isr(int vector, void *param)
{
    rt_uint32_t pending = aic_read32(IRQ_STATUS) & aic_read32(IRQ_ENABLE);

    for (rt_uint32_t i = 0; i < DMA_CHANNEL_COUNT; i++)
    {
        rt_uint32_t bits = pending & IRQ_MASK(i);
        if (bits && callbacks[i])
        {
            aic_write32(IRQ_STATUS, bits);
            callbacks[i](i, ((bits >> (4 * i)) & ADDRESS_ERROR) ? -RT_EIO : RT_EOK);
        }
    }
}

rt_bool_t aic_dma_active(rt_uint32_t index)
{
    RT_ASSERT(index < DMA_CHANNEL_COUNT);
    /* A channel waiting for a peripheral request can still own its task. */
    return (aic_read32(CHANNEL(index) + CH_ENABLE) & 1U) ||
           (aic_read32(ACTIVE) & (1U << index));
}

rt_err_t aic_dma_start(rt_uint32_t index, const struct dma_task *task, rt_uint32_t mode, aic_dma_callback_t callback)
{
    rt_ubase_t base = CHANNEL(index);
    rt_uint32_t done = task->next == DMA_END_OF_CHAIN ? CHAIN_DONE : TASK_DONE;
    rt_base_t level;

    RT_ASSERT(index < DMA_CHANNEL_COUNT);
    level = rt_hw_interrupt_disable();
    if (callbacks[index] || aic_dma_active(index))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    callbacks[index] = callback;
    aic_write32(base + CH_MODE, mode);
    aic_write32(base + CH_TASK, (rt_ubase_t)task);
    aic_write32(base + CH_PAUSE, 0);
    aic_write32(IRQ_STATUS, IRQ_MASK(index));
    aic_write32(IRQ_ENABLE, aic_read32(IRQ_ENABLE) | ((done | ADDRESS_ERROR) << (4 * index)));
    aic_write32(base + CH_ENABLE, 1);
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

/* DMA_PKG_NUM counts completed descriptors even when IRQs coalesce. */
rt_uint32_t aic_dma_completed(rt_uint32_t index)
{
    RT_ASSERT(index < DMA_CHANNEL_COUNT);
    return aic_read32(CHANNEL(index) + CH_PACKAGES);
}

/* Stop requests from interrupt context must not poll for the bus to idle.
 * The channel still owns its buffers until aic_dma_stop() succeeds. */
void aic_dma_cancel(rt_uint32_t index)
{
    rt_base_t level;

    RT_ASSERT(index < DMA_CHANNEL_COUNT);
    level = rt_hw_interrupt_disable();
    aic_write32(IRQ_ENABLE, aic_read32(IRQ_ENABLE) & ~IRQ_MASK(index));
    aic_write32(CHANNEL(index) + CH_ENABLE, 0);
    callbacks[index] = RT_NULL;
    rt_hw_interrupt_enable(level);
}

rt_err_t aic_dma_stop(rt_uint32_t index)
{
    rt_uint64_t start;

    aic_dma_cancel(index);
    start = riscv_timer_rdtime();
    while (aic_dma_active(index))
    {
        if (riscv_timer_rdtime() - start >= BSP_CLINT_FREQ / 1000)
        {
            return -RT_ETIMEOUT;
        }
    }
    return RT_EOK;
}

static int gpdma_init(void)
{
    rt_uint32_t mask = 0;
#if (defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA)) && defined(BSP_USING_SPI0)
    mask |= IRQ_MASK(0);
#endif
#if (defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA)) && defined(BSP_USING_SPI1)
    mask |= IRQ_MASK(1);
#endif
#ifdef BSP_USING_AUDIO
    mask |= IRQ_MASK(2);
#endif
    /* The BSP owns the shared IRQ. Mask stale loader notifications before
     * enabling the PLIC, and stop only channels reserved by this build.
     * Each start checks for idle before publishing its descriptor. */
    aic_write32(IRQ_ENABLE, 0);
    for (rt_uint32_t i = 0; i < DMA_CHANNEL_COUNT; i++)
    {
        if (mask & IRQ_MASK(i))
        {
            aic_write32(CHANNEL(i) + CH_ENABLE, 0);
        }
    }
    aic_write32(IRQ_STATUS, mask);
    rt_hw_interrupt_install(IRQ_PLIC(32), dma_isr, RT_NULL, "gpdma");
    rt_hw_interrupt_umask(IRQ_PLIC(32));
    return RT_EOK;
}
INIT_BOARD_EXPORT(gpdma_init);
