/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __AIC_MMIO_H__
#define __AIC_MMIO_H__

#include <rtthread.h>
#include <rthw.h>
#include <stdint.h>

/* D21x MMIO helpers shared by the native SoC drivers. */
typedef uint32_t u32;
typedef uint64_t u64;

#ifndef BIT
#define BIT(n) (1U << (n))
#endif

#ifndef DIV_ROUND_UP
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#endif

#ifndef EINVAL
#define EINVAL 22
#endif
#ifndef ERANGE
#define ERANGE 34
#endif
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
#ifndef ETIMEDOUT
#define ETIMEDOUT 110
#endif

#define readl(addr)         (*(volatile u32 *)(uintptr_t)(addr))
#define writel(value, addr) (*(volatile u32 *)(uintptr_t)(addr) = (u32)(value))

static inline void aic_udelay(u32 usec)
{
    rt_hw_us_delay(usec);
}

#define udelay(usec) aic_udelay(usec)

#endif /* __AIC_MMIO_H__ */
