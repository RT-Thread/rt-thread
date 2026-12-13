/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author      Notes
 * 2018/08/29     Bernard     first version
 */

#include <rthw.h>

#include "dlfcn.h"
#include "dlmodule.h"
#include "dlelf.h"

#ifdef RT_USING_POSIX_FS
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#endif

#define DBG_TAG    "DLMD"
#define DBG_LVL    DBG_INFO
#include <rtdbg.h>          /* must after of DEBUG_ENABLE or some other options*/

static struct rt_module_symtab *_rt_module_symtab_begin = RT_NULL;
static struct rt_module_symtab *_rt_module_symtab_end   = RT_NULL;

#if defined(__IAR_SYSTEMS_ICC__) /* for IAR compiler */
    #pragma section="RTMSymTab"
#endif

/**
 * @brief  Extract module name from a file path by stripping directory and extension.
 *
 * @param  path the file path (e.g., "/mnt/sdcard/apps/clock.so")
 * @param  name buffer to store the extracted module name
 * @param  name_size size of the name buffer
 *
 * @note   This function extracts the base name without path and extension.
 *         Examples:
 *         - "/mnt/sdcard/apps/clock.so" -> "clock"
 *         - "/mnt/v1.2/app.so" -> "app" (dots in path are ignored)
 *         - ".hidden" -> ".hidden" (hidden files without extension)
 *         - ".hidden.so" -> ".hidden" (hidden files with extension)
 */
void dlmodule_extract_name(const char *path, char *name, int name_size)
{
    int size;
    const char *first, *end, *ptr, *last_dot;

    RT_ASSERT(path != RT_NULL);
    RT_ASSERT(name != RT_NULL);
    RT_ASSERT(name_size > 0);

    ptr = first = path;
    end = path + rt_strlen(path);

    /* find the start of filename (after last '/') */
    while (*ptr != '\0')
    {
        if (*ptr == '/')
            first = ptr + 1;
        ptr++;
    }

    /* find last extension in filename portion only (after last '/') */
    last_dot = RT_NULL;
    ptr = first;
    while (*ptr != '\0')
    {
        if (*ptr == '.')
            last_dot = ptr;
        ptr++;
    }

    /* determine end position for module name */
    if (last_dot != RT_NULL && last_dot != first)
    {
        /* extension found (dot not at start of filename), strip it */
        end = last_dot;
    }
    /* else: no extension, or filename starts with dot only (e.g., ".hidden"),
     * use entire filename */

    size = end - first;
    if (size <= 0)
    {
        /* defensive: empty path or path ending with "/" */
        size = rt_strlen(first);
    }
    if (size >= name_size)
        size = name_size - 1;

    rt_strncpy(name, first, size);
    name[size] = '\0';
}

/* set the name of module */
static void _dlmodule_set_name(struct rt_dlmodule *module, const char *path)
{
    struct rt_object *object;

    object = &(module->parent);
    dlmodule_extract_name(path, object->name, RT_NAME_MAX);
}

#define RT_MODULE_ARG_MAX    8
static int _rt_module_split_arg(char *cmd, rt_size_t length, char *argv[])
{
    int argc = 0;
    char *ptr = cmd;

    while ((rt_size_t)(ptr - cmd) < length)
    {
        /* strip bank and tab */
        while ((*ptr == ' ' || *ptr == '\t') && ((rt_size_t)(ptr - cmd) < length))
            *ptr++ = '\0';
        /* check whether it's the end of line */
        if ((rt_size_t)(ptr - cmd) >= length) break;

        /* handle string with quote */
        if (*ptr == '"')
        {
            argv[argc++] = ++ptr;

            /* skip this string */
            while (*ptr != '"' && ((rt_size_t)(ptr - cmd) < length))
                if (*ptr ++ == '\\')  ptr ++;
            if ((rt_size_t)(ptr - cmd) >= length) break;

            /* skip '"' */
            *ptr ++ = '\0';
        }
        else
        {
            argv[argc++] = ptr;
            while ((*ptr != ' ' && *ptr != '\t') && ((rt_size_t)(ptr - cmd) < length))
                ptr ++;
        }

        if (argc >= RT_MODULE_ARG_MAX) break;
    }

    return argc;
}

/* invoked by main thread for exit */
static void _dlmodule_exit(void)
{
    struct rt_dlmodule *module;

    module = dlmodule_self();
    if (!module) return; /* not a module thread */

    rt_enter_critical();
    if (module->stat == RT_DLMODULE_STAT_RUNNING)
    {
        struct rt_object    *object = RT_NULL;
        struct rt_list_node *node = RT_NULL;

        /* Exclude new dlopen references before suspending the module. */
        struct rt_object_information *info = rt_object_get_information(RT_Object_Class_Module);
        rt_base_t level = rt_spin_lock_irqsave(&info->spinlock);
        module->stat = RT_DLMODULE_STAT_CLOSING;
        /* The walk below reads every node of object_list, and rt_enter_critical()
         * only protects this core: a subthread that reaches the defunct pass on
         * another core could unlink its node and release the object while the
         * walk still reads it. Publish that the walk is in flight under the same
         * lock the subthread side reads it with, so that side comes back later
         * instead of releasing anything. */
        module->exiting_threads = RT_TRUE;
        rt_spin_unlock_irqrestore(&info->spinlock, level);

        /* suspend all threads in this module */
        for (node = module->object_list.next; node != &(module->object_list); node = node->next)
        {
            object = rt_list_entry(node, struct rt_object, list);

            if ((object->type & ~RT_Object_Class_Static) == RT_Object_Class_Thread)
            {
                rt_thread_t thread = (rt_thread_t)object;

                /* stop timer and suspend thread*/
                if ((RT_SCHED_CTX(thread).stat & RT_THREAD_STAT_MASK) != RT_THREAD_CLOSE &&
                    (RT_SCHED_CTX(thread).stat & RT_THREAD_STAT_MASK) != RT_THREAD_INIT)
                {
                    rt_timer_stop(&(thread->thread_timer));
#if defined(RT_USING_MAILBOX) || defined(RT_USING_MESSAGEQUEUE)
                    /* A suspended module thread cannot finish a claimed
                     * handoff while its module is being torn down. */
                    if (rt_thread_suspend(thread) == RT_EOK)
                    {
                        rt_ipc_handoff_thread_cleanup(thread);
                    }
#else
                    rt_thread_suspend(thread);
#endif
                }
            }
        }

        /* Every node the walk above read is either still linked, or owned by
         * the flow that unlinked it under its own lock: the subthread side may
         * unlink and release again. No spinlock is held across the walk, which
         * suspends threads. */
        level = rt_spin_lock_irqsave(&info->spinlock);
        module->exiting_threads = RT_FALSE;
        rt_spin_unlock_irqrestore(&info->spinlock, level);
    }
    rt_exit_critical();

    return;
}

