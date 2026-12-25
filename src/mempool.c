/*
 * Copyright (c) 2006-2022, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2006-05-27     Bernard      implement memory pool
 * 2006-06-03     Bernard      fix the thread timer init bug
 * 2006-06-30     Bernard      fix the allocate/free block bug
 * 2006-08-04     Bernard      add hook support
 * 2006-08-10     Bernard      fix interrupt bug in rt_mp_alloc
 * 2010-07-13     Bernard      fix RT_ALIGN issue found by kuronca
 * 2010-10-26     yi.qiu       add module support in rt_mp_delete
 * 2011-01-24     Bernard      add object allocation check.
 * 2012-03-22     Bernard      fix align issue in rt_mp_init and rt_mp_create.
 * 2022-01-07     Gabriel      Moving __on_rt_xxxxx_hook to mempool.c
 * 2023-09-15     xqyjlj       perf rt_hw_interrupt_disable/enable
 * 2023-12-10     xqyjlj       fix spinlock assert
 */

#include <rthw.h>
#include <rtthread.h>

#ifdef RT_USING_MEMPOOL

#if defined(RT_USING_HOOK) && defined(RT_HOOK_USING_FUNC_PTR)
static void (*rt_mp_alloc_hook)(struct rt_mempool *mp, void *block);
static void (*rt_mp_free_hook)(struct rt_mempool *mp, void *block);

/**
 * @addtogroup group_hook
 */

/**@{*/

/**
 * @brief This function will set a hook function, which will be invoked when a memory
 *        block is allocated from the memory pool.
 *
 * @param hook the hook function
 */
void rt_mp_alloc_sethook(void (*hook)(struct rt_mempool *mp, void *block))
{
    rt_mp_alloc_hook = hook;
}

/**
 * @brief This function will set a hook function, which will be invoked when a memory
 *        block is released to the memory pool.
 *
 * @param hook the hook function
 */
void rt_mp_free_sethook(void (*hook)(struct rt_mempool *mp, void *block))
{
    rt_mp_free_hook = hook;
}

/**@}*/
#endif /* RT_USING_HOOK */

/**
 * @addtogroup group_memory_management
 */

/**@{*/

#ifdef RT_USING_HEAP
static void _mp_destroy(rt_mp_t mp)
{
    rt_free(mp->start_address);
    rt_object_delete(&(mp->parent));
}

#endif /* RT_USING_HEAP */

static void _mp_put(rt_mp_t mp)
{
#ifdef RT_USING_HEAP
    if (rt_atomic_sub(&(mp->ref_count), 1) == 1)
    {
        _mp_destroy(mp);
    }
#else
    rt_atomic_sub(&(mp->ref_count), 1);
#endif
}

struct _mp_thread_guard
{
    rt_list_t list;
    rt_thread_t thread;
    rt_mp_t mp;
    rt_thread_cleanup_t prev_cleanup;
    rt_bool_t registered;
};

static rt_list_t _mp_thread_guard_list = RT_LIST_OBJECT_INIT(_mp_thread_guard_list);
static struct rt_spinlock _mp_thread_guard_lock = RT_SPINLOCK_INIT;

static void _mp_thread_cleanup(struct rt_thread *tid)
{
    rt_list_t *node;
    rt_list_t *next;
    rt_mp_t mp = RT_NULL;
    rt_thread_cleanup_t prev_cleanup = RT_NULL;
    rt_base_t level;

    level = rt_spin_lock_irqsave(&_mp_thread_guard_lock);
    rt_list_for_each_safe(node, next, &_mp_thread_guard_list)
    {
        struct _mp_thread_guard *guard = rt_list_entry(node, struct _mp_thread_guard, list);

        if (guard->thread == tid && guard->registered)
        {
            guard->registered = RT_FALSE;
            mp = guard->mp;
            guard->mp = RT_NULL;
            prev_cleanup = guard->prev_cleanup;
            rt_list_remove(&guard->list);
            if (tid->cleanup == _mp_thread_cleanup)
            {
                tid->cleanup = prev_cleanup;
            }
            break;
        }
    }
    rt_spin_unlock_irqrestore(&_mp_thread_guard_lock, level);

    if (mp != RT_NULL)
    {
        _mp_put(mp);
    }
    if (prev_cleanup != RT_NULL)
    {
        prev_cleanup(tid);
    }
}

