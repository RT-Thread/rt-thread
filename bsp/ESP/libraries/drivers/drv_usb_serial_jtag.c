/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB-Serial-JTAG console for boards without a UART bridge.  The
 * peripheral is already configured by the
 * bootloader; this driver only polls its FIFOs, so it never installs the
 * ESP-IDF usb_serial_jtag driver (which needs the RT-Thread heap and the
 * scheduler) and does not touch the USB PHY.
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-16     RT-Thread    add change logs
 */

#include <rtthread.h>
#include <rtdevice.h>

#ifdef BSP_USING_USB_SERIAL_JTAG

#include "hal/usb_serial_jtag_ll.h"

#define USB_JTAG_DEVICE_NAME  "usb_jtag"
#define USB_JTAG_RX_RING_SIZE 256

static struct rt_serial_device _serial;
static rt_uint8_t _rx_ring[USB_JTAG_RX_RING_SIZE];
static volatile rt_uint16_t _rx_head;
static volatile rt_uint16_t _rx_tail;
static struct rt_thread _rx_thread;
rt_align(RT_ALIGN_SIZE) static rt_uint8_t _rx_thread_stack[1024];

static rt_err_t usb_jtag_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    serial->config = *cfg;
    return RT_EOK;
}

static rt_err_t usb_jtag_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    RT_UNUSED(serial);
    RT_UNUSED(cmd);
    RT_UNUSED(arg);
    return RT_EOK;
}

static int usb_jtag_putc(struct rt_serial_device *serial, char c)
{
    uint8_t ch = (uint8_t)c;
    int retry = 1000;

    RT_UNUSED(serial);

    /* Polled TX: safe before the scheduler exists and from any context. */
    while (!usb_serial_jtag_ll_txfifo_writable() && retry-- > 0)
    {
        rt_hw_us_delay(10);
    }
    if (!usb_serial_jtag_ll_txfifo_writable())
    {
        return -1;
    }

    usb_serial_jtag_ll_write_txfifo(&ch, 1);
    usb_serial_jtag_ll_txfifo_flush();
    return 0;
}

static int usb_jtag_getc(struct rt_serial_device *serial)
{
    rt_base_t level;
    int ch = -1;

    RT_UNUSED(serial);

    level = rt_hw_interrupt_disable();
    if (_rx_head != _rx_tail)
    {
        ch = _rx_ring[_rx_tail];
        _rx_tail = (_rx_tail + 1) % USB_JTAG_RX_RING_SIZE;
    }
    rt_hw_interrupt_enable(level);

    return ch;
}

static const struct rt_uart_ops _usb_jtag_ops = {
    usb_jtag_configure,
    usb_jtag_control,
    usb_jtag_putc,
    usb_jtag_getc,
    RT_NULL,
};

static void usb_jtag_rx_thread_entry(void *parameter)
{
    struct rt_serial_device *serial = (struct rt_serial_device *)parameter;
    rt_uint8_t buf[32];

    while (1)
    {
        int len = usb_serial_jtag_ll_read_rxfifo(buf, sizeof(buf));

        if (len > 0)
        {
            rt_base_t level = rt_hw_interrupt_disable();

            for (int i = 0; i < len; i++)
            {
                rt_uint16_t next = (_rx_head + 1) % USB_JTAG_RX_RING_SIZE;

                if (next != _rx_tail)
                {
                    _rx_ring[_rx_head] = buf[i];
                    _rx_head = next;
                }
            }
            rt_hw_interrupt_enable(level);

            /* The serial core only has an rx fifo between open() and close() */
            if (serial->serial_rx != RT_NULL)
            {
                rt_hw_serial_isr(serial, RT_SERIAL_EVENT_RX_IND);
            }
        }

        rt_thread_delay(1);
    }
}

int rt_hw_usb_serial_jtag_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    /* Keep the module clocked; the bootloader already configured the PHY. */
    usb_serial_jtag_ll_enable_bus_clock(true);

    _serial.ops = &_usb_jtag_ops;
    _serial.config = config;

    return rt_hw_serial_register(&_serial, USB_JTAG_DEVICE_NAME,
                                 RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                                 RT_NULL);
}
INIT_BOARD_EXPORT(rt_hw_usb_serial_jtag_init);

/* The RX thread must not be started before the scheduler ready list exists. */
static int rt_hw_usb_serial_jtag_rx_start(void)
{
    rt_thread_init(&_rx_thread, "usbjtag", usb_jtag_rx_thread_entry, &_serial,
                   _rx_thread_stack, sizeof(_rx_thread_stack), 10, 10);
    rt_thread_startup(&_rx_thread);
    return RT_EOK;
}
INIT_APP_EXPORT(rt_hw_usb_serial_jtag_rx_start);

#endif /* BSP_USING_USB_SERIAL_JTAG */
