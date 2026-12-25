/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2024-04-30     Shell        init ver.
 * 2025-11-16     ChuanN-sudo  add standardized utest documentation block
 */

/**
 * Test Case Name: IPC Completion Basic Test
 *
 * Test Objectives:
 * - Validate rt_completion initialization, wait, and wake-up mechanisms.
 * - Verify thread synchronization in producer-consumer model.
 * - Test core APIs: rt_completion_init(), rt_completion_wait_flags(), rt_completion_wakeup()
 *
 * Test Scenarios:
 * - Producer thread generates incrementing data and notifies consumer.
 * - Consumer thread waits for data updates and validates integrity.
 * - Random delays simulate race conditions in synchronization.
 *
 * Verification Metrics:
 * - The producer should correctly increment the test data and signal completion.
 * - The consumer should correctly wait for data update, consume it, and signal completion.
 * - Data integrity should be maintained between producer and consumer.
 * - Synchronization is properly done so both can see consistent data.
 * - Random latency is introduced to simulate racing scenarios.
 *
 * Dependencies:
 * - Hardware requirements: QEMU emulator or any hardware platform that supports RT-Thread.
 * - Software configuration:
 *     - RT_USING_UTEST must be enabled (select "RT-Thread Utestcases" in menuconfig).
 *     - RT_UTEST_COMPLETION must be enabled (enable via: RT-Thread Utestcases -> Kernel Components -> Drivers -> IPC Test -> IPC Completion Test).
 * - Environmental Assumptions: System scheduler working normally.
 *
 * Expected Results:
 * - Progress logs: "[ INFO ] components.drivers.ipc.rt_completion_basic: Summary:...Test times:..."
 * - Final output: "[ PASSED ] [ result ] testcase (components.drivers.ipc.rt_completion_basic)"
 * - No assertions triggered.
 */

#include <rtconfig.h>

#define TEST_LATENCY_TICK (1)
#define TEST_LOOP_TIMES   (60 * RT_TICK_PER_SECOND)
#define TEST_PROGRESS_ON  (RT_TICK_PER_SECOND)

#if defined(RT_USING_HOOK) && defined(RT_HOOK_USING_FUNC_PTR)
static void _hook_testcase(void);
#define __RT_IPC_SOURCE__
#include <rtsched.h>
#undef __RT_IPC_SOURCE__
#endif

#include "utest.h"

#include <ipc/completion.h>
#include <rtthread.h>
#include <stdlib.h>

static struct rt_completion _prod_completion;
static struct rt_completion _cons_completion;
static int _test_data = 0;
static rt_atomic_t _progress_counter;
static struct rt_semaphore _thr_exit_sem;

static void done_safely(struct rt_completion *completion)
{
    rt_err_t error;

    /* Signal completion */
    error = rt_completion_wakeup(completion);

    /* try again if failed to produce */
    if (error == -RT_EEMPTY)
    {
        rt_thread_yield();
    }
    else if (error)
    {
        uassert_false(0);
        rt_thread_delete(rt_thread_self());
    }
}

static void wait_safely(struct rt_completion *completion)
{
    rt_err_t error;
    do
    {
        error = rt_completion_wait_flags(completion, RT_WAITING_FOREVER,
                                         RT_INTERRUPTIBLE);
        if (error)
        {
            uassert_true(error == -RT_EINTR);
            rt_thread_yield();
        }
        else
        {
            break;
        }
    } while (1);
}

static void producer_thread_entry(void *parameter)
{
    for (size_t i = 0; i < TEST_LOOP_TIMES; i++)
    {
        /* Produce data */
        _test_data++;

        /* notify consumer */
        done_safely(&_prod_completion);

        /* Delay before producing next data */
        rt_thread_delay(TEST_LATENCY_TICK);

        /* sync with consumer */
        wait_safely(&_cons_completion);
    }

    rt_sem_release(&_thr_exit_sem);
}

