/*
 * Copyright (c) 2006-2019, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2021-08-12     luckyzjq     the first version
 * 2025-11-17     Ze-Hou       add standardized utest documentation block
 */

/**
 * Test Case Name: Kernel Core Timer Test
 *
 * Test Objectives:
 * - Validate the RT-Thread kernel timer (rt_timer) functionality
 * - Test static and dynamic timer creation, initialization, start, stop, delete,
 *   detach, and control APIs
 * - Verify one-shot and periodic timer behaviors, including hard and soft timer modes
 *
 * Test Scenarios:
 * - Initialize and start static timers in one-shot and periodic modes, with various flag combinations
 * - Start a timer twice before it expires to verify restart behavior
 * - Use timer control APIs to set and get timer period, and verify correct timing
 * - Start and stop timers within their callback functions to test reentrancy and robustness
 * - Create, start, stop, and delete dynamic timers, verifying correct operation and resource management
 * - Perform stress testing by rapidly starting and stopping a large number of timers concurrently
 * - Verify a 32-tick one-shot soft timer fires once at or after its wrapped deadline
 *
 * Verification Metrics:
 * - All uassert assertions pass without failure
 * - Timers are created, started, stopped, detached, and deleted successfully
 * - Timer callbacks are invoked at the expected tick count
 * - Timer restart and control operations behave as expected
 *
 * Dependencies:
 * - Enable Timer Test (RT-Thread Utestcases -> Kernel Core -> Timer Test)
 * - Test on any RT-Thread supported platform (e.g., qemu-virt64-riscv)
 * - For wraparound, define RT_UTEST_TIMER_WRAPAROUND with RT_USING_TIMER_SOFT
 * - only on an isolated single-core test system. Changing the global tick
 * - does not adjust other timers or thread timeouts.
 *
 * Expected Results:
 * - After executing this test in msh, the expected output should be:
 *   "[  PASSED  ] [ result   ] testcase (core.timer)"
 */

#include <rtthread.h>
#include <rthw.h>
#include <stdlib.h>
#include "utest.h"