static void _dlmodule_thread_entry(void* parameter)
{
    int argc = 0;
    char *argv[RT_MODULE_ARG_MAX];

    struct rt_dlmodule *module = (struct rt_dlmodule*)parameter;

    if (module == RT_NULL || module->cmd_line == RT_NULL)
        /* malloc for module_cmd_line failed. */
        return;

    if (module->cmd_line)
    {
        rt_memset(argv, 0x00, sizeof(argv));
        argc = _rt_module_split_arg((char *)module->cmd_line, rt_strlen(module->cmd_line), argv);
        if (argc == 0) goto __exit;
    }

    /* set status of module */
    module->stat = RT_DLMODULE_STAT_RUNNING;

    LOG_D("run main entry: 0x%p with %s",
        module->entry_addr,
        module->cmd_line);

    if (module->entry_addr)
        module->entry_addr(argc, argv);

__exit:
    _dlmodule_exit();

    return ;
}

/**
 * @brief create a dynamic module object and initialize it.
 *
 * @return struct rt_dlmodule* If module create successfully, return the pointer to its rt_dlmodule structure.
 */
struct rt_dlmodule *dlmodule_create(void)
{
    struct rt_dlmodule *module = RT_NULL;

    module = (struct rt_dlmodule*) rt_object_allocate(RT_Object_Class_Module, "module");
    if (module)
    {
        module->stat = RT_DLMODULE_STAT_INIT;
        module->exiting_threads = RT_FALSE;

        /* set initial priority and stack size */
        module->priority = RT_THREAD_PRIORITY_MAX - 1;
        module->stack_size = 2048;

        rt_list_init(&(module->object_list));
    }

    return module;
}

#ifdef RT_USING_SMP
/* rt_thread_close() only marks RT_THREAD_CLOSE: the core that was running the
 * thread keeps executing it until that core reschedules, and only that
 * reschedule detaches it. Handing a dlopen() reservation over or releasing the
 * stack before that point would either leave the reservation owned by a flow
 * that can still run, or free memory the other core still uses. This path
 * never reaches the defunct pass, so nothing would repeat the hand over. */
static void _dlmodule_wait_subthread_detached(rt_thread_t thread)
{
    rt_sched_lock_level_t slvl;

    if (thread == rt_thread_self())
    {
        /* The thread destroys itself: it is never seen detached while it is
         * the one waiting for it. */
        return;
    }

    for (;;)
    {
        rt_bool_t detached;

        rt_sched_lock(&slvl);
        detached = (RT_SCHED_CTX(thread).oncpu == RT_CPU_DETACHED);
        rt_sched_unlock(slvl);

        if (detached)
        {
            return;
        }

        /* Give the core that still runs the thread a chance to reschedule. */
        rt_thread_mdelay(1);
    }
}
#endif /* RT_USING_SMP */

/* Close a subthread of a module and free it, when this flow may own it.
 *
 * owned selects who holds the exclusive right to reap the thread: the caller
 * already owns it, because the defunct pass hands the thread it took over to
 * the teardown, or this flow has to take the thread from the defunct queue
 * first.
 *
 * Returns RT_EOK when the thread has been destroyed here. Returns -RT_EBUSY
 * when the thread must be left alone, and the caller must keep the module
 * alive because the thread that is still to be reaped references it: either
 * the teardown runs on that very thread, or the defunct pass has already
 * taken it out of the defunct queue and owns the only right to reap it. */
static rt_err_t _dlmodule_destroy_subthread(struct rt_dlmodule *module, rt_thread_t thread,
                                            rt_bool_t owned)
{
    struct rt_object_information *info = rt_object_get_information(RT_Object_Class_Module);
    rt_thread_cleanup_t cleanup;
    rt_base_t level;

    RT_ASSERT(thread->parent.module_id== module);

    if (thread == rt_thread_self())
    {
        /* The teardown runs on this thread. Closing it and releasing its
         * stack would destroy the memory this flow is executing on, and the
         * thread never reaches the defunct pass on its own while it is the
         * one tearing the module down. Leave it to its own exit path, which
         * enqueues it and lets the defunct pass reap it. */
        return -RT_EBUSY;
    }

    /* Retire the main thread record before the object goes away: it is the
     * token that tells the teardown apart from a plain subthread, and a
     * teardown that fails half way keeps the module alive. */
    level = rt_spin_lock_irqsave(&info->spinlock);
    if (module->main_thread == thread)
    {
        module->main_thread = RT_NULL;
    }
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    /* lock scheduler to prevent scheduling in cleanup function. */
    rt_enter_critical();

    rt_thread_close(thread);

    rt_exit_critical();

#ifdef RT_USING_SMP
    /* The scheduler may still be running the closed thread on another core.
     * Nothing below is safe until it has really left that core. */
    _dlmodule_wait_subthread_detached(thread);
#endif

    /* The closed thread may have returned from its entry on that core and
     * enqueued itself on the defunct queue before it was switched out, and a
     * node that is still queued may also be taken by a running defunct pass.
     * The node is the claim: only the flow that removes it under the queue
     * lock may free the thread, so this path either owns the thread from
     * here on, or it leaves the thread to the flow that owns it. Waiting
     * for the detachment above is what makes this stable: a detached thread
     * can never enqueue itself again. */
    if (!owned && !rt_thread_defunct_take(thread))
    {
        /* The defunct pass owns the thread and will reap it. Releasing the
         * module now would leave that pass with a module that is gone. */
        return -RT_EBUSY;
    }

    /* This path closes and frees the thread without passing _thread_detach()
     * or the defunct pass, so a reservation a dlopen() of this thread still
     * owns would stay on _pending and block the name forever. The thread is
     * confirmed detached above, so the flow can no longer run and the rollback
     * is safe to hand over.
     * No spinlock is held here, so taking _pending_lock and then the module
     * object list lock inside it keeps the documented order. */
    rt_dlopen_thread_gone(thread);

#ifdef RT_USING_SIGNALS
    rt_thread_free_sig(thread);
#endif

    /* store the point of "thread->cleanup" avoid to lose */
    cleanup = thread->cleanup;

    if (thread->parent.type & RT_Object_Class_Static)
    {
        /* detach object */
        rt_object_detach((rt_object_t)thread);

        /* A static object's cleanup is allowed to release the thread object
         * itself: a pthread frees its control block there. Everything that
         * reads the thread therefore happens before it, and the claim is
         * dropped first, so that no walk of the claimed list ever meets the
         * node of a released object. */
        rt_thread_defunct_release(thread);

        /* lock scheduler to prevent scheduling in cleanup function. */
        rt_enter_critical();

        if (cleanup != RT_NULL)
        {
            cleanup(thread);
        }

        rt_exit_critical();

        /* The object may be gone: nothing below may read the thread. */
        return RT_EOK;
    }

    /* lock scheduler to prevent scheduling in cleanup function. */
    rt_enter_critical();

    if (cleanup != RT_NULL)
    {
        cleanup(thread);
    }

    rt_exit_critical();

#ifdef RT_USING_HEAP
    /* release thread's stack */
    RT_KERNEL_FREE(thread->stack_addr);
#endif

    /* The object is about to go away: drop the claim first, so that no walk
     * of the claimed list ever meets the node of a released object. */
    rt_thread_defunct_release(thread);

#ifdef RT_USING_HEAP
    /* delete thread object */
    rt_object_delete((rt_object_t)thread);
#endif

    return RT_EOK;
}

