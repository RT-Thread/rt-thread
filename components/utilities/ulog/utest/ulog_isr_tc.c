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
 * Test Case Name: Ulog ISR Log Test
 *
 * Test Objectives:
 *   Verify that a log line output from interrupt context is handled safely with ULOG_USING_ISR_LOG enabled.
 *   Verify that a log line output while another line is being output does not recurse into the backends.
 *   Prevent regression of the ISR log fixes implemented in components/utilities/ulog/ulog.c.
 *
 * Test Scenarios:
 *   Output log lines from thread context with ulog_output() and ulog_output_ctx().
 *   Output a log line again from the output callback of the test backend.
 *   Run a periodic hard timer, whose callback outputs a log line in interrupt context up to a
 *   limit. The warmup prints the limited lines before the test thread starts; while the timer
 *   runs on, output log lines from the test thread and observe the timer callbacks of the
 *   interrupt context with a separate counter. With RT_UTEST_ULOG_ISR_INTERLEAVE enabled,
 *   one additional ISR line is printed while the first synchronous thread line is active.
 *   Redirect the kernel console to a device of the test while the timer runs, so the log lines going to
 *   the console are counted.
 *   Repeat the timer scenario with asynchronous output enabled.
 *
 * Verification Metrics:
 *   All uassert assertions pass without failure
 *   Every log line of the test thread reaches the test backend with its complete text
 *   A log line output in interrupt context goes to the console backend only in synchronous output mode
 *   Every log line output in interrupt context goes to the console in synchronous output mode
 *   A log line output while another line is being output never reaches the backends
 *
 * Dependencies:
 *   Enable ulog (RT-Thread Components -> Utilities -> Enable ulog)
 *   Enable ISR log (RT-Thread Components -> Utilities -> Enable ulog -> Enable ISR log.)
 *   ISR Log Test (RT-Thread Utestcases -> Kernel Components -> Ulog Test -> ISR Log Test)
 *   The log lines going to the console are counted only when the kernel console is a device and the
 *   device operations table is enabled (RT_USING_CONSOLE and RT_USING_DEVICE_OPS).
 *
 * Expected Results:
 *   [  PASSED  ] [ result   ] testcase (components.utilities.ulog.isr_log)
 */

#include <rtthread.h>
#include <ulog.h>
#include "utest.h"
#include "ulog_utest_console.h"

#define UTEST_ULOG_BACKEND_NAME "utest"     /**< name of the test backend */
#define UTEST_ULOG_THREAD_TAG   "utest_thr" /**< tag of the log lines output by the thread */
#define UTEST_ULOG_ISR_TAG      "utest_isr" /**< tag of the log lines output in interrupt context */

#define UTEST_ULOG_THREAD_BODY "thread log line END" /**< text of the log lines output by the thread */
#define UTEST_ULOG_ISR_BODY    "isr log line END"    /**< text of the log lines output in interrupt context */
#define UTEST_ULOG_NESTED_BODY "nested log line END" /**< text of the log line output from the backend */

#ifdef ULOG_USING_ASYNC_OUTPUT
/* The asynchronous thread needs time to output the queued log lines. */
#define UTEST_ULOG_THREAD_LINES 200 /**< log lines output by the thread while the timer runs */
#else
#define UTEST_ULOG_THREAD_LINES 1000 /**< log lines output by the thread while the timer runs */
#endif

#define UTEST_ULOG_DRAIN_ROUNDS  100 /**< rounds of waiting for the queued log lines */
#define UTEST_ULOG_DRAIN_TICKS   10  /**< millisecond of every round of waiting */
#define UTEST_ULOG_LINE_WAIT_MS  20  /**< millisecond limit of the wait for one queued log line */
#define UTEST_ULOG_ISR_WARMUP_MS 200 /**< millisecond limit of the wait for the timer calls */
/*
 * Warmup prints 16 lines (160 ms at 100 Hz). The gated synchronous scenario reserves
 * one extra line for the first thread output. The timer only counts ticks once the
 * active quota is used up, keeping output limited as required by coding style §11.
 */
