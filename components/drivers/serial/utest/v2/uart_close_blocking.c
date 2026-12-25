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
    struct rt_semaphore deleted;
    rt_bool_t tx;
    rt_ssize_t transferred;
};

struct serial_inflight_test
{
    struct rt_serial_device serial;
    struct rt_semaphore transmit_entered;
    struct rt_semaphore transmit_hold;
    struct rt_semaphore writer_done;
    struct rt_semaphore closer_done;
    struct rt_semaphore deleted;
    rt_ssize_t transferred;
    rt_err_t close_result;
    rt_bool_t tx_pointer_valid;
};

static struct serial_close_test close_test;
static struct serial_close_test delete_test;
static struct serial_inflight_test inflight_test;
static struct serial_inflight_test timeout_test;
static struct serial_inflight_test delete_inflight_test;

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

static const struct rt_uart_ops test_uart_ops = {
    .control = test_control,
    .transmit = test_transmit,
};

static rt_err_t inflight_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    RT_UNUSED(serial);
    RT_UNUSED(arg);

    return cmd == RT_DEVICE_CHECK_OPTMODE ? RT_SERIAL_TX_BLOCKING_NO_BUFFER : RT_EOK;
}

static rt_ssize_t inflight_transmit(struct rt_serial_device *serial, rt_uint8_t *buf,
                                    rt_size_t size, rt_uint32_t flag)
{
    struct serial_inflight_test *test = (struct serial_inflight_test *)serial->parent.user_data;

    RT_UNUSED(buf);
    RT_UNUSED(flag);

    rt_sem_release(&test->transmit_entered);
    rt_sem_take(&test->transmit_hold, RT_WAITING_FOREVER);
    test->tx_pointer_valid = serial->serial_tx != RT_NULL;
    return size;
}