rt_err_t dlmodule_destroy_subthread(struct rt_dlmodule *module, rt_thread_t thread)
{
    return _dlmodule_destroy_subthread(module, thread, RT_FALSE);
}

/* Tear a module down. run_cleanup selects whether the module's own
 * destructor runs: a module whose module_init() never returned must not run
 * it, because the destructor may touch state the initialization never set up.
 * The caller must own the module and must have excluded every other user.
 * claimed is a thread the defunct pass already owns and hands over to this
 * teardown, and consumed reports whether the teardown took it over: a thread
 * that was not needed here stays with the pass that owns it. */
static rt_err_t _dlmodule_teardown(struct rt_dlmodule *module, rt_bool_t run_cleanup,
                                   struct dlmodule_load_ctx *ctx, rt_thread_t claimed,
                                   rt_bool_t *consumed)
{
    struct rt_object_information *info = rt_object_get_information(RT_Object_Class_Module);
    rt_base_t level;
    rt_err_t result = RT_EOK;
    int i;
    struct rt_object *object = RT_NULL;
    struct rt_list_node *node = RT_NULL;

    /* Cleanup can run destructors which need to sleep while draining IPC. */
    if (run_cleanup && module->cleanup_func)
    {
        module->cleanup_func(module);
    }

    /* Tear the mailbox and message queue objects down first. Their storage
     * lives in the module memory space, so an object whose handoff cannot be
     * drained keeps the whole module alive: report the error and let the
     * caller retry instead of freeing memory a handoff thread still uses.
     * Objects already torn down are unlinked from object_list, so a retry
     * only sees what is still pending. No thread is destroyed before this
     * pass succeeded. */
    for (node = module->object_list.next; node != &(module->object_list);)
    {
        object = rt_list_entry(node, struct rt_object, list);

        /* to next node */
        node = node->next;

        switch (object->type & ~RT_Object_Class_Static)
        {
#ifdef RT_USING_MAILBOX
        case RT_Object_Class_MailBox:
            if (object->type & RT_Object_Class_Static)
            {
                result = rt_mb_detach((rt_mailbox_t)object);
            }
            else
            {
                result = rt_mb_delete((rt_mailbox_t)object);
            }
            break;
#endif
#ifdef RT_USING_MESSAGEQUEUE
        case RT_Object_Class_MessageQueue:
            if (object->type & RT_Object_Class_Static)
            {
                result = rt_mq_detach((rt_mq_t)object);
            }
            else
            {
                result = rt_mq_delete((rt_mq_t)object);
            }
            break;
#endif
        default:
            break;
        }
        if (result != RT_EOK)
        {
            level = rt_spin_lock_irqsave(&info->spinlock);
            module->stat = RT_DLMODULE_STAT_CLOSED;
            rt_spin_unlock_irqrestore(&info->spinlock, level);
            return result;
        }
    }

    /* cleanup for all remaining kernel objects inside module*/
    {
        /* detach/delete all threads in this module */
        for (node = module->object_list.next; node != &(module->object_list); )
        {
            int object_type;

            object = rt_list_entry(node, struct rt_object, list);
            object_type = object->type & ~RT_Object_Class_Static;

            /* to next node */
            node = node->next;

            if (object->type & RT_Object_Class_Static)
            {
                switch (object_type)
                {
                case RT_Object_Class_Thread:
                {
                    /* Whether this is the thread the defunct pass handed over
                     * has to be decided before the object goes away. */
                    rt_bool_t owned = (object == (rt_object_t)claimed);

                    result = _dlmodule_destroy_subthread(module, (rt_thread_t)object, owned);
                    if (result != RT_EOK)
                    {
                        /* The thread is not ours to destroy: it is the thread
                         * this teardown runs on, or a defunct pass already
                         * took it. Keep the module alive so the reaper that
                         * owns the thread still finds it, and retry later. */
                        level = rt_spin_lock_irqsave(&info->spinlock);
                        module->stat = RT_DLMODULE_STAT_CLOSED;
                        rt_spin_unlock_irqrestore(&info->spinlock, level);
                        return result;
                    }
                    if (owned)
                    {
                        /* The thread the defunct pass handed over was
                         * destroyed here: that pass must not touch it. */
                        if (consumed != RT_NULL)
                        {
                            *consumed = RT_TRUE;
                        }
                        claimed = RT_NULL;
                    }
                    break;
                }
#ifdef RT_USING_SEMAPHORE
                case RT_Object_Class_Semaphore:
                    rt_sem_detach((rt_sem_t)object);
                    break;
#endif
#ifdef RT_USING_MUTEX
                case RT_Object_Class_Mutex:
                    rt_mutex_detach((rt_mutex_t)object);
                    break;
#endif
#ifdef RT_USING_EVENT
                case RT_Object_Class_Event:
                    rt_event_detach((rt_event_t)object);
                    break;
#endif
                    /* mailboxes and message queues are torn down above */
#ifdef RT_USING_MEMHEAP
                case RT_Object_Class_MemHeap:
                    rt_memheap_detach((struct rt_memheap*)object);
                    break;
#endif
#ifdef RT_USING_MEMPOOL
                case RT_Object_Class_MemPool:
                    rt_mp_detach((struct rt_mempool*)object);
                    break;
#endif
                case RT_Object_Class_Timer:
                    rt_timer_detach((rt_timer_t)object);
                    break;
                default:
                    LOG_E("Unsupported oject type in module.");
                    break;
                }
            }
            else
            {
                switch (object_type)
                {
                case RT_Object_Class_Thread:
                {
                    /* See the static branch above: the owner is decided
                     * before the object goes away. */
                    rt_bool_t owned = (object == (rt_object_t)claimed);

                    result = _dlmodule_destroy_subthread(module, (rt_thread_t)object, owned);
                    if (result != RT_EOK)
                    {
                        /* See the static branch above: the module stays
                         * alive for the reaper that owns this thread. */
                        level = rt_spin_lock_irqsave(&info->spinlock);
                        module->stat = RT_DLMODULE_STAT_CLOSED;
                        rt_spin_unlock_irqrestore(&info->spinlock, level);
                        return result;
                    }
                    if (owned)
                    {
                        /* See the static branch above. */
                        if (consumed != RT_NULL)
                        {
                            *consumed = RT_TRUE;
                        }
                        claimed = RT_NULL;
                    }
                    break;
                }
#ifdef RT_USING_SEMAPHORE
                case RT_Object_Class_Semaphore:
                    rt_sem_delete((rt_sem_t)object);
                    break;
#endif
#ifdef RT_USING_MUTEX
                case RT_Object_Class_Mutex:
                    rt_mutex_delete((rt_mutex_t)object);
                    break;
#endif
#ifdef RT_USING_EVENT
                case RT_Object_Class_Event:
                    rt_event_delete((rt_event_t)object);
                    break;
#endif
                    /* mailboxes and message queues are torn down above */
#ifdef RT_USING_MEMHEAP
                    /* no delete operation */
#endif
#ifdef RT_USING_MEMPOOL
                case RT_Object_Class_MemPool:
                    rt_mp_delete((struct rt_mempool*)object);
                    break;
#endif
                case RT_Object_Class_Timer:
                    rt_timer_delete((rt_timer_t)object);
                    break;
                default:
                    LOG_E("Unsupported oject type in module.");
                    break;
                }
            }
        }
    }

    if (module->cmd_line)
    {
        char *cmd_line = module->cmd_line;
        module->cmd_line = RT_NULL;
        rt_free(cmd_line);
    }
    /* release module symbol table */
    if (module->symtab != RT_NULL)
    {
        struct rt_module_symtab *symtab = module->symtab;

        for (i = 0; i < module->nsym; i++)
        {
            if (symtab[i].name)
            {
                const char *name = symtab[i].name;
                /* Retire the slot before releasing it. A reclaimer deleted in
                 * the middle of this teardown hands a table to the next thread
                 * that walks only the names it has not released yet, so no
                 * block is ever released twice. */
                symtab[i].name = RT_NULL;
                rt_free((void *)name);
            }
        }
        module->nsym = 0;
        module->symtab = RT_NULL;
        rt_free(symtab);
    }

    /* destory module */
    {
        rt_addr_t mem_space = module->mem_space;
        module->mem_space = RT_NULL;
        module->mem_size = 0;
        rt_free(mem_space);
    }
    /* Retire the exclusive claim before the object can be reused. */
    if (ctx)
    {
        level = rt_spin_lock_irqsave(&info->spinlock);
        ctx->module = RT_NULL;
        rt_spin_unlock_irqrestore(&info->spinlock, level);
    }
    /* delete module object */
    rt_object_delete((rt_object_t)module);

    return RT_EOK;
}

