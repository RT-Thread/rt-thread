/*
 * Copyright (c) 2006-2022, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2024-08-30     heyuanjie87  the first version
 *
 */

#include <rthw.h>
#include <rtthread.h>

#ifdef RT_USING_MODULE
#include <dlmodule.h>
#else
/* Internal to the kernel: dlmodule.h declares the same prototype for the
 * module teardown. */
void rt_thread_defunct_release(rt_thread_t thread);
#endif

#ifndef SYSTEM_THREAD_STACK_SIZE
#define SYSTEM_THREAD_STACK_SIZE IDLE_THREAD_STACK_SIZE
#endif
static rt_list_t _rt_thread_defunct = RT_LIST_OBJECT_INIT(_rt_thread_defunct);
/* Threads a reaper took out of the queue and has not released yet. A node on
 * this list belongs to that reaper alone: nobody else may free the thread, and
 * a reaper moves the node off this list before it releases the thread object,
 * so no walk of this list ever meets a node of a released object. */
static rt_list_t _rt_thread_defunct_claimed = RT_LIST_OBJECT_INIT(_rt_thread_defunct_claimed);
static struct rt_spinlock _defunct_spinlock;
#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
static struct rt_thread rt_system_thread;
rt_align(RT_ALIGN_SIZE) static rt_uint8_t rt_system_stack[SYSTEM_THREAD_STACK_SIZE];
static struct rt_semaphore system_sem;
#endif

/* Is this node linked on that list? Callers hold _defunct_spinlock. */
static rt_bool_t _defunct_on_list(rt_list_t *head, rt_list_t *node)
{
    rt_list_t *pos;

    rt_list_for_each(pos, head)
    {
        if (pos == node)
        {
            return RT_TRUE;
        }
    }

    return RT_FALSE;
}

#ifdef RT_USING_MODULE
/**
 * @brief Register an external delete before the thread is closed.
 *
 * @param thread the thread another flow is about to delete.
 *
 * @return RT_TRUE when the caller owns the delete and must finish it with
 *         rt_thread_defunct_delete_end(), RT_FALSE when the thread already
 *         belongs to somebody else: a reaper claimed it, it is already
 *         queued, another flow is already deleting it, or it is being reaped
 *         and its object is about to go away. The caller must leave such a
 *         thread completely alone.
 *
 * @note Internal to the kernel. rt_thread_close() only marks the thread, and
 *       from that moment the thread is a candidate for a module teardown that
 *       waits for the detachment and then takes the exclusive right to reap
 *       it. That teardown would free an object this flow still cleans up and
 *       queues, so the delete is registered here, before the close, and the
 *       registration ends in the same critical section that queues the
 *       thread.
 */
rt_bool_t rt_thread_defunct_delete_begin(rt_thread_t thread)
{
    rt_base_t level;
    rt_list_t *node = &RT_THREAD_LIST_NODE(thread);
    rt_bool_t mine = RT_TRUE;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
    if (thread->defunct_deleting || thread->defunct_reaping ||
        _defunct_on_list(&_rt_thread_defunct_claimed, node) ||
        _defunct_on_list(&_rt_thread_defunct, node))
    {
        /* Somebody already owns the thread: continuing would hand one thread
         * object to two flows. A thread that is being reaped has already lost
         * its claim and its object is going away: registering a delete on it
         * would close, clean up and queue a thread that is released while this
         * flow is still inside it. */
        mine = RT_FALSE;
    }
    else
    {
        thread->defunct_deleting = RT_TRUE;
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);

    return mine;
}

/**
 * @brief End an external delete: clear the registration and queue the thread.
 *
 * @param thread the thread the caller registered with
 *        rt_thread_defunct_delete_begin().
 *
 * @note Internal to the kernel. The registration is cleared and the thread is
 *       queued under the same lock, so there is no moment at which the thread
 *       is neither protected nor owned: a teardown that finds it queued takes
 *       it only after this flow has stopped touching it. A thread that is being
 *       reaped is not queued: its object is going away and its node must not
 *       reach the queue.
 */
