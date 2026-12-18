/*
 * Copyright (c) 2006-2023, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2012-09-30     Bernard      first version.
 * 2021-08-18     chenyingchun add comments
 * 2023-09-15     xqyjlj       perf rt_hw_interrupt_disable/enable
 * 2024-01-25     Shell        reduce resource usage in completion for better synchronization
 *                             and smaller footprint.
 * 2026-12-18     RT-Thread    drop the cached thread reference when a thread is closed,
 *                             and let the waiting thread own its reverse pointer
 * 2026-12-18     RT-Thread    keep the delivery of a wait private to the waiter, so a
 *                             revoked or an already delivered wait never swallows
 *                             the done event of the next wait
 */

#define DBG_TAG           "drivers.ipc"
#define DBG_LVL           DBG_INFO
#include <rtdbg.h>

#include <rthw.h>
#include <rtdevice.h>

/*
 * The cached thread reference lives in struct rt_thread under
 * RT_USING_DEVICE_IPC, and components/drivers/ipc/SConscript only builds this
 * file under the same condition. Fail loudly instead of silently breaking the
 * struct contract if it is ever compiled into a configuration without it.
 */
#ifndef RT_USING_DEVICE_IPC
#error "completion implementation requires RT_USING_DEVICE_IPC"
#endif

/**
 * This is an implementation of completion core on UP system.
 * Noted that spinlock is (preempt_lock + irq_mask) on UP scheduler.
 */

#define RT_COMPLETED    1
#define RT_UNCOMPLETED  0
#define RT_COMPLETION_FLAG(comp) ((comp)->susp_thread_n_flag & 1)
#define RT_COMPLETION_THREAD(comp) ((rt_thread_t)((comp)->susp_thread_n_flag & ~1))
#define RT_COMPLETION_NEW_STAT(thread, flag) (((flag) & 1) | (((rt_base_t)thread) & ~1))

static struct rt_spinlock _completion_lock = RT_SPINLOCK_INIT;

/**
 * @brief This function will initialize a completion object.
 *
 * @param completion is a pointer to a completion object.
 */
void rt_completion_init(struct rt_completion *completion)
{
    RT_ASSERT(completion != RT_NULL);

    completion->susp_thread_n_flag = RT_COMPLETION_NEW_STAT(RT_NULL, RT_UNCOMPLETED);
}
RTM_EXPORT(rt_completion_init);

/**
 * Turn the errno a thread carries into the return value of a failed wait.
 *
 * @param thread is the waiting thread.
 *
 * @return the (negated) errno of the thread.
 */
static rt_err_t _comp_wait_error(rt_thread_t thread)
{
    rt_err_t error = thread->error;

    return error > 0 ? -error : error;
}

/**
 * @brief This function will wait for a completion, if the completion is unavailable, the thread shall wait for
 *        the completion up to a specified time.
 *
 * @param completion is a pointer to a completion object.
 *
 * @param timeout is a timeout period (unit: OS ticks). If the completion is unavailable, the thread will wait for
 *                the completion done up to the amount of time specified by the argument.
 *                NOTE: Generally, we use the macro RT_WAITING_FOREVER to set this parameter, which means that when the
 *                completion is unavailable, the thread will be waitting forever.
 * @param suspend_flag suspend flags. See rt_thread_suspend_with_flag()
 *
 * @return Return the operation status. ONLY when the return value is RT_EOK, the operation is successful.
 *         If the return value is any other values, it means that the completion wait failed.
 *
 * @warning This function can ONLY be called in the thread context. It MUST NOT be called in interrupt context.
 */