/**
 * @brief Take the exclusive right to tear a module down.
 *
 * @param module  the module to destroy.
 * @param cleanup set to RT_TRUE when the module's own destructor still has to
 *                run.
 * @param claimed the thread that owns the right to destroy this module, or
 *                RT_NULL when the caller does not come from the defunct pass.
 *
 * @return RT_EOK when this flow owns the module and every other user is
 *         excluded, -RT_ERROR on a NULL module, and -RT_EBUSY while the
 *         module is loading, running, already being destroyed, still
 *         referenced, or still owned by a main thread this flow is not.
 *
 * @note The module lock is what makes this exclusive: a teardown that is
 *       already in flight leaves the module alive and in DESTROYING, so this
 *       flow never reads a module another flow is about to release.
 *
 * @note A module that was started with dlmodule_exec() is owned by its main
 *       thread: only that thread, once the defunct pass has taken it, may
 *       release the module. Every other entry has to wait, so a subthread that
 *       exits first can never free a module its main thread still runs.
 */
static rt_err_t _dlmodule_destroy_enter(struct rt_dlmodule *module, rt_bool_t *cleanup,
                                        rt_thread_t claimed)
{
    struct rt_object_information *info;
    rt_base_t level;

    RT_DEBUG_NOT_IN_INTERRUPT;

    /* check parameter */
    if (module == RT_NULL)
    {
        return -RT_ERROR;
    }

    info = rt_object_get_information(RT_Object_Class_Module);
    level = rt_spin_lock_irqsave(&info->spinlock);
    if (module->stat == RT_DLMODULE_STAT_LOADING ||
        module->stat == RT_DLMODULE_STAT_RUNNING ||
        module->stat == RT_DLMODULE_STAT_DESTROYING || module->nref > 1 ||
        (module->main_thread != RT_NULL && module->main_thread != claimed))
    {
        rt_spin_unlock_irqrestore(&info->spinlock, level);
        return -RT_EBUSY;
    }

    *cleanup = module->stat != RT_DLMODULE_STAT_CLOSED;
    module->stat = RT_DLMODULE_STAT_DESTROYING;
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    return RT_EOK;
}

/**
 * @brief destroy dynamic module and cleanup all kernel objects inside it.
 *
 * @param module Pointer to the module to be destroyed.
 * @return rt_err_t  On success, it returns RT_EOK. Otherwise, it returns the error code.
 *
 * @note A mailbox or message queue whose handoff cannot be drained keeps the
 *       module and its memory alive and the error is returned, so the caller
 *       can retry. The module cleanup function is only run once.
 */
rt_err_t dlmodule_destroy(struct rt_dlmodule *module)
{
    rt_bool_t cleanup;
    rt_err_t result = _dlmodule_destroy_enter(module, &cleanup, RT_NULL);

    if (result != RT_EOK)
    {
        return result;
    }

    return _dlmodule_teardown(module, cleanup, RT_NULL, RT_NULL, RT_NULL);
}