static void _wait_until_edge(void)
{
    rt_tick_t entry_level, current;
    rt_base_t random_latency;

    entry_level = rt_tick_get();
    do
    {
        current = rt_tick_get();
    } while (current == entry_level);

    /* give a random latency for test */
    random_latency = rand();
    entry_level = current;
    for (size_t i = 0; i < random_latency; i++)
    {
        current = rt_tick_get();
        if (current != entry_level) break;
    }
}

static void consumer_thread_entry(void *parameter)
{
    int local_test_data = 0;

    rt_thread_startup(parameter);

    for (size_t i = 0; i < TEST_LOOP_TIMES; i++)
    {
        /* add more random case for test */
        _wait_until_edge();

        /* Wait for data update */
        wait_safely(&_prod_completion);

        /* Consume data */
        if (local_test_data + 1 != _test_data)
        {
            LOG_I("local test data is %d, shared test data is %d",
                  local_test_data, _test_data);
            uassert_true(0);
        }
        else if (rt_atomic_add(&_progress_counter, 1) % TEST_PROGRESS_ON == 0)
        {
            uassert_true(1);
        }

        local_test_data = _test_data;
        done_safely(&_cons_completion);
    }

    rt_sem_release(&_thr_exit_sem);
}

static void testcase(void)
{
    /* Initialize completion object */
    rt_completion_init(&_prod_completion);
    rt_completion_init(&_cons_completion);

    /* Create producer and consumer threads */
    rt_thread_t producer_thread =
        rt_thread_create("producer", producer_thread_entry, RT_NULL,
                         UTEST_THR_STACK_SIZE, UTEST_THR_PRIORITY, 100);
    rt_thread_t consumer_thread =
        rt_thread_create("consumer", consumer_thread_entry, producer_thread,
                         UTEST_THR_STACK_SIZE, UTEST_THR_PRIORITY, 100);
    uassert_true(producer_thread != RT_NULL);
    uassert_true(consumer_thread != RT_NULL);

    LOG_I("Summary:\n"
          "\tTest times: %ds(%d)",
          TEST_LOOP_TIMES / RT_TICK_PER_SECOND, TEST_LOOP_TIMES);

    rt_thread_startup(consumer_thread);

    for (size_t i = 0; i < 2; i++)
    {
        rt_sem_take(&_thr_exit_sem, RT_WAITING_FOREVER);
    }

#if defined(RT_USING_HOOK) && defined(RT_HOOK_USING_FUNC_PTR)
    _UTEST_UNIT_RUN(_hook_testcase);
#endif
}

#if defined(RT_USING_HOOK) && defined(RT_HOOK_USING_FUNC_PTR)
static struct rt_completion _hook_completion;
static rt_thread_t _hook_waiter;
static void (*_old_suspend_hook)(rt_thread_t thread);
static void (*_old_resume_hook)(rt_thread_t thread);
static rt_atomic_t _hook_suspend_calls;
static rt_atomic_t _hook_resume_calls;
static rt_atomic_t _hook_wait_result;

static void _count_suspend_hook(rt_thread_t thread)
{
    if (thread == _hook_waiter)
    {
        rt_atomic_add(&_hook_suspend_calls, 1);
    }
}

static void _count_resume_hook(rt_thread_t thread)
{
    if (thread == _hook_waiter)
    {
        rt_atomic_add(&_hook_resume_calls, 1);
    }
}

static void _hook_waiter_entry(void *parameter)
{
    rt_err_t error;

    (void)parameter;
    error = rt_completion_wait_flags(&_hook_completion,
                                     rt_tick_from_millisecond(1000),
                                     RT_INTERRUPTIBLE);
    rt_atomic_store(&_hook_wait_result, error);
    rt_sem_release(&_thr_exit_sem);
}

static void _hook_restore(void)
{
    /* Do not overwrite a hook installed concurrently after our check. */
    if (rt_thread_suspend_hook == _count_suspend_hook)
    {
        rt_thread_suspend_sethook(_old_suspend_hook);
    }
    if (rt_thread_resume_hook == _count_resume_hook)
    {
        rt_thread_resume_sethook(_old_resume_hook);
    }
}