#define UTEST_ULOG_ISR_WARMUP_LOGS 16
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
#define UTEST_ULOG_ISR_MAX_LOGS (UTEST_ULOG_ISR_WARMUP_LOGS + 1)
static rt_uint32_t utest_isr_log_limit;
#else
#define UTEST_ULOG_ISR_MAX_LOGS UTEST_ULOG_ISR_WARMUP_LOGS
#endif

/* the kernel console can be redirected to a device of the test on this configuration */
#if defined(ULOG_BACKEND_USING_CONSOLE) && defined(RT_USING_DEVICE) && defined(RT_USING_CONSOLE) && defined(RT_USING_DEVICE_OPS)
#define UTEST_ULOG_CONSOLE_HOOK
#define UTEST_ULOG_CONSOLE_NAME "utest_cs" /**< name of the console device of the test */
#endif

enum
{
    UTEST_ULOG_NESTED_IDLE = 0, /* no nested output is armed */
    UTEST_ULOG_NESTED_ARMED,    /* the next callback outputs a nested log line */
    UTEST_ULOG_NESTED_RUNNING,  /* the nested log line is being output */
};

/* statistics collected by the output callback of the test backend */
struct rt_utest_ulog_stat
{
    rt_uint32_t thread_total;     /* log lines received with the tag of the thread */
    rt_uint32_t thread_matched;   /* received log lines holding the complete text of the thread */
    rt_uint32_t isr_total;        /* log lines received with the tag of the interrupt context */
    rt_uint32_t isr_matched;      /* received log lines holding the complete text of the interrupt context */
    rt_uint32_t nested_hits;      /* nested log lines which reached the backend */
    rt_uint32_t calls;            /* number of the hard timer callbacks */
    rt_uint32_t console_isr_hits; /* console writes holding a log line of the interrupt context */
    rt_bool_t in_isr;             /* RT_TRUE when the hard timer callback ran in interrupt context */
};

static struct ulog_backend utest_backend;
static struct rt_utest_ulog_stat utest_stat;
static RT_DEFINE_SPINLOCK(utest_stat_lock);
static volatile rt_uint32_t utest_nested_state;
static rt_bool_t utest_wait_for_isr;
static rt_bool_t utest_isr_overlapped;
static rt_bool_t utest_backend_registered;
static volatile rt_uint32_t utest_isr_ticks; /* hard timer callbacks, counted to observe the interrupt */
#ifdef UTEST_ULOG_CONSOLE_HOOK
static struct rt_device utest_console_dev;
static rt_device_t utest_console_saved;    /* console device used before the test */
static rt_bool_t utest_console_registered; /* RT_TRUE when the console device of the test is registered */
static rt_bool_t utest_console_redirected; /* RT_TRUE when the kernel console is the console device of the test */
#endif

/* Take a snapshot of the statistics. */
static void _utest_stat_get(struct rt_utest_ulog_stat *stat)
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
    utest_isr_ticks = 0;
    utest_nested_state = UTEST_ULOG_NESTED_IDLE;
    rt_spin_unlock_irqrestore(&utest_stat_lock, level);
}

/*
 * Drop the log lines of the thread on the console backend, the utest framework reports through it.
 * The log lines of the interrupt context are kept, a synchronous ISR log line goes to the console directly.
 * The filter used before the test runs first, so a log line it rejects is dropped by it.
 */
static rt_bool_t _utest_console_drop(const char *tag, rt_bool_t is_raw, const char *log, rt_size_t len)
{
    RT_UNUSED(is_raw);
    RT_UNUSED(log);
    RT_UNUSED(len);

    return (rt_bool_t)((tag != RT_NULL) && (rt_strcmp(tag, UTEST_ULOG_THREAD_TAG) == 0));
}