/**
 * @brief Destroy a module on behalf of the defunct pass, which already owns a
 *        thread of that module.
 *
 * @param module   Pointer to the module to be destroyed.
 * @param thread   the thread the defunct pass owns and hands over.
 * @param consumed set to RT_TRUE when the teardown took that thread over and
 *                 released it.
 *
 * @return rt_err_t  On success, it returns RT_EOK. Otherwise, it returns the error code.
 *
 * @note The pass never puts the thread back on the queue, so no other core can
 *       take it while the module is being destroyed, and nothing has to find
 *       it back by address afterwards. A teardown that did not need the thread
 *       leaves it to the pass that owns it.
 *
 * @note A module that still has a main thread is only ever torn down by that
 *       main thread. Any other thread of the module that reached the pass on
 *       its own is taken out of the module here, under the module lock and
 *       mutually exclusive with a teardown, and RT_EOK is returned with
 *       @p consumed untouched: the pass reaps it as a plain thread instead of
 *       waiting for a module that may run for a long time. -RT_EBUSY is only
 *       returned while a teardown is in flight, or while the main thread is
 *       still walking the module object list to suspend its subthreads, so the
 *       pass retries later without ever touching a module that is going away
 *       and without ever unlinking a node a walk is reading.
 */
rt_err_t dlmodule_destroy_claimed(struct rt_dlmodule *module, rt_thread_t thread,
                                  rt_bool_t *consumed)
{
    struct rt_object_information *info;
    rt_bool_t cleanup;
    rt_err_t result;
    rt_base_t level;

    if (consumed != RT_NULL)
    {
        *consumed = RT_FALSE;
    }

    info = rt_object_get_information(RT_Object_Class_Module);
    level = rt_spin_lock_irqsave(&info->spinlock);

    if (module->stat == RT_DLMODULE_STAT_DESTROYING || module->exiting_threads)
    {
        /* A teardown, or the exit walk of the main thread, is reading the
         * module object list right now. Unlinking the node here, and releasing
         * the object afterwards, would leave that walk on a node that is gone:
         * come back on a later pass instead, and keep the node linked. */
        rt_spin_unlock_irqrestore(&info->spinlock, level);
        return -RT_EBUSY;
    }

    if (module->main_thread != RT_NULL && module->main_thread != thread)
    {
        struct rt_object_information *oinfo;
        rt_base_t olevel;

        /* A subthread of a module that is still owned by its main thread: take
         * it out of the module so the pass reaps it as a plain thread, and a
         * teardown that starts later never meets it.
         *
         * The node is known, so it is unlinked directly, and under the lock of
         * its own object class: that is the lock src/object.c takes when it
         * links a node on the object list of a module and when it unlinks it
         * again. Searching the list under the module lock would protect
         * nothing, because a concurrent insert or remove does not take that
         * lock. This thread is owned by the pass that calls here, so its node
         * cannot be released while it is read, and no spinlock is held across
         * a suspend. */
        oinfo = rt_object_get_information((enum rt_object_class_type)thread->parent.type);
        olevel = rt_spin_lock_irqsave(&oinfo->spinlock);
        rt_list_remove(&(thread->parent.list));
        rt_spin_unlock_irqrestore(&oinfo->spinlock, olevel);

        thread->parent.module_id = RT_NULL;
        rt_spin_unlock_irqrestore(&info->spinlock, level);

        return RT_EOK;
    }

    rt_spin_unlock_irqrestore(&info->spinlock, level);

    result = _dlmodule_destroy_enter(module, &cleanup, thread);
    if (result != RT_EOK)
    {
        return result;
    }

    return _dlmodule_teardown(module, cleanup, RT_NULL, thread, consumed);
}

/* The stopped loader's context stays linked until teardown succeeds.
 * Consume a shared reference exactly once. For the last reference, record
 * ownership of DESTROYING before sleeping so a successor can resume the
 * IPC drain without running cleanup twice. */
rt_err_t dlmodule_reclaim(struct dlmodule_load_ctx *ctx)
{
    struct rt_object_information *info = rt_object_get_information(RT_Object_Class_Module);
    struct rt_dlmodule *module;
    rt_bool_t cleanup = RT_FALSE;
    rt_base_t level = rt_spin_lock_irqsave(&info->spinlock);

    module = ctx->module;
    if (!module)
    {
        rt_spin_unlock_irqrestore(&info->spinlock, level);
        return RT_EOK;
    }

    if (!ctx->reaped)
    {
        if (module->nref > 1)
        {
            module->nref--;
            ctx->module = RT_NULL;
            rt_spin_unlock_irqrestore(&info->spinlock, level);
            return RT_EOK;
        }
        if (module->nref == 1 && !module->main_thread &&
            module->stat != RT_DLMODULE_STAT_RUNNING &&
            module->stat != RT_DLMODULE_STAT_DESTROYING &&
            module->stat != RT_DLMODULE_STAT_LOADING)
        {
            module->nref = 0;
            cleanup = module->stat != RT_DLMODULE_STAT_CLOSED;
        }
        else if (module->nref || module->stat != RT_DLMODULE_STAT_LOADING)
        {
            rt_spin_unlock_irqrestore(&info->spinlock, level);
            return -RT_EBUSY;
        }
        ctx->reaped = RT_TRUE;
    }
    module->stat = RT_DLMODULE_STAT_DESTROYING;
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    return _dlmodule_teardown(module, cleanup, ctx, RT_NULL, RT_NULL);
}

/**
 * @brief retrieve the dynamically loaded module that the current thread belongs to.
 *
 * @return struct rt_dlmodule* On success, it returns a pointer to the module. otherwise, it returns RT_NULL.
 */
struct rt_dlmodule *dlmodule_self(void)
{
    rt_thread_t tid;
    struct rt_dlmodule *ret = RT_NULL;

    tid = rt_thread_self();
    if (tid)
    {
        ret = (struct rt_dlmodule*) tid->parent.module_id;
    }

    return ret;
}

/*
 * Compatible with old API
 */
struct rt_dlmodule *rt_module_self(void)
{
    return dlmodule_self();
}

/* Claim the load: mark the module LOADING and hand it to the load context
 * under the module object list lock. The canceller takes the same lock, so a
 * load that was already cancelled never starts. */
