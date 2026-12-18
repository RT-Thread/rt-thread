/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2024-04-26     Shell        lockless rt_completion for MP system
 * 2026-12-18     RT-Thread    serialize the whole completion state machine under
 *                             the scheduler lock, and drop the cached thread
 *                             reference before a thread object is reclaimed
 * 2026-12-18     RT-Thread    never lose a done event when the waiter can not
 *                             be made ready, and let the waiter own its
 *                             reverse pointer
 * 2026-12-18     RT-Thread    arm and insert the thread timer before the region
 *                             is left, keep the delivery of a wait private to
 *                             the waiter, and restore the SMART signal check
 */

/* the internal scheduling primitives of <rtsched.h> are required here */
#define __RT_IPC_SOURCE__

#define DBG_TAG           "drivers.ipc"
#define DBG_LVL           DBG_INFO
#include <rtdbg.h>

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>

#ifdef RT_USING_SMART
#include <lwp_signal.h>
#endif /* RT_USING_SMART */

/*
 * The cached thread reference lives in struct rt_thread under
 * RT_USING_DEVICE_IPC, and components/drivers/ipc/SConscript only builds this
 * file under the same condition. Fail loudly instead of silently breaking the
 * struct contract if it is ever compiled into a configuration without it.
 */
#ifndef RT_USING_DEVICE_IPC
#error "completion implementation requires RT_USING_DEVICE_IPC"
#endif

#define RT_COMPLETED   1
#define RT_UNCOMPLETED 0

#define RT_COMPLETION_FLAG(comp)             ((comp)->susp_thread_n_flag & 1)
#define RT_COMPLETION_THREAD(comp)           ((rt_thread_t)((comp)->susp_thread_n_flag & ~1))
#define RT_COMPLETION_NEW_STAT(thread, flag) (((flag) & 1) | (((rt_base_t)thread) & ~1))

/**
 * The C11 atomic can be ~5% and even faster in testing on the arm64 platform
 * compared to rt_atomic. So the C11 way is always preferred.
 *
 * Every access to the completion word below is serialized by the scheduler
 * lock, so relaxed ordering is enough: the lock itself carries the ordering.
 */
#ifdef RT_USING_STDC_ATOMIC
#include <stdatomic.h>

#define IPC_STORE(dst, val, morder) atomic_store_explicit(dst, val, morder)
#define IPC_LOAD(dst, morder)       atomic_load_explicit(dst, morder)
#define IPC_BARRIER(morder)         atomic_thread_fence(morder)

#else /* !RT_USING_STDC_ATOMIC */
#include <rtatomic.h>

#define IPC_STORE(dst, val, morder) rt_atomic_store(dst, val)
#define IPC_LOAD(dst, morder)       rt_atomic_load(dst)
#define IPC_BARRIER(morder)

#endif /* RT_USING_STDC_ATOMIC */

/**
 * @brief This function will initialize a completion object.
 *
 * @param completion is a pointer to a completion object.
 */
void rt_completion_init(struct rt_completion *completion)
{
    RT_ASSERT(completion != RT_NULL);

    IPC_STORE(&completion->susp_thread_n_flag, RT_UNCOMPLETED,
              memory_order_relaxed);
}
RTM_EXPORT(rt_completion_init);

/**
 * Suspend the calling thread without leaving the scheduler lock.
 *
 * rt_thread_suspend_with_flag() takes the scheduler lock on its own, and the MP
 * scheduler lock is not recursive, so the completion has to drive the internal
 * primitives directly. No rescheduling is triggered here: the caller decides
 * when the synchronized region ends.
 *
 * @param thread is the current thread, which must be running on this core.
 * @param suspend_flag is the suspend flag, see rt_thread_suspend_with_flag().
 */