static rt_bool_t _utest_console_filter(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                       rt_bool_t is_raw, const char *log, rt_size_t len)
{
    return utest_ulog_console_filter_apply(backend, level, tag, is_raw, log, len, _utest_console_drop);
}

#ifdef UTEST_ULOG_CONSOLE_HOOK
/**
 * @brief    Check whether a console write holds the log line output in interrupt context.
 *
 * @note     The log line goes to the console with its log head, or as the bare text when it hits a line being output.
 *
 * @param    buffer points to the text written to the kernel console, it is not terminated.
 * @param    size is the byte count of the text.
 *
 * @return   RT_TRUE when the text holds the log line output in interrupt context.
 */
static rt_bool_t _utest_console_is_isr_log(const char *buffer, rt_size_t size)
{
    const rt_size_t body_len = sizeof(UTEST_ULOG_ISR_BODY) - 1;
    rt_size_t index;

    if (size < body_len)
    {
        return RT_FALSE;
    }

    /* the text is not terminated, the log line is searched in the written bytes only */
    for (index = 0; index <= size - body_len; index++)
    {
        if (rt_memcmp(buffer + index, UTEST_ULOG_ISR_BODY, body_len) == 0)
        {
            return RT_TRUE;
        }
    }

    return RT_FALSE;
}

/**
 * @brief    Write callback of the console device of the test.
 *
 * @note     The write callback runs in interrupt context when a log line is output in interrupt context.
 *
 * @param    dev is the console device of the test.
 * @param    pos is not used.
 * @param    buffer points to the text written to the kernel console, it is not terminated.
 * @param    size is the byte count of the text.
 *
 * @return   The byte count of the text.
 */
static rt_ssize_t _utest_console_write(rt_device_t dev, rt_off_t pos, const void *buffer, rt_size_t size)
{
    rt_base_t level;

    RT_UNUSED(dev);
    RT_UNUSED(pos);

    /* a log line hitting a line being output goes to the console without the log head */
    if (_utest_console_is_isr_log(buffer, size) != RT_FALSE)
    {
        level = rt_spin_lock_irqsave(&utest_stat_lock);
        utest_stat.console_isr_hits++;
        rt_spin_unlock_irqrestore(&utest_stat_lock, level);
    }

    /* every write goes on to the console device used before the test */
    if (utest_console_saved != RT_NULL)
    {
        rt_device_write(utest_console_saved, 0, buffer, size);
    }

    return (rt_ssize_t)size;
}

static const struct rt_device_ops utest_console_ops = {
    RT_NULL,
    RT_NULL,
    RT_NULL,
    RT_NULL,
    _utest_console_write,
    RT_NULL,
};

/* Give the kernel console back to the device used before the test. */
static rt_err_t _utest_console_restore(void)
{
    rt_err_t ret = RT_EOK;

    if (utest_console_redirected != RT_FALSE)
    {
        /* the kernel console must be restored before the console device of the test is unregistered */
        rt_console_set_device(utest_console_saved->parent.name);
        utest_console_redirected = (rt_console_get_device() == &utest_console_dev);
        if (utest_console_redirected != RT_FALSE)
        {
            /* the kernel console is still the device of the test, its writes are counted further on */
            ret = -RT_ERROR;
        }
    }

    if ((utest_console_registered != RT_FALSE) && (utest_console_redirected == RT_FALSE))
    {
        rt_device_unregister(&utest_console_dev);
        utest_console_registered = RT_FALSE;
    }

    if ((utest_console_saved != RT_NULL) && (utest_console_registered == RT_FALSE))
    {
        /* release the reference kept for the writes passed on by the console device of the test */
        rt_device_close(utest_console_saved);
        utest_console_saved = RT_NULL;
    }

    return ret;
}