static rt_bool_t _dlmodule_load_claim(struct rt_object_information *info,
                                      struct rt_dlmodule *module,
                                      struct dlmodule_load_ctx *ctx)
{
    rt_base_t level;
    rt_bool_t claimed = RT_TRUE;

    level = rt_spin_lock_irqsave(&info->spinlock);
    if (ctx && ctx->aborted)
    {
        claimed = RT_FALSE;
    }
    else
    {
        module->stat = RT_DLMODULE_STAT_LOADING;
        if (ctx)
        {
            ctx->module = module;
        }
    }
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    return claimed;
}

/* Publish the first reference only after initialization returned. Cancelling
 * takes the same lock, so a load that was cancelled while it was initializing
 * can never publish: the module stays unpublished for the reclaimer. */
static rt_bool_t _dlmodule_load_publish(struct rt_object_information *info,
                                        struct rt_dlmodule *module,
                                        struct dlmodule_load_ctx *ctx)
{
    rt_base_t level;
    rt_bool_t published = RT_TRUE;

    level = rt_spin_lock_irqsave(&info->spinlock);
    if (ctx && ctx->aborted)
    {
        published = RT_FALSE;
    }
    else
    {
        module->nref = 1;
        module->stat = RT_DLMODULE_STAT_INIT;
    }
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    return published;
}

/* Take the module back from the load context before tearing it down here.
 * RT_FALSE means a reclaimer already owns it and this flow must not touch it
 * anymore. */
static rt_bool_t _dlmodule_load_disown(struct rt_object_information *info,
                                       struct rt_dlmodule *module,
                                       struct dlmodule_load_ctx *ctx)
{
    rt_base_t level;
    rt_bool_t mine = RT_TRUE;

    if (!ctx)
    {
        return RT_TRUE;
    }

    level = rt_spin_lock_irqsave(&info->spinlock);
    if (ctx->reaped)
    {
        mine = RT_FALSE;
    }
    else if (ctx->module == module)
    {
        ctx->module = RT_NULL;
    }
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    return mine;
}

/**
 * @brief load an ELF module to memory, cancellable through a load context.
 *
 * @param filename the path to the module to load.
 * @param ctx the load context, or RT_NULL for a load that cannot be cancelled.
 * @return struct rt_dlmodule* On success, it returns a pointer to the module object. otherwise, RT_NULL is returned.
 *
 * @note The load context ties the unpublished module to the dlopen()
 *       reservation that owns it. When the loading thread is closed or
 *       deleted, the canceller marks the context aborted under the module
 *       object list lock, which is the lock the publish step takes as well.
 *       A cancelled load therefore never publishes, and the module stays
 *       owned by the reclaimer, which rolls it back from a sleepable context
 *       once the cancelled flow has stopped.
 */
struct rt_dlmodule *dlmodule_load_ctx(const char *filename, struct dlmodule_load_ctx *ctx)
{
#ifdef RT_USING_POSIX_FS
    int fd = -1, length = 0;
#endif
    rt_err_t ret = RT_EOK;
    struct rt_object_information *info = rt_object_get_information(RT_Object_Class_Module);
    rt_base_t level;
    rt_uint8_t *module_ptr = RT_NULL;
    rt_size_t module_len = 0;
    struct rt_dlmodule *module = RT_NULL;

#ifdef RT_USING_POSIX_FS
    fd = open(filename, O_RDONLY, 0);
    if (fd >= 0)
    {
        length = lseek(fd, 0, SEEK_END);
        lseek(fd, 0, SEEK_SET);

        if (length < (int)sizeof(Elf_Ehdr))
        {
            goto __exit;
        }

        module_ptr = (uint8_t*) rt_malloc (length);
        if (!module_ptr) goto __exit;

        if (read(fd, module_ptr, length) != length)
            goto __exit;

        module_len = (rt_size_t)length;

        /* close file and release fd */
        close(fd);
        fd = -1;
    }
    else
    {
        goto __exit;
    }
#endif

    if (!module_ptr) goto __exit;

    /* check ELF header */
    if (rt_memcmp(elf_module->e_ident, RTMMAG, SELFMAG) != 0 &&
        rt_memcmp(elf_module->e_ident, ELFMAG, SELFMAG) != 0)
    {
        rt_kprintf("Module: magic error\n");
        goto __exit;
    }

    /* check ELF class */
    if ((elf_module->e_ident[EI_CLASS] != ELFCLASS32)&&(elf_module->e_ident[EI_CLASS] != ELFCLASS64))
    {
        rt_kprintf("Module: ELF class error\n");
        goto __exit;
    }

    module = dlmodule_create();
    if (!module) goto __exit;

    /* set the name of module. The object is already linked, but a caller
     * can only match it once nref is published below, so the name is set
     * outside the lock: dlmodule_extract_name() asserts, and asserting
     * under a spinlock would deadlock on the console. */
    _dlmodule_set_name(module, filename);

    /* Mark the load as claimed before anything can be reused, and hand the
     * unpublished module to the load context in the same critical section. */
    if (!_dlmodule_load_claim(info, module, ctx))
    {
        goto __exit;
    }

    LOG_D("rt_module_load: %.*s", RT_NAME_MAX, module->parent.name);

    if (elf_module->e_type == ET_REL)
    {
        ret = dlmodule_load_relocated_object_with_size(module, module_ptr, module_len);
    }
    else if (elf_module->e_type == ET_DYN)
    {
        ret = dlmodule_load_shared_object(module, module_ptr);
    }
    else
    {
        rt_kprintf("Module: unsupported elf type\n");
        goto __exit;
    }

    /* check return value */
    if (ret != RT_EOK) goto __exit;

    /* release module data */
    rt_free(module_ptr);
    module_ptr = RT_NULL;

    /* deal with cache */
#ifdef RT_USING_CACHE
    rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, module->mem_space, module->mem_size);
    rt_hw_cpu_icache_ops(RT_HW_CACHE_INVALIDATE, module->mem_space, module->mem_size);
#endif

    /* set module initialization and cleanup function */
    module->init_func = dlsym(module, "module_init");
    module->cleanup_func = dlsym(module, "module_cleanup");
    /* do module initialization */
    if (module->init_func)
    {
        module->init_func(module);
    }

    /* Publish the first reference only after initialization returns. A load
     * that was cancelled in the meantime must not publish. */
    if (!_dlmodule_load_publish(info, module, ctx))
    {
        goto __cancelled;
    }

    return module;

__cancelled:
    /* The reclaimer owns the module now and rolls it back once the cancelled
     * flow has stopped. This flow must not touch the module anymore. */
    return RT_NULL;

