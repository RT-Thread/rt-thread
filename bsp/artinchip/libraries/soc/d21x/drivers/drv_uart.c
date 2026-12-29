/*
 * Copyright (c) 2021-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D213 serial-v1 adapter. Register sequence adapted from Luban-Lite
 * bsp/artinchip/hal/uart/aic_hal_uart.c. No vendor OSAL or DMA dependency.
 */

#include <rthw.h>
#include <rtdevice.h>
#include <interrupt.h>
#include <drivers/misc.h>
#include <riscv_timer.h>
#include "aic_soc.h"
#include "aic_uart_reg.h"

struct aic_uart
{
    struct rt_serial_device serial;
    struct aic_device_resource resource;
    const char *name;
    rt_bool_t rx_enabled;
    rt_uint64_t tx_timeout_ticks;
};

#define AIC_UART_INSTANCE(index) \
    { .resource = AIC_UART_RESOURCE(index), .name = "uart" #index, .tx_timeout_ticks = BSP_CLINT_FREQ / 10 }

static struct aic_uart uart_instances[] = {
#ifdef BSP_USING_UART0
    AIC_UART_INSTANCE(0),
#endif
#ifdef BSP_USING_UART1
    AIC_UART_INSTANCE(1),
#endif
#ifdef BSP_USING_UART2
    AIC_UART_INSTANCE(2),
#endif
#ifdef BSP_USING_UART3
    AIC_UART_INSTANCE(3),
#endif
#ifdef BSP_USING_UART4
    AIC_UART_INSTANCE(4),
#endif
#ifdef BSP_USING_UART5
    AIC_UART_INSTANCE(5),
#endif
#ifdef BSP_USING_UART6
    AIC_UART_INSTANCE(6),
#endif
#ifdef BSP_USING_UART7
    AIC_UART_INSTANCE(7),
#endif
};

/* DLL/DLH alias the data and interrupt registers. Only access them after
 * confirming DLAB, and check for writes rejected while the UART is busy. */
static rt_uint32_t uart_divisor(rt_ubase_t base)
{
    return (aic_read32(base + UART_DLL) & 0xff) | ((aic_read32(base + UART_DLH) & 0xff) << 8);
}

static void uart_set_divisor(rt_ubase_t base, rt_uint32_t divisor)
{
    aic_write32(base + UART_DLL, divisor & 0xff);
    aic_write32(base + UART_DLH, divisor >> 8);
}

/* Called with interrupts disabled. Keep the requested RX state across a
 * failed line change, but never write IER while it aliases DLH. */
static rt_err_t uart_sync_rx(struct aic_uart *uart)
{
    if (aic_read32(uart->resource.base + UART_LCR) & UART_LCR_DLAB)
    {
        rt_hw_interrupt_mask(IRQ_PLIC(uart->resource.irq));
        return -RT_EIO;
    }
    if (uart->rx_enabled)
    {
        aic_write32(uart->resource.base + UART_IER, UART_IER_RDA);
        rt_hw_interrupt_umask(IRQ_PLIC(uart->resource.irq));
    }
    else
    {
        /* Serial-v1 frees the receive FIFO after CLR_INT returns. */
        rt_hw_interrupt_mask(IRQ_PLIC(uart->resource.irq));
        aic_write32(uart->resource.base + UART_IER, 0);
    }
    return RT_EOK;
}

static rt_err_t aic_uart_configure(struct rt_serial_device *serial,
                                   struct serial_configure *cfg)
{
    struct aic_uart *uart = serial->parent.user_data;
    rt_uint32_t divisor, old_divisor, lcr, old_lcr, frame_bits;
    rt_uint64_t deadline, tx_timeout;
    rt_err_t ret = -RT_EIO;
    rt_base_t level;

    if (!cfg->baud_rate || cfg->data_bits < DATA_BITS_5 ||
        cfg->data_bits > DATA_BITS_8 ||
        (cfg->stop_bits != STOP_BITS_1 && cfg->stop_bits != STOP_BITS_2) ||
        (cfg->data_bits == DATA_BITS_5 && cfg->stop_bits == STOP_BITS_2) ||
        (cfg->parity != PARITY_NONE && cfg->parity != PARITY_ODD &&
         cfg->parity != PARITY_EVEN) ||
        cfg->bit_order != BIT_ORDER_LSB || cfg->invert != NRZ_NORMAL ||
        cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE)
    {
        /* With five data bits the hardware STOP bit means 1.5 stop bits,
         * which serial-v1 cannot represent. Reject a request for two. */
        return -RT_EINVAL;
    }
    lcr = cfg->data_bits - DATA_BITS_5;
    if (cfg->stop_bits == STOP_BITS_2)
    {
        lcr |= UART_LCR_STOP;
    }
    if (cfg->parity != PARITY_NONE)
    {
        lcr |= UART_LCR_PARITY;
        if (cfg->parity == PARITY_EVEN)
        {
            lcr |= UART_LCR_EVEN;
        }
    }
    divisor = ((rt_uint64_t)BSP_UART_CLK_FREQ + cfg->baud_rate * 8ULL) /
              (cfg->baud_rate * 16ULL);
    if (!divisor || divisor > 0xffff)
    {
        return -RT_EINVAL;
    }

    /* TFNF needs one FIFO slot, not an empty FIFO. Allow two actual frame
     * times, rounded up, with the existing 100 ms minimum for fast rates. */
    frame_bits = 1 + cfg->data_bits + (cfg->parity != PARITY_NONE) +
                 (cfg->stop_bits == STOP_BITS_2 ? 2 : 1);
    tx_timeout = (16ULL * divisor * frame_bits * BSP_CLINT_FREQ + BSP_UART_CLK_FREQ - 1) /
                 BSP_UART_CLK_FREQ;
    tx_timeout *= 2;
    if (tx_timeout < BSP_CLINT_FREQ / 10)
    {
        tx_timeout = BSP_CLINT_FREQ / 10;
    }

    deadline = riscv_timer_rdtime() + BSP_CLINT_FREQ / 10;
    for (;;)
    {
        level = rt_hw_interrupt_disable();
        /* Like the vendor HAL, reset FIFOs before waiting for idle.
         * A busy controller can ignore LCR writes; DLL then aliases THR. */
        aic_write32(uart->resource.base + UART_FCR,
                    UART_FCR_ENABLE | UART_FCR_RX_RESET | UART_FCR_TX_RESET |
                        UART_FCR_TX_TRIGGER | UART_FCR_RX_TRIGGER);
        if (!(aic_read32(uart->resource.base + UART_USR) & UART_USR_BUSY))
        {
            break;
        }
        rt_hw_interrupt_enable(level);
        if (riscv_timer_rdtime() >= deadline)
        {
            return -RT_ETIMEOUT;
        }
    }
    /* IER aliases DLH while DLAB is set, including on loader handoff. */
    old_lcr = aic_read32(uart->resource.base + UART_LCR) & ~UART_LCR_DLAB;
    aic_write32(uart->resource.base + UART_LCR, old_lcr);
    if (aic_read32(uart->resource.base + UART_LCR) & UART_LCR_DLAB)
    {
        goto restore_lcr;
    }
    aic_write32(uart->resource.base + UART_IER, 0);
    aic_write32(uart->resource.base + UART_LCR, lcr | UART_LCR_DLAB);
    if ((aic_read32(uart->resource.base + UART_LCR) & 0xff) != (lcr | UART_LCR_DLAB))
    {
        goto restore_lcr;
    }
    old_divisor = uart_divisor(uart->resource.base);
    uart_set_divisor(uart->resource.base, divisor);
    if (uart_divisor(uart->resource.base) == divisor)
    {
        aic_write32(uart->resource.base + UART_LCR, lcr);
    }
    if ((aic_read32(uart->resource.base + UART_LCR) & 0xff) != lcr)
    {
        /* Serial-v1 keeps the previous configuration on error. */
        if (aic_read32(uart->resource.base + UART_LCR) & UART_LCR_DLAB)
        {
            uart_set_divisor(uart->resource.base, old_divisor);
        }
        goto restore_lcr;
    }
    aic_write32(uart->resource.base + UART_MCR, 0);
    uart->tx_timeout_ticks = tx_timeout;
    ret = RT_EOK;
    goto out;

restore_lcr:
    aic_write32(uart->resource.base + UART_LCR, old_lcr);
out:
    uart_sync_rx(uart);
    rt_hw_interrupt_enable(level);
    return ret;
}

static rt_err_t aic_uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct aic_uart *uart = serial->parent.user_data;
    rt_base_t level;
    rt_err_t ret;

    if (cmd != RT_DEVICE_CTRL_SET_INT && cmd != RT_DEVICE_CTRL_CLR_INT)
    {
        return -RT_ENOSYS;
    }

    level = rt_hw_interrupt_disable();
    uart->rx_enabled = (cmd == RT_DEVICE_CTRL_SET_INT);
    ret = uart_sync_rx(uart);
    rt_hw_interrupt_enable(level);
    return ret;
}