/* Redirect the kernel console to the device of the test, so the log lines going to the console are counted. */
static void _utest_console_redirect(void)
{
    rt_err_t ret;

    /* the kernel console is still the device of the test when an earlier restore failed */
    _utest_console_restore();
    if (utest_console_registered != RT_FALSE)
    {
        /* the console device of the test is still registered, it can not be set up again */
        return;
    }

    utest_console_saved = rt_console_get_device();
    if (utest_console_saved == RT_NULL)
    {
        /* the kernel console is not a device, its writes can not be counted */
        return;
    }

    /* keep the console device open for the writes passed on by the console device of the test */
    ret = rt_device_open(utest_console_saved, RT_DEVICE_OFLAG_RDWR | RT_DEVICE_FLAG_STREAM);
    if ((ret != RT_EOK) && (ret != -RT_ENOSYS))
    {
        utest_console_saved = RT_NULL;
        return;
    }

    rt_memset(&utest_console_dev, 0, sizeof(utest_console_dev));
    utest_console_dev.type = RT_Device_Class_Char;
    utest_console_dev.ops = &utest_console_ops;

    ret = rt_device_register(&utest_console_dev, UTEST_ULOG_CONSOLE_NAME, RT_DEVICE_FLAG_RDWR);
    if (ret != RT_EOK)
    {
        _utest_console_restore();
        return;
    }
    utest_console_registered = RT_TRUE;

    /* the return value does not tell whether the kernel console was switched, the device is checked instead */
    rt_console_set_device(UTEST_ULOG_CONSOLE_NAME);
    utest_console_redirected = (rt_console_get_device() == &utest_console_dev);
}

/* Verify every log line output in interrupt context went to the console. */
static void _utest_console_verify(const struct rt_utest_ulog_stat *stat)
{
    uassert_true(utest_console_redirected == RT_TRUE);
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
    uassert_int_equal(stat->console_isr_hits, stat->calls);
#else
    uassert_true(stat->console_isr_hits >= stat->calls);
#endif
}
#else
/* The kernel console can not be redirected on this configuration, its writes are not verified. */
static rt_err_t _utest_console_restore(void)
{
    return RT_EOK;
}

static void _utest_console_redirect(void)
{
}

static void _utest_console_verify(const struct rt_utest_ulog_stat *stat)
{
    /* Kconfig keeps the interleave check off when the console can not be redirected, so this
     * check is skipped instead of failing on a configuration the check can not cover. */
    RT_UNUSED(stat);
    utest_ulog_skip("ISR console check: console backend and device ops are required.");
}
#endif /* UTEST_ULOG_CONSOLE_HOOK */

/* Count the log line received by the test backend. */
static void _utest_backend_count(rt_uint32_t level, const char *tag, const char *text)
{
    if (tag == RT_NULL)
    {
        return;
    }

    if (rt_strcmp(tag, UTEST_ULOG_THREAD_TAG) == 0)
    {
        utest_stat.thread_total++;
        if (rt_strstr(text, UTEST_ULOG_THREAD_BODY) != RT_NULL)
        {
            utest_stat.thread_matched++;
        }
    }
    else if (rt_strcmp(tag, UTEST_ULOG_ISR_TAG) == 0)
    {
        utest_stat.isr_total++;
        if ((level == LOG_LVL_ERROR) && (rt_strstr(text, UTEST_ULOG_ISR_BODY) != RT_NULL))
        {
            utest_stat.isr_matched++;
        }
    }
}