__exit:
#ifdef RT_USING_POSIX_FS
    if (fd >= 0) close(fd);
#endif
    if (module_ptr) rt_free(module_ptr);
    if (module)
    {
        /* Give the module back to the load context first, so a reclaimer never
         * touches a module this flow already tore down. */
        if (_dlmodule_load_disown(info, module, ctx))
        {
            level = rt_spin_lock_irqsave(&info->spinlock);
            module->stat = RT_DLMODULE_STAT_INIT;
            rt_spin_unlock_irqrestore(&info->spinlock, level);
            dlmodule_destroy(module);
        }
    }

    return RT_NULL;
}

/**
 * @brief load an ELF module to memory.
 *
 * @param filename the path to the module to load.
 * @return struct rt_dlmodule* On success, it returns a pointer to the module object. otherwise, RT_NULL is returned.
 *
 * @note the function is used to load an ELF (Executable and Linkable Format) module from a file, validate it,
 *       and initialize it as a dynamically loaded module. what it implements are as follows:
 *       1. Load and Validate ELF: It loads an ELF file, checks its validity, and identifies it as either a relocatable or shared object.
 *       2. Memory Allocation and Cleanup: Uses rt_malloc and rt_free to allocate and free memory for module data.
 *          Error handling ensures all resources are released if an error occurs.
 *       3. Symbol Resolution and Initialization: Sets up init function and cleanup function, and calls the module_init function if it is present.
 *       4. Cache Management: Optionally (when RT_USING_CACHE defined) flushes data and invalidates instruction caches to ensure the module is correctly loaded into memory.
 */
struct rt_dlmodule *dlmodule_load(const char *filename)
{
    return dlmodule_load_ctx(filename, RT_NULL);
}

/**
 * @brief load a dynamic module, and create a thread to excute the module main function.
 *
 * @param pgname path of the module to be loaded.
 * @param cmd the command string (with commandline options) for startup module.
 * @param cmd_size the command's length.
 * @return struct rt_dlmodule* On success, it returns a pointer to the module object. otherwise, RT_NULL is returned.
 */
struct rt_dlmodule* dlmodule_exec(const char* pgname, const char* cmd, int cmd_size)
{
    struct rt_dlmodule *module = RT_NULL;

    (void)cmd_size;

    module = dlmodule_load(pgname);
    if (module)
    {
        if (module->entry_addr)
        {
            /* exec this module */
            rt_thread_t tid;

            module->cmd_line = rt_strdup(cmd);

            /* check stack size and priority */
            if (module->priority > RT_THREAD_PRIORITY_MAX) module->priority = RT_THREAD_PRIORITY_MAX - 1;
            if (module->stack_size < 2048 || module->stack_size > (1024 * 32)) module->stack_size = 2048;

            tid = rt_thread_create(module->parent.name, _dlmodule_thread_entry, (void*)module,
                module->stack_size, module->priority, 10);
            if (tid)
            {
                tid->parent.module_id= module;
                module->main_thread = tid;

                rt_thread_startup(tid);
            }
            else
            {
                /* destory dl module */
                dlmodule_destroy(module);
                module = RT_NULL;
            }
        }
    }

    return module;
}

#if defined(RT_USING_CUSTOM_DLMODULE)
struct rt_dlmodule* dlmodule_load_custom(const char* filename, struct rt_dlmodule_ops* ops)
{
#ifdef RT_USING_POSIX_FS
    int fd = -1, length = 0;
#endif
    rt_err_t ret = RT_EOK;
    rt_uint8_t *module_ptr = RT_NULL;
    rt_size_t module_len = 0;
    struct rt_dlmodule *module = RT_NULL;

    if (ops)
    {
        RT_ASSERT(ops->load);
        RT_ASSERT(ops->unload);
        module_ptr = ops->load(filename);
    }
#ifdef RT_USING_POSIX_FS
    else
    {
        fd = open(filename, O_RDONLY, 0);
        if (fd >= 0)
        {
            length = lseek(fd, 0, SEEK_END);
            lseek(fd, 0, SEEK_SET);

            if (length < (int)sizeof(Elf_Ehdr))
            {
                goto __exit;
            }

            module_ptr = (uint8_t*) rt_malloc (length);
            if (!module_ptr) goto __exit;

            if (read(fd, module_ptr, length) != length)
                goto __exit;

            module_len = (rt_size_t)length;

            /* close file and release fd */
            close(fd);
            fd = -1;
        }
        else
        {
            goto __exit;
        }
    }
#endif

    if (!module_ptr) goto __exit;

    /* check ELF header */
    if (rt_memcmp(elf_module->e_ident, RTMMAG, SELFMAG) != 0 &&
        rt_memcmp(elf_module->e_ident, ELFMAG, SELFMAG) != 0)
    {
        rt_kprintf("Module: magic error\n");
        goto __exit;
    }

    /* check ELF class */
    if (elf_module->e_ident[EI_CLASS] != ELFCLASS32)
    {
        rt_kprintf("Module: ELF class error\n");
        goto __exit;
    }

    module = dlmodule_create();
    if (!module) goto __exit;

    /* set the name of module */
    _dlmodule_set_name(module, filename);

    LOG_D("rt_module_load: %.*s", RT_NAME_MAX, module->parent.name);

    if (elf_module->e_type == ET_REL)
    {
        ret = dlmodule_load_relocated_object_with_size(module, module_ptr, module_len);
    }
    else if (elf_module->e_type == ET_DYN)
    {
        ret = dlmodule_load_shared_object(module, module_ptr);
    }
    else
    {
        rt_kprintf("Module: unsupported elf type\n");
        goto __exit;
    }

    /* check return value */
    if (ret != RT_EOK) goto __exit;

    /* release module data */
    if (ops)
    {
        ops->unload(module_ptr);
    }
    else
    {
        rt_free(module_ptr);
    }

    /* increase module reference count */
    module->nref ++;

    /* deal with cache */
#ifdef RT_USING_CACHE
    rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, module->mem_space, module->mem_size);
    rt_hw_cpu_icache_ops(RT_HW_CACHE_INVALIDATE, module->mem_space, module->mem_size);
#endif

    /* set module initialization and cleanup function */
    module->init_func = dlsym(module, "module_init");
    module->cleanup_func = dlsym(module, "module_cleanup");
    module->stat = RT_DLMODULE_STAT_INIT;
    /* do module initialization */
    if (module->init_func)
    {
        module->init_func(module);
    }

    return module;

