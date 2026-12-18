/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <pthread.h>
#include <errno.h>
#include "utest.h"

#define WORKERS     4
#define ROUNDS      32
#define ITERATIONS  64
#define START_EVENT 1

static pthread_mutex_t lazy_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t unlock_mutex = PTHREAD_MUTEX_INITIALIZER;
static struct rt_semaphore start[WORKERS];
static struct rt_semaphore ready;
static struct rt_semaphore done;
static struct rt_event gate;
static int errors[WORKERS];
static int counter;
static int stop_workers;

static void worker(void *parameter)
{
    rt_ubase_t id = (rt_ubase_t)parameter;
    int i, result;

    for (;;)
    {
        rt_sem_take(&start[id], RT_WAITING_FOREVER);
        if (stop_workers)
        {
            rt_sem_release(&done);
            return;
        }

        rt_sem_release(&ready);
        rt_event_recv(&gate, START_EVENT, RT_EVENT_FLAG_OR,
                      RT_WAITING_FOREVER, RT_NULL);

        for (i = 0; i < ITERATIONS; i++)
        {
            if (id & 1)
            {
                do
                {
                    result = pthread_mutex_trylock(&lazy_mutex);
                    if (result == EBUSY)
                    {
                        rt_thread_yield();
                    }
                } while (result == EBUSY);
            }
            else
            {
                result = pthread_mutex_lock(&lazy_mutex);
            }

            if (result != 0)
            {
                errors[id] = result;
                break;
            }
            counter++;
            result = pthread_mutex_unlock(&lazy_mutex);
            if (result != 0)
            {
                errors[id] = result;
                break;
            }
        }
        rt_sem_release(&done);
    }
}

static void pthread_mutex_lazy_init_test(void)
{
    rt_thread_t threads[WORKERS];
    int i, round, started = 0, start_count = 0;

    rt_sem_init(&ready, "pmready", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&done, "pmdone", 0, RT_IPC_FLAG_FIFO);
    rt_event_init(&gate, "pmgate", RT_IPC_FLAG_FIFO);
    stop_workers = 0;

    for (i = 0; i < WORKERS; i++)
    {
        rt_sem_init(&start[i], "pmstart", 0, RT_IPC_FLAG_FIFO);
        start_count++;
        threads[i] = rt_thread_create("pmwork", worker, (void *)(rt_ubase_t)i,
                                      4096, RT_THREAD_PRIORITY_MAX / 2, 10);
        uassert_not_null(threads[i]);
        if (threads[i] == RT_NULL)
        {
            break;
        }
        rt_thread_startup(threads[i]);
        started++;
    }

    for (round = 0; started == WORKERS && round < ROUNDS; round++)
    {
        counter = 0;
        for (i = 0; i < WORKERS; i++)
        {
            errors[i] = 0;
            rt_sem_release(&start[i]);
        }
        for (i = 0; i < WORKERS; i++)
        {
            rt_sem_take(&ready, RT_WAITING_FOREVER);
        }
        rt_event_send(&gate, START_EVENT);
        for (i = 0; i < WORKERS; i++)
        {
            rt_sem_take(&done, RT_WAITING_FOREVER);
        }
        rt_event_control(&gate, RT_IPC_CMD_RESET, RT_NULL);

        for (i = 0; i < WORKERS; i++)
        {
            uassert_int_equal(errors[i], 0);
        }
        uassert_int_equal(counter, WORKERS * ITERATIONS);
        uassert_int_equal(pthread_mutex_destroy(&lazy_mutex), 0);
    }

    stop_workers = 1;
    for (i = 0; i < started; i++)
    {
        rt_sem_release(&start[i]);
    }
    for (i = 0; i < started; i++)
    {
        rt_sem_take(&done, RT_WAITING_FOREVER);
    }
    for (i = 0; i < start_count; i++)
    {
        rt_sem_detach(&start[i]);
    }
    rt_event_detach(&gate);
    rt_sem_detach(&done);
    rt_sem_detach(&ready);

    /* Preserve the existing unlock behavior for a static normal mutex. */
    uassert_int_equal(pthread_mutex_unlock(&unlock_mutex), 0);
    uassert_int_equal(pthread_mutex_lock(&unlock_mutex), 0);
    uassert_int_equal(pthread_mutex_unlock(&unlock_mutex), 0);
    uassert_int_equal(pthread_mutex_destroy(&unlock_mutex), 0);
    LOG_I("%d rounds, %d workers, %d increments per worker: completed",
          round, started, ITERATIONS);
}

static void pthread_mutex_explicit_init_test(void)
{
    pthread_mutexattr_t attr;
    pthread_mutex_t mutex;

    uassert_int_equal(pthread_mutexattr_init(&attr), 0);
    uassert_int_equal(pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE), 0);
    uassert_int_equal(pthread_mutex_init(&mutex, &attr), 0);
    uassert_int_equal(pthread_mutex_lock(&mutex), 0);
    uassert_int_equal(pthread_mutex_trylock(&mutex), 0);
    uassert_int_equal(pthread_mutex_destroy(&mutex), EBUSY);
    uassert_int_equal(pthread_mutex_unlock(&mutex), 0);
    uassert_int_equal(pthread_mutex_unlock(&mutex), 0);
    uassert_int_equal(pthread_mutex_destroy(&mutex), 0);
    uassert_int_equal(pthread_mutex_destroy(&mutex), EINVAL);
    uassert_int_equal(pthread_mutexattr_destroy(&attr), 0);
}

static void pthread_mutex_trylock_initializing_test(void)
{
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

    /* Simulate another core holding PTHREAD_MUTEX_INITIALIZING (-2) mid-init. */
    mutex.attr = -2;
    uassert_int_equal(pthread_mutex_trylock(&mutex), EBUSY);

    /* Restore to uninitialized and verify normal lazy init still succeeds. */
    mutex.attr = -1;
    uassert_int_equal(pthread_mutex_trylock(&mutex), 0);
    uassert_int_equal(pthread_mutex_unlock(&mutex), 0);
    uassert_int_equal(pthread_mutex_destroy(&mutex), 0);
}

static void testcase(void)
{
    UTEST_UNIT_RUN(pthread_mutex_lazy_init_test);
    UTEST_UNIT_RUN(pthread_mutex_explicit_init_test);
    UTEST_UNIT_RUN(pthread_mutex_trylock_initializing_test);
}
UTEST_TC_EXPORT(testcase, "libc.pthread_mutex_lazy_init", RT_NULL, RT_NULL, 60);
