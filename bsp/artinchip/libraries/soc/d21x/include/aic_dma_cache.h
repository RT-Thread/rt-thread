/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AIC_DMA_CACHE_H
#define AIC_DMA_CACHE_H

#include <rtthread.h>
#include <rthw.h>
#include <opcode.h>

/* D213 C906, physical addressing in M-mode. Only use buffers that own
 * complete cache lines, including padding after the last byte. */
#define AIC_CACHE_LINE 64U

/* The opcode macros stringify the %0 operand. */
/* clang-format off */
/* Write back CPU-produced data without invalidating it. */
rt_inline void aic_dma_clean(void *buffer, rt_size_t size)
{
    rt_ubase_t addr = (rt_ubase_t)buffer;
    rt_ubase_t end = addr + size;

    RT_ASSERT(!(addr & (AIC_CACHE_LINE - 1)));
    for (; addr < end; addr += AIC_CACHE_LINE)
    {
        __asm__ volatile(OPC_DCACHE_CVA(%0)::"r"(addr) : "memory");
    }
    __asm__ volatile(OPC_SYNC_S ::: "memory");
}

rt_inline void aic_dma_prepare(void *buffer, rt_size_t size)
{
    rt_ubase_t addr = (rt_ubase_t)buffer;
    rt_ubase_t end = addr + size;

    RT_ASSERT(!(addr & (AIC_CACHE_LINE - 1)));
    for (; addr < end; addr += AIC_CACHE_LINE)
    {
        __asm__ volatile(OPC_DCACHE_CIVA(%0)::"r"(addr) : "memory");
    }
    __asm__ volatile(OPC_SYNC_S ::: "memory");
}

rt_inline void aic_dma_complete(void *buffer, rt_size_t size)
{
    rt_ubase_t addr = (rt_ubase_t)buffer;
    rt_ubase_t end = addr + size;

    RT_ASSERT(!(addr & (AIC_CACHE_LINE - 1)));
    for (; addr < end; addr += AIC_CACHE_LINE)
    {
        __asm__ volatile(OPC_DCACHE_IVA(%0)::"r"(addr) : "memory");
    }
    __asm__ volatile(OPC_SYNC_S ::: "memory");
}

/* clang-format on */
#endif