static int aic_uart_putc(struct rt_serial_device *serial, char c)
{
    struct aic_uart *uart = serial->parent.user_data;

    /* Bound a stalled transmitter without depending on scheduler state. */
    rt_uint64_t start = riscv_timer_rdtime();

    /* Like the vendor hal_usart_putchar, wait for room in the TX FIFO.
     * LSR.THRE reports the TX threshold, not whether a byte can be queued. */
    while (!(aic_read32(uart->resource.base + UART_USR) & UART_USR_TFNF))
    {
        if (riscv_timer_rdtime() - start >= uart->tx_timeout_ticks)
        {
            return -1;
        }
    }
    if (aic_read32(uart->resource.base + UART_LCR) & UART_LCR_DLAB)
    {
        return -1;
    }
    aic_write32(uart->resource.base + UART_THR, (rt_uint8_t)c);
    return 1;
}

static int aic_uart_getc(struct rt_serial_device *serial)
{
    struct aic_uart *uart = serial->parent.user_data;

    if ((aic_read32(uart->resource.base + UART_LSR) & UART_LSR_DR) &&
        !(aic_read32(uart->resource.base + UART_LCR) & UART_LCR_DLAB))
    {
        return aic_read32(uart->resource.base + UART_RBR) & 0xff;
    }
    return -1;
}