static const struct rt_uart_ops inflight_uart_ops = {
    .control = inflight_control,
    .transmit = inflight_transmit,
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

static rt_bool_t wait_suspended(rt_thread_t thread, rt_tick_t timeout)
{
    rt_tick_t start = rt_tick_get();

    do
    {
        if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
        {
            rt_thread_delay(1);
            if (RT_SCHED_CTX(thread).stat & RT_THREAD_SUSPEND_MASK)
            {
                return RT_TRUE;
            }
        }
        rt_thread_delay(1);
    } while (rt_tick_get_delta(start) < timeout);

    return RT_FALSE;
}

static void test_close_blocking(rt_bool_t tx)
{
    struct serial_close_test *test = &close_test;
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    rt_thread_t worker;
    rt_err_t result;
    rt_bool_t suspended = RT_FALSE;
    rt_tick_t timeout = rt_tick_from_millisecond(500);
    rt_tick_t start;
    struct rt_completion *io_completion;

    rt_memset(test, 0, sizeof(*test));
    test->serial.ops = &test_uart_ops;
    test->serial.config = config;
    test->tx = tx;
    test->transferred = -1;

    result = rt_hw_serial_register(&test->serial, "closeio", RT_DEVICE_FLAG_RDWR, RT_NULL);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    result = rt_device_open(&test->serial.parent, RT_DEVICE_FLAG_RX_BLOCKING | RT_DEVICE_FLAG_TX_BLOCKING);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_device_unregister(&test->serial.parent);
        return;
    }

    rt_completion_init(&test->finished);
    worker = rt_thread_create("closeio", blocking_io, test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(worker);
    if (worker == RT_NULL)
    {
        rt_device_close(&test->serial.parent);
        rt_device_unregister(&test->serial.parent);
        return;
    }

    if (tx)
    {
        struct rt_serial_tx_fifo *fifo = test->serial.serial_tx;
        io_completion = &fifo->tx_cpt;
    }
    else
    {
        struct rt_serial_rx_fifo *fifo = test->serial.serial_rx;
        io_completion = &fifo->rx_cpt;
    }

    result = rt_thread_startup(worker);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_thread_delete(worker);
        rt_device_close(&test->serial.parent);
        rt_device_unregister(&test->serial.parent);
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
    if (!suspended)
    {
        return;
    }

    uassert_int_equal(rt_device_close(&test->serial.parent), RT_EOK);
    result = rt_completion_wait(&test->finished, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result == RT_EOK)
    {
        rt_uint8_t input = 'a';
        rt_uint8_t output = 0;

        uassert_int_equal(test->transferred, 0);
        result = rt_device_open(&test->serial.parent, RT_DEVICE_FLAG_RX_NON_BLOCKING |
                                                          RT_DEVICE_FLAG_TX_BLOCKING);
        uassert_int_equal(result, RT_EOK);
        if (result == RT_EOK)
        {
            uassert_int_equal(rt_hw_serial_control_isr(&test->serial, RT_HW_SERIAL_CTRL_PUTC, &input), RT_EOK);
            rt_hw_serial_isr(&test->serial, RT_SERIAL_EVENT_RX_IND);
            uassert_int_equal(rt_device_read(&test->serial.parent, 0, &output, 1), 1);
            uassert_int_equal(output, input);
            uassert_int_equal(rt_device_close(&test->serial.parent), RT_EOK);
        }
    }
    else
    {
        rt_thread_delete(worker);
    }

    rt_device_unregister(&test->serial.parent);
}

static void delete_cleanup(struct rt_thread *tid)
{
    struct serial_close_test *test = (struct serial_close_test *)tid->parameter;

    if (test != RT_NULL)
    {
        rt_sem_release(&test->deleted);
    }
}

static void test_delete_blocking(rt_bool_t tx, rt_bool_t wake)
{
    struct serial_close_test *test = &delete_test;
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    rt_thread_t worker;
    rt_err_t result;
    rt_bool_t suspended;
    rt_tick_t timeout = rt_tick_from_millisecond(500);
    struct rt_completion *io_completion;

    rt_memset(test, 0, sizeof(*test));
    test->serial.ops = &test_uart_ops;
    test->serial.config = config;
    test->tx = tx;
    test->transferred = -1;

    result = rt_hw_serial_register(&test->serial, "delio", RT_DEVICE_FLAG_RDWR, RT_NULL);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    result = rt_device_open(&test->serial.parent, RT_DEVICE_FLAG_RX_BLOCKING | RT_DEVICE_FLAG_TX_BLOCKING);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_device_unregister(&test->serial.parent);
        return;
    }

    rt_completion_init(&test->finished);
    rt_sem_init(&test->deleted, "delio", 0, RT_IPC_FLAG_FIFO);
    worker = rt_thread_create("delio", blocking_io, test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(worker);
    if (worker == RT_NULL)
    {
        rt_sem_detach(&test->deleted);
        rt_device_close(&test->serial.parent);
        rt_device_unregister(&test->serial.parent);
        return;
    }
    worker->cleanup = delete_cleanup;

    if (tx)
    {
        struct rt_serial_tx_fifo *fifo = test->serial.serial_tx;
        io_completion = &fifo->tx_cpt;
    }
    else
    {
        struct rt_serial_rx_fifo *fifo = test->serial.serial_rx;
        io_completion = &fifo->rx_cpt;
    }

    result = rt_thread_startup(worker);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_thread_delete(worker);
        rt_sem_detach(&test->deleted);
        rt_device_close(&test->serial.parent);
        rt_device_unregister(&test->serial.parent);
        return;
    }

    suspended = (rt_atomic_load(&io_completion->susp_thread_n_flag) & ~(rt_atomic_t)1) != 0;
    if (!suspended)
    {
        rt_tick_t start = rt_tick_get();
        do
        {
            suspended = (rt_atomic_load(&io_completion->susp_thread_n_flag) & ~(rt_atomic_t)1) != 0;
            if (suspended)
            {
                break;
            }
            rt_thread_delay(1);
        } while (rt_tick_get_delta(start) < timeout);
    }
    uassert_true(suspended);
    if (!suspended)
    {
        return;
    }

    uassert_int_equal(rt_thread_delete(worker), RT_EOK);
    if (wake)
    {
        /* The device still owns the FIFO. Race a late completion with
         * defunct cleanup cancelling the deleted waiter's registration.
         */
        rt_completion_done(io_completion);
    }
    result = rt_sem_take(&test->deleted, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    uassert_int_equal(rt_device_close(&test->serial.parent), RT_EOK);
    result = rt_device_open(&test->serial.parent, RT_DEVICE_FLAG_RX_NON_BLOCKING |
                                                      RT_DEVICE_FLAG_TX_BLOCKING);
    uassert_int_equal(result, RT_EOK);
    if (result == RT_EOK)
    {
        uassert_int_equal(rt_device_close(&test->serial.parent), RT_EOK);
    }

    rt_sem_detach(&test->deleted);
    rt_device_unregister(&test->serial.parent);
}

static rt_err_t inflight_setup(struct serial_inflight_test *test, const char *name)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    rt_err_t result;

    rt_memset(test, 0, sizeof(*test));
    test->serial.ops = &inflight_uart_ops;
    test->serial.config = config;

    result = rt_hw_serial_register(&test->serial, name, RT_DEVICE_FLAG_RDWR, test);
    if (result != RT_EOK)
    {
        return result;
    }
    result = rt_device_open(&test->serial.parent, RT_DEVICE_FLAG_RX_BLOCKING | RT_DEVICE_FLAG_TX_BLOCKING);
    if (result != RT_EOK)
    {
        rt_device_unregister(&test->serial.parent);
        return result;
    }

    rt_sem_init(&test->transmit_entered, "txin", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&test->transmit_hold, "txh", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&test->writer_done, "txw", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&test->closer_done, "txc", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&test->deleted, "txd", 0, RT_IPC_FLAG_FIFO);
    return RT_EOK;
}

