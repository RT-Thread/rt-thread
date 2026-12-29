/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <riscv_timer.h>
#include "aic_soc.h"
#include "aic_dma_cache.h"
#include "aic_ge.h"

/* D21x User Manual 9.2.5. Direct register mode, no destination blending. */
#define GE_BASE       0x18b00000UL
#define GE_STATUS     (GE_BASE + 0x004)
#define GE_START      (GE_BASE + 0x008)
#define SRC_CTRL      (GE_BASE + 0x010)
#define SRC_SIZE      (GE_BASE + 0x014)
#define SRC_STRIDE    (GE_BASE + 0x018)
#define SRC_FILL      (GE_BASE + 0x01c)
#define SRC_ADDR      (GE_BASE + 0x020)
#define OUT_CTRL      (GE_BASE + 0x100)
#define OUT_SIZE      (GE_BASE + 0x104)
#define OUT_STRIDE    (GE_BASE + 0x108)
#define OUT_ADDR      (GE_BASE + 0x110)
#define GE_DONE       (1U << 0)
#define GE_ERROR      (1U << 1)
#define SRC_ENABLE    (1U << 0)
#define SRC_SOLID     (1U << 2)
#define FORMAT_RGB565 (0x0eU << 8)

static struct rt_mutex ge_lock;

static rt_err_t ge_wait(void)
{
    rt_uint64_t start = riscv_timer_rdtime();
    do
    {
        rt_uint32_t status = aic_read32(GE_STATUS);
        if (status & (GE_ERROR | GE_DONE))
        {
            return status & GE_ERROR ? -RT_EIO : RT_EOK;
        }
    } while (riscv_timer_rdtime() - start < BSP_CLINT_FREQ / 10);
    return -RT_ETIMEOUT;
}

rt_err_t aic_ge_rgb565(void *dst, const void *src, rt_uint32_t stride,
                       rt_uint32_t width, rt_uint32_t height, rt_uint32_t color)
{
    rt_ubase_t from = (rt_ubase_t)src;
    rt_ubase_t to = (rt_ubase_t)dst;
    rt_uint32_t size = (height << 16) | width;
    rt_size_t pitch = stride * sizeof(rt_uint16_t);
    rt_size_t bytes = width * sizeof(rt_uint16_t);
    rt_size_t span;
    rt_err_t ret;

    if (!dst || !width || !height || width > 2048 || height > 2048 ||
        width > stride || pitch > 0xffff || ((from | to | pitch | bytes) & (AIC_CACHE_LINE - 1)))
    {
        return -RT_EINVAL;
    }
    span = (height - 1) * pitch + bytes;
    if (to > (1ULL << 32) - span || from > (1ULL << 32) - span ||
        (src && from < to + span && to < from + span))
    {
        return -RT_EINVAL;
    }
    ret = rt_mutex_take(&ge_lock, RT_WAITING_FOREVER);
    if (ret != RT_EOK)
    {
        return ret;
    }
    for (rt_size_t offset = 0; offset < span; offset += pitch)
    {
        if (src)
        {
            aic_dma_clean((void *)(from + offset), bytes);
        }
        aic_dma_prepare((void *)(to + offset), bytes);
    }
    aic_write32(GE_STATUS, GE_DONE | GE_ERROR);
    aic_write32(SRC_CTRL, SRC_ENABLE | (src ? FORMAT_RGB565 : SRC_SOLID));
    aic_write32(SRC_SIZE, size);
    aic_write32(SRC_STRIDE, pitch);
    aic_write32(SRC_ADDR, from);
    aic_write32(SRC_FILL, color);
    aic_write32(OUT_CTRL, FORMAT_RGB565);
    aic_write32(OUT_SIZE, size);
    aic_write32(OUT_STRIDE, pitch);
    aic_write32(OUT_ADDR, to);
    aic_write32(GE_START, 1);
    ret = ge_wait();
    if (ret != RT_EOK)
    {
        /* Stop outstanding writes before allowing a CPU fallback. */
        aic_ge_reset();
    }
    for (rt_size_t offset = 0; offset < span; offset += pitch)
    {
        aic_dma_complete((void *)(to + offset), bytes);
    }
    rt_mutex_release(&ge_lock);
    return ret;
}

static int ge_init(void)
{
    aic_ge_reset();
    return rt_mutex_init(&ge_lock, "ge", RT_IPC_FLAG_PRIO);
}
INIT_DEVICE_EXPORT(ge_init);