#undef uassert_true
#define uassert_true(value)                                 \
    do                                                      \
    {                                                       \
        if (!(value))                                       \
        {                                                   \
            __utest_assert(value, "(" #value ") is false"); \
        }                                                   \
    } while (0)

/* notify user that the test is not corrupted */
#define PRINT_PROGRESS(id) LOG_I("Testing on %d", id)

static rt_uint8_t timer_flag_oneshot[] = {
    RT_TIMER_FLAG_ONE_SHOT,
    RT_TIMER_FLAG_ONE_SHOT | RT_TIMER_FLAG_HARD_TIMER,
    RT_TIMER_FLAG_ONE_SHOT | RT_TIMER_FLAG_SOFT_TIMER,
};

static rt_uint8_t timer_flag_periodic[] = {
    RT_TIMER_FLAG_PERIODIC,
    RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_HARD_TIMER,
    RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER,
};

typedef struct test_timer_struct
{
    struct rt_timer static_timer; /* static timer handler */
    rt_timer_t dynamic_timer;     /* dynamic timer pointer */
    rt_tick_t expect_tick;        /* expect tick */
    rt_ubase_t callbacks;         /* timer callback times */
    rt_bool_t is_static;          /* static or dynamic timer */
} timer_struct;
static timer_struct timer;

static void timer_oneshot(void *param)
{
    timer_struct *timer_call;
    timer_call = (timer_struct *)param;
    timer_call->callbacks++;

    uassert_true(rt_tick_get() == timer_call->expect_tick);
}

static void timer_periodic(void *param)
{
    rt_err_t result;
    timer_struct *timer_call;
    timer_call = (timer_struct *)param;
    timer_call->callbacks++;

    uassert_true(rt_tick_get() == timer_call->expect_tick);

    if (timer_call->is_static)
    {
        timer_call->expect_tick = rt_tick_get() + timer_call->static_timer.init_tick;
    }
    else
    {
        timer_call->expect_tick = rt_tick_get() + timer_call->dynamic_timer->init_tick;
    }

    if (timer_call->callbacks == 5)
    {
        /* periodic timer can stop */
        if (timer_call->is_static)
        {
            result = rt_timer_stop(&timer_call->static_timer);
        }
        else
        {
            result = rt_timer_stop(timer_call->dynamic_timer);
        }

        uassert_true(result == RT_EOK);
    }
}

#if defined(RT_UTEST_TIMER_WRAPAROUND) && defined(RT_USING_TIMER_SOFT) && !defined(RT_USING_SMP)
#if !defined(RT_USING_HOOK) || !defined(RT_HOOK_USING_FUNC_PTR)
#error "RT_UTEST_TIMER_WRAPAROUND requires RT_USING_HOOK and RT_HOOK_USING_FUNC_PTR"
#endif

extern void (*rt_object_put_hook)(struct rt_object *object);

static const rt_tick_t wrap_start = RT_TICK_MAX - 15U;
static const rt_tick_t wrap_period = 32;
static rt_object_t wrap_sem;
static void (*saved_put_hook)(struct rt_object *object);
static volatile rt_ubase_t wrap_releases;
static volatile rt_ubase_t wrap_early_releases;
static volatile rt_tick_t wrap_callback_tick;
static volatile rt_ubase_t wrap_callbacks;

static void wrap_put_hook(struct rt_object *object)
{
    if (object == wrap_sem)
    {
        /* Count release attempts, even if the timer thread consumes the token. */
        rt_tick_t elapsed = rt_tick_get() - wrap_start;

        wrap_releases++;
        if (elapsed < wrap_period)
        {
            wrap_early_releases++;
        }
    }

    if (saved_put_hook != RT_NULL)
    {
        saved_put_hook(object);
    }
}

static void timer_wraparound(void *parameter)
{
    RT_UNUSED(parameter);

    wrap_callback_tick = rt_tick_get();
    wrap_callbacks++;
}

static void test_soft_timer_wraparound(void)
{
    rt_base_t level;
    rt_tick_t saved_tick, elapsed, deadline, callback_elapsed;
    rt_err_t result, detach_result;

    wrap_sem = rt_object_find("stimer", RT_Object_Class_Semaphore);
    uassert_true(wrap_sem != RT_NULL);
    if (wrap_sem == RT_NULL)
    {
        return;
    }

    wrap_releases = 0;
    wrap_early_releases = 0;
    wrap_callbacks = 0;
    wrap_callback_tick = 0;

    rt_timer_init(&timer.static_timer,
                  "wrap",
                  timer_wraparound,
                  RT_NULL,
                  wrap_period,
                  RT_TIMER_FLAG_ONE_SHOT | RT_TIMER_FLAG_SOFT_TIMER);

    /* Start at 0xfffffff0 so the 32-tick deadline wraps to 0x00000010. */
    level = rt_hw_interrupt_disable();
    saved_tick = rt_tick_get();
    rt_tick_set(wrap_start);
    saved_put_hook = rt_object_put_hook;
    rt_object_put_sethook(wrap_put_hook);
    result = rt_timer_start(&timer.static_timer);
    deadline = timer.static_timer.timeout_tick;
    rt_hw_interrupt_enable(level);

    if (result == RT_EOK)
    {
        /* Allow the soft timer thread time to run after the deadline. */
        result = rt_thread_delay(2 * wrap_period);
    }

    /* Restore the original time base before reporting any failures. */
    level = rt_hw_interrupt_disable();
    rt_object_put_sethook(saved_put_hook);
    detach_result = rt_timer_detach(&timer.static_timer);
    elapsed = rt_tick_get_delta(wrap_start);
    rt_tick_set(saved_tick + elapsed);
    rt_hw_interrupt_enable(level);

    uassert_true(result == RT_EOK);
    uassert_true(detach_result == RT_EOK);
    uassert_true(deadline == 0x10U);
    uassert_true(wrap_early_releases == 0);
    uassert_true(wrap_releases > 0);
    uassert_true(wrap_callbacks == 1);

    /* A pre-wrap callback has a large absolute tick but a small elapsed time. */
    callback_elapsed = wrap_callback_tick - wrap_start;
    uassert_true(callback_elapsed >= wrap_period);
    uassert_true(callback_elapsed <= elapsed);
}
#endif /* RT_UTEST_TIMER_WRAPAROUND && RT_USING_TIMER_SOFT && !RT_USING_SMP */

static void test_static_timer(void)
{
    rt_err_t result;

    timer.callbacks = 0;
    timer.is_static = RT_TRUE;

    /* one shot timer test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_oneshot); i++)
        {
            rt_timer_init(&timer.static_timer,
                          "static_timer",
                          timer_oneshot,
                          &timer,
                          time_out,
                          timer_flag_oneshot[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(&timer.static_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(3 * time_out + 1);

            uassert_true(timer.callbacks == 1);

            /* detach timer */
            result = rt_timer_detach(&timer.static_timer);
            uassert_true(result == RT_EOK);
            timer.callbacks = 0;
        }
    }

    /* periodic timer test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_periodic); i++)
        {
            rt_timer_init(&timer.static_timer,
                          "static_timer",
                          timer_periodic,
                          &timer,
                          time_out,
                          timer_flag_periodic[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(&timer.static_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(5 * time_out + 1);

            uassert_true(timer.callbacks >= 5);

            /* detach timer */
            result = rt_timer_detach(&timer.static_timer);
            uassert_true(result == RT_EOK);
            timer.callbacks = 0;
        }
    }
}