/* Output callback of the test backend, it counts the received log lines. */
static void _utest_backend_output(struct ulog_backend *backend, rt_uint32_t level, const char *tag,
                                  rt_bool_t is_raw, const char *log, rt_size_t len)
{
    char text[ULOG_LINE_BUF_SIZE + 1];
    rt_base_t irq_level;
    rt_size_t copy_len;

    /* Keep one synchronous output active until the hard timer fires. */
    if (utest_wait_for_isr && tag != RT_NULL && rt_strcmp(tag, UTEST_ULOG_THREAD_TAG) == 0)
    {
        rt_uint32_t ticks_before, ticks_after;
        rt_tick_t start = rt_tick_get();

        utest_wait_for_isr = RT_FALSE;
        irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
        ticks_before = utest_isr_ticks;
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
        /* Release the reserved log only while this synchronous output is active. */
        if (utest_stat.calls == UTEST_ULOG_ISR_WARMUP_LOGS)
        {
            utest_isr_log_limit = UTEST_ULOG_ISR_MAX_LOGS;
        }
#endif
        rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
        do
        {
            rt_thread_mdelay(1);
            irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
            ticks_after = utest_isr_ticks;
            rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
        } while (ticks_after == ticks_before &&
                 rt_tick_get() - start < rt_tick_from_millisecond(UTEST_ULOG_ISR_WARMUP_MS));
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
        irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
        utest_isr_log_limit = UTEST_ULOG_ISR_WARMUP_LOGS;
        rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
#endif
        utest_isr_overlapped = (rt_bool_t)(ticks_after != ticks_before);
    }

    /* the log line is not terminated */
    copy_len = (len < sizeof(text) - 1) ? len : (sizeof(text) - 1);
    rt_memcpy(text, log, copy_len);
    text[copy_len] = '\0';

    /* output a nested log line while the current log line is being output */
    if (utest_nested_state == UTEST_ULOG_NESTED_ARMED)
    {
        utest_nested_state = UTEST_ULOG_NESTED_RUNNING;
        ulog_output(LOG_LVL_ERROR, UTEST_ULOG_THREAD_TAG, RT_TRUE, UTEST_ULOG_NESTED_BODY);
        utest_nested_state = UTEST_ULOG_NESTED_IDLE;
    }
    else if (utest_nested_state == UTEST_ULOG_NESTED_RUNNING)
    {
        /* the nested log line reached the backend, stop it from recursing deeper */
        irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
        utest_stat.nested_hits++;
        rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
        utest_nested_state = UTEST_ULOG_NESTED_IDLE;
    }

    irq_level = rt_spin_lock_irqsave(&utest_stat_lock);
    _utest_backend_count(level, tag, text);
    rt_spin_unlock_irqrestore(&utest_stat_lock, irq_level);
}

/* Output a log line in interrupt context, up to the limit of the log lines. */
static void _utest_ulog_timeout(void *parameter)
{
    rt_base_t level;

    level = rt_spin_lock_irqsave(&utest_stat_lock);
    /* every callback is counted here, so the thread can observe the interrupt
     * even after the log lines of the interrupt context are limited */
    utest_isr_ticks++;
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
    if (utest_stat.calls >= utest_isr_log_limit)
#else
    if (utest_stat.calls >= UTEST_ULOG_ISR_MAX_LOGS)
#endif
    {
        /* the limit keeps the timer from printing a lot of log, the calls stop being counted */
        rt_spin_unlock_irqrestore(&utest_stat_lock, level);
        return;
    }
    utest_stat.calls++;
    utest_stat.in_isr = (rt_in_thread_context() == RT_FALSE);
    rt_spin_unlock_irqrestore(&utest_stat_lock, level);

    ulog_output(LOG_LVL_ERROR, UTEST_ULOG_ISR_TAG, RT_TRUE, "%s", UTEST_ULOG_ISR_BODY);
}

/* Run the hard timer and output log lines from the thread while the timer is running. */
static void _ulog_isr_run(struct rt_utest_ulog_stat *stat, rt_bool_t async)
{
    rt_timer_t timer;
    rt_tick_t tick;
    rt_err_t ret;
    rt_uint32_t i;

    _utest_stat_clear();
    rt_memset(stat, 0, sizeof(*stat));
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
    utest_isr_log_limit = UTEST_ULOG_ISR_WARMUP_LOGS;
#endif

    /* a hard timer callback runs in interrupt context */
    timer = rt_timer_create("utest_isr", _utest_ulog_timeout, RT_NULL, 1, RT_TIMER_FLAG_PERIODIC);
    uassert_not_null(timer);
    if (timer == RT_NULL)
    {
        return;
    }

    ret = rt_timer_start(timer);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        rt_timer_delete(timer);
        return;
    }

    /*
     * Let the timer print its limited log lines in interrupt context before the thread
     * outputs. Without the interleave check, later callbacks only count ticks.
     */
    tick = rt_tick_get();
    do
    {
        rt_thread_mdelay(1);
        _utest_stat_get(stat);
    } while ((stat->calls < UTEST_ULOG_ISR_WARMUP_LOGS) &&
             ((rt_tick_get() - tick) < rt_tick_from_millisecond(UTEST_ULOG_ISR_WARMUP_MS)));

