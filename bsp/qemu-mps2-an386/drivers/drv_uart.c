/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * CMSDK APB UART0 driver for ARM MPS2 AN386 on QEMU.
 */

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>
#include "board.h"
#include "drv_uart.h"

struct cmsdk_uart_regs
{
    volatile rt_uint32_t data;
    volatile rt_uint32_t state;
    volatile rt_uint32_t ctrl;
    volatile rt_uint32_t intstatus;
    volatile rt_uint32_t bauddiv;
};

#define CMSDK_UART_STATE_TXBF   (1UL << 0)
#define CMSDK_UART_STATE_RXBF   (1UL << 1)
#define CMSDK_UART_CTRL_TXEN    (1UL << 0)
#define CMSDK_UART_CTRL_RXEN    (1UL << 1)
#define CMSDK_UART_CTRL_RXIRQEN (1UL << 3)
#define CMSDK_UART_INT_RX       (1UL << 1)

#define UART0 ((struct cmsdk_uart_regs *)MPS2_UART0_BASE)

static struct rt_serial_device _serial0;

static rt_err_t mps2_uart_configure(struct rt_serial_device *serial,
                                    struct serial_configure *cfg)
{
    rt_uint32_t bauddiv;
    rt_uint32_t rxirqen;

    RT_ASSERT(serial != RT_NULL);
    RT_ASSERT(cfg != RT_NULL);

    bauddiv = BOARD_SYSCLK_HZ / cfg->baud_rate;
    if (bauddiv < 16U)
    {
        bauddiv = 16U;
    }

    rxirqen = UART0->ctrl & CMSDK_UART_CTRL_RXIRQEN;
    UART0->ctrl = 0U;
    UART0->bauddiv = bauddiv;
    UART0->intstatus = CMSDK_UART_INT_RX;
    UART0->ctrl = CMSDK_UART_CTRL_TXEN | CMSDK_UART_CTRL_RXEN | rxirqen;

    return RT_EOK;
}

static rt_err_t mps2_uart_control(struct rt_serial_device *serial,
                                  int cmd, void *arg)
{
    RT_ASSERT(serial != RT_NULL);
    RT_UNUSED(arg);

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        UART0->ctrl &= ~CMSDK_UART_CTRL_RXIRQEN;
        NVIC_ICER0 = (1UL << MPS2_UART0_RX_IRQ);
        break;
    case RT_DEVICE_CTRL_SET_INT:
        UART0->ctrl |= CMSDK_UART_CTRL_RXIRQEN;
        NVIC_ISER0 = (1UL << MPS2_UART0_RX_IRQ);
        break;
    default:
        break;
    }

    return RT_EOK;
}

static int mps2_uart_putc(struct rt_serial_device *serial, char c)
{
    RT_ASSERT(serial != RT_NULL);

    while (UART0->state & CMSDK_UART_STATE_TXBF)
    {
    }
    UART0->data = (rt_uint8_t)c;

    return 1;
}

static int mps2_uart_getc(struct rt_serial_device *serial)
{
    RT_ASSERT(serial != RT_NULL);

    if (UART0->state & CMSDK_UART_STATE_RXBF)
    {
        return (int)(UART0->data & 0xFFU);
    }

    return -1;
}

static const struct rt_uart_ops _uart_ops = {
    mps2_uart_configure,
    mps2_uart_control,
    mps2_uart_putc,
    mps2_uart_getc,
    RT_NULL,
};

void UART0_RX_Handler(void)
{
    rt_interrupt_enter();

    if (UART0->intstatus & CMSDK_UART_INT_RX)
    {
        UART0->intstatus = CMSDK_UART_INT_RX;
        rt_hw_serial_isr(&_serial0, RT_SERIAL_EVENT_RX_IND);
    }

    rt_interrupt_leave();
}

int rt_hw_uart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    _serial0.ops = &_uart_ops;
    _serial0.config = config;

    return rt_hw_serial_register(&_serial0, "uart0",
                                 RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                                 RT_NULL);
}