void rt_thread_defunct_delete_end(rt_thread_t thread)
{
    rt_base_t level;
    rt_list_t *node = &RT_THREAD_LIST_NODE(thread);
    rt_bool_t queued = RT_FALSE;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
    thread->defunct_deleting = RT_FALSE;
    if (!thread->defunct_reaping &&
        !_defunct_on_list(&_rt_thread_defunct_claimed, node) &&
        !_defunct_on_list(&_rt_thread_defunct, node))
    {
        rt_list_insert_after(&_rt_thread_defunct, node);
        queued = RT_TRUE;
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);
    if (queued)
    {
#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
        rt_sem_release(&system_sem);
#endif
    }
}
#endif /* RT_USING_MODULE */

/**
 * @brief Enqueue a thread to defunct queue.
 *
 * @param thread the thread to be enqueued.
 *
 * @note It must be called between rt_hw_interrupt_disable and rt_hw_interrupt_enable
 */
void rt_thread_defunct_enqueue(rt_thread_t thread)
{
    rt_base_t level;
    rt_list_t *node = &RT_THREAD_LIST_NODE(thread);
    rt_bool_t queued = RT_FALSE;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
#ifdef RT_USING_MODULE
    if (thread->defunct_deleting)
    {
        /* Another flow is deleting this thread right now and puts it on the
         * queue itself when it is done: queueing it here would hand one
         * thread object to two flows. */
        rt_spin_unlock_irqrestore(&_defunct_spinlock, level);
        return;
    }
    if (thread->defunct_reaping)
    {
        /* The claim has already been dropped and the object is going away:
         * queueing its node would leave a node of a released object on the
         * queue and hand it to a second reaper. */
        rt_spin_unlock_irqrestore(&_defunct_spinlock, level);
        return;
    }
#endif
    /* A node that is already claimed belongs to the reaper that took it, and
     * a node that is already queued must not be queued twice. Either would
     * hand one thread object to two reapers. */
    if (!_defunct_on_list(&_rt_thread_defunct_claimed, node) &&
        !_defunct_on_list(&_rt_thread_defunct, node))
    {
        rt_list_insert_after(&_rt_thread_defunct, node);
        queued = RT_TRUE;
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);
    if (queued)
    {
#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
        rt_sem_release(&system_sem);
#endif
    }
}

/**
 * @brief Dequeue a thread from defunct queue.
 *
 * @return the thread that was queued first, or RT_NULL when the queue is
 *         empty. The node is returned orphaned, as it always was.
 */
rt_thread_t rt_thread_defunct_dequeue(void)
{
    rt_base_t level;
    rt_thread_t thread = RT_NULL;
    rt_list_t *l = &_rt_thread_defunct;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
    if (!rt_list_isempty(l))
    {
        thread = RT_THREAD_LIST_NODE_ENTRY(l->next);
        rt_list_remove(&RT_THREAD_LIST_NODE(thread));
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);

    return thread;
}

/* Take the head of the queue and register the caller as the only owner of
 * that thread: the node moves to the claimed list, and every later take of
 * the same thread fails until the owner releases it. */
static rt_thread_t _defunct_claim_next(void)
{
    rt_base_t level;
    rt_thread_t thread = RT_NULL;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
    if (!rt_list_isempty(&_rt_thread_defunct))
    {
        thread = RT_THREAD_LIST_NODE_ENTRY(_rt_thread_defunct.next);
        rt_list_remove(&RT_THREAD_LIST_NODE(thread));
        rt_list_insert_after(&_rt_thread_defunct_claimed, &RT_THREAD_LIST_NODE(thread));
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);

    return thread;
}

