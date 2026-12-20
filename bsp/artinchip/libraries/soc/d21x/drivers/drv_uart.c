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
#include <riscv_timer.h>
#include "aic_soc.h"
#include "aic_uart_reg.h"

struct aic_uart
{
    struct rt_serial_device serial;
    const struct aic_device_resource *resource;
    const char *name;
    rt_bool_t rx_enabled;
    rt_uint64_t tx_timeout_ticks;
    struct rt_thread rx_thread;
    rt_align(RT_ALIGN_SIZE) rt_uint8_t rx_stack[512];
};

#define AIC_UART_RESOURCE_ENTRY(index) \
    AIC_UART_RESOURCE(index)

static const struct aic_device_resource uart_resources[8] = {
    AIC_UART_RESOURCE_ENTRY(0),
    AIC_UART_RESOURCE_ENTRY(1),
    AIC_UART_RESOURCE_ENTRY(2),
    AIC_UART_RESOURCE_ENTRY(3),
    AIC_UART_RESOURCE_ENTRY(4),
    AIC_UART_RESOURCE_ENTRY(5),
    AIC_UART_RESOURCE_ENTRY(6),
    AIC_UART_RESOURCE_ENTRY(7),
};

#define AIC_UART_INSTANCE(index) \
    { .resource = &uart_resources[index], .name = "uart" #index, .tx_timeout_ticks = BSP_CLINT_FREQ / 10 }

static struct aic_uart uart_instances[8] = {
    AIC_UART_INSTANCE(0),
    AIC_UART_INSTANCE(1),
    AIC_UART_INSTANCE(2),
    AIC_UART_INSTANCE(3),
    AIC_UART_INSTANCE(4),
    AIC_UART_INSTANCE(5),
    AIC_UART_INSTANCE(6),
    AIC_UART_INSTANCE(7),
};

static rt_bool_t aic_uart_enabled(unsigned int index)
{
    switch (index)
    {
#ifdef BSP_USING_UART0
    case 0:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART1
    case 1:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART2
    case 2:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART3
    case 3:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART4
    case 4:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART5
    case 5:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART6
    case 6:
        return RT_TRUE;
#endif
#ifdef BSP_USING_UART7
    case 7:
        return RT_TRUE;
#endif
    default:
        return RT_FALSE;
    }
}

static rt_err_t aic_uart_configure(struct rt_serial_device *serial,
                                   struct serial_configure *cfg)
{
    struct aic_uart *uart = serial->parent.user_data;
    rt_uint32_t divisor, lcr, old_lcr, frame_bits;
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
        aic_write32(uart->resource->base + UART_FCR,
                    UART_FCR_ENABLE | UART_FCR_RX_RESET | UART_FCR_TX_RESET |
                        UART_FCR_TX_TRIGGER | UART_FCR_RX_TRIGGER);
        if (!(aic_read32(uart->resource->base + UART_USR) & UART_USR_BUSY))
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
    old_lcr = aic_read32(uart->resource->base + UART_LCR) & ~UART_LCR_DLAB;
    aic_write32(uart->resource->base + UART_LCR, old_lcr);
    if (aic_read32(uart->resource->base + UART_LCR) & UART_LCR_DLAB)
    {
        goto restore_lcr;
    }
    aic_write32(uart->resource->base + UART_IER, 0);
    aic_write32(uart->resource->base + UART_LCR, lcr | UART_LCR_DLAB);
    if ((aic_read32(uart->resource->base + UART_LCR) & 0xff) != (lcr | UART_LCR_DLAB))
    {
        goto restore_lcr;
    }
    aic_write32(uart->resource->base + UART_DLL, divisor & 0xff);
    aic_write32(uart->resource->base + UART_DLH, divisor >> 8);
    aic_write32(uart->resource->base + UART_LCR, lcr);
    if ((aic_read32(uart->resource->base + UART_LCR) & 0xff) != lcr)
    {
        goto restore_lcr;
    }
    aic_write32(uart->resource->base + UART_MCR, 0);
    uart->tx_timeout_ticks = tx_timeout;
    ret = RT_EOK;
    goto out;

restore_lcr:
    aic_write32(uart->resource->base + UART_LCR, old_lcr);
out:
    rt_hw_interrupt_enable(level);
    return ret;
}

static rt_err_t aic_uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct aic_uart *uart = serial->parent.user_data;
    rt_base_t level;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_SET_INT:
    case RT_DEVICE_CTRL_CLR_INT:
        level = rt_hw_interrupt_disable();
        uart->rx_enabled = (cmd == RT_DEVICE_CTRL_SET_INT);
        rt_hw_interrupt_enable(level);
        return RT_EOK;
    default:
        return -RT_ENOSYS;
    }
}

