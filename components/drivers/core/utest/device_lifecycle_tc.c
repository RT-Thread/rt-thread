/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* A counting device checks init/open, close/open and exclusive first opens.
 * A lower-priority witness on the opener's CPU releases the mock callback
 * only after the opener has either finished or blocked. No hardware required. */
#include <rtthread.h>
#include <rthw.h>
#if defined(RT_USING_DFS_V2) && defined(RT_USING_DFS_DEVFS)
#include <fcntl.h>
#include <unistd.h>
#endif
#include "utest.h"

#if defined(RT_USING_DEVICE_LIFECYCLE_LOCK) && defined(RT_USING_SEMAPHORE) && defined(RT_USING_HEAP)

static struct rt_device dev;
static struct rt_semaphore witness_done, opener_done;
enum
{
    WITNESS = 1,
    OPENER = 2
};
/* Only the thread running the testcase updates these bits. */
static unsigned int pending_workers;
static int init_calls, open_calls, close_calls;
static int callback_cpu, target_cpu, opener_cpu;
static rt_err_t open_result;
static enum
{
    NO_OVERLAP,
    DURING_INIT,
    DURING_OPEN,
    DURING_CLOSE
} overlap;

static rt_err_t wait_for_worker(unsigned int worker, rt_int32_t ticks)
{
    rt_err_t result;

    if (!(pending_workers & worker))
    {
        return -RT_ERROR;
    }
    result = rt_sem_take(worker == WITNESS ? &witness_done : &opener_done, ticks);
    if (result == RT_EOK)
    {
        pending_workers &= ~worker;
    }
    else if (ticks > 0)
    {
        rt_kprintf("device lifecycle: %s %s (%d), callback CPU %d, target CPU %d\n",
                   worker == WITNESS ? "witness_done" : "opener_done",
                   result == -RT_ETIMEOUT ? "timed out" : "wait failed", (int)result, callback_cpu, target_cpu);
    }
    return result;
}

static void open_entry(void *arg)
{
    opener_cpu = rt_cpu_get_id();
    open_result = rt_device_open(&dev, RT_DEVICE_OFLAG_RDONLY);
    rt_sem_release(&opener_done);
}

static void witness_entry(void *arg)
{
    rt_sem_release(&witness_done);
}

static rt_err_t run_contender(void (*entry)(void *), rt_uint32_t stack_size)
{
    rt_err_t result = -RT_ENOMEM;
    rt_thread_t opener, witness;
#ifdef RT_USING_SMP
    rt_base_t level;
#endif

    overlap = NO_OVERLAP;
    opener = rt_thread_create("lcopen", entry, RT_NULL, stack_size, RT_THREAD_PRIORITY_MAX / 2, 10);
    witness = rt_thread_create("lcseen", witness_entry, RT_NULL, 1024, RT_THREAD_PRIORITY_MAX / 2 + 1, 10);
    if (!opener || !witness)
    {
        goto fail;
    }

    /* The witness cannot run ahead of the higher-priority opener on that CPU. */
#ifdef RT_USING_SMP
    level = rt_enter_critical();
    callback_cpu = rt_cpu_get_id();
    rt_exit_critical_safe(level);
    target_cpu = (callback_cpu + 1) % RT_CPUS_NR;
    result = rt_thread_control(opener, RT_THREAD_CTRL_BIND_CPU, (void *)(rt_ubase_t)target_cpu);
    if (result != RT_EOK)
    {
        goto fail;
    }
    result = rt_thread_control(witness, RT_THREAD_CTRL_BIND_CPU, (void *)(rt_ubase_t)target_cpu);
    if (result != RT_EOK)
    {
        goto fail;
    }
#else
    callback_cpu = target_cpu = 0;
#endif
    pending_workers = WITNESS | OPENER;
    rt_thread_startup(opener);
    rt_thread_startup(witness);
    return wait_for_worker(WITNESS, 2 * RT_TICK_PER_SECOND);

fail:
    if (opener)
    {
        rt_thread_delete(opener);
    }
    if (witness)
    {
        rt_thread_delete(witness);
    }
    return result;
}

static rt_bool_t wait_for_opener(rt_err_t expected)
{
    rt_err_t result = wait_for_worker(OPENER, 2 * RT_TICK_PER_SECOND);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK || pending_workers)
    {
        return RT_FALSE;
    }
    uassert_int_equal(open_result, expected);
    return RT_TRUE;
}

static rt_err_t mock_init(rt_device_t device)
{
    init_calls++;
    return overlap == DURING_INIT ? run_contender(open_entry, 1024) : RT_EOK;
}

static rt_err_t mock_open(rt_device_t device, rt_uint16_t oflag)
{
    open_calls++;
    device->open_flag = oflag & RT_DEVICE_OFLAG_MASK;
    return overlap == DURING_OPEN ? run_contender(open_entry, 1024) : RT_EOK;
}

static rt_err_t mock_close(rt_device_t device)
{
    close_calls++;
    return overlap == DURING_CLOSE ? run_contender(open_entry, 1024) : RT_EOK;
}

