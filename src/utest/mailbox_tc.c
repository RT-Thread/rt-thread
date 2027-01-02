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

#define __RT_KERNEL_SOURCE__
#include <rtthread.h>
#ifdef RT_USING_SMP
#include <rthw.h>
#endif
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

static struct rt_mailbox handoff_mb;
static rt_ubase_t handoff_mb_pool[1];
static rt_err_t handoff_mb_result;
rt_align(RT_ALIGN_SIZE) static char handoff_mb_stack[UTEST_THR_STACK_SIZE];
static struct rt_thread handoff_mb_thread;

static void _mb_handoff_waiter(void *param)
{
    rt_ubase_t value = 0;

    handoff_mb_result = rt_mb_recv((rt_mailbox_t)param, &value, 5);
}

static rt_bool_t _mb_handoff_waiter_blocked(rt_mailbox_t mb)
{
    int wait;

    for (wait = 0; wait < 200; wait++)
    {
        if (!rt_list_isempty(&(mb->parent.suspend_thread)))
        {
            return RT_TRUE;
        }

        rt_thread_mdelay(1);
    }

    return RT_FALSE;
}

static void _mb_handoff_delete_case(rt_bool_t detach)
{
    rt_err_t ret;
    rt_base_t critical;
    rt_mailbox_t mb;

    if (detach)
    {
        ret = rt_mb_init(&handoff_mb, "mbh", handoff_mb_pool, 1, RT_IPC_FLAG_FIFO);
        uassert_true(ret == RT_EOK);
        mb = &handoff_mb;
    }
    else
    {
        mb = rt_mb_create("mbh", 1, RT_IPC_FLAG_FIFO);
        uassert_true(mb != RT_NULL);
    }

    handoff_mb_result = RT_EOK;

    ret = rt_thread_init(&handoff_mb_thread, "mb_handoff", _mb_handoff_waiter, mb,
                         handoff_mb_stack, sizeof(handoff_mb_stack), 24, 20);
    uassert_true(ret == RT_EOK);
#ifdef RT_USING_SMP
    rt_thread_control(&handoff_mb_thread, RT_THREAD_CTRL_BIND_CPU, (void *)0);
#endif
    ret = rt_thread_startup(&handoff_mb_thread);
    uassert_true(ret == RT_EOK);

    uassert_true(_mb_handoff_waiter_blocked(mb));

    critical = rt_enter_critical();
    ret = rt_mb_send(mb, 0x1234);
    rt_exit_critical_safe(critical);
    uassert_true(ret == RT_EOK);
    ret = detach ? rt_mb_detach(mb) : rt_mb_delete(mb);
    uassert_true(ret == RT_EOK);

    rt_thread_mdelay(20);

    uassert_int_equal(handoff_mb_result, -RT_ERROR);
}

static void test_mb_handoff_delete_after_wakeup(void)
{
    _mb_handoff_delete_case(RT_FALSE);
}

static void test_mb_handoff_detach_after_wakeup(void)
{
    _mb_handoff_delete_case(RT_TRUE);
}

#define MB_HANDOFF_FLOOD_COUNT 65

static struct rt_mailbox mb_flood;
static char mb_flood_pool[MB_HANDOFF_FLOOD_COUNT * sizeof(rt_ubase_t)];
static rt_uint32_t mb_flood_value[MB_HANDOFF_FLOOD_COUNT];
static rt_bool_t mb_flood_done[MB_HANDOFF_FLOOD_COUNT];
static int mb_flood_expect[MB_HANDOFF_FLOOD_COUNT];
static rt_err_t mb_flood_thief;
static struct rt_semaphore mb_flood_go;

static void _mb_flood_receiver(void *param)
{
    rt_ubase_t value = 0;
    int idx = (int)(rt_ubase_t)param;

    if (rt_mb_recv(&mb_flood, &value, RT_WAITING_FOREVER) == RT_EOK)
    {
        mb_flood_value[idx] = (rt_uint32_t)value;
    }
    mb_flood_done[idx] = RT_TRUE;
}

static void _mb_flood_thief(void *param)
{
    rt_ubase_t value = 0;

    RT_UNUSED(param);
    rt_sem_take(&mb_flood_go, RT_WAITING_FOREVER);
    mb_flood_thief = rt_mb_recv(&mb_flood, &value, RT_WAITING_NO);
}

