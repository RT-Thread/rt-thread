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
 * Test Case Name: Ulog Raw Output Test
 *
 * Test Objectives:
 *   Verify that a raw log output with ulog_raw() reaches the backends as it is, and that it is flagged as raw.
 *   With the recursion regression check enabled, verify that raw output from a formatted
 *   log callback does not reach the backends.
 *
 * Test Scenarios:
 *   Register a test backend, its output callback copies every received raw log and records the level, the tag
 *   and the text.
 *   Output raw logs from the test thread with ulog_raw(), with and without format arguments.
 *   Output a log line with ulog_output(), the output callback of the test backend outputs a nested raw log while
 *   the line is being output, the callback does it once only.
 *   Disable the asynchronous output while the test runs, the queued raw logs would be output together otherwise.
 *
 * Verification Metrics:
 *   All uassert assertions pass without failure
 *   Every raw log output by the test thread reaches the test backend on its own, with its complete text
 *   Every raw log reaching the test backend is flagged as raw, with the empty tag and the debug level
 *   The nested raw log is output from the callback of the test backend while a log line is being output, and it
 *   never reaches the backends
 *
 * Dependencies:
 *   Enable ulog (RT-Thread Components -> Utilities -> Enable ulog)
 *   Raw Output Test (RT-Thread Utestcases -> Kernel Components -> Ulog Test -> Raw Output Test)
 *
 * Expected Results:
 *   [  PASSED  ] [ result   ] testcase (components.utilities.ulog.raw)
 */

#include <rtthread.h>
#include <ulog.h>
#include "utest.h"
#include "ulog_utest_console.h"

#define UTEST_ULOG_BACKEND_NAME "utest_raw" /**< name of the test backend */
#define UTEST_ULOG_RAW_TAG      "utest_raw" /**< tag of the log line whose output outputs the nested raw log */

#define UTEST_ULOG_RAW_BODY        "raw line END"   /**< text of the raw logs output by the test thread */
#define UTEST_ULOG_RAW_FORMAT_BODY "value 7 END"    /**< text of the raw log output with format arguments */
#define UTEST_ULOG_RAW_NESTED_BODY "nested raw END" /**< text of the raw log output from the backend */
#define UTEST_ULOG_RAW_LOG_BODY    "log line END"   /**< text of the log line output by ulog_output() */

enum
{
    UTEST_ULOG_RAW_NESTED_IDLE = 0, /* no nested output is armed */
    UTEST_ULOG_RAW_NESTED_ARMED,    /* the next callback outputs a nested raw log */
    UTEST_ULOG_RAW_NESTED_RUNNING,  /* the nested raw log is being output */
};

/* statistics collected by the output callback of the test backend */
struct rt_utest_ulog_raw_stat
{
    rt_uint32_t calls;        /* raw logs received by the test backend */
    rt_uint32_t matched;      /* received raw logs holding the expected text */
    rt_uint32_t level_errors; /* received raw logs with another level than debug */
    rt_uint32_t tag_errors;   /* received raw logs with another tag than the empty one */
    rt_uint32_t unflagged;    /* received logs with the empty tag which are not flagged as raw */
    rt_uint32_t formatted;    /* log lines received with the tag of the test */
    rt_uint32_t nested_done;  /* nested raw logs output from the callback of the test backend */
    rt_uint32_t nested_hits;  /* nested raw logs which reached the backend */
};

static struct ulog_backend utest_backend;
static struct rt_utest_ulog_raw_stat utest_stat;
static RT_DEFINE_SPINLOCK(utest_stat_lock);
static rt_thread_t utest_thread;
static volatile rt_uint32_t utest_nested_state;
static rt_bool_t utest_backend_registered;
static const char *utest_raw_expect;   /* text the raw logs are expected to hold */
static rt_size_t utest_raw_expect_len; /* length of the expected text */
static char utest_raw_long[ULOG_LINE_BUF_SIZE + 16];
static char utest_raw_truncated[ULOG_LINE_BUF_SIZE];