#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
    uassert_int_equal(stat->calls, UTEST_ULOG_ISR_WARMUP_LOGS);
#endif
    utest_wait_for_isr = !async;
    utest_isr_overlapped = RT_FALSE;
    for (i = 0; i < UTEST_ULOG_THREAD_LINES; i++)
    {
        ulog_output(LOG_LVL_WARNING, UTEST_ULOG_THREAD_TAG, RT_TRUE, "%s", UTEST_ULOG_THREAD_BODY);
#ifdef ULOG_USING_ASYNC_OUTPUT
        /* wait until the line is output by the asynchronous thread, so the queue can not overflow */
        if (async)
        {
            tick = rt_tick_get();
            do
            {
                rt_thread_mdelay(1);
                _utest_stat_get(stat);
            } while ((stat->thread_total < i + 1) &&
                     ((rt_tick_get() - tick) < rt_tick_from_millisecond(UTEST_ULOG_LINE_WAIT_MS)));
        }
#else
        RT_UNUSED(async);
#endif
    }

    utest_wait_for_isr = RT_FALSE;
    rt_timer_stop(timer);
    rt_timer_delete(timer);

    _utest_stat_get(stat);
}

/* Verify the statistics collected while the hard timer was running. */
static void _ulog_isr_verify(const struct rt_utest_ulog_stat *stat)
{
    /* the hard timer callback ran in interrupt context */
    uassert_true(stat->calls > 0);
    uassert_true(stat->in_isr == RT_TRUE);

    /* no log line of the thread was damaged by the log lines of the interrupt context */
    uassert_int_equal(stat->thread_total, UTEST_ULOG_THREAD_LINES);
    uassert_int_equal(stat->thread_matched, UTEST_ULOG_THREAD_LINES);
}

/* Verify the log lines of the thread reach the test backend. */
static void _ulog_output_test(void)
{
    struct rt_utest_ulog_stat stat;

    _utest_stat_clear();

    ulog_output(LOG_LVL_WARNING, UTEST_ULOG_THREAD_TAG, RT_TRUE, "%s", UTEST_ULOG_THREAD_BODY);
    ulog_output_ctx(LOG_LVL_WARNING, UTEST_ULOG_THREAD_TAG, __FILE__, __func__, __LINE__, RT_TRUE,
                    "%s", UTEST_ULOG_THREAD_BODY);

    _utest_stat_get(&stat);
    uassert_int_equal(stat.thread_total, 2);
    uassert_int_equal(stat.thread_matched, 2);
}

/* Verify a log line output while another line is being output does not reach the backends. */
static void _ulog_recursive_test(void)
{
    struct rt_utest_ulog_stat stat;

    _utest_stat_clear();
    utest_nested_state = UTEST_ULOG_NESTED_ARMED;

    ulog_output(LOG_LVL_WARNING, UTEST_ULOG_THREAD_TAG, RT_TRUE, "%s", UTEST_ULOG_THREAD_BODY);

    uassert_int_equal(utest_nested_state, UTEST_ULOG_NESTED_IDLE);
    _utest_stat_get(&stat);
    uassert_int_equal(stat.thread_total, 1);
    uassert_int_equal(stat.thread_matched, 1);
    uassert_int_equal(stat.nested_hits, 0);
}