static int _mb_suspend_count(struct rt_mailbox *mb)
{
    rt_list_t *node;
    int count = 0;

    for (node = mb->parent.suspend_thread.next;
         node != &mb->parent.suspend_thread;
         node = node->next)
    {
        count++;
    }

    return count;
}

static void test_mb_handoff_flood_fifo(void)
{
    rt_err_t ret;
    rt_thread_t thread;
    rt_base_t critical;
    rt_list_t *node;
    int wait;
    int i;

    for (i = 0; i < MB_HANDOFF_FLOOD_COUNT; i++)
    {
        mb_flood_done[i] = RT_FALSE;
    }
    mb_flood_thief = RT_EOK;

    ret = rt_sem_init(&mb_flood_go, "mbf_go", 0, RT_IPC_FLAG_FIFO);
    uassert_true(ret == RT_EOK);
    ret = rt_mb_init(&mb_flood, "mbf", mb_flood_pool, MB_HANDOFF_FLOOD_COUNT,
                     RT_IPC_FLAG_FIFO);
    uassert_true(ret == RT_EOK);

    for (i = 0; i < MB_HANDOFF_FLOOD_COUNT; i++)
    {
        thread = rt_thread_create("mbf_r", _mb_flood_receiver,
                                  (void *)(rt_ubase_t)i,
                                  UTEST_THR_STACK_SIZE, 24, 20);
        uassert_true(thread != RT_NULL);
        thread->user_data = (rt_ubase_t)i;
        rt_thread_startup(thread);
    }

    for (wait = 0; wait < 200; wait++)
    {
        if (_mb_suspend_count(&mb_flood) >= MB_HANDOFF_FLOOD_COUNT)
        {
            break;
        }
        rt_thread_mdelay(1);
    }
    uassert_int_equal(_mb_suspend_count(&mb_flood), MB_HANDOFF_FLOOD_COUNT);

    for (i = 0, node = mb_flood.parent.suspend_thread.next;
         node != &mb_flood.parent.suspend_thread && i < MB_HANDOFF_FLOOD_COUNT;
         node = node->next, i++)
    {
        mb_flood_expect[i] = (int)RT_THREAD_LIST_NODE_ENTRY(node)->user_data;
    }
    uassert_int_equal(i, MB_HANDOFF_FLOOD_COUNT);

    thread = rt_thread_create("mbf_t", _mb_flood_thief, RT_NULL,
                              UTEST_THR_STACK_SIZE, 15, 20);
    uassert_true(thread != RT_NULL);
    rt_thread_startup(thread);
    rt_thread_mdelay(10);

    critical = rt_enter_critical();
    for (i = 0; i < MB_HANDOFF_FLOOD_COUNT; i++)
    {
        ret = rt_mb_send(&mb_flood, (rt_ubase_t)(i + 1));
        if (ret != RT_EOK)
        {
            break;
        }
    }
    rt_sem_release(&mb_flood_go);
    rt_exit_critical_safe(critical);
    uassert_int_equal(i, MB_HANDOFF_FLOOD_COUNT);

    for (wait = 0; wait < 200; wait++)
    {
        if (mb_flood_thief != RT_EOK)
        {
            break;
        }
        rt_thread_mdelay(1);
    }
    uassert_int_equal(mb_flood_thief, -RT_ETIMEOUT);

    for (wait = 0; wait < 500; wait++)
    {
        rt_bool_t done = RT_TRUE;

        for (i = 0; i < MB_HANDOFF_FLOOD_COUNT; i++)
        {
            if (!mb_flood_done[i])
            {
                done = RT_FALSE;
                break;
            }
        }
        if (done)
        {
            break;
        }
        rt_thread_mdelay(1);
    }

    for (i = 0; i < MB_HANDOFF_FLOOD_COUNT; i++)
    {
        uassert_true(mb_flood_done[i]);
        uassert_int_equal(mb_flood_value[mb_flood_expect[i]], (rt_uint32_t)(i + 1));
    }

    ret = rt_mb_detach(&mb_flood);
    uassert_true(ret == RT_EOK);
    rt_sem_detach(&mb_flood_go);
}

