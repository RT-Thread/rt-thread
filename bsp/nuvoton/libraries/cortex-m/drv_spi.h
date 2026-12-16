/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __DRV_SPI_H__
#define __DRV_SPI_H__

#include "drv_sys.h"

#if defined(BSP_USING_SPI_PDMA)

    #include "drv_pdma.h"
#endif
#ifndef NU_SPI_USE_PDMA_MIN_THRESHOLD

    #define NU_SPI_USE_PDMA_MIN_THRESHOLD (128)
#endif

struct nu_spi
{
    struct rt_spi_bus dev;
    const struct nu_module m_module;
    rt_uint32_t *dummy;
#if defined(BSP_USING_SPI_PDMA)
    rt_int32_t  pdma_perp_tx;
    rt_int32_t  pdma_chanid_tx;
    rt_int32_t  pdma_perp_rx;
    rt_int32_t  pdma_chanid_rx;
    rt_sem_t  m_psSemBus;
#endif
};

typedef struct nu_spi *nu_spi_t;

void nu_spi_drain_rxfifo(SPI_T *spi_base);
void nu_spi_transfer(struct nu_spi *spi_bus, rt_uint8_t *tx, rt_uint8_t *rx, int length, rt_uint8_t bytes_per_word);
#if defined(BSP_USING_SPI_PDMA)
    rt_err_t nu_hw_spi_pdma_allocate(struct nu_spi *spi_bus);
#endif

#endif /* __DRV_SPI_H__ */
