/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <drivers/misc.h>
#include <riscv_timer.h>
#include "aic_soc.h"
#include "aic_cmu_reg.h"
#if defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA)
#include "gpdma.h"
#include "spi_dma.h"
#endif

/* D21x User Manual 11.3. Use the single-bit data path and software
 * control of the native CS0 output across RT-Thread message boundaries. */
#define QSPI_BASE(n) (0x10400000UL + (n) * 0x10000UL)
#define SPI_CFG      0x004
#define SPI_TCFG     0x008
#define SPI_ICR      0x010
#define SPI_ISTS     0x014
#define SPI_FCTL     0x018
#define SPI_FSTS     0x01c
#define SPI_CCFG     0x024
#define SPI_TBC      0x030
#define SPI_TWC      0x034
#define SPI_TMC      0x038
#define SPI_TXD      0x200
#define SPI_RXD      0x300
#define CFG_PAUSE    (1U << 7)
#define DUMMY_FF     (1U << 9)
#define DISCARD_RX   (1U << 8)
#define TX_DMA       (1U << 24)
#define RX_DMA       (1U << 8)
#define CFG_MASTER   (1U << 1)
#define CFG_ENABLE   (1U << 0)
#define CFG_RESET    (1U << 31)
#define CS_LOW       (1U << 2)
#define CS_MANUAL    (1U << 6)
#define CS_HIGH      (1U << 7)
#define LSB_FIRST    (1U << 12)
#define START        (1U << 31)
#define FIFO_RESET   ((1U << 31) | (1U << 15))
#define FIFO_ERROR   (0xfU << 8)
#define DONE         (1U << 12)
#define DIV_LINEAR   (1U << 12)
#define FIFO_SIZE    64U

struct aic_spi
{
    struct rt_spi_bus bus;
    rt_ubase_t base;
    const char *name;
    rt_uint32_t index;
    rt_uint32_t rate;
    rt_uint32_t control;
};

static struct aic_spi ports[] = {
#ifdef BSP_USING_SPI0
    { .base = QSPI_BASE(0), .name = "spi0", .index = 0 },
#endif
#ifdef BSP_USING_SPI1
    { .base = QSPI_BASE(1), .name = "spi1", .index = 1 },
#endif
};

static rt_err_t spi_wait_clear(rt_ubase_t reg, rt_uint32_t mask)
{
    rt_uint64_t start = riscv_timer_rdtime();

    while (aic_read32(reg) & mask)
    {
        if (riscv_timer_rdtime() - start >= BSP_CLINT_FREQ / 1000)
        {
            return -RT_ETIMEOUT;
        }
    }
    return RT_EOK;
}

/* In interrupt context the SPI core takes a spinlock instead of the bus
 * mutex. Do not preempt a thread holding CS or waiting for DMA. */
static rt_bool_t spi_bus_busy(struct rt_spi_bus *bus)
{
    return !rt_scheduler_is_available() && rt_mutex_get_owner(&bus->lock) != RT_NULL;
}

static void spi_invalidate(struct aic_spi *port)
{
    if (port->control && !(port->control & CS_HIGH))
    {
        aic_write32(port->base + SPI_TCFG, port->control | CS_HIGH);
    }
    port->control = 0;
}