static void inflight_teardown(struct serial_inflight_test *test)
{
    rt_sem_detach(&test->transmit_entered);
    rt_sem_detach(&test->transmit_hold);
    rt_sem_detach(&test->writer_done);
    rt_sem_detach(&test->closer_done);
    rt_sem_detach(&test->deleted);
    rt_device_unregister(&test->serial.parent);
}

static void inflight_writer(void *parameter)
{
    struct serial_inflight_test *test = parameter;
    rt_uint8_t byte = 0;

    test->transferred = rt_device_write(&test->serial.parent, 0, &byte, 1);
    rt_sem_release(&test->writer_done);
}

static void inflight_closer(void *parameter)
{
    struct serial_inflight_test *test = parameter;

    test->close_result = rt_device_close(&test->serial.parent);
    rt_sem_release(&test->closer_done);
}

static void test_close_inflight_transmit(void)
{
    struct serial_inflight_test *test = &inflight_test;
    rt_thread_t writer;
    rt_thread_t closer;
    rt_err_t result;
    rt_tick_t timeout = rt_tick_from_millisecond(500);

    result = inflight_setup(test, "inflight");
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    writer = rt_thread_create("txw", inflight_writer, test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    closer = rt_thread_create("txc", inflight_closer, test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(writer);
    uassert_not_null(closer);
    if (writer == RT_NULL || closer == RT_NULL)
    {
        if (writer != RT_NULL)
        {
            rt_thread_delete(writer);
        }
        if (closer != RT_NULL)
        {
            rt_thread_delete(closer);
        }
        inflight_teardown(test);
        return;
    }

    rt_thread_startup(writer);
    result = rt_sem_take(&test->transmit_entered, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_thread_delete(writer);
        rt_thread_delete(closer);
        return;
    }

    rt_thread_startup(closer);
    rt_thread_mdelay(20);
    rt_sem_release(&test->transmit_hold);
    uassert_int_equal(rt_sem_take(&test->writer_done, timeout), RT_EOK);
    uassert_int_equal(rt_sem_take(&test->closer_done, timeout), RT_EOK);
    uassert_true(test->tx_pointer_valid);
    uassert_int_equal(test->close_result, RT_EOK);

    inflight_teardown(test);
}

static void inflight_delete_cleanup(struct rt_thread *tid)
{
    struct serial_inflight_test *test = (struct serial_inflight_test *)tid->parameter;

    if (test != RT_NULL)
    {
        rt_sem_release(&test->deleted);
    }
}

static void test_delete_inflight_transmit(void)
{
    struct serial_inflight_test *test = &delete_inflight_test;
    rt_thread_t writer;
    rt_err_t result;
    rt_bool_t suspended;
    rt_tick_t timeout = rt_tick_from_millisecond(500);

    result = inflight_setup(test, "txdel");
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    writer = rt_thread_create("txdw", inflight_writer, test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(writer);
    if (writer == RT_NULL)
    {
        inflight_teardown(test);
        return;
    }
    writer->cleanup = inflight_delete_cleanup;

    rt_thread_startup(writer);
    result = rt_sem_take(&test->transmit_entered, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_thread_delete(writer);
        return;
    }

    suspended = wait_suspended(writer, timeout);
    uassert_true(suspended);
    if (!suspended)
    {
        return;
    }

    uassert_int_equal(rt_thread_delete(writer), RT_EOK);
    result = rt_sem_take(&test->deleted, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    uassert_int_equal(rt_device_close(&test->serial.parent), RT_EOK);
    inflight_teardown(test);
}

static void test_close_inflight_timeout(void)
{
    struct serial_inflight_test *test = &timeout_test;
    rt_thread_t writer;
    rt_err_t result;
    rt_tick_t timeout = rt_tick_from_millisecond(500);

    result = inflight_setup(test, "txto");
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    writer = rt_thread_create("txto", inflight_writer, test, 2048, RT_THREAD_PRIORITY_MAX / 2, 10);
    uassert_not_null(writer);
    if (writer == RT_NULL)
    {
        inflight_teardown(test);
        return;
    }

    rt_thread_startup(writer);
    result = rt_sem_take(&test->transmit_entered, timeout);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        rt_thread_delete(writer);
        return;
    }

    result = rt_device_close(&test->serial.parent);
    uassert_int_equal(result, -RT_EBUSY);
    uassert_not_null(test->serial.serial_tx);
    uassert_int_equal(test->serial.parent.ref_count, 1);

    rt_sem_release(&test->transmit_hold);
    if (result == -RT_EBUSY)
    {
        uassert_int_equal(rt_device_close(&test->serial.parent), RT_EOK);
    }
    uassert_int_equal(rt_sem_take(&test->writer_done, timeout), RT_EOK);
    uassert_true(test->tx_pointer_valid);
    uassert_int_equal(test->transferred, 0);

    inflight_teardown(test);
}

static rt_ssize_t synchronous_transmit(struct rt_serial_device *serial,
                                       rt_uint8_t *buf, rt_size_t size,
                                       rt_uint32_t flag)
{
    struct rt_serial_tx_fifo *fifo = serial->serial_tx;

    RT_UNUSED(buf);
    RT_UNUSED(flag);
    uassert_not_null(fifo);
    if (fifo != RT_NULL)
    {
        uassert_int_equal(fifo->hw_users, 1);
        uassert_int_equal(rt_atomic_load(&fifo->ref_count), 2);
    }
    /* Exercise nested ISR admission while the hardware guard is active.
     * transmit must be called without serial->spinlock held.
     */
    rt_hw_serial_isr(serial, RT_SERIAL_EVENT_TX_DONE);
    return size;
}

static const struct rt_uart_ops synchronous_uart_ops = {
    .control = test_control,
    .transmit = synchronous_transmit,
};

static void test_synchronous_transmit_guard(void)
{
    static struct rt_serial_device serial;
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;
    struct rt_serial_tx_fifo *fifo;
    rt_thread_cleanup_t cleanup = rt_thread_self()->cleanup;
    rt_uint8_t byte = 0;
    rt_err_t result;

    rt_memset(&serial, 0, sizeof(serial));
    serial.ops = &synchronous_uart_ops;
    serial.config = config;
    result = rt_hw_serial_register(&serial, "txsync", RT_DEVICE_FLAG_RDWR, RT_NULL);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }
    result = rt_device_open(&serial.parent, RT_DEVICE_FLAG_TX_BLOCKING);
    uassert_int_equal(result, RT_EOK);
    if (result == RT_EOK)
    {
        uassert_int_equal(rt_device_write(&serial.parent, 0, &byte, 1), 1);
        fifo = serial.serial_tx;
        uassert_not_null(fifo);
        if (fifo != RT_NULL)
        {
            uassert_int_equal(fifo->hw_users, 0);
            uassert_int_equal(rt_atomic_load(&fifo->ref_count), 1);
        }
        uassert_true(rt_thread_self()->cleanup == cleanup);
        uassert_int_equal(rt_device_close(&serial.parent), RT_EOK);
    }
    rt_device_unregister(&serial.parent);
}

static void test_close_rx(void)
{
    test_close_blocking(RT_FALSE);
}

static void test_close_tx(void)
{
    test_close_blocking(RT_TRUE);
}

static void test_delete_rx(void)
{
    test_delete_blocking(RT_FALSE, RT_FALSE);
}

static void test_delete_tx(void)
{
    test_delete_blocking(RT_TRUE, RT_FALSE);
}

static void test_delete_rx_wakeup(void)
{
    test_delete_blocking(RT_FALSE, RT_TRUE);
}

static void test_delete_tx_wakeup(void)
{
    test_delete_blocking(RT_TRUE, RT_TRUE);
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_synchronous_transmit_guard);
    UTEST_UNIT_RUN(test_close_rx);
    UTEST_UNIT_RUN(test_close_tx);
    UTEST_UNIT_RUN(test_delete_rx);
    UTEST_UNIT_RUN(test_delete_tx);
    UTEST_UNIT_RUN(test_delete_rx_wakeup);
    UTEST_UNIT_RUN(test_delete_tx_wakeup);
    UTEST_UNIT_RUN(test_close_inflight_transmit);
    UTEST_UNIT_RUN(test_delete_inflight_transmit);
    UTEST_UNIT_RUN(test_close_inflight_timeout);
}

UTEST_TC_EXPORT(testcase, "components.drivers.serial.v2.close_blocking", RT_NULL, RT_NULL, 5);