static void _comp_suspend_self_locked(rt_thread_t thread, int suspend_flag)
{
    rt_uint8_t stat;

    /* remove from the ready queue and mark as suspended */
    rt_sched_remove_thread(thread);

    switch (suspend_flag)
    {
    case RT_INTERRUPTIBLE:
        stat = RT_THREAD_SUSPEND_INTERRUPTIBLE;
        break;

    case RT_KILLABLE:
        stat = RT_THREAD_SUSPEND_KILLABLE;
        break;

    case RT_UNINTERRUPTIBLE:
    default:
        stat = RT_THREAD_SUSPEND_UNINTERRUPTIBLE;
        break;
    }

    RT_SCHED_CTX(thread).stat = stat | (RT_SCHED_CTX(thread).stat & ~RT_THREAD_STAT_MASK);

    /* stop the thread timer anyway, exactly like rt_thread_suspend_to_list() */
    rt_sched_thread_timer_stop(thread);
}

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
 * Arbitrate who owns the wakeup of a waiter that just came back.
 *
 * It has to run inside the very same synchronized region the producer uses, so
 * that the cancellation of a timed out wait and the claiming of a wakeup are
 * decided atomically: a producer can never still be touching this thread or
 * this completion once this function returns.
 *
 * The outcome of this very wait is kept private to the thread, so a waiter that
 * was already delivered never reads nor writes the shared completion word. A
 * done event that was published for the *next* wait therefore survives, and a
 * wait that was revoked from the outside never consumes it.
 *
 * @param completion is the completion the thread was waiting on.
 * @param thread is the waiting thread, which runs on this core again.
 * @param waiting_stat is the state word published when the thread suspended.
 *
 * @return RT_EOK when a producer completed the wait, the (negated) thread
 *         errno otherwise.
 */