#ifdef RT_USING_DEVICE_OPS
static const struct rt_device_ops ops = {
    .init = mock_init,
    .open = mock_open,
    .close = mock_close,
};
#endif

static void test_shared_open(void)
{
    overlap = DURING_INIT;
    uassert_int_equal(rt_device_init(&dev), RT_EOK);
    if (!wait_for_opener(RT_EOK))
    {
        return;
    }
    uassert_int_equal(rt_device_open(&dev, RT_DEVICE_OFLAG_RDONLY), RT_EOK);
    rt_kprintf("device lifecycle: init calls %d, first-open calls %d, refs %d\n", init_calls, open_calls, dev.ref_count);
    uassert_int_equal(init_calls, 1);
    uassert_int_equal(open_calls, 1);
    uassert_int_equal(dev.ref_count, 2);
    uassert_int_equal(rt_device_close(&dev), RT_EOK);
    uassert_int_equal(close_calls, 0);
    uassert_int_equal(rt_device_close(&dev), RT_EOK);
    uassert_int_equal(close_calls, 1);
}

static void test_reopen_during_close(void)
{
    int before;

    uassert_int_equal(rt_device_open(&dev, RT_DEVICE_OFLAG_RDONLY), RT_EOK);
    before = open_calls;
    overlap = DURING_CLOSE;
    uassert_int_equal(rt_device_close(&dev), RT_EOK);
    if (!wait_for_opener(RT_EOK))
    {
        return;
    }
    uassert_int_equal(dev.ref_count, 1);
    uassert_int_equal(dev.open_flag, RT_DEVICE_OFLAG_OPEN | RT_DEVICE_OFLAG_RDONLY);
    uassert_int_equal(open_calls, before + 1);
#if defined(RT_USING_SMP) && RT_CPUS_NR > 1
    uassert_int_not_equal(callback_cpu, opener_cpu);
#endif
    rt_kprintf("device lifecycle: close cpu %d, open cpu %d, refs %d, flags 0x%x, driver reopens %d\n",
               callback_cpu, opener_cpu, dev.ref_count, dev.open_flag, open_calls - before);
    uassert_int_equal(rt_device_close(&dev), RT_EOK);
    uassert_int_equal(dev.ref_count, 0);
    uassert_int_equal(dev.open_flag, RT_DEVICE_OFLAG_CLOSE);
}

static void test_standalone_open(void)
{
    int before = open_calls;

    /* This private device is closed and has no other users. */
    dev.flag |= RT_DEVICE_FLAG_STANDALONE;
    overlap = DURING_OPEN;
    uassert_int_equal(rt_device_open(&dev, RT_DEVICE_OFLAG_RDONLY), RT_EOK);
    if (!wait_for_opener(-RT_EBUSY))
    {
        return;
    }
    rt_kprintf("device lifecycle: standalone refs %d, driver opens %d\n", dev.ref_count, open_calls - before);
    uassert_int_equal(dev.ref_count, 1);
    uassert_int_equal(open_calls, before + 1);

    if (open_result == RT_EOK)
    {
        rt_device_close(&dev);
    }
    uassert_int_equal(rt_device_close(&dev), RT_EOK);
}

static void test_masked_irq(void)
{
    rt_base_t level;
    rt_err_t init_result, open_result, close_result;
    rt_bool_t masked;
    rt_uint16_t flags;

    uassert_int_equal(rt_device_open(&dev, RT_DEVICE_OFLAG_RDONLY), RT_EOK);
    flags = dev.open_flag;
    level = rt_hw_local_irq_disable();
    init_result = rt_device_init(&dev);
    open_result = rt_device_open(&dev, RT_DEVICE_OFLAG_RDONLY);
    close_result = rt_device_close(&dev);
    masked = rt_hw_interrupt_is_disabled();
    rt_hw_local_irq_enable(level);

    uassert_true(masked);
    uassert_int_equal(init_result, -RT_EPERM);
    uassert_int_equal(open_result, -RT_EPERM);
    uassert_int_equal(close_result, -RT_EPERM);
    uassert_int_equal(dev.ref_count, 1);
    uassert_int_equal(dev.open_flag, flags);
    uassert_int_equal(rt_device_close(&dev), RT_EOK);
}

#if defined(RT_USING_DFS_V2) && defined(RT_USING_DFS_DEVFS)
static struct rt_device parent_dev, child_dev;

static rt_ssize_t child_write(rt_device_t device, rt_off_t pos, const void *buf, rt_size_t size)
{
    return device == &child_dev ? (rt_ssize_t)size : -RT_EIO;
}

static const struct rt_device_ops child_ops = {
    .write = child_write,
};

