/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AIC_SPI_DMA_H
#define AIC_SPI_DMA_H

#include <rtthread.h>

#define SPI_DMA_SIZE 2048U

rt_err_t aic_spi_dma_start(rt_uint32_t index, rt_ubase_t fifo, const void *tx, rt_size_t len);
rt_err_t aic_spi_dma_finish(rt_uint32_t index, const rt_uint8_t **buffer, rt_size_t len);

#endif