__exit:
#ifdef RT_USING_POSIX_FS
    if (fd >= 0) close(fd);
#endif
    if (module_ptr)
    {
        if (ops)
        {
            ops->unload(module_ptr);
        }
        else
        {
            rt_free(module_ptr);
        }
    }

    if (module) dlmodule_destroy(module);

    return RT_NULL;
}

struct rt_dlmodule* dlmodule_exec_custom(const char* pgname, const char* cmd, int cmd_size, struct rt_dlmodule_ops* ops)
{
    struct rt_dlmodule *module = RT_NULL;

    module = dlmodule_load_custom(pgname, ops);
    if (module)
    {
        if (module->entry_addr)
        {
            /* exec this module */
            rt_thread_t tid;

            module->cmd_line = rt_strdup(cmd);

            /* check stack size and priority */
            if (module->priority > RT_THREAD_PRIORITY_MAX) module->priority = RT_THREAD_PRIORITY_MAX - 1;
            if (module->stack_size < 2048 || module->stack_size > (1024 * 32)) module->stack_size = 2048;

            tid = rt_thread_create(module->parent.name, _dlmodule_thread_entry, (void*)module,
                module->stack_size, module->priority, 10);
            if (tid)
            {
                tid->parent.module_id= module;
                module->main_thread = tid;

                rt_thread_startup(tid);
            }
            else
            {
                /* destory dl module */
                dlmodule_destroy(module);
                module = RT_NULL;
            }
        }
    }

    return module;
}
#endif

/**
 * @brief exit a dynamically loaded module.
 *
 * @param ret_code the return code for module exit.
 *
 * @note this function is responsible for gracefully exiting a dynamically loaded module, releasing resources associated with the module,
 *       and handling cleanup operations. what it implements are as follows:
 *       1. Thread and Resource Cleanup: The function safely exits a module by deleting its main thread and freeing resources associated with it.
 *       2. Status Management: Checks and updates the module's state, setting a return code and calling _dlmodule_exit() to transition to a closing state.
 *       3. Critical Sections: Critical sections ensure that the exit process is atomic and free from race conditions.
 */
void dlmodule_exit(int ret_code)
{
    rt_thread_t thread;
    struct rt_dlmodule *module;

    module = dlmodule_self();
    if (!module) return;

    /* disable scheduling */
    rt_enter_critical();

    /* module is not running */
    if (module->stat != RT_DLMODULE_STAT_RUNNING)
    {
        /* restore scheduling */
        rt_exit_critical();

        return;
    }

    /* set return code */
    module->ret_code = ret_code;

    /* do exit for this module */
    _dlmodule_exit();
    /* the stat of module was changed to CLOSING in _dlmodule_exit */

    thread = module->main_thread;
    if ((RT_SCHED_CTX(thread).stat & RT_THREAD_STAT_MASK) == RT_THREAD_CLOSE)
    {
        /* main thread already closed */
        rt_exit_critical();

        return ;
    }

    /* delete thread: insert to defunct thread list */
    rt_thread_delete(thread);
    /* enable scheduling */
    rt_exit_critical();
}

/**
 * @brief search for a symbol by its name in the kernel symbol table.
 *
 * @param sym_str the symbol name string.
 * @return rt_ubase_t On success, it returns the address of the symbol.
 *         Otherwise, it returns 0 (indicating the symbol was not found).
 */
rt_ubase_t dlmodule_symbol_find(const char *sym_str)
{
    /* find in kernel symbol table */
    struct rt_module_symtab *index;

    for (index = _rt_module_symtab_begin; index != _rt_module_symtab_end; index ++)
    {
        if (rt_strcmp(index->name, sym_str) == 0)
            return (rt_ubase_t)index->addr;
    }

    return 0;
}

int rt_system_dlmodule_init(void)
{
#if defined(__GNUC__) && !defined(__CC_ARM)
    extern int __rtmsymtab_start;
    extern int __rtmsymtab_end;

    _rt_module_symtab_begin = (struct rt_module_symtab *)&__rtmsymtab_start;
    _rt_module_symtab_end   = (struct rt_module_symtab *)&__rtmsymtab_end;
#elif defined (__CC_ARM)
    extern int RTMSymTab$$Base;
    extern int RTMSymTab$$Limit;

    _rt_module_symtab_begin = (struct rt_module_symtab *)&RTMSymTab$$Base;
    _rt_module_symtab_end   = (struct rt_module_symtab *)&RTMSymTab$$Limit;
#elif defined (__IAR_SYSTEMS_ICC__)
    _rt_module_symtab_begin = __section_begin("RTMSymTab");
    _rt_module_symtab_end   = __section_end("RTMSymTab");
#endif

    return 0;
}
INIT_COMPONENT_EXPORT(rt_system_dlmodule_init);

/**
 * This function will find the specified module.
 *
 * @param name the name of module finding
 *
 * @return the module
 */
struct rt_dlmodule *dlmodule_find(const char *name)
{
    rt_object_t object;
    struct rt_dlmodule *ret = RT_NULL;

    object = rt_object_find(name, RT_Object_Class_Module);
    if (object)
    {
        ret = (struct rt_dlmodule*) object;
    }

    return ret;
}
RTM_EXPORT(dlmodule_find);

int list_symbols(void)
{
    extern int __rtmsymtab_start;
    extern int __rtmsymtab_end;

    /* find in kernel symbol table */
    struct rt_module_symtab *index;

    for (index = _rt_module_symtab_begin;
         index != _rt_module_symtab_end;
         index ++)
    {
        rt_kprintf("%s => 0x%08x\n", index->name, index->addr);
    }

    return 0;
}
MSH_CMD_EXPORT(list_symbols, list symbols information);

int list_module(void)
{
    struct rt_dlmodule *module;
    struct rt_list_node *list, *node;
    struct rt_object_information *info;

    info = rt_object_get_information(RT_Object_Class_Module);
    list = &info->object_list;

    rt_kprintf("module   ref      address \n");
    rt_kprintf("-------- -------- ------------\n");
    for (node = list->next; node != list; node = node->next)
    {
        module = (struct rt_dlmodule *)(rt_list_entry(node, struct rt_object, list));
        rt_kprintf("%-*.*s %-04d  0x%08x\n",
                   RT_NAME_MAX, RT_NAME_MAX, module->parent.name, module->nref, module->mem_space);
    }

    return 0;
}
MSH_CMD_EXPORT(list_module, list modules in system);