static void test_static_timer_start_twice(void)
{
    rt_err_t result;

    timer.callbacks = 0;
    timer.is_static = RT_TRUE;

    /* timer start twice test */
    for (int time_out = 2; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_oneshot); i++)
        {
            rt_timer_init(&timer.static_timer,
                          "static_timer",
                          timer_oneshot,
                          &timer,
                          time_out,
                          timer_flag_oneshot[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(&timer.static_timer);
            uassert_true(result == RT_EOK);

            rt_thread_delay(1);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(&timer.static_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(3 * time_out + 1);

            uassert_true(timer.callbacks == 1);

            /* detach timer */
            result = rt_timer_detach(&timer.static_timer);
            uassert_true(result == RT_EOK);
            timer.callbacks = 0;
        }
    }
}

static void timer_control(void *param)
{
    rt_err_t result;
    timer_struct *timer_call;
    timer_call = (timer_struct *)param;
    timer_call->callbacks++;

    uassert_true(rt_tick_get() == timer_call->expect_tick);

    /* periodic timer can stop */
    if (timer_call->is_static)
    {
        result = rt_timer_stop(&timer_call->static_timer);
    }
    else
    {
        result = rt_timer_stop(timer_call->dynamic_timer);
    }

    uassert_true(result == RT_EOK);
}

static void test_static_timer_control(void)
{
    rt_err_t result;
    rt_tick_t set_data;
    rt_tick_t get_data;
    rt_tick_t invalid_period = RT_TICK_MAX / 2;

    timer.callbacks = 0;
    timer.is_static = RT_TRUE;

    rt_timer_init(&timer.static_timer,
                  "static_timer",
                  timer_control,
                  &timer,
                  5,
                  RT_TIMER_FLAG_PERIODIC);

    /* The largest valid period must be accepted. */
    set_data = RT_TICK_MAX / 2 - 1;
    result = rt_timer_control(&timer.static_timer, RT_TIMER_CTRL_SET_TIME, &set_data);
    uassert_true(result == RT_EOK);
    result = rt_timer_control(&timer.static_timer, RT_TIMER_CTRL_GET_TIME, &get_data);
    uassert_true(result == RT_EOK);
    uassert_true(set_data == get_data);

    /* test set data */
    set_data = 10;
    result = rt_timer_control(&timer.static_timer, RT_TIMER_CTRL_SET_TIME, &set_data);

    uassert_true(result == RT_EOK);

    /* test get data */
    result = rt_timer_control(&timer.static_timer, RT_TIMER_CTRL_GET_TIME, &get_data);

    uassert_true(result == RT_EOK);
    uassert_true(set_data == get_data);

    /* calc expect tick */
    timer.expect_tick = rt_tick_get() + set_data;

    /* start timer */
    result = rt_timer_start(&timer.static_timer);
    uassert_true(result == RT_EOK);

    /* An out-of-range change must leave the running timer intact. */
    result = rt_timer_control(&timer.static_timer, RT_TIMER_CTRL_SET_TIME, &invalid_period);
    uassert_true(result == -RT_EINVAL);

    result = rt_timer_control(&timer.static_timer, RT_TIMER_CTRL_GET_TIME, &get_data);
    uassert_true(result == RT_EOK);
    uassert_true(set_data == get_data);

    rt_thread_delay(3 * set_data + 1);

    /* detach timer */
    result = rt_timer_detach(&timer.static_timer);
    uassert_true(result == RT_EOK);
    uassert_true(timer.callbacks == 1);
}

static void timer_start_in_callback(void *param)
{
    rt_err_t result;
    timer_struct *timer_call;
    timer_call = (timer_struct *)param;
    timer_call->callbacks++;

    uassert_true(rt_tick_get() == timer_call->expect_tick);

    if (timer_call->is_static)
    {
        timer_call->expect_tick = rt_tick_get() + timer_call->static_timer.init_tick;
        result = rt_timer_start(&timer_call->static_timer);
    }
    else
    {
        timer_call->expect_tick = rt_tick_get() + timer_call->dynamic_timer->init_tick;
        result = rt_timer_start(timer_call->dynamic_timer);
    }

    uassert_true(result == RT_EOK);
}

static void timer_start_stop_in_callback(void *param)
{
    rt_err_t result;
    timer_struct *timer_call;
    timer_call = (timer_struct *)param;
    timer_call->callbacks++;

    uassert_true(rt_tick_get() == timer_call->expect_tick);

    if (timer_call->is_static)
    {
        result = rt_timer_start(&timer_call->static_timer);
    }
    else
    {
        result = rt_timer_start(timer_call->dynamic_timer);
    }

    uassert_true(result == RT_EOK);

    if (timer_call->is_static)
    {
        result = rt_timer_stop(&timer_call->static_timer);
    }
    else
    {
        result = rt_timer_stop(timer_call->dynamic_timer);
    }

    uassert_true(result == RT_EOK);
}

static void test_static_timer_op_in_callback(void)
{
    rt_err_t result;

    timer.callbacks = 0;
    timer.is_static = RT_TRUE;

    /* start in callback test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_oneshot); i++)
        {
            rt_timer_init(&timer.static_timer,
                          "static_timer",
                          timer_start_in_callback,
                          &timer,
                          time_out,
                          timer_flag_oneshot[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(&timer.static_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(5 * time_out + 1);

            uassert_true(timer.callbacks >= 5);

            /* detach timer */
            result = rt_timer_detach(&timer.static_timer);
            uassert_true(result == RT_EOK);

            timer.callbacks = 0;
        }
    }

    /* start & stop in callback test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_periodic); i++)
        {
            rt_timer_init(&timer.static_timer,
                          "static_timer",
                          timer_start_stop_in_callback,
                          &timer,
                          time_out,
                          timer_flag_periodic[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(&timer.static_timer);

            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(3 * time_out + 1);

            uassert_true(timer.callbacks == 1);

            /* detach timer */
            result = rt_timer_detach(&timer.static_timer);

            uassert_true(result == RT_EOK);

            timer.callbacks = 0;
        }
    }
}