static rt_err_t mb_tx_handoff_result;
static rt_ubase_t mb_tx_handoff_value;
rt_align(RT_ALIGN_SIZE) static char mb_tx_handoff_stack[UTEST_THR_STACK_SIZE];
static struct rt_thread mb_tx_handoff_thread;

static void _mb_tx_handoff_sender(void *param)
{
    mb_tx_handoff_result = rt_mb_send_wait((rt_mailbox_t)param, 0x5678,
                                           RT_WAITING_FOREVER);
}

static rt_bool_t _mb_sender_blocked(rt_mailbox_t mb)
{
    int wait;

    for (wait = 0; wait < 200; wait++)
    {
        if (!rt_list_isempty(&(mb->suspend_sender_thread)))
        {
            return RT_TRUE;
        }

        rt_thread_mdelay(1);
    }

    return RT_FALSE;
}

static void _mb_tx_handoff_delete_case(rt_bool_t detach)
{
    rt_err_t ret;
    rt_err_t recv_ret;
    rt_base_t critical;
    rt_mailbox_t mb;

    if (detach)
    {
        ret = rt_mb_init(&handoff_mb, "mbt", handoff_mb_pool, 1, RT_IPC_FLAG_FIFO);
        uassert_true(ret == RT_EOK);
        mb = &handoff_mb;
    }
    else
    {
        mb = rt_mb_create("mbt", 1, RT_IPC_FLAG_FIFO);
        uassert_true(mb != RT_NULL);
    }

    mb_tx_handoff_result = RT_EOK;
    ret = rt_mb_send(mb, 0x1111);
    uassert_true(ret == RT_EOK);

    ret = rt_thread_init(&mb_tx_handoff_thread, "mb_tx_hb", _mb_tx_handoff_sender, mb,
                         mb_tx_handoff_stack, sizeof(mb_tx_handoff_stack), 24, 20);
    uassert_true(ret == RT_EOK);
#ifdef RT_USING_SMP
    rt_thread_control(&mb_tx_handoff_thread, RT_THREAD_CTRL_BIND_CPU, (void *)0);
#endif
    ret = rt_thread_startup(&mb_tx_handoff_thread);
    uassert_true(ret == RT_EOK);

    uassert_true(_mb_sender_blocked(mb));

    critical = rt_enter_critical();
    recv_ret = rt_mb_recv(mb, &mb_tx_handoff_value, RT_WAITING_NO);
    rt_exit_critical_safe(critical);
    ret = detach ? rt_mb_detach(mb) : rt_mb_delete(mb);
    uassert_true(recv_ret == RT_EOK);
    uassert_true(ret == RT_EOK);

    rt_thread_mdelay(20);

    uassert_int_equal(mb_tx_handoff_result, -RT_ERROR);
}

static void test_mb_handoff_tx_delete_after_wakeup(void)
{
    _mb_tx_handoff_delete_case(RT_FALSE);
}

static void test_mb_handoff_tx_detach_after_wakeup(void)
{
    _mb_tx_handoff_delete_case(RT_TRUE);
}

static void _mb_exit_waiter(void *param)
{
    rt_ubase_t value;

    handoff_mb_result = rt_mb_recv(param, &value, RT_WAITING_FOREVER);
}