static rt_err_t _comp_arbitrate_wait_locked(struct rt_completion *completion,
                                            rt_thread_t thread,
                                            rt_base_t waiting_stat)
{
    rt_err_t result;

    switch (thread->completion_wait_state)
    {
    case RT_COMPLETION_WAIT_RESUMED:
    case RT_COMPLETION_WAIT_DELIVERED:
        /*
         * A producer claimed this wait and published its result privately, so
         * the shared completion word belongs to the next wait already. Never
         * touch it here, otherwise a second done event published meanwhile
         * would be swallowed by this waiter.
         *
         * The errno has to be restored from the snapshot the producer took as
         * well: a thread timer that already left the timer list may still have
         * run _thread_timeout() after the delivery and overwritten
         * thread->error with -RT_ETIMEOUT, while rt_sched_thread_ready() of
         * the producer could not stop that timer anymore.
         */
        thread->error = thread->completion_delivered_errno;
        result = RT_EOK;
        break;

    case RT_COMPLETION_WAIT_REVOKED:
        /*
         * rt_completion_detach_thread() aborted this wait from the outside.
         * Revoking wins over consuming a published completion, so the shared
         * word is left untouched as well.
         */
        result = _comp_wait_error(thread);
        if (result == RT_EOK)
        {
            result = -RT_ERROR;
        }
        break;

    default:
        /*
         * Nobody claimed us: a timeout, a signal or a plain resume woke us up.
         * Cancel our own registration, but only while the word still is ours.
         */
        if (IPC_LOAD(&completion->susp_thread_n_flag, memory_order_relaxed) ==
            waiting_stat)
        {
            IPC_STORE(&completion->susp_thread_n_flag, RT_UNCOMPLETED,
                      memory_order_relaxed);
        }

        result = _comp_wait_error(thread);
        if (result == RT_EOK)
        {
            /* no producer delivered this wait, so it can not have succeeded */
            result = -RT_ERROR;
        }
        break;
    }

    /* we are no longer waiting on this completion */
    thread->pending_completion = RT_NULL;
    thread->completion_wait_state = RT_COMPLETION_WAIT_NONE;
    thread->completion_delivered_errno = RT_EOK;
    thread->completion_delivered_errno_set = RT_FALSE;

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
    rt_err_t result;
    rt_err_t error;
    rt_thread_t thread;
    rt_base_t waiting_stat;
    rt_bool_t resumed;
    rt_sched_lock_level_t slvl;

    RT_ASSERT(completion != RT_NULL);

    /* current context checking */
    RT_DEBUG_SCHEDULER_AVAILABLE(timeout != 0);

    thread = rt_thread_self();

    /*
     * Entering the synchronized region: interrupts are masked on this core and
     * the scheduler lock is held, so no producer, no timeout callback and no
     * closing thread can observe a half updated completion.
     */
    rt_sched_lock(&slvl);

    if (RT_COMPLETION_FLAG(completion) == RT_COMPLETED)
    {
        /* consume one completion, now return EOK */
        IPC_STORE(&completion->susp_thread_n_flag, RT_UNCOMPLETED,
                  memory_order_relaxed);
        rt_sched_unlock(slvl);
        return RT_EOK;
    }

    if (timeout == 0)
    {
        rt_sched_unlock(slvl);
        return -RT_ETIMEOUT;
    }

    /**
     * API rules say: only one thread can suspend on complete.
     * So we assert if debug.
     */
    RT_ASSERT(RT_COMPLETION_THREAD(completion) == RT_NULL);

#ifdef RT_USING_SMART
    if (thread->lwp)
    {
        rt_uint8_t stat;

        /* check pending signals for thread before suspend, outside the lock */
        rt_sched_unlock(slvl);

        if (lwp_thread_signal_suspend_check(thread, suspend_flag) == 0)
        {
            /* not to suspend */
            return -RT_EINTR;
        }

        rt_sched_lock(&slvl);

        /* a producer may have published a done event while we were unlocked */
        if (RT_COMPLETION_FLAG(completion) == RT_COMPLETED)
        {
            IPC_STORE(&completion->susp_thread_n_flag, RT_UNCOMPLETED,
                      memory_order_relaxed);
            rt_sched_unlock(slvl);
            return RT_EOK;
        }

        if (RT_COMPLETION_THREAD(completion) != RT_NULL)
        {
            rt_sched_unlock(slvl);
            return -RT_EBUSY;
        }

        /* and our own state must still allow a suspend */
        stat = rt_sched_thread_get_stat(thread);
        if (stat != RT_THREAD_READY && stat != RT_THREAD_RUNNING)
        {
            rt_sched_unlock(slvl);
            return -RT_ERROR;
        }

        /*
         * A signal may have been queued on another core between the unlocked
         * check above and the moment we took the lock again, and a sender only
         * wakes a target that is not running anymore. Re-check the pending
         * bitmap here, while we still hold the scheduler lock and before we
         * register, so that window can never swallow the signal and leave us
         * waiting forever. lwp_thread_signal_suspend_check() only peeks the
         * pending bitmap, so it does not need the signal lock.
         */
        if (lwp_thread_signal_suspend_check(thread, suspend_flag) == 0)
        {
            rt_sched_unlock(slvl);
            return -RT_EINTR;
        }
    }
#endif /* RT_USING_SMART */

    /* reset thread error number */
    thread->error = RT_EOK;

    /*
     * Publish both references before the thread leaves the synchronized region,
     * so a concurrent rt_thread_close() can always find and drop them.
     */
    thread->pending_completion = completion;
    thread->completion_wait_state = RT_COMPLETION_WAIT_PENDING;
    thread->completion_delivered_errno = RT_EOK;
    thread->completion_delivered_errno_set = RT_FALSE;
    waiting_stat = RT_COMPLETION_NEW_STAT(thread, RT_UNCOMPLETED);
    IPC_STORE(&completion->susp_thread_n_flag, waiting_stat,
              memory_order_relaxed);

    /* suspend ourselves without triggering any rescheduling */
    _comp_suspend_self_locked(thread, suspend_flag);

    /* current context checking */
    RT_DEBUG_NOT_IN_INTERRUPT;

    /*
     * Arm the built-in thread timer and insert it into the timer list before
     * the region is left. A producer that claims us in this region can then
     * always stop a timer that really sits in the list and make us ready, so a
     * done event is never reduced to a completed flag we would have to sleep
     * out, and our errno is never overwritten by a timeout we never waited for.
     */
    if (timeout > 0)
    {
        rt_tick_t timeout_tick = timeout;

        rt_timer_control(&(thread->thread_timer), RT_TIMER_CTRL_SET_TIME,
                         &timeout_tick);

        error = rt_timer_start_sched_locked(&(thread->thread_timer));
        if (error)
        {
            LOG_D("%s: failed to start the thread timer with %d", __func__,
                  error);
        }
    }

    rt_sched_unlock(slvl);

    RT_OBJECT_HOOK_CALL(rt_thread_suspend_hook, (thread));

    /* do schedule */
    rt_schedule();

    /*
     * We are back. Re-enter the very same synchronized region to arbitrate
     * whether a producer claimed us or whether we were woken up by a timeout,
     * a signal or a close. The producer can only touch this thread while it
     * holds the same lock, so no use-after-free is possible once we own it.
     */
    rt_sched_lock(&slvl);

    resumed = thread->completion_wait_state == RT_COMPLETION_WAIT_RESUMED;
    result = _comp_arbitrate_wait_locked(completion, thread, waiting_stat);

    rt_sched_unlock(slvl);

    /*
     * Notify from the waiter itself. Once the producer unlocks, the waiter
     * could exit and be reclaimed on another CPU before the producer calls
     * the hook. A delivery that lost the ready race needs no second resume.
     */
    if (resumed)
    {
        RT_OBJECT_HOOK_CALL(rt_thread_resume_hook, (thread));
    }

    return result;
}