static int aic_uart_putc(struct rt_serial_device *serial, char c)
{
    struct aic_uart *uart = serial->parent.user_data;

    /* Bound a stalled transmitter without depending on scheduler state. */
    rt_uint64_t start = riscv_timer_rdtime();

    /* Like the vendor hal_usart_putchar, wait for room in the TX FIFO.
     * LSR.THRE reports the TX threshold, not whether a byte can be queued. */
    while (!(aic_read32(uart->resource->base + UART_USR) & UART_USR_TFNF))
    {
        if (riscv_timer_rdtime() - start >= uart->tx_timeout_ticks)
        {
            return -1;
        }
    }
    aic_write32(uart->resource->base + UART_THR, (rt_uint8_t)c);
    return 1;
}

static int aic_uart_getc(struct rt_serial_device *serial)
{
    struct aic_uart *uart = serial->parent.user_data;

    if (aic_read32(uart->resource->base + UART_LSR) & UART_LSR_DR)
    {
        return aic_read32(uart->resource->base + UART_RBR) & 0xff;
    }
    return -1;
}

static const struct rt_uart_ops aic_uart_ops = {
    .configure = aic_uart_configure,
    .control = aic_uart_control,
    .putc = aic_uart_putc,
    .getc = aic_uart_getc,
};

static void aic_uart_rx_poll(void *parameter)
{
    struct aic_uart *uart = parameter;

    for (;;)
    {
        rt_base_t level = rt_hw_interrupt_disable();

        /* Serial-v1 owns the FIFO. Serialize with close/reconfigure
         * so the single-core poller cannot access a freed FIFO. */
        if (uart->rx_enabled && uart->serial.serial_rx != RT_NULL &&
            (aic_read32(uart->resource->base + UART_LSR) & UART_LSR_DR))
        {
            rt_hw_serial_isr(&uart->serial, RT_SERIAL_EVENT_RX_IND);
        }
        rt_hw_interrupt_enable(level);
        rt_thread_mdelay(1);
    }
}

static int aic_uart_poll_init(void)
{
    rt_err_t ret;
    int priority = RT_THREAD_PRIORITY_MAX / 2;

#ifdef RT_USING_FINSH
    /* Poll RX even while the shell is busy transmitting console output. */
    priority = FINSH_THREAD_PRIORITY > 0 ? FINSH_THREAD_PRIORITY - 1 : 0;
#endif

    for (unsigned int index = 0; index < 8; index++)
    {
        struct aic_uart *uart;

        if (!aic_uart_enabled(index))
        {
            continue;
        }
        uart = &uart_instances[index];
        ret = rt_thread_init(&uart->rx_thread, uart->name, aic_uart_rx_poll,
                             uart, uart->rx_stack, sizeof(uart->rx_stack),
                             priority, 10);
        if (ret != RT_EOK)
        {
            return ret;
        }
        ret = rt_thread_startup(&uart->rx_thread);
        if (ret != RT_EOK)
        {
            return ret;
        }
    }
    return RT_EOK;
}
INIT_DEVICE_EXPORT(aic_uart_poll_init);

void rt_hw_serial_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    for (unsigned int index = 0; index < 8; index++)
    {
        struct aic_uart *uart;
        rt_err_t ret;

        if (!aic_uart_enabled(index))
        {
            continue;
        }
        uart = &uart_instances[index];
        uart->serial.ops = &aic_uart_ops;
        uart->serial.config = config;
        rt_hw_interrupt_mask(IRQ_PLIC(uart->resource->irq));
        ret = rt_hw_serial_register(&uart->serial, uart->name,
                                    RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                                    uart);
        RT_ASSERT(ret == RT_EOK);
    }
}