static rt_err_t spi_configure(struct rt_spi_device *device, struct rt_spi_configuration *cfg)
{
    struct aic_spi *port = rt_container_of(device->bus, struct aic_spi, bus);
    rt_ubase_t base = port->base;
    rt_uint32_t div;

    if (spi_bus_busy(device->bus))
    {
        return -RT_EBUSY;
    }
    /* A failed reconfiguration after rt_spi_take() must release CS even
     * if the new configuration also prevents rt_spi_release(). */
    spi_invalidate(port);
    if (!cfg->max_hz || cfg->data_width != 8 || device->cs_pin != PIN_NONE ||
        (cfg->mode & ~(RT_SPI_MSB | RT_SPI_CPHA | RT_SPI_CPOL)))
    {
        return -RT_EINVAL;
    }
    /* Linear divider: SCK = module clock / (2 * (CKDIV2 + 1)). */
    div = (port->rate - 1) / cfg->max_hz / 2 + 1;
    if (div > 256)
    {
        return -RT_EINVAL;
    }
    aic_write32(base + SPI_CFG, CFG_RESET);
    if (spi_wait_clear(base + SPI_CFG, CFG_RESET) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_write32(base + SPI_ICR, 0);
    aic_write32(base + SPI_CCFG, DIV_LINEAR | (div - 1));
    port->control = CS_LOW | CS_MANUAL | CS_HIGH | (cfg->mode & (RT_SPI_CPHA | RT_SPI_CPOL));
    if (!(cfg->mode & RT_SPI_MSB))
    {
        port->control |= LSB_FIRST;
    }
    aic_write32(base + SPI_TCFG, port->control);
    aic_write32(base + SPI_CFG, CFG_MASTER | CFG_ENABLE | CFG_PAUSE);
    return RT_EOK;
}

static rt_err_t spi_wait_done(rt_ubase_t base)
{
    rt_uint64_t start = riscv_timer_rdtime();

    while (1)
    {
        rt_uint32_t status = aic_read32(base + SPI_ISTS);
        if (status & FIFO_ERROR)
        {
            return -RT_EIO;
        }
        if (status & DONE)
        {
            return RT_EOK;
        }
        if (riscv_timer_rdtime() - start >= BSP_CLINT_FREQ / 20)
        {
            return -RT_ETIMEOUT;
        }
    }
}

static rt_err_t spi_chunk(struct aic_spi *port, const rt_uint8_t *tx, rt_uint8_t *rx, rt_size_t len)
{
    rt_ubase_t base = port->base;
    rt_err_t ret;
    rt_size_t i;

    /* Limit a burst to one FIFO so preemption cannot overrun RX. */
    aic_write32(base + SPI_ISTS, FIFO_ERROR | DONE);
    aic_write32(base + SPI_TBC, len);
    aic_write32(base + SPI_TWC, len);
    aic_write32(base + SPI_TMC, len);
    for (i = 0; i < len; i++)
    {
        HWREG8(base + SPI_TXD) = tx ? tx[i] : 0xff;
    }
    aic_write32(base + SPI_TCFG, port->control | START);
    ret = spi_wait_done(base);
    if (ret != RT_EOK)
    {
        return ret;
    }
    if ((aic_read32(base + SPI_FSTS) & 0xff) != len)
    {
        return -RT_EIO;
    }
    for (i = 0; i < len; i++)
    {
        rt_uint8_t byte = HWREG8(base + SPI_RXD);
        if (rx)
        {
            rx[i] = byte;
        }
    }
    return RT_EOK;
}

#if defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA)
static rt_bool_t spi_can_dma(const void *tx, void *rx)
{
#ifdef BSP_SPI_RX_DMA
    if (!tx && rx)
    {
        return RT_TRUE;
    }
#endif
#ifdef BSP_SPI_TX_DMA
    if (tx && !rx)
    {
        return RT_TRUE;
    }
#endif
    return RT_FALSE;
}

static rt_err_t spi_dma_chunk(struct aic_spi *port, const void *tx, void *rx, rt_size_t len)
{
    rt_ubase_t base = port->base;
    const rt_uint8_t *buffer = RT_NULL;
    rt_uint32_t threshold = FIFO_SIZE / 2;
    rt_err_t ret;

    aic_write32(base + SPI_ISTS, FIFO_ERROR | DONE);
    aic_write32(base + SPI_TBC, len);
    aic_write32(base + SPI_TWC, tx ? len : 0);
    aic_write32(base + SPI_TMC, tx ? len : 0);
    ret = aic_spi_dma_start(port->index, base + (tx ? SPI_TXD : SPI_RXD), tx, len);
    if (ret != RT_EOK)
    {
        return ret;
    }
    /* Discard incoming bytes on TX to avoid filling the unserviced RX
     * FIFO. RX end-of-transfer requests drain below the watermark. */
    aic_write32(base + SPI_FCTL, tx ? TX_DMA | (threshold << 16) : RX_DMA | threshold);
    aic_write32(base + SPI_TCFG, port->control | (tx ? DISCARD_RX : DUMMY_FF) | START);
    ret = aic_spi_dma_finish(port->index, rx ? &buffer : RT_NULL, len);
    aic_write32(base + SPI_FCTL, 0);
    if (ret != RT_EOK)
    {
        return ret;
    }
    /* The last TX request can complete before the last bit leaves MOSI. */
    ret = spi_wait_done(base);
    if (ret == RT_EOK && rx)
    {
        rt_memcpy(rx, buffer, len);
    }
    return ret;
}
#endif

static rt_ssize_t spi_xfer(struct rt_spi_device *device, struct rt_spi_message *msg)
{
    struct aic_spi *port = rt_container_of(device->bus, struct aic_spi, bus);
    const rt_uint8_t *tx = msg->send_buf;
    rt_uint8_t *rx = msg->recv_buf;
    rt_size_t left = msg->length;
    rt_err_t ret;

    if (spi_bus_busy(device->bus))
    {
        return -RT_EBUSY;
    }
    /* A successful transfer must fit the signed byte count returned by xfer. */
    if (left > RT_SIZE_MAX / 2)
    {
        ret = -RT_EINVAL;
        goto reset;
    }
#if defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA)
    /* A timed-out DMA stop can leave a peripheral access in flight.
     * Even a FIFO-only retry must wait for the channel to go idle. */
    if (aic_dma_active(port->index))
    {
        ret = -RT_EBUSY;
        goto reset;
    }
#endif
    /* A reset invalidates the registers even if the caller holds the bus. */
    if (!port->control)
    {
        ret = spi_configure(device, &device->config);
        if (ret != RT_EOK)
        {
            return ret;
        }
    }
    if (msg->cs_take)
    {
        aic_write32(port->base + SPI_FCTL, FIFO_RESET);
        ret = spi_wait_clear(port->base + SPI_FCTL, FIFO_RESET);
        if (ret != RT_EOK)
        {
            goto reset;
        }
        port->control &= ~CS_HIGH;
        aic_write32(port->base + SPI_TCFG, port->control);
    }
    while (left)
    {
        rt_size_t len = rt_min(left, (rt_size_t)FIFO_SIZE);

#if defined(BSP_SPI_RX_DMA) || defined(BSP_SPI_TX_DMA)
        if (left >= FIFO_SIZE && spi_can_dma(tx, rx) && rt_scheduler_is_available())
        {
            len = rt_min(left, (rt_size_t)SPI_DMA_SIZE);
            len = RT_ALIGN_DOWN(len, FIFO_SIZE);
            ret = spi_dma_chunk(port, tx, rx, len);
        }
        else
#endif
        {
            ret = spi_chunk(port, tx, rx, len);
        }
        if (ret != RT_EOK)
        {
            goto reset;
        }
        if (tx)
        {
            tx += len;
        }
        if (rx)
        {
            rx += len;
        }
        left -= len;
    }
    if (msg->cs_release)
    {
        port->control |= CS_HIGH;
        aic_write32(port->base + SPI_TCFG, port->control);
    }
    return msg->length;

reset:
    /* Terminate even a failed intermediate message with CS inactive. */
    spi_invalidate(port);
    aic_write32(port->base + SPI_CFG, CFG_RESET);
    return ret;
}

static const struct rt_spi_ops spi_ops = {
    .configure = spi_configure,
    .xfer = spi_xfer,
};

static int aic_spi_init(void)
{
    for (rt_size_t i = 0; i < RT_ARRAY_SIZE(ports); i++)
    {
        struct aic_spi *port = &ports[i];
        rt_err_t ret;

        port->rate = aic_storage_clock_enable(AIC_CMU_QSPI_REG(port->index), 50000000);
        if (!port->rate)
        {
            return -RT_EIO;
        }
        ret = rt_spi_bus_register(&port->bus, port->name, &spi_ops);
        if (ret != RT_EOK)
        {
            return ret;
        }
    }
    return RT_EOK;
}
INIT_BOARD_EXPORT(aic_spi_init);
