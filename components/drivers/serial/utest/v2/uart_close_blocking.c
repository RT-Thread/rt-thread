/*
 * Copyright (c) 2006-2026 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <rtthread.h>
#include "utest.h"

struct serial_close_test
{
    struct rt_serial_device serial;
    struct rt_completion finished;
    rt_bool_t tx;
    rt_ssize_t transferred;
};

static rt_err_t test_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    RT_UNUSED(serial);
    RT_UNUSED(arg);

    return cmd == RT_DEVICE_CHECK_OPTMODE ? RT_SERIAL_TX_BLOCKING_NO_BUFFER : RT_EOK;
}

static rt_ssize_t test_transmit(struct rt_serial_device *serial, rt_uint8_t *buf,
                               rt_size_t size, rt_uint32_t flag)
{
    RT_UNUSED(serial);
    RT_UNUSED(buf);
    RT_UNUSED(flag);

    /* Accept the transfer without reporting completion. */
    return size;
}

static const struct rt_uart_ops test_uart_ops =
{
    .control = test_control,
    .transmit = test_transmit,
};

static void blocking_io(void *parameter)
{
    struct serial_close_test *test = parameter;
    rt_uint8_t byte = 0;

    if (test->tx)
    {
        test->transferred = rt_device_write(&test->serial.parent, 0, &byte, 1);
    }
    else
    {
        test->transferred = rt_device_read(&test->serial.parent, 0, &byte, 1);
    }
    rt_completion_done(&test->finished);
}

static void test_close_blocking(rt_bool_t tx)
{
    struct serial_close_test test = {0};
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    rt_thread_t worker;
    rt_err_t result;
    rt_bool_t suspended = RT_FALSE;
    rt_tick_t timeout = rt_tick_from_millisecond(500);
    rt_tick_t start;
    struct rt_completion *io_completion;

    test.serial.ops = &test_uart_ops;
    test.serial.config = config;
    test.tx = tx;
    test.transferred = -1;

    result = rt_hw_serial_register(&test.serial, "closeio", RT_DEVICE_FLAG_RDWR, RT_NULL);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    result = rt_device_open(&test.serial.parent, RT_DEVICE_FLAG_RX_BLOCKING | RT_DEVICE_FLAG_TX_BLOCKING);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_device_unregister(&test.serial.parent);
        return;
    }

    rt_completion_init(&test.finished);
    worker = rt_thread_create("closeio", blocking_io, &test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(worker);
    if (worker == RT_NULL)
    {
        rt_device_close(&test.serial.parent);
        rt_device_unregister(&test.serial.parent);
        return;
    }

    if (tx)
    {
        struct rt_serial_tx_fifo *fifo = test.serial.serial_tx;
        io_completion = &fifo->tx_cpt;
    }
    else
    {
        struct rt_serial_rx_fifo *fifo = test.serial.serial_rx;
        io_completion = &fifo->rx_cpt;
    }

    result = rt_thread_startup(worker);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_thread_delete(worker);
        rt_device_close(&test.serial.parent);
        rt_device_unregister(&test.serial.parent);
        return;
    }

    start = rt_tick_get();
    do
    {
        /* The aligned thread pointer occupies every bit except the flag. */
        suspended = (rt_atomic_load(&io_completion->susp_thread_n_flag) & ~(rt_atomic_t)1) != 0;
        if (suspended)
        {
            break;
        }
        rt_thread_delay(1);
    } while (rt_tick_get_delta(start) < timeout);
    uassert_true(suspended);

    uassert_int_equal(rt_device_close(&test.serial.parent), RT_EOK);
    result = rt_completion_wait(&test.finished, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result == RT_EOK)
    {
        rt_uint8_t input = 'a';
        rt_uint8_t output = 0;

        uassert_int_equal(test.transferred, 0);
        result = rt_device_open(&test.serial.parent, RT_DEVICE_FLAG_RX_NON_BLOCKING |
                                                     RT_DEVICE_FLAG_TX_BLOCKING);
        uassert_int_equal(result, RT_EOK);
        if (result == RT_EOK)
        {
            uassert_int_equal(rt_hw_serial_control_isr(&test.serial, RT_HW_SERIAL_CTRL_PUTC, &input), RT_EOK);
            rt_hw_serial_isr(&test.serial, RT_SERIAL_EVENT_RX_IND);
            uassert_int_equal(rt_device_read(&test.serial.parent, 0, &output, 1), 1);
            uassert_int_equal(output, input);
            uassert_int_equal(rt_device_close(&test.serial.parent), RT_EOK);
        }
    }
    else if (suspended)
    {
        rt_thread_delete(worker);
    }

    rt_device_unregister(&test.serial.parent);
}

static void test_close_rx(void)
{
    test_close_blocking(RT_FALSE);
}

static void test_close_tx(void)
{
    test_close_blocking(RT_TRUE);
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_close_rx);
    UTEST_UNIT_RUN(test_close_tx);
}

UTEST_TC_EXPORT(testcase, "components.drivers.serial.v2.close_blocking", RT_NULL, RT_NULL, 5);