#ifdef RT_USING_HEAP

static void test_dynamic_timer(void)
{
    rt_err_t result;

    timer.callbacks = 0;
    timer.is_static = RT_FALSE;

    /* one shot timer test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_oneshot); i++)
        {
            timer.dynamic_timer = rt_timer_create("dynamic_timer",
                                                  timer_oneshot,
                                                  &timer,
                                                  time_out,
                                                  timer_flag_oneshot[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(timer.dynamic_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(3 * time_out + 1);
            uassert_true(timer.callbacks == 1);

            /* detach timer */
            result = rt_timer_delete(timer.dynamic_timer);
            uassert_true(result == RT_EOK);
            timer.callbacks = 0;
        }
    }

    /* periodic timer test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_periodic); i++)
        {
            timer.dynamic_timer = rt_timer_create("dynamic_timer",
                                                  timer_periodic,
                                                  &timer,
                                                  time_out,
                                                  timer_flag_periodic[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(timer.dynamic_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(5 * time_out + 1);
            uassert_true(timer.callbacks >= 5);

            /* detach timer */
            result = rt_timer_delete(timer.dynamic_timer);
            uassert_true(result == RT_EOK);
            timer.callbacks = 0;
        }
    }
}

static void test_dynamic_timer_control(void)
{
    rt_err_t result;
    rt_tick_t set_data;
    rt_tick_t get_data;

    timer.callbacks = 0;
    timer.is_static = RT_FALSE;

    timer.dynamic_timer = rt_timer_create("dynamic_timer",
                                          timer_control,
                                          &timer,
                                          5,
                                          RT_TIMER_FLAG_PERIODIC);

    /* test set data */
    set_data = 10;
    result = rt_timer_control(timer.dynamic_timer, RT_TIMER_CTRL_SET_TIME, &set_data);
    uassert_true(result == RT_EOK);

    /* test get data */
    result = rt_timer_control(timer.dynamic_timer, RT_TIMER_CTRL_GET_TIME, &get_data);

    uassert_true(result == RT_EOK);
    uassert_true(set_data == get_data);

    /* calc expect tick */
    timer.expect_tick = rt_tick_get() + set_data;

    /* start timer */
    result = rt_timer_start(timer.dynamic_timer);
    uassert_true(result == RT_EOK);

    rt_thread_delay(3 * set_data + 1);

    /* detach timer */
    result = rt_timer_delete(timer.dynamic_timer);
    uassert_true(result == RT_EOK);
    uassert_true(timer.callbacks == 1);
}

