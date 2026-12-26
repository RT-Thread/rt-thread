/*
 * Copyright (c) 2006-2021, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2021-09-08     liukang     the first version
 * 2023-09-15     xqyjlj       change stack size in cpu64
 * 2025-11-16     ChuanN-sudo  add standardized utest documentation block
 */

/**
 * Test Case Name: IPC Mailbox Test
 *
 * Test Objectives:
 * - Validate mailbox core functionality under different scheduling policies and allocation methods.
 * - Test comprehensive mailbox operations including send, receive, send-wait, and urgent delivery.
 * - Test core APIs:
 *      - rt_mb_init(), rt_mb_detach(), rt_mb_create(), rt_mb_delete(),
 *      - rt_mb_send(), rt_mb_send_wait(), rt_mb_urgent(), rt_mb_recv().
 *
 * Test Scenarios:
 * - Static mailbox initialization and detachment with FIFO and PRIO scheduling.
 * - Dynamic mailbox creation and deletion with FIFO and PRIO scheduling.
 * - Multi-threaded communication using normal send, timed send-wait, and urgent messages in FIFO mode.
 * - Thread coordination using completion flags to validate test sequence execution.
 *
 * Verification Metrics:
 * - All mailbox initialization and creation operations return RT_EOK status.
 * - Mailbox detachment and deletion operations complete successfully without resource leaks.
 * - Sent messages are correctly received with preserved content integrity.
 * - Send-wait operations are verified to respect specified timeout values.
 * - No memory corruption or race conditions during concurrent mailbox access.
 *
 * Dependencies:
 * - Hardware requirements: QEMU emulator or any hardware platform that supports RT-Thread.
 * - Software configuration:
 *     - RT_USING_UTEST must be enabled (select "RT-Thread Utestcases" in menuconfig).
 *     - RT_UTEST_MAILBOX must be enabled (enable via: RT-Thread Utestcases -> Kernel Core -> Mailbox Test).
 * - Environmental Assumptions: System scheduler working normally.
 *
 * Expected Results:
 * - Final output: "[ PASSED ] [ result ] testcase (core.ipc_mailbox)"
 * - No memory leaks or race condition detections in logs
 * - No assertions triggered during test execution
 */

#include <rtthread.h>
#include "utest.h"
#include <stdlib.h>

#define THREAD_STACKSIZE UTEST_THR_STACK_SIZE

static struct rt_mailbox test_static_mb;
static char mb_pool[128];

static rt_mailbox_t test_dynamic_mb;

static uint8_t static_mb_recv_thread_finish, static_mb_send_thread_finish;
static uint8_t dynamic_mb_recv_thread_finish, dynamic_mb_send_thread_finish;

rt_align(RT_ALIGN_SIZE) static char thread1_stack[UTEST_THR_STACK_SIZE];
static struct rt_thread thread1;

rt_align(RT_ALIGN_SIZE) static char thread2_stack[UTEST_THR_STACK_SIZE];
static struct rt_thread thread2;

#define THREAD_PRIORITY  9
#define THREAD_TIMESLICE 5

static rt_thread_t mb_send = RT_NULL;
static rt_thread_t mb_recv = RT_NULL;

static rt_uint8_t mb_send_str1[] = "this is first mail!";
static rt_uint8_t mb_send_str2[] = "this is second mail!";
static rt_uint8_t mb_send_str3[] = "this is thirdy mail!";

static rt_uint8_t *mb_recv_str1;
static rt_uint8_t *mb_recv_str2;
static rt_uint8_t *mb_recv_str3;