static rt_bool_t _mp_thread_guard_begin(struct _mp_thread_guard *guard, rt_mp_t mp)
{
    rt_thread_t self = rt_thread_self();
    rt_base_t level;
    rt_base_t object_level;

    rt_list_init(&guard->list);
    guard->thread = self;
    guard->mp = mp;
    guard->prev_cleanup = RT_NULL;
    guard->registered = RT_FALSE;

    object_level = rt_spin_lock_irqsave(&mp->spinlock);
    if (mp->deleting)
    {
        guard->mp = RT_NULL;
        rt_spin_unlock_irqrestore(&mp->spinlock, object_level);
        return RT_FALSE;
    }
    rt_atomic_add(&mp->ref_count, 1);
#if defined(RT_USING_HEAP) && defined(RT_USING_SMP)
    if (rt_interrupt_get_nest() != 0)
    {
        rt_atomic_add(&mp->irq_users, 1);
    }
#endif

    if (self == RT_NULL || rt_interrupt_get_nest() != 0)
    {
        rt_spin_unlock_irqrestore(&mp->spinlock, object_level);
        return RT_TRUE;
    }

    level = rt_spin_lock_irqsave(&_mp_thread_guard_lock);
    guard->prev_cleanup = self->cleanup;
    rt_list_insert_after(&_mp_thread_guard_list, &guard->list);
    self->cleanup = _mp_thread_cleanup;
    guard->registered = RT_TRUE;
    rt_spin_unlock_irqrestore(&_mp_thread_guard_lock, level);
    rt_spin_unlock_irqrestore(&mp->spinlock, object_level);
    return RT_TRUE;
}

static void _mp_thread_guard_end(struct _mp_thread_guard *guard)
{
    rt_thread_t self = rt_thread_self();
    rt_mp_t mp = RT_NULL;
    rt_base_t level;
    rt_bool_t destroy = RT_FALSE;

    if (!guard->registered)
    {
        if (guard->mp != RT_NULL)
        {
            _mp_put(guard->mp);
            guard->mp = RT_NULL;
        }
        return;
    }

    level = rt_spin_lock_irqsave(&_mp_thread_guard_lock);
    if (guard->registered)
    {
        guard->registered = RT_FALSE;
        mp = guard->mp;
        guard->mp = RT_NULL;
        rt_list_remove(&guard->list);
        if (self != RT_NULL && self->cleanup == _mp_thread_cleanup)
        {
            self->cleanup = guard->prev_cleanup;
        }
    }
    if (mp != RT_NULL)
    {
        destroy = rt_atomic_sub(&mp->ref_count, 1) == 1;
    }
    rt_spin_unlock_irqrestore(&_mp_thread_guard_lock, level);

#ifdef RT_USING_HEAP
    /* The heap destructor may block. */
    if (destroy)
    {
        _mp_destroy(mp);
    }
#else
    RT_UNUSED(destroy);
#endif
}

/**
 * @brief  This function will initialize a memory pool object, normally which is used
 *         for static object.
 *
 * @param  mp is the memory pool object.
 *
 * @param  name is the name of the memory pool.
 *
 * @param  start is the start address of the memory pool.
 *
 * @param  size is the total size of the memory pool.
 *
 * @param  block_size is the size for each block..
 *
 * @return RT_EOK
 */
