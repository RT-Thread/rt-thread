/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rthw.h>
#include <rtthread.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

struct task_tls
{
    void *values[configNUM_THREAD_LOCAL_STORAGE_POINTERS];
    TlsDeleteCallbackFunction_t callbacks[configNUM_THREAD_LOCAL_STORAGE_POINTERS];
    rt_thread_cleanup_t previous_cleanup;
};

/* Native and wrapper-created threads both call the SDK. Reserve slots above their initial stack. */
static struct task_tls *tls_at_end(rt_uint8_t *end)
{
    return (struct task_tls *)RT_ALIGN_DOWN((rt_uintptr_t)end - sizeof(struct task_tls), 16);
}

rt_uint8_t *__real_rt_hw_stack_init(void *entry, void *parameter, rt_uint8_t *stack_addr, void *exit);

rt_uint8_t *__wrap_rt_hw_stack_init(void *entry, void *parameter, rt_uint8_t *stack_addr, void *exit)
{
    struct task_tls *tls = tls_at_end(stack_addr + sizeof(rt_ubase_t));

    rt_memset(tls, 0, sizeof(*tls));
    return __real_rt_hw_stack_init(entry, parameter, (rt_uint8_t *)tls - sizeof(rt_ubase_t), exit);
}

static struct task_tls *thread_tls(rt_thread_t thread)
{
    return tls_at_end((rt_uint8_t *)thread->stack_addr + thread->stack_size);
}

static void cleanup_tls(rt_thread_t thread)
{
    struct task_tls *tls = thread_tls(thread);
    rt_thread_cleanup_t previous = tls->previous_cleanup;

    thread->cleanup = previous;
    for (int i = 0; i < configNUM_THREAD_LOCAL_STORAGE_POINTERS; i++)
    {
        if (tls->callbacks[i])
        {
            tls->callbacks[i](i, tls->values[i]);
        }
    }
    if (previous)
    {
        previous(thread);
    }
}

static rt_thread_t tls_thread(TaskHandle_t task, BaseType_t index)
{
    if (index < 0 || index >= configNUM_THREAD_LOCAL_STORAGE_POINTERS)
    {
        return RT_NULL;
    }
    return task ? (rt_thread_t)task : rt_thread_self();
}

void *__wrap_pvTaskGetThreadLocalStoragePointer(TaskHandle_t task, BaseType_t index)
{
    rt_thread_t thread = tls_thread(task, index);

    return thread ? thread_tls(thread)->values[index] : RT_NULL;
}

void __wrap_vTaskSetThreadLocalStoragePointerAndDelCallback(TaskHandle_t task, BaseType_t index,
                                                            void *value, TlsDeleteCallbackFunction_t callback)
{
    rt_thread_t thread = tls_thread(task, index);
    struct task_tls *tls;
    rt_base_t level;

    if (!thread)
    {
        return;
    }
    tls = thread_tls(thread);
    level = rt_hw_interrupt_disable();
    tls->values[index] = value;
    tls->callbacks[index] = callback;
    if (callback && thread->cleanup != cleanup_tls)
    {
        tls->previous_cleanup = thread->cleanup;
        thread->cleanup = cleanup_tls;
    }
    rt_hw_interrupt_enable(level);
}

void __wrap_vTaskSetThreadLocalStoragePointer(TaskHandle_t task, BaseType_t index, void *value)
{
    rt_thread_t thread = tls_thread(task, index);

    if (thread)
    {
        thread_tls(thread)->values[index] = value;
    }
}
