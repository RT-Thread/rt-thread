/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dlfcn.h>
#include <rtthread.h>
#include <rtm.h>
#include "utest.h"
#include "../dlmodule.h"
#include "dlmodule_fixtures.h"

#define TEST_DIR "/dlmutest"

typedef uint32_t *(*probe_fn)(void);
typedef int (*value_fn)(void);

static rt_bool_t in_module(void *handle, const void *address, rt_size_t size)
{
    struct rt_dlmodule *module = handle;
    rt_ubase_t base = (rt_ubase_t)module->mem_space;
    rt_ubase_t value = (rt_ubase_t)address;

    return address != RT_NULL && value >= base && size <= module->mem_size &&
           value - base <= module->mem_size - size;
}

static void fixture_path(char *path, rt_size_t size, unsigned index)
{
    rt_snprintf(path, size, "%s/%s", TEST_DIR, dlmodule_fixtures[index].name);
}

/* Write one fixture to the filesystem and close it. Loading is a separate
 * step: a fixture that is still being written can make dlmodule_load() fail
 * before it ever reaches module_init(). */
static int write_fixture(unsigned index)
{
    const struct dlmodule_fixture *fixture = &dlmodule_fixtures[index];
    char path[64];
    unsigned written = 0;
    int fd;

    fixture_path(path, sizeof(path), index);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    uassert_true(fd >= 0);
    if (fd < 0)
    {
        return -1;
    }

    while (written < fixture->size)
    {
        int count = write(fd, fixture->data + written, fixture->size - written);
        if (count <= 0)
        {
            uassert_true(count > 0);
            close(fd);
            return -1;
        }
        written += count;
    }
    if (close(fd) != 0)
    {
        uassert_true(0);
        return -1;
    }

    return 0;
}

static void *load_fixture(unsigned index)
{
    char path[64];

    if (write_fixture(index) != 0)
    {
        return RT_NULL;
    }

    fixture_path(path, sizeof(path), index);

    return dlopen(path, RTLD_NOW);
}

static uint32_t *get_results(void *handle, unsigned count)
{
    probe_fn probe = (probe_fn)dlsym(handle, "probe");
    uint32_t *result;
    rt_bool_t valid;

    valid = in_module(handle, (void *)probe, 4);
    uassert_true(valid);
    if (!valid)
    {
        return RT_NULL;
    }
    result = probe();
    valid = in_module(handle, result, count * sizeof(*result));
    uassert_true(valid);
    return valid ? result : RT_NULL;
}

static void close_fixture(void *handle)
{
    uassert_int_equal(dlclose(handle), RT_TRUE);
}

static void globals_test(unsigned index)
{
    void *handle = load_fixture(index);
    uint32_t *result;

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }

    result = get_results(handle, 8);
    if (result != RT_NULL)
    {
        rt_bool_t addresses_valid = RT_TRUE;
        for (unsigned i = 0; i < 3; i++)
        {
            rt_bool_t valid = in_module(handle, (void *)result[i], sizeof(uint32_t));
            uassert_true(valid);
            addresses_valid = addresses_valid && valid;
        }
        uassert_int_not_equal(result[0], result[1]);
        uassert_int_not_equal(result[1], result[2]);
        uassert_int_not_equal(result[0], result[2]);
        if (index == 0)
        {
            uassert_int_equal(result[2] & 15, 0);
        }
        uassert_int_equal(result[3], 7);
        uassert_int_equal(result[4], 0);
        uassert_int_equal(result[5], 0);
        uassert_int_equal(result[6], 0);
        uassert_true((void *)result[7] == dlsym(handle, "probe"));
        if (addresses_valid)
        {
            uassert_int_equal(*(uint32_t *)result[0], 0x11223344);
            uassert_int_equal(*(uint32_t *)result[1], 0x55667788);
            uassert_int_equal(*(uint32_t *)result[2], 0x12345678);
        }
    }
    close_fixture(handle);
}

static void globals_rel(void)
{
    globals_test(0);
}

static void globals_dyn(void)
{
    globals_test(1);
}

static void kernel_import(void)
{
    globals_test(2);
}