static void devfs_open_entry(void *arg)
{
    int fd = open("/dev/lcpar", O_RDWR);

    open_result = -RT_ERROR;
    if (fd >= 0)
    {
        int child_fd = open("/dev/lcchild", O_RDWR);
        if (child_fd >= 0)
        {
            /* Keep the child descriptor while releasing the parent. */
            int closed = close(fd);
            ssize_t written = write(child_fd, "x", 1);
            if (close(child_fd) == 0 && closed == 0 && written == 1)
            {
                open_result = RT_EOK;
            }
        }
        else
        {
            close(fd);
        }
    }
    rt_sem_release(&opener_done);
}

static rt_err_t parent_init(rt_device_t device)
{
    return overlap == DURING_INIT ? run_contender(devfs_open_entry, 4096) : RT_EOK;
}

static rt_err_t parent_open(rt_device_t device, rt_uint16_t flags)
{
    return rt_device_open(&child_dev, RT_DEVICE_OFLAG_RDWR);
}

static rt_err_t parent_close(rt_device_t device)
{
    return rt_device_close(&child_dev);
}

static const struct rt_device_ops parent_ops = {
    .init = parent_init,
    .open = parent_open,
    .close = parent_close,
};

static void test_devfs_child(void)
{
    rt_err_t result;

    rt_memset(&child_dev, 0, sizeof(child_dev));
    child_dev.type = RT_Device_Class_Char;
    child_dev.ops = &child_ops;
    result = rt_device_register(&child_dev, "lcchild", RT_DEVICE_FLAG_RDWR);
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        return;
    }

    rt_memset(&parent_dev, 0, sizeof(parent_dev));
    parent_dev.type = RT_Device_Class_Char;
    result = rt_device_register(&parent_dev, "lcpar", RT_DEVICE_FLAG_RDWR);
    uassert_int_equal(result, RT_EOK);
    if (result == RT_EOK)
    {
        /* Native init overlaps a DevFS open. The parent owns the already
         * registered child throughout both calls and until the worker exits. */
        parent_dev.ops = &parent_ops;
        overlap = DURING_INIT;
        result = rt_device_init(&parent_dev);
        uassert_int_equal(result, RT_EOK);
        if (wait_for_opener(RT_EOK))
        {
            uassert_int_equal(parent_dev.ref_count, 0);
            uassert_int_equal(child_dev.ref_count, 0);
        }
    }
}
#endif

static rt_err_t testcase_cleanup(void)
{
    rt_err_t result;

    /* A late worker can still use the semaphores and registered devices. */
    if (pending_workers)
    {
        wait_for_worker(WITNESS, 0);
        wait_for_worker(OPENER, 0);
        if (pending_workers)
        {
            return -RT_EBUSY;
        }
    }
    /* A late open may have succeeded after the test stopped waiting. */
    overlap = NO_OVERLAP;
    while (dev.ref_count)
    {
        result = rt_device_close(&dev);
        if (result != RT_EOK)
        {
            return result;
        }
    }
#if defined(RT_USING_DFS_V2) && defined(RT_USING_DFS_DEVFS)
    if (rt_object_get_type(&parent_dev.parent) == RT_Object_Class_Device)
    {
        rt_device_unregister(&parent_dev);
    }
    if (rt_object_get_type(&child_dev.parent) == RT_Object_Class_Device)
    {
        rt_device_unregister(&child_dev);
    }
#endif
    rt_sem_detach(&opener_done);
    rt_sem_detach(&witness_done);
    return rt_device_unregister(&dev);
}

static rt_err_t testcase_init(void)
{
    rt_err_t result;

    if (rt_object_get_type(&dev.parent) == RT_Object_Class_Device && testcase_cleanup() != RT_EOK)
    {
        return -RT_EBUSY;
    }
    rt_memset(&dev, 0, sizeof(dev));
    dev.type = RT_Device_Class_Char;
    /* Install the counting callbacks after devfs has published the test node. */
    result = rt_device_register(&dev, "lcdev", RT_DEVICE_FLAG_RDWR);
    if (result != RT_EOK)
    {
        return result;
    }
#ifdef RT_USING_DEVICE_OPS
    dev.ops = &ops;
#else
    dev.init = mock_init;
    dev.open = mock_open;
    dev.close = mock_close;
#endif
    rt_sem_init(&witness_done, "lcseen", 0, RT_IPC_FLAG_PRIO);
    rt_sem_init(&opener_done, "lcdone", 0, RT_IPC_FLAG_PRIO);
    init_calls = open_calls = close_calls = 0;
    return RT_EOK;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_shared_open);
    if (pending_workers)
    {
        return;
    }
    UTEST_UNIT_RUN(test_reopen_during_close);
    if (pending_workers)
    {
        return;
    }
    UTEST_UNIT_RUN(test_standalone_open);
    if (pending_workers)
    {
        return;
    }
    UTEST_UNIT_RUN(test_masked_irq);
#if defined(RT_USING_DFS_V2) && defined(RT_USING_DFS_DEVFS)
    UTEST_UNIT_RUN(test_devfs_child);
#endif
}
UTEST_TC_EXPORT(testcase, "components.drivers.core.lifecycle", testcase_init, testcase_cleanup, 10);
#endif