static void test_mb_handoff_cancel_one_slot(void)
{
    rt_mailbox_t mb = &handoff_mb;
    rt_ubase_t value = 0;
    rt_base_t critical;
    rt_err_t ret, full, closed;
    rt_uint16_t entry;
#ifdef RT_USING_SMP
    rt_thread_t self = rt_thread_self();
    int saved_cpu = RT_SCHED_CTX(self).bind_cpu;
    void *cpu = (void *)(rt_ubase_t)rt_hw_cpu_id();

    rt_thread_control(self, RT_THREAD_CTRL_BIND_CPU, cpu);
#endif

    uassert_int_equal(rt_mb_init(mb, "mbc", handoff_mb_pool, 1, RT_IPC_FLAG_FIFO), RT_EOK);
    uassert_int_equal(rt_thread_init(&handoff_mb_thread, "mb_crx", _mb_exit_waiter, mb,
                                     handoff_mb_stack, sizeof(handoff_mb_stack), 24, 20),
                      RT_EOK);
#ifdef RT_USING_SMP
    rt_thread_control(&handoff_mb_thread, RT_THREAD_CTRL_BIND_CPU, cpu);
#endif
    uassert_int_equal(rt_thread_startup(&handoff_mb_thread), RT_EOK);
    uassert_true(_mb_handoff_waiter_blocked(mb));

    critical = rt_enter_critical();
    ret = rt_mb_send(mb, 0x1234);
    entry = mb->entry;
    full = rt_mb_send(mb, 0x5678);
    closed = rt_thread_detach(&handoff_mb_thread);
    rt_exit_critical_safe(critical);
    uassert_int_equal(ret, RT_EOK);
    uassert_int_equal(entry, 0);
    uassert_int_equal(full, -RT_EFULL);
    uassert_int_equal(closed, RT_EOK);
    uassert_int_equal(mb->entry, 1);
    uassert_int_equal(rt_atomic_load(&mb->parent.in_flight), 0);
    uassert_int_equal(rt_mb_send(mb, 0x5678), -RT_EFULL);
    uassert_int_equal(rt_mb_recv(mb, &value, RT_WAITING_NO), RT_EOK);
    uassert_int_equal(value, 0x1234);

    uassert_int_equal(rt_mb_send(mb, 0x1111), RT_EOK);
    uassert_int_equal(rt_thread_init(&mb_tx_handoff_thread, "mb_ctx", _mb_tx_handoff_sender, mb,
                                     mb_tx_handoff_stack, sizeof(mb_tx_handoff_stack), 24, 20),
                      RT_EOK);
#ifdef RT_USING_SMP
    rt_thread_control(&mb_tx_handoff_thread, RT_THREAD_CTRL_BIND_CPU, cpu);
#endif
    uassert_int_equal(rt_thread_startup(&mb_tx_handoff_thread), RT_EOK);
    uassert_true(_mb_sender_blocked(mb));

    critical = rt_enter_critical();
    ret = rt_mb_recv(mb, &value, RT_WAITING_NO);
    entry = mb->entry;
    full = rt_mb_send(mb, 0x2222);
    closed = rt_thread_detach(&mb_tx_handoff_thread);
    rt_exit_critical_safe(critical);
    uassert_int_equal(ret, RT_EOK);
    uassert_int_equal(value, 0x1111);
    uassert_int_equal(entry, 0);
    uassert_int_equal(full, -RT_EFULL);
    uassert_int_equal(closed, RT_EOK);
    uassert_int_equal(mb->entry, 0);
    uassert_int_equal(rt_atomic_load(&mb->parent.in_flight), 0);
    uassert_int_equal(rt_mb_send(mb, 0x2222), RT_EOK);
    uassert_int_equal(rt_mb_send(mb, 0x3333), -RT_EFULL);
    uassert_int_equal(rt_mb_recv(mb, &value, RT_WAITING_NO), RT_EOK);
    uassert_int_equal(value, 0x2222);
    uassert_int_equal(rt_mb_recv(mb, &value, RT_WAITING_NO), -RT_ETIMEOUT);
    uassert_int_equal(rt_mb_detach(mb), RT_EOK);
    rt_thread_mdelay(20);
#ifdef RT_USING_SMP
    rt_thread_control(self, RT_THREAD_CTRL_BIND_CPU, (void *)(rt_ubase_t)saved_cpu);
#endif
}

#if defined(RT_USING_HOOK) && defined(RT_HOOK_USING_FUNC_PTR)
extern void (*rt_object_take_hook)(struct rt_object *object);

static rt_atomic_t mb_exit_at_hook;
static rt_atomic_t mb_exit_destroyed;
static rt_err_t mb_exit_destroy_result;
static struct rt_thread mb_exit_destroyer;
rt_align(RT_ALIGN_SIZE) static char mb_exit_destroy_stack[UTEST_THR_STACK_SIZE];

static void _mb_exit_take_hook(struct rt_object *object)
{
    if (rt_object_get_type(object) == RT_Object_Class_MailBox &&
        rt_thread_self() == &handoff_mb_thread)
    {
        /* The receiver has finished the handoff, but still holds its ref. */
        rt_thread_suspend(rt_thread_self());
        rt_atomic_store(&mb_exit_at_hook, 1);
        rt_schedule();
    }
}