static void common_target(void)
{
    void *handle = load_fixture(3);
    uint32_t *result;

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }
    result = get_results(handle, 4);
    if (result != RT_NULL)
    {
        uassert_true(in_module(handle, (void *)result[0], 4));
        uassert_int_equal(result[0], result[1]);
        uassert_int_equal(result[2], 42);
        uassert_int_equal(result[3], 0);
    }
    close_fixture(handle);
}

static void multi_nobits(void)
{
    void *handle = load_fixture(4);
    uint32_t *result;

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }
    result = get_results(handle, 6);
    if (result != RT_NULL)
    {
        uassert_true(in_module(handle, (void *)result[0], 4));
        uassert_true(in_module(handle, (void *)result[1], 4));
        uassert_int_not_equal(result[0], result[1]);
        uassert_int_equal(result[2], 0);
        uassert_int_equal(result[3], 0);
        uassert_int_equal(result[4], 0x11223344);
        uassert_int_equal(result[5], 0x55667788);
    }
    close_fixture(handle);
}

static void sections_test(unsigned index)
{
    void *handle = load_fixture(index);
    uint32_t *result;

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }
    result = get_results(handle, 4);
    if (result != RT_NULL)
    {
        uassert_int_equal(result[0], 7);
        uassert_int_equal(result[1], 9);
        uassert_int_equal(result[2], 0);
        uassert_true((void *)result[3] == dlsym(handle, "probe"));
    }
    close_fixture(handle);
}

static void nonzero_sections(void)
{
    sections_test(5);
}

static void debug_sections(void)
{
    sections_test(6);
}

static void multi_text(void)
{
    void *handle = load_fixture(7);
    value_fn first, second;
    rt_bool_t valid;

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }
    first = (value_fn)dlsym(handle, "first");
    second = (value_fn)dlsym(handle, "second");
    valid = in_module(handle, (void *)first, 4) && in_module(handle, (void *)second, 4);
    uassert_true(valid);
    uassert_true(first != second);
    if (valid)
    {
        uassert_int_equal(first(), 11);
        uassert_int_equal(second(), 22);
    }
    close_fixture(handle);
}

static void undefined_symbol(void)
{
    void *handle = load_fixture(8);
    value_fn present;
    rt_bool_t valid;

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }
    uassert_null(dlsym(handle, "external_func"));
    present = (value_fn)dlsym(handle, "present");
    valid = in_module(handle, (void *)present, 4);
    uassert_true(valid);
    if (valid)
    {
        uassert_int_equal(present(), 42);
    }
    close_fixture(handle);
}

static void zero_exports(void)
{
    void *handle = load_fixture(9);

    uassert_not_null(handle);
    if (handle == RT_NULL)
    {
        return;
    }
    uassert_int_equal(((struct rt_dlmodule *)handle)->nsym, 0);
    uassert_null(dlsym(handle, "external_func"));
    close_fixture(handle);
}

/*
 * A thread deleted while dlmodule_load() is running never returns to
 * dlopen(), so it cannot drop the reservation it took for the module name,
 * and the module it was loading never publishes. Every later opener of that
 * name must still be able to make progress, and the module that was left
 * behind must be rolled back first.
 */

/* A legal priority inside the configured range. The test thread blocks on
 * semaphores, so the workers may run at any priority. */
#define DLOPEN_TEST_PRIORITY (RT_THREAD_PRIORITY_MAX - 2)

/* Every wait below has an explicit handshake behind it: no path relies on a
 * delay to assume a thread is still alive, so a handle is only ever deleted
 * while the thread it names is provably still under control. */
#define DLOPEN_TEST_WAIT_MS 5000

static struct rt_semaphore init_entered; /* module_init() started */
static struct rt_semaphore init_gate;    /* explicit latch the first load waits on */
static struct rt_semaphore loader_done;  /* the loader left dlopen() on its own */
static struct rt_semaphore loader_release;
static struct rt_semaphore loader_exited;
static struct rt_semaphore reopen_done;    /* the reopener published its result */
static struct rt_semaphore reopen_release; /* keeps the reopener under control */
static struct rt_semaphore reopen_exited;  /* the reopener made its last access */
static volatile rt_bool_t gate_open;
static void *reopen_handle;
static char reopen_path[64];