/* Drop the raw logs of the test thread on the console backend, the utest framework reports through it.
 * The filter used before the test runs first, so a log it rejects is dropped by it. */
static rt_bool_t _utest_console_drop(const char *tag, rt_bool_t is_raw, const char *log, rt_size_t len)
{
    RT_UNUSED(tag);
    RT_UNUSED(log);
    RT_UNUSED(len);

    return (rt_bool_t)((is_raw != RT_FALSE) && (rt_thread_self() == utest_thread) &&
                       (rt_interrupt_get_nest() == 0));
}

static rt_bool_t _utest_console_filter(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                       rt_bool_t is_raw, const char *log, rt_size_t len)
{
    return utest_ulog_console_filter_apply(backend, level, tag, is_raw, log, len, _utest_console_drop);
}

/* Take a snapshot of the statistics. */
static void _utest_stat_get(struct rt_utest_ulog_raw_stat *stat)
{
    rt_base_t level;

    level = rt_spin_lock_irqsave(&utest_stat_lock);
    rt_memcpy(stat, &utest_stat, sizeof(*stat));
    rt_spin_unlock_irqrestore(&utest_stat_lock, level);
}

/* Clear the statistics and reset the nested state. */
static void _utest_stat_clear(void)
{
    rt_base_t level;

    level = rt_spin_lock_irqsave(&utest_stat_lock);
    rt_memset(&utest_stat, 0, sizeof(utest_stat));
    utest_nested_state = UTEST_ULOG_RAW_NESTED_IDLE;
    rt_spin_unlock_irqrestore(&utest_stat_lock, level);
}

/* Set the text the next raw logs are expected to hold. */
static void _utest_raw_expect_set(const char *text, rt_size_t len)
{
    utest_raw_expect = text;
    utest_raw_expect_len = len;
}

/* Count the log received by the test backend. */
static void _utest_backend_count(rt_uint32_t level, const char *tag, rt_bool_t is_raw, const char *text, rt_size_t len)
{
    if (is_raw == RT_FALSE)
    {
        if ((tag != RT_NULL) && (rt_strcmp(tag, UTEST_ULOG_RAW_TAG) == 0))
        {
            utest_stat.formatted++;
        }
        else if ((tag != RT_NULL) && (tag[0] == '\0'))
        {
            /* ulog_raw() outputs its text with the empty tag, a log of this tag lost its raw flag then */
            utest_stat.unflagged++;
        }
        return;
    }

    utest_stat.calls++;
    if (level != LOG_LVL_DBG)
    {
        utest_stat.level_errors++;
    }
    if ((tag == RT_NULL) || (tag[0] != '\0'))
    {
        utest_stat.tag_errors++;
    }
    if ((utest_raw_expect != RT_NULL) && (len == utest_raw_expect_len) &&
        (rt_memcmp(text, utest_raw_expect, len) == 0))
    {
        utest_stat.matched++;
    }
}

/**
 * @brief    Output callback of the test backend.
 *
 * @note     The callback outputs a nested raw log once while the log line of the test is being output. A raw log
 *           reaching the callback while the nested one is being output is counted, so the recursion is stopped.
 *
 * @param    backend is the test backend, it is not used.
 * @param    level is the level of the log line.
 * @param    tag is the tag of the log line, it is empty for a raw log.
 * @param    is_raw tells whether the log line is a raw log.
 * @param    log points to the text of the log line.
 * @param    len is the byte count of the text.
 */