rt_err_t rt_completion_wait_flags(struct rt_completion *completion,
                                  rt_int32_t timeout, int suspend_flag)
{
    rt_err_t result;
    rt_base_t level;
    rt_thread_t thread;
    rt_bool_t registered = RT_FALSE;
    RT_ASSERT(completion != RT_NULL);

    /* current context checking */
    RT_DEBUG_SCHEDULER_AVAILABLE(timeout != 0);

    result = RT_EOK;
    thread = rt_thread_self();

    level = rt_spin_lock_irqsave(&_completion_lock);

    if (RT_COMPLETION_FLAG(completion) == RT_COMPLETED)
    {
        /* consume one completion, now return EOK */
        completion->susp_thread_n_flag = RT_COMPLETION_NEW_STAT(RT_NULL, RT_UNCOMPLETED);
        goto __exit;
    }

    /* only one thread can suspend on complete */
    RT_ASSERT(RT_COMPLETION_THREAD(completion) == RT_NULL);

    if (timeout == 0)
    {
        result = -RT_ETIMEOUT;
        goto __exit;
    }

    /* reset thread error number */
    thread->error = RT_EOK;

    /* record the completion before suspending, so that a concurrent
     * close of this thread can always find and drop the reference */
    thread->pending_completion = completion;
    thread->completion_wait_state = RT_COMPLETION_WAIT_PENDING;
    thread->completion_delivered_errno = RT_EOK;
    thread->completion_delivered_errno_set = RT_FALSE;
    registered = RT_TRUE;

    /* suspend thread */
    result = rt_thread_suspend_with_flag(thread, suspend_flag);
    if (result == RT_EOK)
    {
        /* add to suspended thread */
        rt_base_t waiting_stat = RT_COMPLETION_NEW_STAT(thread, RT_UNCOMPLETED);
        completion->susp_thread_n_flag = waiting_stat;

        /* current context checking */
        RT_DEBUG_NOT_IN_INTERRUPT;

        /* start timer */
        if (timeout > 0)
        {
            rt_tick_t timeout_tick = timeout;
            /* reset the timeout of thread timer and start it */
            rt_timer_control(&(thread->thread_timer),
                             RT_TIMER_CTRL_SET_TIME,
                             &timeout_tick);
            rt_timer_start(&(thread->thread_timer));
        }
        /* enable interrupt */
        rt_spin_unlock_irqrestore(&_completion_lock, level);

        /* do schedule */
        rt_schedule();

        level = rt_spin_lock_irqsave(&_completion_lock);

        switch (thread->completion_wait_state)
        {
        case RT_COMPLETION_WAIT_DELIVERED:
            /**
             * A producer claimed this wait and published its result privately,
             * so the shared completion word belongs to the next wait already.
             * Never touch it here, otherwise a done event published meanwhile
             * would be swallowed by this waiter.
             *
             * The errno has to be restored from the snapshot the producer took
             * as well: a thread timer that already left the timer list may
             * still have run _thread_timeout() after the delivery and
             * overwritten thread->error with -RT_ETIMEOUT.
             */
            thread->error = thread->completion_delivered_errno;
            result = RT_EOK;
            break;

        case RT_COMPLETION_WAIT_REVOKED:
            /**
             * The cached reference was dropped by rt_thread_close() while we
             * were suspended, so the wait was aborted from the outside.
             * Revoking wins over consuming a completed flag that was published
             * meanwhile. Never suspend again.
             */
            result = _comp_wait_error(thread);
            if (result == RT_EOK)
            {
                result = -RT_ERROR;
            }
            break;

        default:
            /**
             * Nobody claimed us, so a timeout or a plain resume woke us up:
             * cancel our own registration, but only while it still is ours.
             */
            if (completion->susp_thread_n_flag == waiting_stat)
            {
                completion->susp_thread_n_flag = RT_COMPLETION_NEW_STAT(RT_NULL, RT_UNCOMPLETED);
            }

            result = _comp_wait_error(thread);
            if (result == RT_EOK)
            {
                /* no producer delivered this wait, so it can not have
                 * succeeded */
                result = -RT_ERROR;
            }
            break;
        }
    }
    else
    {
        /* we never suspended, so nothing of ours was published */
        completion->susp_thread_n_flag = RT_COMPLETION_NEW_STAT(RT_NULL, RT_UNCOMPLETED);
    }

__exit:
    /* we are no longer waiting on this completion, only if we ever registered */
    if (registered)
    {
        thread->pending_completion = RT_NULL;
        thread->completion_wait_state = RT_COMPLETION_WAIT_NONE;
        thread->completion_delivered_errno = RT_EOK;
        thread->completion_delivered_errno_set = RT_FALSE;
    }

    rt_spin_unlock_irqrestore(&_completion_lock, level);

    return result;
}

/**
 * @brief This is same as rt_completion_wait_flags(), except that this API is NOT
 *        ISR-safe (you can NOT call completion_done() on isr routine).
 *
 * @param completion is a pointer to a completion object.
 * @param timeout is a timeout period (unit: OS ticks). If the completion is unavailable, the thread will wait for
 *                the completion done up to the amount of time specified by the argument.
 *                NOTE: Generally, we use the macro RT_WAITING_FOREVER to set this parameter, which means that when the
 *                completion is unavailable, the thread will be waitting forever.
 * @param suspend_flag suspend flags. See rt_thread_suspend_with_flag()
 *
 * @return Return the operation status. ONLY when the return value is RT_EOK, the operation is successful.
 *         If the return value is any other values, it means that the completion wait failed.
 *
 * @warning This function can ONLY be called in the thread context. It MUST NOT be called in interrupt context.
 */
rt_err_t rt_completion_wait_flags_noisr(struct rt_completion *completion,
                                        rt_int32_t timeout, int suspend_flag)
{
    return rt_completion_wait_flags(completion, timeout, suspend_flag);
}