static void _mb_exit_destroy(void *param)
{
    rt_mailbox_t mb = param;

    mb_exit_destroy_result = rt_object_is_systemobject(&mb->parent.parent)
                                 ? rt_mb_detach(mb)
                                 : rt_mb_delete(mb);
    rt_atomic_store(&mb_exit_destroyed, 1);
}

static void _mb_handoff_exit_case(rt_bool_t detach)
{
    rt_mailbox_t mb;
    rt_err_t ret;
    int wait;
    rt_bool_t draining = RT_FALSE;
    void (*saved_hook)(struct rt_object *object) = rt_object_take_hook;

    if (detach)
    {
        mb = &handoff_mb;
        ret = rt_mb_init(mb, "mb_fin", handoff_mb_pool, 1, RT_IPC_FLAG_FIFO);
        uassert_int_equal(ret, RT_EOK);
        if (ret != RT_EOK)
        {
            return;
        }
    }
    else
    {
        mb = rt_mb_create("mb_fin", 1, RT_IPC_FLAG_FIFO);
        uassert_true(mb != RT_NULL);
        if (mb == RT_NULL)
        {
            return;
        }
    }

    rt_atomic_store(&mb_exit_at_hook, 0);
    rt_atomic_store(&mb_exit_destroyed, 0);
    uassert_int_equal(rt_thread_init(&handoff_mb_thread, "mb_rx", _mb_exit_waiter, mb,
                                     handoff_mb_stack, sizeof(handoff_mb_stack), 24, 20),
                      RT_EOK);
    uassert_int_equal(rt_thread_init(&mb_exit_destroyer, "mb_del", _mb_exit_destroy, mb,
                                     mb_exit_destroy_stack, sizeof(mb_exit_destroy_stack), 0, 20),
                      RT_EOK);
#ifdef RT_USING_SMP
    /* Do not close the receiver until it has switched off this CPU. */
    void *cpu = (void *)(rt_ubase_t)rt_hw_cpu_id();
    rt_thread_control(&handoff_mb_thread, RT_THREAD_CTRL_BIND_CPU, cpu);
    rt_thread_control(&mb_exit_destroyer, RT_THREAD_CTRL_BIND_CPU, cpu);
#endif
    uassert_int_equal(rt_thread_startup(&handoff_mb_thread), RT_EOK);
    uassert_true(_mb_handoff_waiter_blocked(mb));
    rt_object_take_sethook(_mb_exit_take_hook);
    ret = rt_mb_send(mb, 0x1234);
    for (wait = 0; wait < 200 && !rt_atomic_load(&mb_exit_at_hook); wait++)
    {
        rt_thread_mdelay(1);
    }
    rt_object_take_sethook(saved_hook);
    uassert_int_equal(ret, RT_EOK);
    uassert_int_equal(rt_atomic_load(&mb_exit_at_hook), 1);
    uassert_int_equal(rt_atomic_load(&mb->parent.in_flight), 1);
    uassert_int_equal(rt_thread_startup(&mb_exit_destroyer), RT_EOK);
    for (wait = 0; wait < 200 && !rt_atomic_load(&mb_exit_destroyed); wait++)
    {
        rt_sched_lock_level_t level;

        rt_sched_lock(&level);
        draining = rt_sched_thread_is_suspended(&mb_exit_destroyer);
        rt_sched_unlock(level);
        if (draining)
        {
            break;
        }
        rt_thread_mdelay(1);
    }
    uassert_true(draining);
    uassert_int_equal(rt_atomic_load(&mb_exit_destroyed), 0);

    uassert_int_equal(rt_thread_detach(&handoff_mb_thread), RT_EOK);
    for (wait = 0; wait < 200 && !rt_atomic_load(&mb_exit_destroyed); wait++)
    {
        rt_thread_mdelay(1);
    }
    if (!rt_atomic_load(&mb_exit_destroyed))
    {
        /* A leaked reference must fail the test without stranding a thread. */
        rt_thread_detach(&mb_exit_destroyer);
        uassert_true(RT_FALSE);
    }
    else
    {
        uassert_int_equal(mb_exit_destroy_result, RT_EOK);
    }
    if (detach)
    {
        uassert_int_equal(rt_atomic_load(&mb->parent.in_flight), 0);
    }
    rt_thread_mdelay(20);
}