static void _utest_backend_output(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                  rt_bool_t is_raw, const char *log, rt_size_t len)
{
    rt_base_t irq_level;
    rt_bool_t is_test_log;

    RT_UNUSED(backend);

    if (rt_thread_self() != utest_thread || rt_interrupt_get_nest() != 0)
    {
        return;
    }

    /* the log line of the test is identified by its tag, the raw logs have the empty tag */
    is_test_log = (rt_bool_t)((is_raw == RT_FALSE) && (tag != RT_NULL) && (rt_strcmp(tag, UTEST_ULOG_RAW_TAG) == 0));

    /* output a nested raw log while the log line of the test is being output */
#ifdef RT_UTEST_ULOG_RAW_RECURSION
    if (is_test_log && (utest_nested_state == UTEST_ULOG_RAW_NESTED_ARMED))
    {
        utest_nested_state = UTEST_ULOG_RAW_NESTED_RUNNING;
        ulog_raw("%s", UTEST_ULOG_RAW_NESTED_BODY);
        utest_nested_state = UTEST_ULOG_RAW_NESTED_IDLE;

        irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
        utest_stat.nested_done++;
        rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
    }
    else if ((is_raw != RT_FALSE) && (utest_nested_state == UTEST_ULOG_RAW_NESTED_RUNNING))
    {
        /* the nested raw log reached the backend, stop it from recursing deeper */
        irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
        utest_stat.nested_hits++;
        rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
        utest_nested_state = UTEST_ULOG_RAW_NESTED_IDLE;
    }
#else
    RT_UNUSED(is_test_log);
#endif

    irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
    _utest_backend_count(level, tag, is_raw, log, len);
    rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
}

/* Verify a raw log output by the test thread reaches the test backend as it is. */
static void _ulog_raw_output_test(void)
{
    struct rt_utest_ulog_raw_stat stat;

    _utest_raw_expect_set(UTEST_ULOG_RAW_BODY, sizeof(UTEST_ULOG_RAW_BODY) - 1);
    _utest_stat_clear();

    ulog_raw("%s", UTEST_ULOG_RAW_BODY);

    _utest_stat_get(&stat);
    /* the raw log reaches the backend once, with its complete text */
    uassert_int_equal(stat.calls, 1);
    uassert_int_equal(stat.matched, 1);
    /* it is flagged as raw, ulog_raw() outputs it as a debug log with the empty tag */
    uassert_int_equal(stat.unflagged, 0);
    uassert_int_equal(stat.level_errors, 0);
    uassert_int_equal(stat.tag_errors, 0);
}

/* Verify every raw log of the test thread reaches the test backend on its own, with the formatted text. */
static void _ulog_raw_format_test(void)
{
    struct rt_utest_ulog_raw_stat stat;

    /* ulog_raw() adds no new line, the text is output as it is */
    _utest_raw_expect_set(UTEST_ULOG_RAW_BODY, sizeof(UTEST_ULOG_RAW_BODY) - 1);
    _utest_stat_clear();
    ulog_raw("%s", UTEST_ULOG_RAW_BODY);

    _utest_raw_expect_set(UTEST_ULOG_RAW_BODY "\n", sizeof(UTEST_ULOG_RAW_BODY "\n") - 1);
    ulog_raw("%s\n", UTEST_ULOG_RAW_BODY);

    /* the format arguments are formatted into the text */
    _utest_raw_expect_set(UTEST_ULOG_RAW_FORMAT_BODY, sizeof(UTEST_ULOG_RAW_FORMAT_BODY) - 1);
    ulog_raw("value %d END", 7);

    _utest_stat_get(&stat);
    uassert_int_equal(stat.calls, 3);
    uassert_int_equal(stat.matched, 3);
    uassert_int_equal(stat.unflagged, 0);
}

