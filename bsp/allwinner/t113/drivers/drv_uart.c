/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-15     embedim      first version
 */

#include <rtthread.h>
#include <rtdevice.h>

#include "drv_uart.h"

#ifdef BSP_USING_UART

#include <hal_uart.h>

#ifndef RT_USING_SERIAL_V1
#error "this driver supports RT_USING_SERIAL_V1 only"
#endif

struct hw_uart_device
{
    uart_port_t port;
    struct rt_serial_device *serial;
    const char *device_name;
    volatile rt_bool_t rx_int;
};

/* the baud rates that are supported */
static const struct
{
    rt_uint32_t baud;
    uart_baudrate_t hal;
} baud_map[] = {
    { 9600, UART_BAUDRATE_9600 },
    { 115200, UART_BAUDRATE_115200 },
};

#ifdef BSP_USING_UART0
static struct rt_serial_device serial0;
#endif
#ifdef BSP_USING_UART3
static struct rt_serial_device serial3;
#endif

static struct hw_uart_device _uart_device[] = {
#ifdef BSP_USING_UART0
    { UART_0, &serial0, "uart0" },
#endif
#ifdef BSP_USING_UART3
    { UART_3, &serial3, "uart3" },
#endif
};

/* called by the HAL from its interrupt after it has queued the received characters */
void hal_uart_handler_hook(uart_port_t port)
{
    rt_size_t i;

    for (i = 0; i < sizeof(_uart_device) / sizeof(_uart_device[0]); i++)
    {
        struct rt_serial_device *serial = _uart_device[i].serial;

        if (_uart_device[i].port == port && _uart_device[i].rx_int)
        {
            rt_hw_serial_isr(serial, RT_SERIAL_EVENT_RX_IND);
        }
    }
}

static rt_err_t uart_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    struct hw_uart_device *uart = (struct hw_uart_device *)serial->parent.user_data;
    _uart_config_t hal_cfg;
    rt_size_t i;

    if (cfg->data_bits < DATA_BITS_5 || cfg->data_bits > DATA_BITS_8 ||
        (cfg->stop_bits != STOP_BITS_1 && cfg->stop_bits != STOP_BITS_2) ||
        cfg->parity > PARITY_EVEN || cfg->bit_order != BIT_ORDER_LSB ||
        cfg->invert != NRZ_NORMAL || cfg->flowcontrol != RT_SERIAL_FLOWCONTROL_NONE)
    {
        return -RT_ENOSYS;
    }

    for (i = 0; i < sizeof(baud_map) / sizeof(baud_map[0]); i++)
    {
        if (baud_map[i].baud == cfg->baud_rate)
        {
            break;
        }
    }
    if (i == sizeof(baud_map) / sizeof(baud_map[0]))
    {
        return -RT_ENOSYS;
    }

    hal_cfg.baudrate = baud_map[i].hal;
    hal_cfg.word_length = (uart_word_length_t)(cfg->data_bits - DATA_BITS_5 + UART_WORD_LENGTH_5);
    hal_cfg.stop_bit = cfg->stop_bits == STOP_BITS_2 ? UART_STOP_BIT_2 : UART_STOP_BIT_1;
    hal_cfg.parity = cfg->parity == PARITY_EVEN ? UART_PARITY_EVEN : cfg->parity == PARITY_ODD ? UART_PARITY_ODD
                                                                                               : UART_PARITY_NONE;

    return hal_uart_control(uart->port, 0, &hal_cfg) == SUNXI_HAL_OK ? RT_EOK : -RT_ERROR;
}

static rt_err_t uart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct hw_uart_device *uart = (struct hw_uart_device *)serial->parent.user_data;

    switch (cmd)
    {
    /* the receive interrupt of the HAL stays on */
    case RT_DEVICE_CTRL_CLR_INT:
        uart->rx_int = RT_FALSE;
        break;

    case RT_DEVICE_CTRL_SET_INT:
        uart->rx_int = RT_TRUE;
        break;

    default:
        return -RT_ENOSYS;
    }

    return RT_EOK;
}

static int uart_putc(struct rt_serial_device *serial, char ch)
{
    struct hw_uart_device *uart = (struct hw_uart_device *)serial->parent.user_data;

    return hal_uart_put_char(uart->port, ch);
}

static int uart_getc(struct rt_serial_device *serial)
{
    struct hw_uart_device *uart = (struct hw_uart_device *)serial->parent.user_data;
    rt_uint8_t ch;

    return hal_uart_receive_no_block(uart->port, &ch, 1, 0) == 1 ? ch : -1;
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

        hal_uart_init(uart->port);

        uart->serial->ops = &_uart_ops;
        uart->serial->config = config;

        rt_hw_serial_register(uart->serial, uart->device_name,
                              RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                              uart);
    }

    return 0;
}
INIT_BOARD_EXPORT(rt_hw_uart_init);

#endif /* BSP_USING_UART */
