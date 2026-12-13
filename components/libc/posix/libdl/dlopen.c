/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author        Notes
 * 2010-11-17      yi.qiu   first version
 */

#include <rtthread.h>
#include <rtm.h>
#include <string.h>

#include "dlfcn.h"
#include "dlmodule.h"

#define MODULE_ROOT_DIR     "/modules"

/* How many times an opener waits for the teardown of a module an interrupted
 * load left under the same name before it gives up. The wait covers both a
 * cancelled flow that may still be running and a teardown another thread is
 * draining; neither can be waited for forever, because a cancelled flow may
 * still be parked on another core and a teardown may block on an IPC handoff
 * that never drains. Giving up returns NULL instead of handing out a module
 * nobody owns, and the entry keeps the ownership for a later attempt. The
 * teardown itself is always driven from this sleepable context, never under a
 * lock. */
#define DLOPEN_RECLAIM_RETRIES 200

/*
 * A reservation is heap owned and is linked on _pending from the moment it is
 * allocated, so a thread that is closed while it still waits for a name is
 * visible to the cleanup path too. Only the flow that allocated an entry
 * unlinks it from _pending; once the entry is orphaned it moves to _reap and
 * the reclaimer owns the final free.
 *
 * inflight is the single token that decides who may touch an entry. The flow
 * may touch it while inflight is set, and the reclaimer may take it only after
 * inflight was cleared. inflight is cleared by the flow itself when it leaves
 * dlopen(), by the cleanup path when it can prove the flow stopped, and by the
 * destroy path when the thread object itself goes away.
 *
 * The reservation also owns the load context of the unpublished module, so a
 * cancelled load is rolled back instead of leaving a module that blocks its
 * own name forever. It covers that rollback as well: an opener that only gets
 * the name after the previous loader was deleted drives the rollback from its
 * own sleepable context and waits for it, instead of meeting the leftover
 * object and failing. A rollback or a close that cannot finish keeps the
 * ownership on the entry and is retried later, so nothing is ever dropped
 * into a state nobody can recover.
 *
 * Never hold _pending_lock across I/O, allocation or module callbacks. The
 * module object list lock may be taken inside it to cancel a load, never the
 * other way round.
 */
struct dlopen_pending
{
    rt_list_t node;        /* on _pending while owned, on _reap once orphaned */
    rt_thread_t owner;     /* the loading thread, kept as a key */
    rt_uint8_t registered; /* this reservation owns the module name */
    rt_uint8_t active;     /* still linked on _pending by its own flow */
    rt_uint8_t inflight;   /* the flow may still touch this entry */
    rt_uint8_t owns_path;  /* fullpath is heap owned by this entry */
    rt_thread_t reaper;    /* exclusive while teardown may sleep */
    char *fullpath;        /* the path handed to the loader */
    char name[RT_NAME_MAX];
    struct dlmodule_load_ctx ctx; /* ties the reservation to the unpublished module */
};

static rt_list_t _pending = RT_LIST_OBJECT_INIT(_pending);
static rt_list_t _reap = RT_LIST_OBJECT_INIT(_reap);
static RT_DEFINE_SPINLOCK(_pending_lock);

static void _dlopen_flow_end(struct dlopen_pending *entry);

/* Free what an entry owns. Only the side that owns the entry calls this. */
static void _dlopen_entry_free(struct dlopen_pending *entry)
{
    if (entry->owns_path)
    {
        rt_free(entry->fullpath);
        entry->fullpath = RT_NULL;
    }
    rt_free(entry);
}

/* Cancel a load under the lock the publish step takes, so a cancelled flow can
 * never publish the module it was loading. */
static void _dlopen_ctx_abort(struct dlmodule_load_ctx *ctx)
{
    struct rt_object_information *info = rt_object_get_information(RT_Object_Class_Module);
    rt_base_t level = rt_spin_lock_irqsave(&info->spinlock);

    ctx->aborted = RT_TRUE;

    rt_spin_unlock_irqrestore(&info->spinlock, level);
}

/* A cancelled flow may only be rolled back once it cannot run again: the
 * module memory is freed by the rollback. */