static void _hook_testcase(void)
{
    rt_thread_t waiter;
    rt_err_t wakeup_result = -RT_ERROR;
    rt_err_t wait_result = -RT_ERROR;
    rt_err_t exit_err;
    rt_tick_t start_tick;
    rt_tick_t timeout_ticks = rt_tick_from_millisecond(500);

    /* These hooks are process-wide; leave any external registration intact. */
    if (rt_thread_suspend_hook != RT_NULL ||
        rt_thread_resume_hook != RT_NULL)
    {
        LOG_I("completion hook test skipped: hooks already registered");
        return;
    }

    rt_completion_init(&_hook_completion);
    _hook_waiter = RT_NULL;
    rt_atomic_store(&_hook_suspend_calls, 0);
    rt_atomic_store(&_hook_resume_calls, 0);
    rt_atomic_store(&_hook_wait_result, -RT_ERROR);

    _old_suspend_hook = rt_thread_suspend_hook;
    _old_resume_hook = rt_thread_resume_hook;
    rt_thread_suspend_sethook(_count_suspend_hook);
    rt_thread_resume_sethook(_count_resume_hook);

    waiter = rt_thread_create("comp_hook", _hook_waiter_entry, RT_NULL,
                              UTEST_THR_STACK_SIZE, UTEST_THR_PRIORITY, 100);
    _hook_waiter = waiter;
    if (waiter == RT_NULL)
    {
        _hook_restore();
        _hook_waiter = RT_NULL;
        uassert_not_null(waiter);
        return;
    }

    rt_thread_startup(waiter);

    /* startup() resumes the waiter; exclude that notification from the test. */
    rt_atomic_store(&_hook_resume_calls, 0);

    start_tick = rt_tick_get();
    while (rt_atomic_load(&_hook_suspend_calls) != 1 &&
           (rt_uint32_t)(rt_tick_get() - start_tick) < timeout_ticks)
    {
        rt_thread_mdelay(1);
    }

    if (rt_atomic_load(&_hook_suspend_calls) == 1)
    {
        wakeup_result = rt_completion_wakeup(&_hook_completion);
    }

    /* Release a waiter that did not suspend in time before joining it. */
    if (wakeup_result != RT_EOK)
    {
        rt_completion_wakeup(&_hook_completion);
    }

    exit_err = rt_sem_take(&_thr_exit_sem, rt_tick_from_millisecond(2000));
    if (exit_err == RT_EOK)
    {
        /* Let the natural return path finish before the semaphore is detached. */
        rt_thread_mdelay(1);
    }
    else
    {
        /*
         * Join the waiter before cleanup detaches the shared semaphore. Its
         * finite completion wait guarantees the final release.
         */
        rt_sem_take(&_thr_exit_sem, RT_WAITING_FOREVER);
    }
    wait_result = rt_atomic_load(&_hook_wait_result);

    _hook_restore();
    _hook_waiter = RT_NULL;

    uassert_int_equal(wakeup_result, RT_EOK);
    uassert_int_equal(wait_result, RT_EOK);
    uassert_int_equal(exit_err, RT_EOK);
    uassert_int_equal(rt_atomic_load(&_hook_suspend_calls), 1);
    uassert_int_equal(rt_atomic_load(&_hook_resume_calls), 1);
}
#endif /* RT_USING_HOOK && RT_HOOK_USING_FUNC_PTR */

static rt_err_t utest_tc_init(void)
{
    _test_data = 0;
    _progress_counter = 0;
    rt_sem_init(&_thr_exit_sem, "test", 0, RT_IPC_FLAG_PRIO);
    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    rt_sem_detach(&_thr_exit_sem);
    return RT_EOK;
}

UTEST_TC_EXPORT(testcase, "components.drivers.ipc.rt_completion_basic",
                utest_tc_init, utest_tc_cleanup, 10);
