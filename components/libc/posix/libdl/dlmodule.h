/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2018/08/11     Bernard      the first version
 */

#ifndef RT_DL_MODULE_H__
#define RT_DL_MODULE_H__

#include <rtthread.h>

#define RT_DLMODULE_STAT_INIT       0x00
#define RT_DLMODULE_STAT_RUNNING    0x01
#define RT_DLMODULE_STAT_CLOSING    0x02
#define RT_DLMODULE_STAT_CLOSED     0x03
#define RT_DLMODULE_STAT_DESTROYING 0x04
#define RT_DLMODULE_STAT_LOADING    0x05

struct rt_dlmodule;
typedef void* rt_addr_t;

typedef void (*rt_dlmodule_init_func_t)(struct rt_dlmodule *module);
typedef void (*rt_dlmodule_cleanup_func_t)(struct rt_dlmodule *module);
typedef int  (*rt_dlmodule_entry_func_t)(int argc, char** argv);

struct rt_dlmodule
{
    struct rt_object parent;
    rt_list_t object_list;  /* objects inside this module */

    rt_uint8_t stat;        /* status of module */

    /* Set under the module object list lock while the main thread of this
     * module walks object_list to suspend its subthreads, and cleared under
     * the same lock once that walk is over. A subthread that reaches the
     * defunct pass on another core while it is set must not unlink its node
     * from object_list nor release the object, because the walk is reading
     * that node right now. */
    rt_uint8_t exiting_threads;

    /* main thread of this module */
    rt_uint16_t priority;
    rt_uint32_t stack_size;
    struct rt_thread *main_thread;
    /* the return code */
    int ret_code;

    /* VMA base address for the first LOAD segment */
    rt_uint32_t vstart_addr;

    /* module entry, RT_NULL for dynamic library */
    rt_dlmodule_entry_func_t  entry_addr;
    char *cmd_line;         /* command line */

    rt_addr_t   mem_space;  /* memory space */
    rt_uint32_t mem_size;   /* sizeof memory space */

    /* init and clean function */
    rt_dlmodule_init_func_t     init_func;
    rt_dlmodule_cleanup_func_t  cleanup_func;

    rt_uint16_t nref;       /* reference count */

    rt_uint16_t nsym;       /* number of symbols in the module */
    struct rt_module_symtab *symtab;    /* module symbol table */
};

struct rt_dlmodule_ops
{
    rt_uint8_t *(*load)(const char* filename);  /* load dlmodule file data */
    rt_err_t (*unload)(rt_uint8_t *param);  /* unload dlmodule file data */
};

struct rt_dlmodule *dlmodule_create(void);
rt_err_t dlmodule_destroy(struct rt_dlmodule* module);

/**
 * @brief Tear a module down on behalf of the defunct pass.
 *
 * @param module   the module the thread belongs to.
 * @param thread   the thread the defunct pass already owns, or RT_NULL.
 * @param consumed set to RT_TRUE when the teardown took that thread over and
 *                 released it.
 *
 * @note The defunct pass holds the exclusive right to reap @p thread: instead
 *       of putting it back on the queue, it hands it to the teardown, which
 *       may only destroy a thread it owns. The thread is never on the queue
 *       while the module is being destroyed, so no other core can take it, and
 *       nothing has to find it back by address afterwards. A teardown that did
 *       not need the thread (a module main thread is not linked in the module
 *       object list) leaves @p consumed untouched, and the pass that owns the
 *       thread reaps it itself.
 */
rt_err_t dlmodule_destroy_claimed(struct rt_dlmodule *module, rt_thread_t thread,
                                  rt_bool_t *consumed);

/**
 * @brief Close a subthread of a module and free it, when this flow may own it.
 *
 * @note Returns RT_EOK when the thread has been destroyed here, and -RT_EBUSY
 *       when the thread must be left alone.
 */
rt_err_t dlmodule_destroy_subthread(struct rt_dlmodule *module, rt_thread_t thread);

/**
 * @brief the context a cancellable load publishes its unpublished module to.
 *
 * @note Every member is guarded by the module object list lock, which is the
 *       lock the canceller takes as well. That makes cancelling a load and
 *       publishing its first reference mutually exclusive: a load that was
 *       cancelled can never publish.
 */
struct dlmodule_load_ctx
{
    struct rt_dlmodule *module; /**< the module or reference owned by this load */
    rt_bool_t aborted;          /**< the load was cancelled */
    rt_bool_t reaped;           /**< a reclaimer took the module over */
};

struct rt_dlmodule *dlmodule_load_ctx(const char *filename, struct dlmodule_load_ctx *ctx);
rt_err_t dlmodule_reclaim(struct dlmodule_load_ctx *ctx);

/* Provided by dlopen.c. A thread that is closed or deleted cannot drop the
 * dlopen() reservation it owns, and a thread that is destroyed can no longer
 * run the load it started. */
void rt_dlopen_thread_cleanup(rt_thread_t thread);
void rt_dlopen_thread_gone(rt_thread_t thread);

/* Provided by src/defunct.c. Internal to the kernel: the defunct queue is the
 * only place a thread is claimed from, whoever takes it out owns the only
 * right to reap it, and the owner must release the claim before the object
 * goes away. */
rt_bool_t rt_thread_defunct_take(rt_thread_t thread);
void rt_thread_defunct_release(rt_thread_t thread);

/* Roll back what cancelled loads left behind. RT_EOK when nothing is left,
 * -RT_EBUSY while a cancelled flow may still be running, and -RT_ERROR when a
 * rollback or a close failed: the ownership is kept and retried later. */
rt_err_t rt_dlopen_reclaim(void);

struct rt_dlmodule *dlmodule_self(void);

struct rt_dlmodule *dlmodule_load(const char* pgname);
struct rt_dlmodule *dlmodule_exec(const char* pgname, const char* cmd, int cmd_size);

#if defined(RT_USING_CUSTOM_DLMODULE)
struct rt_dlmodule* dlmodule_load_custom(const char* filename, struct rt_dlmodule_ops* ops);
struct rt_dlmodule* dlmodule_exec_custom(const char* pgname, const char* cmd, int cmd_size, struct rt_dlmodule_ops* ops);
#endif

void dlmodule_exit(int ret_code);

struct rt_dlmodule *dlmodule_find(const char *name);

void dlmodule_extract_name(const char *path, char *name, int name_size);

rt_ubase_t dlmodule_symbol_find(const char *sym_str);

rt_err_t dlmodule_check_rel_target(struct rt_dlmodule *module, rt_ubase_t r_offset, rt_size_t width);

#endif