#ifdef RT_USING_MODULE
/**
 * @brief Claim a thread that no reaper owns yet.
 *
 * @param thread the thread to claim.
 *
 * @return RT_TRUE when the caller owns the only right to reap the thread:
 *         the node was still queued and has been removed by this call, or the
 *         thread was never queued at all. RT_FALSE when a reaper already took
 *         the thread out of the queue and has not released it: the caller must
 *         leave the thread alone.
 *
 * @note Internal to the kernel: it is what a module teardown uses to take the
 *       exclusive right to destroy a subthread. The node is registered on the
 *       claimed list on success, so the same thread can never be taken twice,
 *       and the owner must call rt_thread_defunct_release() before the object
 *       goes away.
 *
 * @note The queue is the only place a thread is claimed from, so the answer is
 *       taken under _defunct_spinlock. A thread that is on neither list was
 *       never enqueued; the caller must only ask for a thread it has already
 *       seen detached, because a detached thread can no longer enqueue itself.
 */
rt_bool_t rt_thread_defunct_take(rt_thread_t thread)
{
    rt_base_t level;
    rt_bool_t taken = RT_TRUE;
    rt_list_t *node = &RT_THREAD_LIST_NODE(thread);

    level = rt_spin_lock_irqsave(&_defunct_spinlock);

    if (thread->defunct_deleting)
    {
        /* Another flow is deleting this thread right now: it is closed, so it
         * may already be detached, but the deleting flow still cleans it up
         * and queues it. Freeing it here would leave that flow with a released
         * object, so the caller has to come back later. */
        taken = RT_FALSE;
    }
    else if (thread->defunct_reaping)
    {
        /* The claim has already been dropped and the object is going away:
         * taking it again would hand one thread object to two flows, and the
         * caller would read a thread that is released right behind this
         * answer. The caller has to leave the thread completely alone. */
        taken = RT_FALSE;
    }
    else if (_defunct_on_list(&_rt_thread_defunct_claimed, node))
    {
        /* A reaper owns the thread and will release it. */
        taken = RT_FALSE;
    }

    if (taken)
    {
        /* Nobody owns it: drop the node if it is still queued, so that no
         * later pass can take the same thread away from this caller. */
        rt_list_t *pos;

        rt_list_for_each(pos, &_rt_thread_defunct)
        {
            if (pos == node)
            {
                rt_list_remove(node);
                break;
            }
        }
        /* Register this caller as the owner, so that a second take of the
         * same thread fails until the object has been released. */
        rt_list_insert_after(&_rt_thread_defunct_claimed, node);
    }

    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);

    return taken;
}
#endif /* RT_USING_MODULE */

/**
 * @brief Drop the claim on a thread that is about to be released.
 *
 * @param thread the thread the caller owns.
 *
 * @note Internal to the kernel. It must run before the object goes away, so
 *       that no walk of the claimed list ever meets the node of a released
 *       object. A thread that is not claimed is left alone.
 *
 * @note The thread is marked as being reaped under the same lock that takes
 *       the node off the claimed list. Between this call and the object going
 *       away the type of the object is still valid and its node is on neither
 *       list, so without that mark a delete registered on another core would
 *       be accepted and would then close, clean up and queue a thread that is
 *       released underneath it. The mark is only cleared by _thread_init().
 */
void rt_thread_defunct_release(rt_thread_t thread)
{
    rt_base_t level;
    rt_list_t *node = &RT_THREAD_LIST_NODE(thread);
    rt_list_t *pos;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
#ifdef RT_USING_MODULE
    /* From here on the object is going away and nobody may register a delete,
     * take the thread or queue it again until it has been reinitialised. */
    thread->defunct_reaping = RT_TRUE;
#endif /* RT_USING_MODULE */
    rt_list_for_each(pos, &_rt_thread_defunct_claimed)
    {
        if (pos == node)
        {
            rt_list_remove(node);
            break;
        }
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);
}

/* Hand a thread this pass could not reap back to the queue, at its tail, and
 * drop the claim: the pass moves on to whatever is behind it, so one busy
 * thread can never keep unrelated threads from being released. Nothing has to
 * find the thread back by address: the node itself is what is queued. */