static void _ulog_raw_long_test(void)
{
    struct rt_utest_ulog_raw_stat stat;
    rt_size_t i;

    for (i = 0; i < sizeof(utest_raw_long) - 1; i++)
    {
        utest_raw_long[i] = '0' + i % 10;
    }
    utest_raw_long[i] = '\0';
    rt_memcpy(utest_raw_truncated, utest_raw_long, sizeof(utest_raw_truncated) - 1);
    /* Synchronous raw output includes the formatted buffer's terminating NUL when truncated. */
    utest_raw_truncated[sizeof(utest_raw_truncated) - 1] = '\0';
    _utest_raw_expect_set(utest_raw_truncated, sizeof(utest_raw_truncated));
    _utest_stat_clear();
    ulog_raw("%s", utest_raw_long);

    _utest_stat_get(&stat);
    uassert_int_equal(stat.calls, 1);
    uassert_int_equal(stat.matched, 1);
    uassert_int_equal(stat.unflagged, 0);
    uassert_int_equal(stat.level_errors, 0);
    uassert_int_equal(stat.tag_errors, 0);
}

#ifdef RT_UTEST_ULOG_RAW_RECURSION
/*
 * Verify a raw log output while a log line is being output does not reach the backends.
 * The recursion flag of ulog is set while ulog_voutput() outputs a log line, and ulog_raw() does not set it.
 * So the nested raw log is output from the callback of a log line, which is output by ulog_output() here.
 */
static void _ulog_raw_recursive_test(void)
{
    struct rt_utest_ulog_raw_stat stat;

    _utest_stat_clear();
    utest_nested_state = UTEST_ULOG_RAW_NESTED_ARMED;

    /* the callback of the test backend outputs a nested raw log while the log line is being output */
    ulog_output(LOG_LVL_WARNING, UTEST_ULOG_RAW_TAG, RT_TRUE, "%s", UTEST_ULOG_RAW_LOG_BODY);

    _utest_stat_get(&stat);
    /* the nested raw log was output from the callback, and it is over */
    uassert_int_equal(stat.nested_done, 1);
    uassert_int_equal(utest_nested_state, UTEST_ULOG_RAW_NESTED_IDLE);

    /* the log line of the test thread reaches the backend, the nested raw log goes to the console directly */
    uassert_int_equal(stat.formatted, 1);
    uassert_int_equal(stat.calls, 0);
    uassert_int_equal(stat.nested_hits, 0);
}
#endif

static rt_err_t _utest_tc_init(void)
{
    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }
    utest_ulog_async_pause();

    _utest_stat_clear();
    utest_thread = rt_thread_self();

    if (utest_ulog_backend_register(&utest_backend, UTEST_ULOG_BACKEND_NAME, _utest_backend_output, RT_FALSE,
                                    &utest_backend_registered) != RT_EOK)
    {
        /* the framework does not call the cleanup when the initialization fails */
        utest_ulog_async_restore();
        return -RT_ERROR;
    }

    utest_ulog_console_filter_install_or_skip(_utest_console_filter, "raw");

    return RT_EOK;
}

static rt_err_t _utest_tc_cleanup(void)
{
    rt_err_t ret = RT_EOK;
    rt_err_t step;

    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }

    utest_ulog_backend_unregister(&utest_backend, &utest_backend_registered);

    /* a failed restore is a failure of the test, it must not pass silently; the steps after it
     * run as well, and the error of the first failed step is the one returned */
    step = utest_ulog_console_filter_restore();
    uassert_int_equal(step, RT_EOK);
    if (ret == RT_EOK)
    {
        ret = step;
    }

    utest_ulog_async_restore();

    return ret;
}

static void _testcase(void)
{
    if (utest_ulog_async_supported() == RT_FALSE)
    {
        utest_ulog_skip_async();
        return;
    }

    UTEST_UNIT_RUN(_ulog_raw_output_test);
    UTEST_UNIT_RUN(_ulog_raw_format_test);
    UTEST_UNIT_RUN(_ulog_raw_long_test);
#ifdef RT_UTEST_ULOG_RAW_RECURSION
    UTEST_UNIT_RUN(_ulog_raw_recursive_test);
#endif
}
UTEST_TC_EXPORT(_testcase, "components.utilities.ulog.raw", _utest_tc_init, _utest_tc_cleanup, 10);
