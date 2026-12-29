/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <ipc/completion.h>
#include "gpdma.h"
#include "spi_dma.h"

/* D21x User Manual 4.3, table 4-2. The SPI bus lock serializes users of
 * each dedicated channel. The two buses may transfer concurrently. */
#define SRC_DRAM      1U
#define SRC_BURST_16  (3U << 6)
#define SRC_WIDTH_32  (2U << 9)
#define DEST_FIXED    (1U << 24)
#define SRC_FIXED     (1U << 8)
#define DEST_DRAM     (1U << 16)
#define DEST_BURST_16 (3U << 22)
#define DEST_WIDTH_32 (2U << 25)
#define SPI_PORT(n)   (10U + (n))

struct spi_dma
{
    struct dma_task task;
    rt_uint8_t buffer[SPI_DMA_SIZE];
    rt_align(AIC_CACHE_LINE) struct rt_completion done;
    volatile rt_err_t result;
};

static struct spi_dma channels[2];

static void spi_complete(rt_uint32_t index, rt_err_t result)
{
    channels[index].result = result;
    rt_completion_done(&channels[index].done);
}

rt_err_t aic_spi_dma_start(rt_uint32_t index, rt_ubase_t fifo, const void *tx, rt_size_t len)
{
    struct spi_dma *ch = &channels[index];

    /* A previous stop may have timed out. Do not recycle a descriptor
     * or write to a buffer still owned by the engine. */
    if (aic_dma_active(index))
    {
        return -RT_EBUSY;
    }
    rt_completion_init(&ch->done);
    /* D21x v1.0: one byte per peripheral request, 16 words per DRAM burst. */
    if (tx)
    {
        rt_memcpy(ch->buffer, tx, len);
        ch->task.cfg = SRC_DRAM | SRC_BURST_16 | SRC_WIDTH_32 | DEST_FIXED | (SPI_PORT(index) << 16);
        ch->task.src = (rt_ubase_t)ch->buffer;
        ch->task.dst = fifo;
    }
    else
    {
        ch->task.cfg = DEST_DRAM | DEST_BURST_16 | DEST_WIDTH_32 | SRC_FIXED | SPI_PORT(index);
        ch->task.src = fifo;
        ch->task.dst = (rt_ubase_t)ch->buffer;
    }
    ch->task.len = len;
    ch->task.next = DMA_END_OF_CHAIN;
    aic_dma_prepare(&ch->task, sizeof(ch->task));
    aic_dma_prepare(ch->buffer, len);
    return aic_dma_start(index, &ch->task, tx ? DMA_DST_REQUEST : DMA_SRC_REQUEST, spi_complete);
}

rt_err_t aic_spi_dma_finish(rt_uint32_t index, const rt_uint8_t **buffer, rt_size_t len)
{
    struct spi_dma *ch = &channels[index];
    rt_err_t ret = rt_completion_wait(&ch->done, rt_tick_from_millisecond(500));
    rt_err_t stopped = aic_dma_stop(index);

    if (stopped != RT_EOK)
    {
        return stopped;
    }
    if (ret != RT_EOK || ch->result != RT_EOK)
    {
        return ret != RT_EOK ? ret : ch->result;
    }
    if (buffer)
    {
        aic_dma_complete(ch->buffer, len);
        *buffer = ch->buffer;
    }
    return RT_EOK;
}