static void _defunct_put_back(rt_thread_t thread)
{
    rt_base_t level;
    rt_list_t *node = &RT_THREAD_LIST_NODE(thread);

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
    rt_list_remove(node);
    rt_list_insert_before(&_rt_thread_defunct, node);
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);
#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
    rt_sem_release(&system_sem);
#endif
}

/* How many threads are waiting. One pass visits at most this many, so a
 * thread it has to leave behind can never keep the pass spinning on it. */
static int _defunct_queue_len(void)
{
    rt_base_t level;
    rt_list_t *pos;
    int len = 0;

    level = rt_spin_lock_irqsave(&_defunct_spinlock);
    rt_list_for_each(pos, &_rt_thread_defunct)
    {
        len++;
    }
    rt_spin_unlock_irqrestore(&_defunct_spinlock, level);

    return len;
}

/* A thread can only be reaped once it can never run again. Closing a thread
 * only sets RT_THREAD_CLOSE: on SMP the core that was running it keeps
 * executing it until its next reschedule, and only that reschedule detaches
 * it. Reaping such a thread would destroy an object, and clear the dlopen()
 * token of a load, that another core is still using. */
static rt_bool_t _defunct_thread_stopped(rt_thread_t thread)
{
    rt_sched_lock_level_t slvl;
    rt_bool_t stopped;

    rt_sched_lock(&slvl);
    stopped = (RT_SCHED_CTX(thread).stat & RT_THREAD_STAT_MASK) == RT_THREAD_CLOSE;
#ifdef RT_USING_SMP
    if (stopped && RT_SCHED_CTX(thread).oncpu != RT_CPU_DETACHED)
    {
        /* Still running on another core until its next reschedule. */
        stopped = RT_FALSE;
    }
#endif
    rt_sched_unlock(slvl);

    return stopped;
}

/**
 * @brief This function will perform system background job when system idle.
 */