rt_err_t rt_mp_init(struct rt_mempool *mp,
                    const char *name,
                    void *start,
                    rt_size_t size,
                    rt_size_t block_size)
{
    rt_uint8_t *block_ptr;
    rt_size_t offset;

    /* parameter check */
    RT_ASSERT(mp != RT_NULL);
    RT_ASSERT(name != RT_NULL);
    RT_ASSERT(start != RT_NULL);
    RT_ASSERT(size > 0 && block_size > 0);

    /* initialize object */
    rt_object_init(&(mp->parent), RT_Object_Class_MemPool, name);

    /* initialize memory pool */
    mp->start_address = start;
    mp->size = RT_ALIGN_DOWN(size, RT_ALIGN_SIZE);

    /* align the block size */
    block_size = RT_ALIGN(block_size, RT_ALIGN_SIZE);
    mp->block_size = block_size;

    /* align to align size byte */
    mp->block_total_count = mp->size / (mp->block_size + sizeof(rt_uint8_t *));
    mp->block_free_count = mp->block_total_count;

    /* initialize suspended thread list */
    rt_list_init(&(mp->suspend_thread));

    /* initialize free block list */
    block_ptr = (rt_uint8_t *)mp->start_address;
    for (offset = 0; offset < mp->block_total_count; offset++)
    {
        *(rt_uint8_t **)(block_ptr + offset * (block_size + sizeof(rt_uint8_t *))) =
            (rt_uint8_t *)(block_ptr + (offset + 1) * (block_size + sizeof(rt_uint8_t *)));
    }

    *(rt_uint8_t **)(block_ptr + (offset - 1) * (block_size + sizeof(rt_uint8_t *))) =
        RT_NULL;

    mp->block_list = block_ptr;
    rt_spin_lock_init(&(mp->spinlock));

    rt_atomic_store(&(mp->ref_count), 1);
    mp->deleting = RT_FALSE;
#if defined(RT_USING_HEAP) && defined(RT_USING_SMP)
    rt_atomic_store(&mp->irq_users, 0);
#endif

    return RT_EOK;
}
RTM_EXPORT(rt_mp_init);

/**
 * @brief  This function will detach a memory pool from system object management.
 *
 * @param  mp is the memory pool object.
 *
 * @return RT_EOK
 */
rt_err_t rt_mp_detach(struct rt_mempool *mp)
{
    rt_base_t level;

    /* parameter check */
    RT_ASSERT(mp != RT_NULL);
    RT_ASSERT(rt_object_get_type(&mp->parent) == RT_Object_Class_MemPool);
    RT_ASSERT(rt_object_is_systemobject(&mp->parent));

    level = rt_spin_lock_irqsave(&(mp->spinlock));
    /* wake up all suspended threads */
    rt_susp_list_resume_all(&mp->suspend_thread, RT_ERROR);

    /* detach object */
    rt_object_detach(&(mp->parent));
    rt_spin_unlock_irqrestore(&(mp->spinlock), level);

    return RT_EOK;
}
RTM_EXPORT(rt_mp_detach);

#ifdef RT_USING_HEAP
/**
 * @brief This function will create a mempool object and allocate the memory pool from
 *        heap.
 *
 * @param name is the name of memory pool.
 *
 * @param block_count is the count of blocks in memory pool.
 *
 * @param block_size is the size for each block.
 *
 * @return the created mempool object
 */
rt_mp_t rt_mp_create(const char *name,
                     rt_size_t block_count,
                     rt_size_t block_size)
{
    rt_uint8_t *block_ptr;
    struct rt_mempool *mp;
    rt_size_t offset;

    RT_DEBUG_NOT_IN_INTERRUPT;

    /* parameter check */
    RT_ASSERT(name != RT_NULL);
    RT_ASSERT(block_count > 0 && block_size > 0);

    /* allocate object */
    mp = (struct rt_mempool *)rt_object_allocate(RT_Object_Class_MemPool, name);
    /* allocate object failed */
    if (mp == RT_NULL)
    {
        return RT_NULL;
    }

    /* initialize memory pool */
    block_size = RT_ALIGN(block_size, RT_ALIGN_SIZE);
    mp->block_size = block_size;
    mp->size = (block_size + sizeof(rt_uint8_t *)) * block_count;

    /* allocate memory */
    mp->start_address = rt_malloc((block_size + sizeof(rt_uint8_t *)) *
                                  block_count);
    if (mp->start_address == RT_NULL)
    {
        /* no memory, delete memory pool object */
        rt_object_delete(&(mp->parent));

        return RT_NULL;
    }

    mp->block_total_count = block_count;
    mp->block_free_count = mp->block_total_count;

    /* initialize suspended thread list */
    rt_list_init(&(mp->suspend_thread));

    /* initialize free block list */
    block_ptr = (rt_uint8_t *)mp->start_address;
    for (offset = 0; offset < mp->block_total_count; offset++)
    {
        *(rt_uint8_t **)(block_ptr + offset * (block_size + sizeof(rt_uint8_t *))) = block_ptr + (offset + 1) * (block_size + sizeof(rt_uint8_t *));
    }

    *(rt_uint8_t **)(block_ptr + (offset - 1) * (block_size + sizeof(rt_uint8_t *))) = RT_NULL;

    mp->block_list = block_ptr;
    rt_spin_lock_init(&(mp->spinlock));

    rt_atomic_store(&(mp->ref_count), 1);
    mp->deleting = RT_FALSE;
#if defined(RT_USING_HEAP) && defined(RT_USING_SMP)
    rt_atomic_store(&mp->irq_users, 0);
#endif

    return mp;
}
RTM_EXPORT(rt_mp_create);