static const struct rt_uart_ops aic_uart_ops = {
    .configure = aic_uart_configure,
    .control = aic_uart_control,
    .putc = aic_uart_putc,
    .getc = aic_uart_getc,
};

static void aic_uart_isr(int vector, void *param)
{
    struct aic_uart *uart = param;

    /* A rejected LCR write can raise busy detect independently of IER.
     * Reading USR acknowledges it (D21x User Manual 11.4.6.6). */
    if ((aic_read32(uart->resource.base + UART_IIR) & UART_IIR_ID_MASK) == UART_IIR_BUSY)
    {
        (void)aic_read32(uart->resource.base + UART_USR);
    }
    /* A pending PLIC request can outlive a FIFO reset. */
    if (uart->rx_enabled && (aic_read32(uart->resource.base + UART_LSR) & UART_LSR_DR))
    {
        rt_hw_serial_isr(&uart->serial, RT_SERIAL_EVENT_RX_IND);
    }
}

void rt_hw_serial_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    for (rt_size_t index = 0; index < RT_ARRAY_SIZE(uart_instances); index++)
    {
        struct aic_uart *uart = &uart_instances[index];
        rt_err_t ret;

        uart->serial.ops = &aic_uart_ops;
        uart->serial.config = config;
        rt_hw_interrupt_mask(IRQ_PLIC(uart->resource.irq));
        ret = rt_hw_serial_register(&uart->serial, uart->name,
                                    RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                                    uart);
        RT_ASSERT(ret == RT_EOK);
        if (ret == RT_EOK)
        {
            rt_hw_interrupt_install(IRQ_PLIC(uart->resource.irq), aic_uart_isr, uart, uart->name);
        }
    }
}