void rt_defunct_execute(void)
{
    /* One pass reaps everything it can. A thread it cannot reap yet goes back
     * to the tail of the queue and the pass moves on, so a module that is
     * still running, or a thread another core has not detached yet, can never
     * keep unrelated threads from being released. The pass visits at most as
     * many threads as were waiting when it started, so it always ends. */
    int budget = _defunct_queue_len();
    rt_bool_t retried = RT_FALSE;

    while (budget > 0)
    {
        rt_thread_t thread;
        void (*cleanup)(struct rt_thread *tid);

#ifdef RT_USING_MODULE
        struct rt_dlmodule *module = RT_NULL;
#endif
        /* get defunct thread: taking the head of the queue also registers this
         * pass as the only owner of that thread. */
        thread = _defunct_claim_next();
        if (thread == RT_NULL)
        {
            break;
        }
        budget--;

        /* The object is only safe to reap once the thread itself can never
         * run again. A thread closed while it was executing on another core
         * may still be inside module_init() or dlopen(): clearing its dlopen
         * token or destroying its object now would release a module that core
         * still initializes. Give it back and go on with what is behind it. */
        if (!_defunct_thread_stopped(thread))
        {
            _defunct_put_back(thread);
            retried = RT_TRUE;
            continue;
        }

#ifdef RT_USING_MODULE
        /* The thread object is going away, so a dlopen() load it started can
         * never run again. Only the inflight token is cleared here: the
         * rollback itself stays in a sleepable context. */
        rt_dlopen_thread_gone(thread);
#endif

#ifdef RT_USING_MODULE
        module = (struct rt_dlmodule *)thread->parent.module_id;
        if (module)
        {
            rt_bool_t consumed = RT_FALSE;

            /* A module teardown destroys every thread that is still linked in
             * the module object list, and it may only do so for a thread it
             * owns. This pass keeps the claim and hands the thread it owns to
             * the teardown explicitly: the node never goes back on the queue,
             * so no other core can take it, and nothing has to find it back by
             * address afterwards. A module that still has a main thread is
             * only ever torn down by that main thread: any other thread of the
             * module is unlinked from the module and comes back as a plain
             * thread, so it is reaped below without waiting for the module. */
            if (dlmodule_destroy_claimed(module, thread, &consumed) != RT_EOK &&
                !consumed)
            {
                /* The module is being destroyed right now, its main thread is
                 * still walking the object list, it is still loading, or it is
                 * still referenced: retry on a later pass, and let the threads
                 * behind this one be reaped in the meantime. */
                _defunct_put_back(thread);
                retried = RT_TRUE;
                continue;
            }

            if (consumed)
            {
                /* The teardown took the thread over and released it: this pass
                 * must not touch the object anymore. */
                continue;
            }

            /* The teardown did not need this thread (a module main thread is
             * not linked in the module object list), so this pass still owns
             * it and reaps it below. */
        }
#endif

#ifdef RT_USING_SIGNALS
        rt_thread_free_sig(thread);
#endif

        /* store the point of "thread->cleanup" avoid to lose */
        cleanup = thread->cleanup;

        /* if it's a system object, detach it */
        if (rt_object_is_systemobject((rt_object_t)thread) == RT_TRUE)
        {
            /* detach this object */
            rt_object_detach((rt_object_t)thread);

#ifdef RT_USING_HEAP
#ifdef RT_USING_MEM_PROTECTION
            if (thread->mem_regions != RT_NULL)
            {
                RT_KERNEL_FREE(thread->mem_regions);
            }
#endif
#endif
            /* A static object's cleanup is allowed to release the thread object
             * itself: a pthread frees its control block there. Everything that
             * reads the thread must therefore happen before it, and the claim
             * must be dropped first, so that no walk of the claimed list ever
             * meets the node of a released object. This pass ends right after
             * cleanup(): the thread must not be touched again. */
            rt_thread_defunct_release(thread);

            if (cleanup != RT_NULL)
            {
                cleanup(thread);
            }

            continue;
        }

        /* invoke thread cleanup */
        if (cleanup != RT_NULL)
        {
            cleanup(thread);
        }

        /* The object is about to go away: drop the claim, so that no walk of
         * the claimed list ever meets the node of a released object. */
        rt_thread_defunct_release(thread);

#ifdef RT_USING_HEAP
#ifdef RT_USING_MEM_PROTECTION
        if (thread->mem_regions != RT_NULL)
        {
            RT_KERNEL_FREE(thread->mem_regions);
        }
#endif
        /* release thread's stack */
#ifdef RT_USING_HW_STACK_GUARD
        RT_KERNEL_FREE(thread->stack_buf);
#else
        RT_KERNEL_FREE(thread->stack_addr);
#endif
        /* delete thread object */
        rt_object_delete((rt_object_t)thread);
#endif
    }

#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
    if (retried)
    {
        /* Something is still waiting for another core to let go of it: do not
         * spin on it, the next pass picks it up from the queue again. */
        rt_thread_mdelay(1);
    }
#else
    RT_UNUSED(retried);
#endif
}

#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
static void rt_thread_system_entry(void *parameter)
{
    RT_UNUSED(parameter);

    while (1)
    {
        int ret = rt_sem_take(&system_sem, RT_WAITING_FOREVER);
        if (ret != RT_EOK)
        {
            rt_kprintf("failed to sem_take() error %d\n", ret);
            RT_ASSERT(0);
        }
        rt_defunct_execute();
    }
}
#endif

void rt_thread_defunct_init(void)
{
    RT_ASSERT(RT_THREAD_PRIORITY_MAX > 2);

    rt_spin_lock_init(&_defunct_spinlock);

#if defined(RT_USING_SMP) || defined(RT_USING_SMART)
    rt_sem_init(&system_sem, "defunct", 0, RT_IPC_FLAG_FIFO);

    /* create defunct thread */
    rt_thread_init(&rt_system_thread,
                   "tsystem",
                   rt_thread_system_entry,
                   RT_NULL,
                   rt_system_stack,
                   sizeof(rt_system_stack),
                   RT_THREAD_PRIORITY_MAX - 2,
                   32);
    /* startup */
    rt_thread_startup(&rt_system_thread);
#endif
}
