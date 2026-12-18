/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version
 */

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>

#include "board.h"
#include "drv_uart.h"

#ifdef BSP_USING_UART

#ifndef RT_USING_SERIAL_V1
#error "this driver supports RT_USING_SERIAL_V1 only"
#endif

#define UART_REG(base, off) (*(volatile rt_uint32_t *)((base) + (off)))

#define UART_RBR 0x00 /* receive buffer (read) */
#define UART_THR 0x00 /* transmit holding (write) */
#define UART_IER 0x04
#define UART_IIR 0x08
#define UART_LSR 0x14
#define UART_USR 0x7c /* reading it clears the "busy detect" irq */

#define UART_IER_ERBFI (1 << 0)
#define UART_LSR_DR    (1 << 0)
#define UART_LSR_THRE  (1 << 5)

struct hw_uart_device
{
    rt_uint32_t hw_base;
    rt_uint32_t irqno;
    struct rt_serial_device *serial;
    const char *device_name;
};

#ifdef BSP_USING_UART0
static struct rt_serial_device serial0;
#endif
#ifdef BSP_USING_UART3
static struct rt_serial_device serial3;
#endif

static struct hw_uart_device _uart_device[] = {
#ifdef BSP_USING_UART0
    { T113_UART0_BASE, T113_IRQ_UART0, &serial0, "uart0" },
#endif
#ifdef BSP_USING_UART3
    { T113_UART3_BASE, T113_IRQ_UART3, &serial3, "uart3" },
#endif
};

static void rt_hw_uart_isr(int irqno, void *param)
{
    struct rt_serial_device *serial = (struct rt_serial_device *)param;
    struct hw_uart_device *uart = (struct hw_uart_device *)serial->parent.user_data;

    /* clear a possible "busy detect" interrupt */
    (void)UART_REG(uart->hw_base, UART_USR);

    while (UART_REG(uart->hw_base, UART_LSR) & UART_LSR_DR)
    {
        rt_hw_serial_isr(serial, RT_SERIAL_EVENT_RX_IND);
    }
}

static rt_err_t uart_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    /* baud rate and frame format are left as set by the boot loader */
    if (cfg->baud_rate != BAUD_RATE_115200 || cfg->data_bits != DATA_BITS_8 ||
        cfg->stop_bits != STOP_BITS_1 || cfg->parity != PARITY_NONE ||
        cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE)
    {
        return -RT_ENOSYS;
    }

    return RT_EOK;
}

static rt_err_t uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct hw_uart_device *uart;

    RT_ASSERT(serial != RT_NULL);
    uart = (struct hw_uart_device *)serial->parent.user_data;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        UART_REG(uart->hw_base, UART_IER) &= ~UART_IER_ERBFI;
        break;

    case RT_DEVICE_CTRL_SET_INT:
        UART_REG(uart->hw_base, UART_IER) |= UART_IER_ERBFI;
        rt_hw_interrupt_umask(uart->irqno);
        break;

    default:
        return -RT_ENOSYS;
    }

    return RT_EOK;
}

static int uart_putc(struct rt_serial_device *serial, char ch)
{
    struct hw_uart_device *uart;

    RT_ASSERT(serial != RT_NULL);
    uart = (struct hw_uart_device *)serial->parent.user_data;

    while (!(UART_REG(uart->hw_base, UART_LSR) & UART_LSR_THRE));
    UART_REG(uart->hw_base, UART_THR) = (rt_uint32_t)ch;

    return 1;
}

static int uart_getc(struct rt_serial_device *serial)
{
    struct hw_uart_device *uart;

    RT_ASSERT(serial != RT_NULL);
    uart = (struct hw_uart_device *)serial->parent.user_data;

    if (UART_REG(uart->hw_base, UART_LSR) & UART_LSR_DR)
    {
        return (int)(UART_REG(uart->hw_base, UART_RBR) & 0xff);
    }

    return -1;
}

static const struct rt_uart_ops _uart_ops = {
    uart_configure,
    uart_control,
    uart_putc,
    uart_getc,
    RT_NULL
};

int rt_hw_uart_init(void)
{
    rt_size_t i;
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    for (i = 0; i < sizeof(_uart_device) / sizeof(_uart_device[0]); i++)
    {
        struct hw_uart_device *uart = &_uart_device[i];

        uart->serial->ops = &_uart_ops;
        uart->serial->config = config;

        rt_hw_serial_register(uart->serial, uart->device_name,
                              RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                              uart);

        rt_hw_interrupt_install(uart->irqno, rt_hw_uart_isr, uart->serial, uart->device_name);
    }

    return 0;
}
INIT_BOARD_EXPORT(rt_hw_uart_init);

#endif /* BSP_USING_UART */