/**
 * @brief This function will wait for a completion, if the completion is unavailable, the thread shall wait for
 *        the completion up to a specified time.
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
rt_err_t rt_completion_wait_flags(struct rt_completion *completion,
                                  rt_int32_t timeout, int suspend_flag)
{
    rt_err_t error;
    rt_ubase_t level;
    level = rt_hw_local_irq_disable();
    error = rt_completion_wait_flags_noisr(completion, timeout, suspend_flag);
    rt_hw_local_irq_enable(level);
    return error;
}

/**
 * @brief   This function indicates a completion has done and wakeup the thread
 *          and update its errno. No update is applied if it's a negative value.
 *
 * @param   completion is a pointer to a completion object.
 * @param   thread_errno is the errno set to waking thread.
 * @return  RT_EOK if wakeup succeed.
 *          RT_EEMPTY if no thread is waiting, the completion is then set to
 *          completed, or if the waiting thread could not be made ready. The
 *          event is never lost in that case either: it is recorded in the
 *          waiting thread itself, which consumes it when it arbitrates.
 *          RT_EBUSY if the completion is still in completed state
 */
rt_err_t rt_completion_wakeup_by_errno(struct rt_completion *completion,
                                       rt_err_t thread_errno)
{
    rt_err_t error;
    rt_thread_t suspend_thread;
    rt_sched_lock_level_t slvl;

    RT_ASSERT(completion != RT_NULL);

    rt_sched_lock(&slvl);

    if (RT_COMPLETION_FLAG(completion) == RT_COMPLETED)
    {
        /* completion still in completed state */
        rt_sched_unlock(slvl);
        return -RT_EBUSY;
    }

    suspend_thread = RT_COMPLETION_THREAD(completion);
    if (suspend_thread == RT_NULL)
    {
        /* no thread waiting, set the completed flag */
        IPC_STORE(&completion->susp_thread_n_flag, RT_COMPLETED,
                  memory_order_relaxed);
        rt_sched_unlock(slvl);
        return -RT_EEMPTY;
    }

    /*
     * Claiming the waiter happens inside this non preemptible region, so a
     * core local ISR can never re-enter a completion we are holding, and no
     * spinning on the peer is ever needed.
     *
     * The result of this very wait is published privately in the thread, and
     * the shared completion word is released for the next wait right away. The
     * waiter can only read its result after it re-takes this very lock, so it
     * is guaranteed to see the state below, and it never touches the shared
     * word again: a done event published for the next wait can not be
     * swallowed by this waiter.
     *
     * A negative argument never updates the errno of the waiter, which is the
     * contract of this API. The errno the wait has to report is snapshotted
     * here as well, because a thread timer that already left the timer list
     * can still run _thread_timeout() after this region and overwrite
     * thread->error with -RT_ETIMEOUT, while rt_sched_thread_ready() below can
     * not stop that timer anymore.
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

    /* the waiter no longer needs the reverse pointer, so a concurrent close
     * never reads a completion that was already delivered */
    suspend_thread->pending_completion = RT_NULL;
    IPC_STORE(&completion->susp_thread_n_flag, RT_UNCOMPLETED,
              memory_order_relaxed);

    error = rt_sched_thread_ready(suspend_thread);
    suspend_thread->completion_wait_state = error ? RT_COMPLETION_WAIT_DELIVERED : RT_COMPLETION_WAIT_RESUMED;

    if (error)
    {
        /*
         * The waiter could not be made ready, e.g. because the timeout callback
         * already resumed it. The done event must not be lost, and it is not:
         * it is already recorded in the waiter, which consumes it when it
         * arbitrates. The reverse pointer was already dropped above, and the
         * waiter can not run before we leave the region.
         */
        LOG_D("%s: failed to resume thread with %d", __func__, error);

        rt_sched_unlock_n_resched(slvl);
        return -RT_EEMPTY;
    }

    /* leave the synchronized region, then reschedule if the context allows it */
    rt_sched_unlock_n_resched(slvl);

    return RT_EOK;
}