/* Exported to the fixture: module_init() publishes an observable entry signal
 * before it blocks, so the test never has to guess when the load started. */
void dlmodule_utest_init_enter(void);

void dlmodule_utest_init_enter(void)
{
    rt_sem_release(&init_entered);
}
RTM_EXPORT(dlmodule_utest_init_enter);

/* Exported to the fixture: the explicit gate instead of a blind delay. The
 * first load blocks here until the test opens the gate, so the loader stays
 * inside module_init() for as long as the test needs it, and every later load
 * passes straight through. */
void dlmodule_utest_init_wait(void);

void dlmodule_utest_init_wait(void)
{
    if (gate_open)
    {
        return;
    }
    rt_sem_take(&init_gate, RT_WAITING_FOREVER);
}
RTM_EXPORT(dlmodule_utest_init_wait);

/* The defunct pass runs these callbacks only after the worker has left
 * every CPU, including when a timeout forced its deletion. */
static void loader_cleanup(rt_thread_t thread)
{
    rt_sem_release(&loader_exited);
}

static void reopen_cleanup(rt_thread_t thread)
{
    rt_sem_release(&reopen_exited);
}

static void wait_for_exit(rt_sem_t exited)
{
    rt_err_t result = rt_sem_take(exited, rt_tick_from_millisecond(DLOPEN_TEST_WAIT_MS));

    uassert_int_equal(result, RT_EOK);
    /* A timeout fails the test but cannot authorize detaching live IPC. */
    while (result != RT_EOK)
    {
        result = rt_sem_take(exited, RT_WAITING_FOREVER);
    }
}

static void interrupted_open(void *parameter)
{
    void *handle = dlopen((const char *)parameter, RTLD_NOW);

    /* Even an early failure must keep the thread handle valid until the
     * test explicitly releases or deletes this worker. */
    rt_sem_release(&loader_done);
    while (rt_sem_take(&loader_release, RT_WAITING_FOREVER) != RT_EOK)
    {
    }
    if (handle)
    {
        dlclose(handle);
    }
}

static void reopen_open(void *parameter)
{
    reopen_handle = dlopen((const char *)parameter, RTLD_NOW);
    rt_sem_release(&reopen_done);
    while (rt_sem_take(&reopen_release, RT_WAITING_FOREVER) != RT_EOK)
    {
    }
}