/**
 * @brief   This function indicates a completion has done and wakeup the thread
 *          and update its errno. No update is applied if it's a negative value.
 *
 * @param   completion is a pointer to a completion object.
 * @param   thread_errno is the errno set to waking thread.
 * @return  RT_EOK if wakeup succeed.
 *          RT_EEMPTY if no thread is waiting, the completion is then set to
 *          completed, or if the waiting thread could not be resumed. The event
 *          is never lost in that case either: it is recorded in the waiting
 *          thread itself, which consumes it when it arbitrates.
 *          RT_EBUSY if the completion is still in completed state
 */
rt_err_t rt_completion_wakeup_by_errno(struct rt_completion *completion,
                                       rt_err_t thread_errno)
{
    rt_base_t level;
    rt_err_t error;
    rt_thread_t suspend_thread;
    RT_ASSERT(completion != RT_NULL);

    level = rt_spin_lock_irqsave(&_completion_lock);
    if (RT_COMPLETION_FLAG(completion) == RT_COMPLETED)
    {
        rt_spin_unlock_irqrestore(&_completion_lock, level);
        return -RT_EBUSY;
    }

    suspend_thread = RT_COMPLETION_THREAD(completion);
    if (suspend_thread)
    {
        /**
         * There is one thread in suspended list. The result of this very wait
         * is published privately in the thread, and the shared completion word
         * is released for the next wait right away, so a waiter that was
         * already delivered never touches the shared word again and can never
         * swallow a done event of the next wait.
         *
         * A negative argument never updates the errno of the waiter, which is
         * the contract of this API. The errno the wait has to report is
         * snapshotted here as well, because a thread timer that already left
         * the timer list can still run _thread_timeout() after this region and
         * overwrite thread->error with -RT_ETIMEOUT.
         */
        if (thread_errno >= 0)
        {
            suspend_thread->error = thread_errno;
            suspend_thread->completion_delivered_errno = thread_errno;
            suspend_thread->completion_delivered_errno_set = RT_TRUE;
        }
        else
        {
            suspend_thread->completion_delivered_errno = suspend_thread->error;
            suspend_thread->completion_delivered_errno_set = RT_FALSE;
        }
        suspend_thread->completion_wait_state = RT_COMPLETION_WAIT_DELIVERED;
        /* the waiter no longer needs the reverse pointer, so a concurrent
         * close never reads a completion that was already delivered */
        suspend_thread->pending_completion = RT_NULL;
        completion->susp_thread_n_flag = RT_COMPLETION_NEW_STAT(RT_NULL, RT_UNCOMPLETED);

        error = rt_thread_resume(suspend_thread);
        if (error)
        {
            LOG_D("%s: failed to resume thread with %d", __func__, error);
            error = -RT_EEMPTY;
        }
        else
        {
            error = RT_EOK;
        }
    }
    else
    {
        /* no thread waiting, set the completed flag */
        completion->susp_thread_n_flag = RT_COMPLETION_NEW_STAT(RT_NULL, RT_COMPLETED);
        error = -RT_EEMPTY;
    }

    rt_spin_unlock_irqrestore(&_completion_lock, level);

    return error;
}

/**
 * @brief   This function drops the thread reference cached by a completion.
 *
 * It is called by the kernel when a thread is closed, before the thread object
 * may be reclaimed. The completion lock is taken so that no wakeup can be in
 * flight while the reference is dropped. On a UP system the lock only masks
 * interrupts, so it is re-entrant and never blocks: calling it from
 * rt_thread_close(), which already masks interrupts, can not deadlock.
 *
 * @param   thread is the thread being closed. It may be RT_NULL.
 */
void rt_completion_detach_thread(rt_thread_t thread)
{
    struct rt_completion *completion;
    rt_base_t level;

    if (thread == RT_NULL)
    {
        return;
    }

    level = rt_spin_lock_irqsave(&_completion_lock);

    completion = thread->pending_completion;
    if (completion != RT_NULL)
    {
        thread->pending_completion = RT_NULL;

        if (RT_COMPLETION_THREAD(completion) == thread)
        {
            /* drop the reference, keeping the completed flag untouched */
            completion->susp_thread_n_flag =
                RT_COMPLETION_NEW_STAT(RT_NULL, RT_COMPLETION_FLAG(completion));
        }

        if (thread->completion_wait_state == RT_COMPLETION_WAIT_PENDING)
        {
            /**
             * The wait was aborted from the outside. Revoking wins over
             * consuming a completed flag that was published meanwhile, so a
             * done event of a later wait is never swallowed by this waiter.
             */
            thread->completion_wait_state = RT_COMPLETION_WAIT_REVOKED;
        }
    }

    rt_spin_unlock_irqrestore(&_completion_lock, level);
}
RTM_EXPORT(rt_completion_detach_thread);