static rt_bool_t _dlopen_flow_stopped(rt_thread_t thread)
{
    rt_sched_lock_level_t slvl;
    rt_bool_t stopped;

    if (thread == rt_thread_self())
    {
        /* The thread is leaving through its own exit path and never returns
         * to dlopen(). */
        return RT_TRUE;
    }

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

/* Reserve the module name before the lookup, including the interval before the
 * loader creates an object: the object list lock is already released when
 * rt_object_for_each() returns, so two threads opening the same module for the
 * first time would otherwise both load it and run module_init() twice.
 *
 * The entry is heap owned rather than stack owned: a thread deleted while
 * inside dlopen() releases its stack, and a stack entry left on a global list
 * would turn that into a dangling node every other thread walks. */
static struct dlopen_pending *_dlopen_reserve(const char *name, char *fullpath,
                                              rt_bool_t owns_path)
{
    struct dlopen_pending *entry, *it;
    rt_thread_t self = rt_thread_self();
    rt_base_t level;

    entry = rt_malloc(sizeof(*entry));
    if (!entry)
    {
        /* the path never reached an entry, so release it here */
        if (owns_path)
        {
            rt_free(fullpath);
        }
        return RT_NULL;
    }

    entry->owner = self;
    entry->registered = RT_FALSE;
    entry->active = RT_TRUE;
    entry->inflight = RT_TRUE;
    entry->owns_path = owns_path ? 1 : 0;
    entry->fullpath = fullpath;
    entry->reaper = RT_NULL;
    rt_memset(&entry->ctx, 0, sizeof(entry->ctx));
    rt_strncpy(entry->name, name, RT_NAME_MAX - 1);
    entry->name[RT_NAME_MAX - 1] = '\0';

    level = rt_spin_lock_irqsave(&_pending_lock);
    rt_list_insert_after(&_pending, &entry->node);
    rt_spin_unlock_irqrestore(&_pending_lock, level);

    for (;;)
    {
        rt_bool_t busy = RT_FALSE;
        rt_bool_t nested = RT_FALSE;
        rt_bool_t registered = RT_FALSE;
        rt_bool_t abandoned = RT_FALSE;

        level = rt_spin_lock_irqsave(&_pending_lock);
        if (!entry->active)
        {
            /* the cleanup path already orphaned this reservation */
            abandoned = RT_TRUE;
        }
        else if (entry->owner->dlopen_closed)
        {
            /* This thread was closed. It may still run until its next
             * reschedule, and it must not register a new reservation. */
            abandoned = RT_TRUE;
        }
        else
        {
            rt_list_for_each_entry(it, &_pending, node)
            {
                if (it == entry || !it->registered)
                {
                    continue;
                }
                if (it->owner == entry->owner)
                {
                    nested = RT_TRUE;
                }
                if (rt_strcmp(it->name, entry->name) == 0)
                {
                    busy = RT_TRUE;
                }
            }
            if (!busy)
            {
                entry->registered = RT_TRUE;
                registered = RT_TRUE;
            }
        }
        rt_spin_unlock_irqrestore(&_pending_lock, level);

        if (abandoned)
        {
            _dlopen_flow_end(entry);
            return RT_NULL;
        }

        if (registered)
        {
            return entry;
        }

        /* A same thread, same name wait can form a cycle, including across
         * loaders, so fail instead of waiting on the reservation this very
         * call chain already holds. */
        if (nested || rt_thread_delay(1) != RT_EOK)
        {
            _dlopen_flow_end(entry);
            return RT_NULL;
        }
    }
}

/* The flow's last access to its reservation. Clearing inflight under the
 * registration lock is what hands the entry over: whoever still owns it here
 * frees it, and an entry the cleanup path already orphaned is left to the
 * reclaimer, so exactly one side performs the final free. */
static void _dlopen_flow_end(struct dlopen_pending *entry)
{
    rt_bool_t mine = RT_FALSE;
    rt_base_t level = rt_spin_lock_irqsave(&_pending_lock);

    entry->inflight = RT_FALSE;
    if (entry->active)
    {
        rt_list_remove(&entry->node);
        entry->active = RT_FALSE;
        mine = RT_TRUE;
    }

    rt_spin_unlock_irqrestore(&_pending_lock, level);

    if (mine)
    {
        _dlopen_entry_free(entry);
    }
}

/* Close may run before a remote CPU has stopped. The defunct pass
 * repeats this operation after detachment, when it is safe to hand off
 * both interrupted loads and interrupted teardowns. */
static void _dlopen_orphan(rt_thread_t thread)
{
    struct dlopen_pending *it, *tmp;
    rt_bool_t stopped = _dlopen_flow_stopped(thread);
    rt_base_t level = rt_spin_lock_irqsave(&_pending_lock);

    thread->dlopen_closed = RT_TRUE;
    /* Every entry on _pending is fully initialised by _dlopen_reserve() before
     * it is linked, but the static analyser cannot follow the ownership across
     * the list, so it reports the member reads below as uninitialised. */
    /* cppcheck-suppress-begin uninitvar */
    rt_list_for_each_entry_safe(it, tmp, &_pending, node)
    {
        if (it->owner != thread)
        {
            continue;
        }

        rt_list_remove(&it->node);
        it->active = RT_FALSE;
        it->registered = RT_FALSE;
        rt_list_insert_after(&_reap, &it->node);

        _dlopen_ctx_abort(&it->ctx);
    }
    /* cppcheck-suppress-end uninitvar */

    if (stopped)
    {
        rt_list_for_each_entry(it, &_reap, node)
        {
            if (it->owner == thread)
            {
                it->inflight = RT_FALSE;
            }
            if (it->reaper == thread)
            {
                it->reaper = RT_NULL;
            }
        }
    }
    rt_spin_unlock_irqrestore(&_pending_lock, level);
}

void rt_dlopen_thread_cleanup(rt_thread_t thread)
{
    _dlopen_orphan(thread);
}

void rt_dlopen_thread_gone(rt_thread_t thread)
{
    _dlopen_orphan(thread);
}

/* Keep claimed nodes visible by name until teardown has actually finished.
 * A named caller waits outside the lock. The global sweep skips busy nodes
 * so unrelated opens can still make progress. */
static rt_err_t _dlopen_reclaim(const char *name)
{
    rt_thread_t self = rt_thread_self();
    struct dlopen_pending *entry, *it;
    rt_base_t level;
    rt_err_t result;

    for (;;)
    {
        entry = RT_NULL;
        result = RT_EOK;
        level = rt_spin_lock_irqsave(&_pending_lock);
        if (self->dlopen_closed)
        {
            rt_spin_unlock_irqrestore(&_pending_lock, level);
            return -RT_ERROR;
        }
        rt_list_for_each_entry(it, &_reap, node)
        {
            if (name && rt_strcmp(it->name, name) != 0)
            {
                continue;
            }
            if (it->inflight || it->reaper)
            {
                if (name && it->reaper == self)
                {
                    /* A destructor cannot wait for its own return. */
                    rt_spin_unlock_irqrestore(&_pending_lock, level);
                    return -RT_ERROR;
                }
                result = -RT_EBUSY;
                continue;
            }
            it->reaper = self;
            entry = it;
            break;
        }
        rt_spin_unlock_irqrestore(&_pending_lock, level);
        if (!entry)
        {
            return result;
        }

        result = dlmodule_reclaim(&entry->ctx);

        level = rt_spin_lock_irqsave(&_pending_lock);
        entry->reaper = RT_NULL;
        rt_list_remove(&entry->node);
        if (result != RT_EOK)
        {
            rt_list_insert_before(&_reap, &entry->node);
            rt_spin_unlock_irqrestore(&_pending_lock, level);
            return -RT_ERROR;
        }
        rt_spin_unlock_irqrestore(&_pending_lock, level);
        _dlopen_entry_free(entry);
    }
}

rt_err_t rt_dlopen_reclaim(void)
{
    return _dlopen_reclaim(RT_NULL);
}

struct dlopen_lookup
{
    const char *name;
    struct rt_dlmodule *module;
    struct dlopen_pending *entry;
};

/* rt_object_for_each holds the module object list lock through the reference
 * acquisition. A module being torn down must not be reopened or loaded twice. */
static rt_err_t _dlopen_lookup(rt_object_t object, void *data)
{
    struct dlopen_lookup *lookup = data;
    struct rt_dlmodule *module = (struct rt_dlmodule *)object;

    if (rt_strcmp(object->name, lookup->name) != 0)
    {
        return RT_EOK;
    }
    if (!module->nref || module->nref == RT_UINT16_MAX ||
        module->stat >= RT_DLMODULE_STAT_CLOSING)
    {
        return -RT_EBUSY;
    }
    module->nref++;
    lookup->module = module;
    /* The reservation owns this reference until the flow hands it back, so a
     * cancelled flow does not leak it. */
    lookup->entry->ctx.module = module;
    return 1;
}

/**
 * @brief  dynamically load a shared library at runtime.
 *
 * @param  filename the path to the shared library to load, which shouldn't be set to NULL.
 * @param  flags options for loading the shared library.
 * @return void* on success, it returns a handle (a pointer) to the opened shared library, otherwise it returns NULL.
 *
 * @note   This function is an API of POSIX standard, which is used for dynamically loading shared libraries at runtime.
 *         the function first tries to check if the module is already loaded, by finding module in module list.
 *         If module is found in memory (RT_NULL check fails), the reference count (nref) is incremented.
 *         Otherwise,  dlmodule_load() will be called to load the module into memory.
 *         A handle (a pointer to the module) is returned at last, which can be used with other functions like dlsym().
 */
void* dlopen(const char *filename, int flags)
{
    struct dlopen_lookup lookup;
    struct dlopen_pending *entry;
    char *fullpath;
    const char *def_path = MODULE_ROOT_DIR;
    char module_name[RT_NAME_MAX];
    rt_err_t result;
    int retries = 0;

    /* check parameters */
    RT_ASSERT(filename != RT_NULL);

    /* Sweep before allocating a path: teardown itself can block and the
     * calling thread may be deleted there. */
    rt_dlopen_reclaim();

    if (filename[0] != '/') /* it's a relative path, prefix with MODULE_ROOT_DIR */
    {
        fullpath = rt_malloc(strlen(def_path) + strlen(filename) + 2);

        if (!fullpath)
        {
            return RT_NULL;
        }

        /* join path and file name */
        rt_snprintf(fullpath, strlen(def_path) + strlen(filename) + 2,
            "%s/%s", def_path, filename);
    }
    else
    {
        fullpath = (char *)filename; /* absolute path, use it directly */
    }

    /* Extract module name from path (strip directory and extension)
     * This matches the logic in _dlmodule_set_name() so that dlmodule_find()
     * can properly locate already-loaded modules by their stored name.
     */
    dlmodule_extract_name(fullpath, module_name, RT_NAME_MAX);

    lookup.name = module_name;
    lookup.module = RT_NULL;
    lookup.entry = RT_NULL;

    /* The reservation covers the gap between the released object list lock
     * and the module object appearing, so only one thread loads a name. It
     * also owns the path from here on, so a flow that is deleted inside the
     * load does not leak it. */
    entry = _dlopen_reserve(module_name, fullpath, fullpath != filename);
    if (entry)
    {
        lookup.entry = entry;

        /* The reservation covers the rollback of a module an interrupted load
         * left under this name: a waiter that only got the reservation after
         * the previous loader was deleted has to finish that rollback here,
         * in this sleepable context, before the lookup can meet the leftover
         * object. The lock is never held while waiting. */
        while ((result = _dlopen_reclaim(module_name)) == -RT_EBUSY)
        {
            if (retries++ >= DLOPEN_RECLAIM_RETRIES || rt_thread_delay(1) != RT_EOK)
            {
                /* The name is still held by a cancelled flow that may still be
                 * running, or by a teardown that cannot drain. Never look the
                 * name up or load it in that state: the module would be handed
                 * out while nobody can guarantee it is initialized. */
                break;
            }
        }
        if (result == RT_EOK &&
            rt_object_for_each(RT_Object_Class_Module, _dlopen_lookup, &lookup) == RT_EOK &&
            !lookup.module)
        {
            lookup.module = dlmodule_load_ctx(entry->fullpath, &entry->ctx);
        }

        /* Releasing after the load lets every waiter see the final state. */
        _dlopen_flow_end(entry);
    }

    return lookup.module;
}
RTM_EXPORT(dlopen);