static void interrupted_reopen(void)
{
    rt_thread_t loader, reopener;
    rt_err_t result;
    void *handle;
    probe_fn probe;
    uint32_t *values;

    fixture_path(reopen_path, sizeof(reopen_path), 10);

    /* The fixture must be complete and closed before the first load starts. */
    uassert_int_equal(write_fixture(10), 0);

    rt_sem_init(&init_entered, "dli-ent", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&init_gate, "dli-gate", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&loader_done, "dli-ldn", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&loader_release, "dli-lrel", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&loader_exited, "dli-lex", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&reopen_done, "dli-done", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&reopen_release, "dli-rel", 0, RT_IPC_FLAG_FIFO);
    rt_sem_init(&reopen_exited, "dli-exit", 0, RT_IPC_FLAG_FIFO);
    gate_open = RT_FALSE;
    reopen_handle = RT_NULL;

    loader = rt_thread_create("dl-load", interrupted_open, reopen_path,
                              UTEST_THR_STACK_SIZE, DLOPEN_TEST_PRIORITY, 10);
    uassert_not_null(loader);
    if (loader == RT_NULL)
    {
        goto cleanup;
    }
    loader->cleanup = loader_cleanup;
    rt_thread_startup(loader);

    /* Observable entry signal: module_init() started, so the loader owns the
     * reservation for this module name and blocks inside dlmodule_load(). */
    result = rt_sem_take(&init_entered, rt_tick_from_millisecond(DLOPEN_TEST_WAIT_MS));
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        if (rt_sem_take(&loader_done, 0) == RT_EOK)
        {
            rt_sem_release(&loader_release);
        }
        else
        {
            rt_thread_delete(loader);
        }
        wait_for_exit(&loader_exited);
        goto cleanup;
    }

    /* The loader is blocked on the explicit gate inside module_init(), so it
     * is under control and still owns the reservation. Deleting it must drop
     * the reservation it can no longer release and leave the unpublished
     * module to be rolled back. */
    result = rt_thread_delete(loader);
    uassert_int_equal(result, RT_EOK);
    wait_for_exit(&loader_exited);

    /* Open the gate: every later load passes straight through. */
    gate_open = RT_TRUE;
    rt_sem_release(&init_gate);

    reopener = rt_thread_create("dl-reopen", reopen_open, reopen_path,
                                UTEST_THR_STACK_SIZE, DLOPEN_TEST_PRIORITY, 10);
    uassert_not_null(reopener);
    if (reopener == RT_NULL)
    {
        goto cleanup;
    }
    reopener->cleanup = reopen_cleanup;
    rt_thread_startup(reopener);

    result = rt_sem_take(&reopen_done, rt_tick_from_millisecond(2 * DLOPEN_TEST_WAIT_MS));
    uassert_int_equal(result, RT_EOK);
    if (result != RT_EOK)
    {
        /* The reopener cannot have ended without publishing its result, so it
         * is still alive and stopping it here is safe. */
        rt_thread_delete(reopener);
        wait_for_exit(&reopen_exited);
        goto cleanup;
    }

    /* The second opener must not wait forever on the orphaned reservation,
     * and it must hand back a real handle instead of NULL. */
    uassert_not_null(reopen_handle);
    if (reopen_handle == RT_NULL)
    {
        goto release_reopener;
    }

    probe = (probe_fn)dlsym(reopen_handle, "probe");
    uassert_true(in_module(reopen_handle, (void *)probe, 4));
    if (probe != RT_NULL)
    {
        values = probe();
        uassert_true(in_module(reopen_handle, values, 2 * sizeof(*values)));
        uassert_int_equal(values[0], 0x5a5a5a5a);
        uassert_int_equal(values[1], 0xa5a5a5a5);
    }
    close_fixture(reopen_handle);
    reopen_handle = RT_NULL;

    /* Opening the same module again must keep working. */
    handle = dlopen(reopen_path, RTLD_NOW);
    uassert_not_null(handle);
    if (handle != RT_NULL)
    {
        close_fixture(handle);
    }

release_reopener:
    /* Let the reopener leave and wait for its last access before the
     * synchronisation objects are reclaimed. */
    rt_sem_release(&reopen_release);
    wait_for_exit(&reopen_exited);

cleanup:
    rt_sem_detach(&loader_release);
    rt_sem_detach(&loader_exited);
    rt_sem_detach(&init_entered);
    rt_sem_detach(&init_gate);
    rt_sem_detach(&loader_done);
    rt_sem_detach(&reopen_done);
    rt_sem_detach(&reopen_release);
    rt_sem_detach(&reopen_exited);
}

static rt_err_t test_init(void)
{
    struct stat st;

    if (stat(TEST_DIR, &st) == 0)
    {
        return S_ISDIR(st.st_mode) ? RT_EOK : -RT_ERROR;
    }
    return mkdir(TEST_DIR, 0700) == 0 ? RT_EOK : -RT_ERROR;
}

static rt_err_t test_cleanup(void)
{
    char path[64];

    for (unsigned i = 0; i < sizeof(dlmodule_fixtures) / sizeof(dlmodule_fixtures[0]); i++)
    {
        fixture_path(path, sizeof(path), i);
        unlink(path);
    }
    return rmdir(TEST_DIR) == 0 ? RT_EOK : -RT_ERROR;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(globals_rel);
    UTEST_UNIT_RUN(globals_dyn);
    UTEST_UNIT_RUN(kernel_import);
    UTEST_UNIT_RUN(common_target);
    UTEST_UNIT_RUN(multi_nobits);
    UTEST_UNIT_RUN(nonzero_sections);
    UTEST_UNIT_RUN(debug_sections);
    UTEST_UNIT_RUN(multi_text);
    UTEST_UNIT_RUN(undefined_symbol);
    UTEST_UNIT_RUN(zero_exports);
    UTEST_UNIT_RUN(interrupted_reopen);
}

UTEST_TC_EXPORT(testcase, "components.libc.posix.libdl.regression", test_init, test_cleanup, 30);