static void test_dynamic_timer_start_twice(void)
{
    rt_err_t result;

    timer.callbacks = 0;
    timer.is_static = RT_FALSE;

    /* timer start twice test */
    for (int time_out = 2; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_oneshot); i++)
        {
            timer.dynamic_timer = rt_timer_create("dynamic_timer",
                                                  timer_oneshot,
                                                  &timer,
                                                  time_out,
                                                  timer_flag_oneshot[i]);
            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(timer.dynamic_timer);
            uassert_true(result == RT_EOK);

            rt_thread_delay(1);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(timer.dynamic_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(3 * time_out + 1);

            uassert_true(timer.callbacks == 1);

            /* detach timer */
            result = rt_timer_delete(timer.dynamic_timer);
            uassert_true(result == RT_EOK);
            timer.callbacks = 0;
        }
    }
}

static void test_dynamic_timer_op_in_callback(void)
{
    rt_err_t result;

    timer.callbacks = 0;
    timer.is_static = RT_FALSE;

    /* start in callback test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_oneshot); i++)
        {
            timer.dynamic_timer = rt_timer_create("dynamic_timer",
                                                  timer_start_in_callback,
                                                  &timer,
                                                  time_out,
                                                  timer_flag_oneshot[i]);

            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(timer.dynamic_timer);
            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(5 * time_out + 1);

            uassert_true(timer.callbacks >= 5);

            /* detach timer */
            result = rt_timer_delete(timer.dynamic_timer);
            uassert_true(result == RT_EOK);

            timer.callbacks = 0;
        }
    }

    /* start & stop in callback test */
    for (int time_out = 1; time_out < 10; time_out++)
    {
        for (int i = 0; i < sizeof(timer_flag_periodic); i++)
        {
            timer.dynamic_timer = rt_timer_create("dynamic_timer",
                                                  timer_start_stop_in_callback,
                                                  &timer,
                                                  time_out,
                                                  timer_flag_periodic[i]);
            /* calc expect tick */
            timer.expect_tick = rt_tick_get() + time_out;

            /* start timer */
            result = rt_timer_start(timer.dynamic_timer);

            uassert_true(result == RT_EOK);

            /* wait for timerout */
            rt_thread_delay(3 * time_out + 1);

            uassert_true(timer.callbacks == 1);

            /* detach timer */
            result = rt_timer_delete(timer.dynamic_timer);

            uassert_true(result == RT_EOK);

            timer.callbacks = 0;
        }
    }
}
#endif /* RT_USING_HEAP */