/* Verify direct ISR console output, including the nested fallback when enabled. */
static void _ulog_isr_output_test(void)
{
    struct rt_utest_ulog_stat stat;

    _ulog_isr_run(&stat, RT_FALSE);
    uassert_true(utest_isr_overlapped);
    _ulog_isr_verify(&stat);
#ifdef RT_UTEST_ULOG_ISR_INTERLEAVE
    uassert_int_equal(stat.calls, UTEST_ULOG_ISR_MAX_LOGS);
#endif
    _utest_console_verify(&stat);
    uassert_int_equal(stat.isr_total, 0);
}

#ifdef ULOG_USING_ASYNC_OUTPUT
/* Verify the log lines output in interrupt context are queued while asynchronous output is enabled. */
static void _ulog_isr_async_test(void)
{
    struct rt_utest_ulog_stat stat;
    struct rt_utest_ulog_stat last;
    rt_uint32_t i;

    ulog_async_output_enabled(RT_TRUE);
    _ulog_isr_run(&stat, RT_TRUE);

    /* the asynchronous thread outputs the queued log lines */
    for (i = 0; (i < UTEST_ULOG_DRAIN_ROUNDS) && (stat.thread_total < UTEST_ULOG_THREAD_LINES); i++)
    {
        rt_thread_mdelay(UTEST_ULOG_DRAIN_TICKS);
        _utest_stat_get(&stat);
    }

    /* leave the log lines queued last to the asynchronous thread as well, it is done when the statistics stay unchanged */
    for (i = 0; i < UTEST_ULOG_DRAIN_ROUNDS; i++)
    {
        last = stat;
        rt_thread_mdelay(UTEST_ULOG_DRAIN_TICKS);
        _utest_stat_get(&stat);
        if ((stat.thread_total == last.thread_total) && (stat.isr_total == last.isr_total))
        {
            break;
        }
    }

    /* Consume any final queued records before pausing async output. */
    ulog_flush();
    ulog_async_output_enabled(RT_FALSE);
    _utest_stat_get(&stat);

    _ulog_isr_verify(&stat);

    /* a log line which hits a line being output goes to the console directly */
    uassert_true(stat.isr_total >= 1);
    uassert_true(stat.isr_total <= stat.calls);
    uassert_int_equal(stat.isr_matched, stat.isr_total);
}
#endif /* ULOG_USING_ASYNC_OUTPUT */

static rt_err_t _utest_tc_init(void)
{
    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }
    utest_ulog_async_pause();

    _utest_stat_clear();
    if (utest_ulog_backend_register(&utest_backend, UTEST_ULOG_BACKEND_NAME, _utest_backend_output, RT_FALSE,
                                    &utest_backend_registered) != RT_EOK)
    {
        /* the framework does not call the cleanup when the initialization fails */
        utest_ulog_async_restore();
        return -RT_ERROR;
    }

    /* the log lines of this test are dropped on the console backend */
    utest_ulog_console_filter_install_or_skip(_utest_console_filter, "ISR");

    /* the log lines going to the console are counted while the test runs */
    _utest_console_redirect();

    return RT_EOK;
}

static rt_err_t _utest_tc_cleanup(void)
{
    rt_err_t ret;
    rt_err_t step;

    if (utest_ulog_async_supported() == RT_FALSE)
    {
        return RT_EOK;
    }

    /* the kernel console is given back before anything else, its error code is the one returned
     * when a later step fails as well */
    ret = _utest_console_restore();
    uassert_int_equal(ret, RT_EOK);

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

    UTEST_UNIT_RUN(_ulog_output_test);
    UTEST_UNIT_RUN(_ulog_recursive_test);
    UTEST_UNIT_RUN(_ulog_isr_output_test);
#ifdef ULOG_USING_ASYNC_OUTPUT
    UTEST_UNIT_RUN(_ulog_isr_async_test);
#endif
}
UTEST_TC_EXPORT(_testcase, "components.utilities.ulog.isr_log", _utest_tc_init, _utest_tc_cleanup, 30);