/**
 * @brief   This function drops the thread reference cached by a completion.
 *
 * It is called by the kernel when a thread is closed, before the thread object
 * may be reclaimed. The whole operation runs inside the scheduler lock and
 * never yields nor sleeps, so it is safe to call it from rt_thread_close().
 *
 * The reverse pointer is owned by the waiting thread and by the producer that
 * claims it, both of which clear it while they hold the same lock; this
 * function is the only other writer, so a producer that already claimed the
 * waiter never finds a dangling reference.
 *
 * @param   thread is the thread being closed. It may be RT_NULL.
 */
void rt_completion_detach_thread(rt_thread_t thread)
{
    struct rt_completion *completion;
    rt_sched_lock_level_t slvl;
    rt_bool_t locked = RT_FALSE;

    if (thread == RT_NULL)
    {
        return;
    }

    /* rt_thread_close() already holds the scheduler lock, never re-enter it */
    if (!rt_sched_is_locked())
    {
        rt_sched_lock(&slvl);
        locked = RT_TRUE;
    }

    completion = thread->pending_completion;
    if (completion != RT_NULL)
    {
        thread->pending_completion = RT_NULL;

        if (RT_COMPLETION_THREAD(completion) == thread)
        {
            /* drop the reference, keeping the completed flag untouched */
            IPC_STORE(&completion->susp_thread_n_flag,
                      RT_COMPLETION_NEW_STAT(RT_NULL,
                                             RT_COMPLETION_FLAG(completion)),
                      memory_order_relaxed);
        }

        if (thread->completion_wait_state == RT_COMPLETION_WAIT_PENDING)
        {
            /*
             * The wait was aborted from the outside. Revoking wins over
             * consuming a completed flag that was published meanwhile, so a
             * done event of a later wait is never swallowed by this waiter.
             */
            thread->completion_wait_state = RT_COMPLETION_WAIT_REVOKED;
        }
    }

    if (locked)
    {
        rt_sched_unlock(slvl);
    }
}
RTM_EXPORT(rt_completion_detach_thread);
