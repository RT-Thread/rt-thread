/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-05     Dongly       the first version
 */

/**
 * Shared console backend helpers of the ulog test cases.
 *
 * The test cases drop their own log lines on the console backend, so the report
 * of the utest framework stays readable. Every test case arms its own filter
 * through utest_ulog_console_filter_install() and gives the original filter
 * back through utest_ulog_console_filter_restore(). The helper remembers the
 * console backend, its filter and the filter of the test, and the restore
 * verifies that the remembered backend is still the console backend of the
 * chain and that its filter is still the one the helper installed, so a failed
 * restore is reported instead of passing silently.
 */

#include <rtthread.h>
#include <ulog.h>
#include "ulog_utest_console.h"

#define ULOG_UTEST_CONSOLE_BACKEND_NAME "console" /* name of the console backend */

static ulog_backend_t console_backend;            /* console backend armed by the test */
static ulog_backend_filter_t console_filter_old;  /* filter used before the test */
static ulog_backend_filter_t console_filter_test; /* filter of the test installed by the helper */
static rt_bool_t console_armed;                   /* RT_TRUE when the filter of the test is installed */

/* Forget the armed console backend and its filters, the saved filter can not be given back any more. */
static void _utest_console_forget(void)
{
    console_backend = RT_NULL;
    console_filter_old = RT_NULL;
    console_filter_test = RT_NULL;
    console_armed = RT_FALSE;
}

rt_bool_t utest_ulog_async_supported(void)
{
#if defined(ULOG_USING_ASYNC_OUTPUT) && !defined(RT_USING_CI_ACTION)
    /* the public API can not read the asynchronous setting, so it can not be given back */
    return RT_FALSE;
#else
    return RT_TRUE;
#endif
}

void utest_ulog_async_pause(void)
{
#if defined(ULOG_USING_ASYNC_OUTPUT) && defined(RT_USING_CI_ACTION)
    /* flush while the asynchronous output is enabled, disabling it also stops queue consumption */
    ulog_flush();
    ulog_async_output_enabled(RT_FALSE);
#endif
}

void utest_ulog_async_restore(void)
{
#if defined(ULOG_USING_ASYNC_OUTPUT) && defined(RT_USING_CI_ACTION)
    /* CI runs with the startup asynchronous setting */
    ulog_async_output_enabled(RT_TRUE);
#endif
}

void utest_ulog_skip_async(void)
{
    utest_ulog_skip("utest: synchronous capture requires CI with a known async setting.");
}

void utest_ulog_skip(const char *what)
{
    rt_kprintf("Skipped ulog %s\n", what);
}

rt_err_t utest_ulog_backend_register(struct ulog_backend *backend, const char *name,
                                     void (*output)(struct ulog_backend *backend, rt_uint32_t level,
                                                    const char *tag, rt_bool_t is_raw, const char *log,
                                                    rt_size_t len),
                                     rt_bool_t support_color, rt_bool_t *registered)
{
    rt_memset(backend, 0, sizeof(*backend));
    backend->output = output;
    *registered = RT_FALSE;

    if (ulog_backend_register(backend, name, support_color) != RT_EOK)
    {
        return -RT_ERROR;
    }
    *registered = RT_TRUE;

    return RT_EOK;
}

void utest_ulog_backend_unregister(struct ulog_backend *backend, rt_bool_t *registered)
{
    if (*registered != RT_FALSE)
    {
        ulog_backend_unregister(backend);
        *registered = RT_FALSE;
    }
}

rt_bool_t utest_ulog_console_filter_apply(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                          rt_bool_t is_raw, const char *log, rt_size_t len,
                                          utest_ulog_console_drop_t drop)
{
    if (utest_ulog_console_filter_delegate(backend, level, tag, is_raw, log, len) == RT_FALSE)
    {
        return RT_FALSE;
    }

    if ((drop != RT_NULL) && (drop(tag, is_raw, log, len) != RT_FALSE))
    {
        return RT_FALSE;
    }

    return RT_TRUE;
}

void utest_ulog_console_filter_install_or_skip(ulog_backend_filter_t filter, const char *name)
{
    if (utest_ulog_console_filter_install(filter) != RT_EOK)
    {
        rt_kprintf("Skipped ulog %s console filter: the console backend was not found.\n", name);
    }
}

rt_bool_t utest_ulog_console_filter_delegate(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                             rt_bool_t is_raw, const char *log, rt_size_t len)
{
    if ((console_armed == RT_FALSE) || (console_filter_old == RT_NULL))
    {
        return RT_TRUE;
    }

    return console_filter_old(backend, level, tag, is_raw, log, len);
}

/* Use one wrapper for every testcase so a leftover wrapper is never saved as the original filter. */
static rt_bool_t _utest_console_filter_wrapper(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                               rt_bool_t is_raw, const char *log, rt_size_t len)
{
    if (backend != console_backend || console_filter_test == RT_NULL)
    {
        return RT_TRUE;
    }

    return console_filter_test(backend, level, tag, is_raw, log, len);
}

rt_err_t utest_ulog_console_filter_install(ulog_backend_filter_t filter)
{
    ulog_backend_t backend;

    if (console_armed != RT_FALSE)
    {
        /* the filter of the test is installed, it can not be armed twice */
        return -RT_ERROR;
    }

    backend = ulog_backend_find(ULOG_UTEST_CONSOLE_BACKEND_NAME);
    if (backend == RT_NULL)
    {
        /* the lines of the test can not be dropped without the console backend */
        return -RT_ERROR;
    }

    if (backend->filter == _utest_console_filter_wrapper || backend->filter == filter)
    {
        /* the filter of the test is on the console backend already, it is left behind by an earlier
         * test or armed twice; saved as the filter to delegate to, the filter would call itself */
        return -RT_ERROR;
    }

    console_backend = backend;
    console_filter_old = backend->filter;
    console_filter_test = filter;
    console_armed = RT_TRUE;
    ulog_backend_set_filter(backend, _utest_console_filter_wrapper);

    return RT_EOK;
}

rt_err_t utest_ulog_console_filter_restore(void)
{
    ulog_backend_t backend;

    if (console_armed == RT_FALSE)
    {
        /* nothing is armed, the restore has nothing to do */
        return RT_EOK;
    }

    /* the console backend is looked up again, so the saved filter is never
     * written through the pointer of a backend which left the backend chain */
    backend = ulog_backend_find(ULOG_UTEST_CONSOLE_BACKEND_NAME);
    if (backend != console_backend)
    {
        _utest_console_forget();

        return -RT_ERROR;
    }

    if (backend->filter != _utest_console_filter_wrapper)
    {
        /* the filter of the console backend was changed by someone else while the test ran, the filter
         * used before the test must not be written over it; it can not be given back any more */
        _utest_console_forget();

        return -RT_ERROR;
    }

    ulog_backend_set_filter(backend, console_filter_old);
    _utest_console_forget();

    return RT_EOK;
}
