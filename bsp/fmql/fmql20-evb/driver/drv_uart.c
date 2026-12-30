/*
 * FMQL20 8250-compatible UART driver (serial v1)
 * UART0 @ 0xE0004000, IRQ 55（DS101 表 4-1 / 表 6-3）
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>

#include "board.h"
#include "drv_uart.h"

#define UART_RBR        0x00
#define UART_THR        0x00
#define UART_DLL        0x00
#define UART_IER        0x04
#define UART_DLM        0x04
#define UART_IIR        0x08
#define UART_FCR        0x08
#define UART_LCR        0x0C
#define UART_MCR        0x10
#define UART_LSR        0x14

#define LSR_DR          (1 << 0)
#define LSR_THRE        (1 << 5)

#define LCR_DLAB        (1 << 7)
#define LCR_8N1         0x03

#define FCR_FIFO_EN     (1 << 0)
#define FCR_RX_RESET    (1 << 1)
#define FCR_TX_RESET    (1 << 2)
#define FCR_TRIG_14     (3 << 6)

#define IER_RX_AVAIL    (1 << 0)

struct fmql_uart
{
    struct rt_serial_device serial;
    rt_ubase_t base;
    int irq;
    rt_uint32_t freq;
    rt_uint32_t ier;
};

static struct fmql_uart uart0 =
{
    .base = FMQL20_UART0_BASE,
    .irq  = FMQL20_UART0_IRQ,
    .freq = BSP_UART0_CLK,
};

rt_inline void uart_wr(rt_ubase_t base, rt_uint32_t reg, rt_uint32_t val)
{
    HWREG32(base + reg) = val;
}

rt_inline rt_uint32_t uart_rd(rt_ubase_t base, rt_uint32_t reg)
{
    return HWREG32(base + reg);
}

static void fmql_uart_set_baud(struct fmql_uart *uart, rt_uint32_t baud)
{
    rt_uint32_t div;

    if (baud == 0)
    {
        return;
    }

    div = (uart->freq + baud * 8) / (baud * 16);

    uart_wr(uart->base, UART_LCR, LCR_DLAB);
    uart_wr(uart->base, UART_DLL, div & 0xFF);
    uart_wr(uart->base, UART_DLM, (div >> 8) & 0xFF);
    uart_wr(uart->base, UART_LCR, LCR_8N1);
}

static rt_err_t fmql_uart_configure(struct rt_serial_device *serial,
                                    struct serial_configure *cfg)
{
    struct fmql_uart *uart = (struct fmql_uart *)serial;

    RT_ASSERT(cfg != RT_NULL);

    fmql_uart_set_baud(uart, cfg->baud_rate);
    uart_wr(uart->base, UART_FCR,
            FCR_FIFO_EN | FCR_RX_RESET | FCR_TX_RESET | FCR_TRIG_14);
    uart_wr(uart->base, UART_MCR, 0x03);

    return RT_EOK;
}

static rt_err_t fmql_uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct fmql_uart *uart = (struct fmql_uart *)serial;
    rt_ubase_t flags = (rt_ubase_t)arg;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        if (flags & RT_DEVICE_FLAG_INT_RX)
        {
            uart->ier &= ~IER_RX_AVAIL;
            uart_wr(uart->base, UART_IER, uart->ier);
        }
        break;

    case RT_DEVICE_CTRL_SET_INT:
        if (flags & RT_DEVICE_FLAG_INT_RX)
        {
            uart->ier |= IER_RX_AVAIL;
            uart_wr(uart->base, UART_IER, uart->ier);
        }
        break;

    case RT_DEVICE_CTRL_CONFIG:
        if (arg != RT_NULL)
        {
            fmql_uart_configure(serial, (struct serial_configure *)arg);
        }
        break;

    default:
        break;
    }

    return RT_EOK;
}

static int fmql_uart_putc(struct rt_serial_device *serial, char c)
{
    struct fmql_uart *uart = (struct fmql_uart *)serial;
    rt_uint32_t timeout = 1000000;

    while (!(uart_rd(uart->base, UART_LSR) & LSR_THRE))
    {
        if (--timeout == 0)
        {
            return -1;
        }
    }

    uart_wr(uart->base, UART_THR, (rt_uint8_t)c);

    return 1;
}

static int fmql_uart_getc(struct rt_serial_device *serial)
{
    struct fmql_uart *uart = (struct fmql_uart *)serial;

    if (uart_rd(uart->base, UART_LSR) & LSR_DR)
    {
        return uart_rd(uart->base, UART_RBR) & 0xFF;
    }

    return -1;
}

static const struct rt_uart_ops fmql_uart_ops =
{
    .configure    = fmql_uart_configure,
    .control      = fmql_uart_control,
    .putc         = fmql_uart_putc,
    .getc         = fmql_uart_getc,
    .dma_transmit = RT_NULL,
};

static void fmql_uart_isr(int irqno, void *param)
{
    struct fmql_uart *uart = (struct fmql_uart *)param;
    rt_uint32_t iir = uart_rd(uart->base, UART_IIR);

    (void)irqno;

    /* SET_INT is called by the serial framework only after serial_rx exists. */
    if (uart->serial.serial_rx == RT_NULL)
    {
        return;
    }

    if (((iir & 0x0F) == 0x04) || ((iir & 0x0F) == 0x0C))
    {
        rt_hw_serial_isr(&uart->serial, RT_SERIAL_EVENT_RX_IND);
    }
    else
    {
        (void)uart_rd(uart->base, UART_LSR);
    }
}

void rt_hw_uart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    struct fmql_uart *uart = &uart0;

    config.baud_rate = BAUD_RATE_115200;

    /*
     * Quiesce the UART before registering it.  When it is not the console,
     * nobody has allocated serial_rx yet.  The serial framework calls SET_INT
     * only after allocating the RX FIFO, and that is when RX interrupts may
     * be enabled.
     */
    uart->ier = 0;
    uart_wr(uart->base, UART_IER, 0);

    uart->serial.ops    = &fmql_uart_ops;
    uart->serial.config = config;

    rt_hw_serial_register(&uart->serial, "uart0",
                          RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX, uart);

    fmql_uart_configure(&uart->serial, &uart->serial.config);

    rt_hw_interrupt_install(uart->irq, fmql_uart_isr, uart, "uart0");
    rt_hw_interrupt_umask(uart->irq);
}