static void test_mailbox_init(void)
{
    rt_err_t result;

    result = rt_mb_init(&test_static_mb, "mbt", &mb_pool[0], sizeof(mb_pool) / 4, RT_IPC_FLAG_FIFO);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }
    result = rt_mb_detach(&test_static_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    result = rt_mb_init(&test_static_mb, "mbt", &mb_pool[0], sizeof(mb_pool) / 4, RT_IPC_FLAG_PRIO);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    result = rt_mb_detach(&test_static_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    uassert_true(1);
}

static void test_mailbox_deatch(void)
{
    rt_err_t result;

    result = rt_mb_init(&test_static_mb, "mbt", &mb_pool[0], sizeof(mb_pool) / 4, RT_IPC_FLAG_FIFO);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }
    result = rt_mb_detach(&test_static_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    result = rt_mb_init(&test_static_mb, "mbt", &mb_pool[0], sizeof(mb_pool) / 4, RT_IPC_FLAG_PRIO);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }
    result = rt_mb_detach(&test_static_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    uassert_true(1);
}

static void test_mailbox_create(void)
{
    rt_err_t result;

    test_dynamic_mb = rt_mb_create("test_dynamic_mb", sizeof(mb_pool) / 4, RT_IPC_FLAG_FIFO);
    if (test_dynamic_mb == RT_NULL)
    {
        uassert_false(1);
    }
    result = rt_mb_delete(test_dynamic_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    test_dynamic_mb = rt_mb_create("test_dynamic_mb", sizeof(mb_pool) / 4, RT_IPC_FLAG_PRIO);
    if (test_dynamic_mb == RT_NULL)
    {
        uassert_false(1);
    }
    result = rt_mb_delete(test_dynamic_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    uassert_true(1);
}

static void test_mailbox_delete(void)
{
    rt_err_t result;

    test_dynamic_mb = rt_mb_create("test_dynamic_mb", sizeof(mb_pool) / 4, RT_IPC_FLAG_FIFO);
    if (test_dynamic_mb == RT_NULL)
    {
        uassert_false(1);
    }
    result = rt_mb_delete(test_dynamic_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    test_dynamic_mb = rt_mb_create("test_dynamic_mb", sizeof(mb_pool) / 4, RT_IPC_FLAG_PRIO);
    if (test_dynamic_mb == RT_NULL)
    {
        uassert_false(1);
    }
    result = rt_mb_delete(test_dynamic_mb);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    uassert_true(1);
}

static void thread2_send_static_mb(void *arg)
{
    rt_err_t res = RT_EOK;

    res = rt_mb_send(&test_static_mb, (rt_ubase_t)&mb_send_str1);
    if (res != RT_EOK)
    {
        uassert_false(1);
    }
    rt_thread_mdelay(100);

    res = rt_mb_send_wait(&test_static_mb, (rt_ubase_t)&mb_send_str2, 10);
    if (res != RT_EOK)
    {
        uassert_false(1);
    }
    rt_thread_mdelay(100);

    res = rt_mb_urgent(&test_static_mb, (rt_ubase_t)&mb_send_str3);
    if (res != RT_EOK)
    {
        uassert_false(1);
    }

    static_mb_send_thread_finish = 1;
}

static void thread1_recv_static_mb(void *arg)
{
    rt_err_t result = RT_EOK;

    result = rt_mb_recv(&test_static_mb, (rt_ubase_t *)&mb_recv_str1, RT_WAITING_FOREVER);
    if (result != RT_EOK || rt_strcmp((const char *)mb_recv_str1, (const char *)mb_send_str1) != 0)
    {
        uassert_false(1);
    }

    result = rt_mb_recv(&test_static_mb, (rt_ubase_t *)&mb_recv_str2, RT_WAITING_FOREVER);
    if (result != RT_EOK || rt_strcmp((const char *)mb_recv_str2, (const char *)mb_send_str2) != 0)
    {
        uassert_false(1);
    }

    result = rt_mb_recv(&test_static_mb, (rt_ubase_t *)&mb_recv_str3, RT_WAITING_FOREVER);
    if (result != RT_EOK || rt_strcmp((const char *)mb_recv_str3, (const char *)mb_send_str3) != 0)
    {
        uassert_false(1);
    }

    static_mb_recv_thread_finish = 1;
}

static void test_static_mailbox_send_recv(void)
{
    rt_err_t result;

    result = rt_mb_init(&test_static_mb, "mbt", &mb_pool[0], sizeof(mb_pool) / 4, RT_IPC_FLAG_FIFO);
    if (result != RT_EOK)
    {
        uassert_false(1);
    }

    rt_thread_init(&thread1,
                   "thread1",
                   thread1_recv_static_mb,
                   RT_NULL,
                   &thread1_stack[0],
                   sizeof(thread1_stack),
                   THREAD_PRIORITY - 1, THREAD_TIMESLICE);
    rt_thread_startup(&thread1);

    rt_thread_init(&thread2,
                   "thread2",
                   thread2_send_static_mb,
                   RT_NULL,
                   &thread2_stack[0],
                   sizeof(thread2_stack),
                   THREAD_PRIORITY, THREAD_TIMESLICE);
    rt_thread_startup(&thread2);

    while (static_mb_recv_thread_finish != 1 || static_mb_send_thread_finish != 1)
    {
        rt_thread_delay(1);
    }

    if (rt_mb_detach(&test_static_mb) != RT_EOK)
    {
        uassert_false(1);
    }

    uassert_true(1);
}

static void thread4_send_dynamic_mb(void *arg)
{
    rt_err_t res = RT_EOK;

    res = rt_mb_send(test_dynamic_mb, (rt_ubase_t)&mb_send_str1);
    if (res != RT_EOK)
    {
        uassert_false(1);
    }
    rt_thread_mdelay(100);

    res = rt_mb_send_wait(test_dynamic_mb, (rt_ubase_t)&mb_send_str2, 10);
    if (res != RT_EOK)
    {
        uassert_false(1);
    }
    rt_thread_mdelay(100);

    res = rt_mb_urgent(test_dynamic_mb, (rt_ubase_t)&mb_send_str3);
    if (res != RT_EOK)
    {
        uassert_false(1);
    }

    dynamic_mb_send_thread_finish = 1;
}

static void thread3_recv_dynamic_mb(void *arg)
{
    rt_err_t result = RT_EOK;

    result = rt_mb_recv(test_dynamic_mb, (rt_ubase_t *)&mb_recv_str1, RT_WAITING_FOREVER);
    if (result != RT_EOK || rt_strcmp((const char *)mb_recv_str1, (const char *)mb_send_str1) != 0)
    {
        uassert_false(1);
    }

    result = rt_mb_recv(test_dynamic_mb, (rt_ubase_t *)&mb_recv_str2, RT_WAITING_FOREVER);
    if (result != RT_EOK || rt_strcmp((const char *)mb_recv_str2, (const char *)mb_send_str2) != 0)
    {
        uassert_false(1);
    }

    result = rt_mb_recv(test_dynamic_mb, (rt_ubase_t *)&mb_recv_str3, RT_WAITING_FOREVER);
    if (result != RT_EOK || rt_strcmp((const char *)mb_recv_str3, (const char *)mb_send_str3) != 0)
    {
        uassert_false(1);
    }

    dynamic_mb_recv_thread_finish = 1;
}

static void test_dynamic_mailbox_send_recv(void)
{
    test_dynamic_mb = rt_mb_create("mbt", sizeof(mb_pool) / 4, RT_IPC_FLAG_FIFO);
    if (test_dynamic_mb == RT_NULL)
    {
        uassert_false(1);
    }

    mb_recv = rt_thread_create("mb_recv_thread",
                               thread3_recv_dynamic_mb,
                               RT_NULL,
                               UTEST_THR_STACK_SIZE,
                               THREAD_PRIORITY - 1,
                               THREAD_TIMESLICE);
    if (mb_recv == RT_NULL)
    {
        uassert_false(1);
    }
    rt_thread_startup(mb_recv);

    mb_send = rt_thread_create("mb_send_thread",
                               thread4_send_dynamic_mb,
                               RT_NULL,
                               UTEST_THR_STACK_SIZE,
                               THREAD_PRIORITY - 1,
                               THREAD_TIMESLICE);
    if (mb_send == RT_NULL)
    {
        uassert_false(1);
    }
    rt_thread_startup(mb_send);

    while (dynamic_mb_recv_thread_finish != 1 || dynamic_mb_send_thread_finish != 1)
    {
        rt_thread_delay(1);
    }

    if (rt_mb_delete(test_dynamic_mb) != RT_EOK)
    {
        uassert_false(1);
    }

    uassert_true(1);
}

struct mb_delete_ctx
{
    rt_mailbox_t mb;
    rt_sem_t done;
    rt_bool_t send;
};

static struct rt_thread mb_delete_thread;
static rt_align(RT_ALIGN_SIZE) rt_uint8_t mb_delete_stack[UTEST_THR_STACK_SIZE];
static struct mb_delete_ctx mb_delete_ctx;
static struct rt_semaphore mb_delete_done;
static rt_bool_t mb_delete_pending;
static int mb_delete_before;

static rt_bool_t mb_delete_reclaim(void)
{
    if (!mb_delete_pending)
    {
        return RT_TRUE;
    }
    if (rt_sem_take(&mb_delete_done, rt_tick_from_millisecond(1000)) != RT_EOK)
    {
        return RT_FALSE;
    }
    mb_delete_pending = RT_FALSE;
    uassert_int_equal(rt_object_get_type((rt_object_t)&mb_delete_thread),
                      RT_Object_Class_Null);
    uassert_int_equal(rt_mb_delete(mb_delete_ctx.mb), RT_EOK);
    uassert_int_equal(rt_object_get_length(RT_Object_Class_MailBox), mb_delete_before);
    rt_sem_detach(&mb_delete_done);
    return RT_TRUE;
}

static void mb_delete_cleanup(struct rt_thread *tid)
{
    RT_UNUSED(tid);
    rt_sem_release(&mb_delete_done);
}

static void mb_delete_entry(void *parameter)
{
    struct mb_delete_ctx *ctx = parameter;

    if (ctx->send)
    {
        rt_mb_send_wait(ctx->mb, 2, RT_WAITING_FOREVER);
    }
    else
    {
        rt_ubase_t value;
        rt_mb_recv(ctx->mb, &value, RT_WAITING_FOREVER);
    }
}

static void test_mailbox_deleted_waiter(void)
{
    rt_err_t ret;
    rt_bool_t suspended;
    int i;
    int before;
    int iteration;

    if (!mb_delete_reclaim())
    {
        uassert_true(RT_FALSE);
        return;
    }

    for (iteration = 0; iteration < 2; iteration++)
    {
        before = rt_object_get_length(RT_Object_Class_MailBox);
        mb_delete_ctx.mb = rt_mb_create("mbdel", 1, RT_IPC_FLAG_FIFO);
        mb_delete_ctx.send = (iteration == 1);
        uassert_not_null(mb_delete_ctx.mb);
        if (mb_delete_ctx.mb == RT_NULL)
        {
            return;
        }
        if (mb_delete_ctx.send)
        {
            uassert_int_equal(rt_mb_send(mb_delete_ctx.mb, 1), RT_EOK);
        }

        rt_sem_init(&mb_delete_done, "mbdone", 0, RT_IPC_FLAG_FIFO);
        ret = rt_thread_init(&mb_delete_thread, "mbdel", mb_delete_entry,
                             &mb_delete_ctx, mb_delete_stack,
                             sizeof(mb_delete_stack), 20, 5);
        uassert_int_equal(ret, RT_EOK);
        if (ret != RT_EOK)
        {
            rt_sem_detach(&mb_delete_done);
            rt_mb_delete(mb_delete_ctx.mb);
            return;
        }
        mb_delete_thread.cleanup = mb_delete_cleanup;
        rt_thread_startup(&mb_delete_thread);

        suspended = RT_FALSE;
        for (i = 0; i < 100; i++)
        {
            if (RT_SCHED_CTX(&mb_delete_thread).stat & RT_THREAD_SUSPEND_MASK)
            {
                rt_thread_mdelay(1);
                if (RT_SCHED_CTX(&mb_delete_thread).stat & RT_THREAD_SUSPEND_MASK)
                {
                    suspended = RT_TRUE;
                    break;
                }
            }
            rt_thread_mdelay(1);
        }
        uassert_true(suspended);
        if (!suspended)
        {
            if (rt_thread_detach(&mb_delete_thread) == RT_EOK)
            {
                mb_delete_before = before;
                mb_delete_pending = RT_TRUE;
            }
            else
            {
                rt_sem_detach(&mb_delete_done);
                rt_mb_delete(mb_delete_ctx.mb);
            }
            return;
        }

        uassert_int_equal(rt_thread_detach(&mb_delete_thread), RT_EOK);
        ret = rt_sem_take(&mb_delete_done, rt_tick_from_millisecond(1000));
        if (ret != RT_EOK)
        {
            uassert_int_equal(ret, RT_EOK);
            mb_delete_before = before;
            mb_delete_pending = RT_TRUE;
            return;
        }
        uassert_int_equal(rt_mb_delete(mb_delete_ctx.mb), RT_EOK);
        uassert_int_equal(rt_object_get_length(RT_Object_Class_MailBox), before);
        rt_sem_detach(&mb_delete_done);
    }
}

static void test_mailbox_guard_return(void)
{
    rt_mailbox_t mb = rt_mb_create("mbguard", 1, RT_IPC_FLAG_FIFO);
    rt_thread_cleanup_t cleanup = rt_thread_self()->cleanup;
    rt_ubase_t value;

    uassert_not_null(mb);
    if (mb == RT_NULL)
    {
        return;
    }
    /* ISR admission must keep irq_users balanced without replacing cleanup. */
    rt_interrupt_enter();
    uassert_int_equal(rt_mb_send(mb, 42), RT_EOK);
    rt_interrupt_leave();
    uassert_true(rt_thread_self()->cleanup == cleanup);
    uassert_int_equal(rt_atomic_load(&mb->lifetime.ref_count), 1);
#if defined(RT_USING_HEAP) && defined(RT_USING_SMP)
    uassert_int_equal(rt_atomic_load(&mb->lifetime.irq_users), 0);
#endif
    uassert_int_equal(rt_mb_recv(mb, &value, RT_WAITING_NO), RT_EOK);
    uassert_int_equal(value, 42);
    uassert_int_equal(rt_mb_recv(mb, &value, RT_WAITING_NO), -RT_ETIMEOUT);
    uassert_true(rt_thread_self()->cleanup == cleanup);
    uassert_int_equal(rt_atomic_load(&mb->lifetime.ref_count), 1);
    uassert_int_equal(rt_mb_delete(mb), RT_EOK);
}

static rt_err_t utest_tc_init(void)
{
    /* This testcase may be run more than once in a single boot. The finish
     * flags are set by the worker threads and read by the test body, so they
     * must be cleared before every run. Otherwise the second run would skip
     * the wait loop, detach/delete the mailbox while the worker threads are
     * still blocked in rt_mb_recv(), and those threads would then use an
     * already detached mailbox. */
    static_mb_recv_thread_finish = 0;
    static_mb_send_thread_finish = 0;
    dynamic_mb_recv_thread_finish = 0;
    dynamic_mb_send_thread_finish = 0;

    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    (void)mb_delete_reclaim();
    return RT_EOK;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(test_mailbox_init);
    UTEST_UNIT_RUN(test_mailbox_deatch);
    UTEST_UNIT_RUN(test_mailbox_create);
    UTEST_UNIT_RUN(test_mailbox_delete);
    UTEST_UNIT_RUN(test_static_mailbox_send_recv);
    UTEST_UNIT_RUN(test_dynamic_mailbox_send_recv);
    UTEST_UNIT_RUN(test_mailbox_deleted_waiter);
    UTEST_UNIT_RUN(test_mailbox_guard_return);
}
UTEST_TC_EXPORT(testcase, "core.ipc_mailbox", utest_tc_init, utest_tc_cleanup, 60);