#define TEST_TIME_S   60 // test 60 seconds
#define STRESS_TIMERS 100

static struct rt_timer stress_timer[STRESS_TIMERS];

static void timer_stress(void *param)
{
    rt_timer_t stress_timer = (rt_timer_t)param;

    if (rand() % 2 == 0)
    {
        rt_timer_start(stress_timer);
    }
    else
    {
        rt_timer_stop(stress_timer);
    }
}

static void test_timer_stress(void)
{
    rt_tick_t start;
    rt_ubase_t iters = 0;
    rt_ubase_t cur_tick;
    rt_ubase_t next_print_time;

    LOG_I("timer stress test begin, it will take %d seconds", 3 * TEST_TIME_S);

    for (int i = 0; i < sizeof(timer_flag_periodic); i++)
    {
        for (int j = 0; j < STRESS_TIMERS; j++)
        {
            rt_timer_init(&stress_timer[j],
                          "stress_timer",
                          timer_stress,
                          &stress_timer[j],
                          j + 1,
                          timer_flag_periodic[i]);
        }

        start = rt_tick_get();
        cur_tick = rt_tick_get();
        next_print_time = cur_tick + RT_TICK_PER_SECOND;
        while (cur_tick - start <= TEST_TIME_S * RT_TICK_PER_SECOND)
        {
            for (int j = 0; j < STRESS_TIMERS; j++)
            {
                if (rand() % 2 == 0)
                {
                    rt_timer_start(&stress_timer[j]);
                }
                else
                {
                    rt_timer_stop(&stress_timer[j]);
                }
            }
            iters++;
            cur_tick = rt_tick_get();
            if (cur_tick > next_print_time)
            {
                PRINT_PROGRESS(next_print_time);
                next_print_time = cur_tick + RT_TICK_PER_SECOND;
            }
        }

        for (int j = 0; j < STRESS_TIMERS; j++)
        {
            rt_timer_detach(&stress_timer[j]);
        }
    }

    LOG_I("success after %lu iterations", iters);
}

static rt_err_t utest_tc_init(void)
{
    timer.dynamic_timer = RT_NULL;
    timer.callbacks = 0;

    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    timer.dynamic_timer = RT_NULL;
    timer.callbacks = 0;

    return RT_EOK;
}

static void testcase(void)
{
#if defined(RT_UTEST_TIMER_WRAPAROUND) && defined(RT_USING_TIMER_SOFT) && !defined(RT_USING_SMP)
    UTEST_UNIT_RUN(test_soft_timer_wraparound);
    PRINT_PROGRESS(__LINE__);
#endif

    UTEST_UNIT_RUN(test_static_timer);
    PRINT_PROGRESS(__LINE__);
    UTEST_UNIT_RUN(test_static_timer_control);
    PRINT_PROGRESS(__LINE__);
    UTEST_UNIT_RUN(test_static_timer_start_twice);
    PRINT_PROGRESS(__LINE__);
    UTEST_UNIT_RUN(test_static_timer_op_in_callback);
    PRINT_PROGRESS(__LINE__);
#ifdef RT_USING_HEAP
    UTEST_UNIT_RUN(test_dynamic_timer);
    PRINT_PROGRESS(__LINE__);
    UTEST_UNIT_RUN(test_dynamic_timer_control);
    PRINT_PROGRESS(__LINE__);
    UTEST_UNIT_RUN(test_dynamic_timer_start_twice);
    PRINT_PROGRESS(__LINE__);
    UTEST_UNIT_RUN(test_dynamic_timer_op_in_callback);
    PRINT_PROGRESS(__LINE__);
#endif /* RT_USING_HEAP */
    UTEST_UNIT_RUN(test_timer_stress);
    PRINT_PROGRESS(__LINE__);
}
UTEST_TC_EXPORT(testcase, "core.timer", utest_tc_init, utest_tc_cleanup, 1000);

/*********************** end of file ****************************/