/**
 * @brief This function will delete a memory pool and release the object memory.
 *
 * @param mp is the memory pool object.
 *
 * @return RT_EOK on success, or -RT_EBUSY if blocks are still allocated.
 *         Return all allocated blocks before retrying deletion.
 */
rt_err_t rt_mp_delete(rt_mp_t mp)
{
    rt_base_t level;

    RT_DEBUG_NOT_IN_INTERRUPT;

    /* parameter check */
    RT_ASSERT(mp != RT_NULL);
    RT_ASSERT(rt_object_get_type(&mp->parent) == RT_Object_Class_MemPool);
    RT_ASSERT(rt_object_is_systemobject(&mp->parent) == RT_FALSE);

    level = rt_spin_lock_irqsave(&(mp->spinlock));
    if (mp->deleting)
    {
        rt_spin_unlock_irqrestore(&(mp->spinlock), level);
        return -RT_EINVAL;
    }

    if (mp->block_free_count != mp->block_total_count)
    {
        rt_spin_unlock_irqrestore(&(mp->spinlock), level);
        return -RT_EBUSY;
    }

    mp->deleting = RT_TRUE;
    /* wake up all suspended threads */
    rt_susp_list_resume_all(&mp->suspend_thread, RT_ERROR);

    rt_spin_unlock_irqrestore(&(mp->spinlock), level);

    /* Drop the owner reference.  A waiting allocator keeps the pool alive
     * until it has left rt_mp_alloc(). */
#ifdef RT_USING_SMP
    while (rt_atomic_load(&mp->irq_users) != 0)
    {
        rt_thread_yield();
    }
#endif
    _mp_put(mp);

    return RT_EOK;
}
RTM_EXPORT(rt_mp_delete);
#endif /* RT_USING_HEAP */

/**
 * @brief This function will allocate a block from memory pool.
 *
 * @param mp is the memory pool object.
 *
 * @param time is the maximum waiting time for allocating memory.
 *             - 0 for not waiting, allocating memory immediately.
 *
 * @return the allocated memory block or RT_NULL on allocated failed.
 */