static void test_mb_handoff_exit_during_destroy(void)
{
    _mb_handoff_exit_case(RT_TRUE);
    _mb_handoff_exit_case(RT_FALSE);
}
#endif /* RT_USING_HOOK && RT_HOOK_USING_FUNC_PTR */

static struct rt_mailbox mb_fifo_order_mb;
static char mb_fifo_order_pool[8];
static rt_ubase_t mb_fifo_order_val[2];
static rt_bool_t mb_fifo_order_done;
static rt_err_t mb_fifo_order_result;
rt_align(RT_ALIGN_SIZE) static char mb_fifo_order_stack[UTEST_THR_STACK_SIZE];
static struct rt_thread mb_fifo_order_thread;

static void _mb_fifo_order_receiver(void *param)
{
    rt_ubase_t value = 0;

    RT_UNUSED(param);
    mb_fifo_order_result = rt_mb_recv(&mb_fifo_order_mb, &value, RT_WAITING_FOREVER);
    mb_fifo_order_val[0] = value;
    mb_fifo_order_result = rt_mb_recv(&mb_fifo_order_mb, &value, RT_WAITING_FOREVER);
    mb_fifo_order_val[1] = value;
    mb_fifo_order_done = RT_TRUE;
}

static void test_mb_fifo_order(void)
{
    rt_err_t ret;
    rt_base_t critical;
    int wait;

    mb_fifo_order_done = RT_FALSE;
    mb_fifo_order_val[0] = 0;
    mb_fifo_order_val[1] = 0;

    ret = rt_mb_init(&mb_fifo_order_mb, "mbo", mb_fifo_order_pool, 2, RT_IPC_FLAG_FIFO);
    uassert_true(ret == RT_EOK);

    ret = rt_thread_init(&mb_fifo_order_thread, "mb_fifo", _mb_fifo_order_receiver, RT_NULL,
                         mb_fifo_order_stack, sizeof(mb_fifo_order_stack), 24, 20);
    uassert_true(ret == RT_EOK);
#ifdef RT_USING_SMP
    rt_thread_control(&mb_fifo_order_thread, RT_THREAD_CTRL_BIND_CPU, (void *)0);
#endif
    ret = rt_thread_startup(&mb_fifo_order_thread);
    uassert_true(ret == RT_EOK);

    uassert_true(_mb_handoff_waiter_blocked(&mb_fifo_order_mb));

    critical = rt_enter_critical();
    ret = rt_mb_send(&mb_fifo_order_mb, 111);
    uassert_true(ret == RT_EOK);
    ret = rt_mb_send(&mb_fifo_order_mb, 222);
    rt_exit_critical_safe(critical);
    uassert_true(ret == RT_EOK);

    for (wait = 0; wait < 200 && !mb_fifo_order_done; wait++)
    {
        rt_thread_mdelay(1);
    }

    uassert_true(mb_fifo_order_done);
    uassert_int_equal(mb_fifo_order_result, RT_EOK);
    uassert_int_equal(mb_fifo_order_val[0], 111);
    uassert_int_equal(mb_fifo_order_val[1], 222);

    ret = rt_mb_detach(&mb_fifo_order_mb);
    uassert_true(ret == RT_EOK);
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
    UTEST_UNIT_RUN(test_mb_handoff_delete_after_wakeup);
    UTEST_UNIT_RUN(test_mb_handoff_detach_after_wakeup);
    UTEST_UNIT_RUN(test_mb_fifo_order);
    UTEST_UNIT_RUN(test_mb_handoff_tx_delete_after_wakeup);
    UTEST_UNIT_RUN(test_mb_handoff_tx_detach_after_wakeup);
    UTEST_UNIT_RUN(test_mb_handoff_cancel_one_slot);
#if defined(RT_USING_HOOK) && defined(RT_HOOK_USING_FUNC_PTR)
    UTEST_UNIT_RUN(test_mb_handoff_exit_during_destroy);
#endif
    UTEST_UNIT_RUN(test_mb_handoff_flood_fifo);
}
UTEST_TC_EXPORT(testcase, "core.ipc_mailbox", utest_tc_init, utest_tc_cleanup, 60);
