/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AIC_IO_H
#define AIC_IO_H

#include <rthw.h>
#include <cpuport.h>

/* The loader maps device registers uncached. Order each access against both
 * memory and I/O, including FIFO byte accesses and DMA descriptor updates.
 * DMA buffer cache maintenance remains the driver's responsibility. */
rt_inline rt_uint32_t aic_read32(rt_ubase_t address)
{
    rt_uint32_t value;

    rt_hw_barrier();
    value = HWREG32(address);
    rt_hw_barrier();
    return value;
}

rt_inline void aic_write32(rt_ubase_t address, rt_uint32_t value)
{
    rt_hw_barrier();
    HWREG32(address) = value;
    rt_hw_barrier();
}

#endif /* AIC_IO_H */