static void *_rt_mp_alloc(rt_mp_t mp, rt_int32_t time)
{
    rt_uint8_t *block_ptr;
    rt_base_t level;
    struct rt_thread *thread;
    rt_uint32_t before_sleep = 0;

    /* parameter check */
    RT_ASSERT(mp != RT_NULL);

    /* get current thread */
    thread = rt_thread_self();

    level = rt_spin_lock_irqsave(&(mp->spinlock));

    while (1)
    {
        if (mp->deleting)
        {
            rt_spin_unlock_irqrestore(&(mp->spinlock), level);
            rt_set_errno(-RT_EINVAL);
            return RT_NULL;
        }

        if (mp->block_free_count != 0)
        {
            break;
        }

        /* memory block is unavailable. */
        if (time == 0)
        {
            rt_spin_unlock_irqrestore(&(mp->spinlock), level);

            rt_set_errno(-RT_ETIMEOUT);

            return RT_NULL;
        }

        RT_DEBUG_NOT_IN_INTERRUPT;

        thread->error = RT_EOK;

        /* need suspend thread */
        rt_thread_suspend_to_list(thread, &mp->suspend_thread, RT_IPC_FLAG_FIFO, RT_UNINTERRUPTIBLE);

        if (time > 0)
        {
            rt_tick_t time_tick = time;
            /* get the start tick of timer */
            before_sleep = rt_tick_get();

            /* init thread timer and start it */
            rt_timer_control(&(thread->thread_timer),
                             RT_TIMER_CTRL_SET_TIME,
                             &time_tick);
            rt_timer_start(&(thread->thread_timer));
        }

        /* enable interrupt */
        rt_spin_unlock_irqrestore(&(mp->spinlock), level);

        /* do a schedule */
        rt_schedule();

        if (thread->error != RT_EOK)
        {
            return RT_NULL;
        }

        if (time > 0)
        {
            time -= rt_tick_get() - before_sleep;
            if (time < 0)
            {
                time = 0;
            }
        }
        level = rt_spin_lock_irqsave(&(mp->spinlock));
    }

    /* memory block is available. decrease the free block counter */
    mp->block_free_count--;

    /* get block from block list */
    block_ptr = mp->block_list;
    RT_ASSERT(block_ptr != RT_NULL);

    /* Setup the next free node. */
    mp->block_list = *(rt_uint8_t **)block_ptr;

    /* point to memory pool */
    *(rt_uint8_t **)block_ptr = (rt_uint8_t *)mp;

    rt_spin_unlock_irqrestore(&(mp->spinlock), level);

    RT_OBJECT_HOOK_CALL(rt_mp_alloc_hook,
                        (mp, (rt_uint8_t *)(block_ptr + sizeof(rt_uint8_t *))));

    return (rt_uint8_t *)(block_ptr + sizeof(rt_uint8_t *));
}

void *rt_mp_alloc(rt_mp_t mp, rt_int32_t time)
{
    void *block;
    struct _mp_thread_guard guard;

    RT_ASSERT(mp != RT_NULL);

    if (!_mp_thread_guard_begin(&guard, mp))
    {
        rt_set_errno(-RT_EINVAL);
        return RT_NULL;
    }

    block = _rt_mp_alloc(mp, time);
#if defined(RT_USING_HEAP) && defined(RT_USING_SMP)
    if (rt_interrupt_get_nest() != 0)
    {
        rt_atomic_sub(&mp->ref_count, 1);
        rt_atomic_sub(&mp->irq_users, 1);
        return block;
    }
#endif
    _mp_thread_guard_end(&guard);

    return block;
}
RTM_EXPORT(rt_mp_alloc);

/**
 * @brief This function will release a memory block.
 *
 * @param block the address of memory block to be released.
 */
void rt_mp_free(void *block)
{
    rt_uint8_t **block_ptr;
    struct rt_mempool *mp;
    rt_base_t level;

    /* parameter check */
    if (block == RT_NULL)
    {
        return;
    }

    /* get the control block of pool which the block belongs to */
    block_ptr = (rt_uint8_t **)((rt_uint8_t *)block - sizeof(rt_uint8_t *));
    mp = (struct rt_mempool *)*block_ptr;

    RT_OBJECT_HOOK_CALL(rt_mp_free_hook, (mp, block));

    level = rt_spin_lock_irqsave(&(mp->spinlock));

    /* increase the free block count */
    mp->block_free_count++;

    /* link the block into the block list */
    *block_ptr = mp->block_list;
    mp->block_list = (rt_uint8_t *)block_ptr;

    if (rt_susp_list_dequeue(&mp->suspend_thread, RT_EOK))
    {
        rt_spin_unlock_irqrestore(&(mp->spinlock), level);

        /* do a schedule */
        rt_schedule();

        return;
    }
    rt_spin_unlock_irqrestore(&(mp->spinlock), level);
}
RTM_EXPORT(rt_mp_free);

/**@}*/

#endif /* RT_USING_MEMPOOL */
