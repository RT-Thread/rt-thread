/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AIC_GPDMA_H
#define AIC_GPDMA_H

#include "aic_dma_cache.h"

#define DMA_SRC_REQUEST  (1U << 2)
#define DMA_DST_REQUEST  (1U << 3)
#define DMA_END_OF_CHAIN 0xfffff800U

struct dma_task
{
    rt_uint32_t cfg;
    rt_uint32_t src;
    rt_uint32_t dst;
    rt_uint32_t len;
    rt_uint32_t delay;
    rt_uint32_t next;
    rt_uint8_t padding[AIC_CACHE_LINE - 24];
};

typedef void (*aic_dma_callback_t)(rt_uint32_t index, rt_err_t result);

rt_bool_t aic_dma_active(rt_uint32_t index);
rt_uint32_t aic_dma_completed(rt_uint32_t index);
void aic_dma_cancel(rt_uint32_t index);
rt_err_t aic_dma_start(rt_uint32_t index, const struct dma_task *task, rt_uint32_t mode, aic_dma_callback_t callback);
rt_err_t aic_dma_stop(rt_uint32_t index);

#endif
