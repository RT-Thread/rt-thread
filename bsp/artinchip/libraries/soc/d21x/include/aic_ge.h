/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AIC_GE_H
#define AIC_GE_H

#include <rtthread.h>

/* Synchronous RGB565 operation. Width, height and common stride are in
 * pixels. Each row must occupy whole 64-byte cache lines in DDR. Pass a
 * null source for a solid 0xAARRGGBB fill, otherwise copy disjoint buffers.
 * The caller owns both regions exclusively until the operation returns. */
rt_err_t aic_ge_rgb565(void *dst, const void *src, rt_uint32_t stride,
                       rt_uint32_t width, rt_uint32_t height, rt_uint32_t color);

#endif
