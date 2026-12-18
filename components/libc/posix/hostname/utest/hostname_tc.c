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
 * Test Case Name: POSIX Hostname Test
 *
 * Test Objectives:
 *   Verify gethostname() returns the current hostname and honours the size of the buffer.
 *   Verify sethostname() validates the calling context, the length and the characters of the name.
 *   Prevent regression of the hostname API implemented in
 *   components/libc/posix/hostname/hostname.c.
 *
 * Test Scenarios:
 *   Read the default hostname with a buffer of enough, exact and too small size.
 *   Set valid hostnames, including the longest one and both limits of the accepted character range.
 *   Reject a NULL name, a zero length, an over-long name and names holding a space, a control
 *   character or a non-ASCII byte.
 *   Call sethostname() from a hard timer callback, which runs in interrupt context.
 *   Assertions on fixed names are compiled only when RT_NAME_MAX leaves room for them,
 *   so the test case holds for every RT_NAME_MAX.
 *
 * Verification Metrics:
 *   All uassert assertions pass without failure
 *   Return value and errno match for every boundary condition
 *   A rejected sethostname() leaves the current hostname unchanged
 *
 * Dependencies:
 *   Enable system hostname (RT-Thread Components -> C/C++ and POSIX layer ->
 *   POSIX (Portable Operating System Interface) layer -> Enable system hostname)
 *   Hostname Test (RT-Thread Utestcases -> Kernel Components -> POSIX Test -> Hostname Test)
 *
 * Expected Results:
 *   [  PASSED  ] [ result   ] testcase (components.posix.hostname)
 */

#include <rtthread.h>
#include <errno.h>
#include <unistd.h>
#include "utest.h"

#define HOSTNAME_ISR_VALUE "utest-isr-name" /**< name tried to set in interrupt context */

/* results of the sethostname() calls made in the hard timer callback */
struct hostname_isr_result
{
    rt_uint32_t calls; /* number of callback invocations */
    int ret;           /* return value of the last sethostname() */
    int err;           /* errno after the last sethostname() */
    rt_bool_t in_isr;  /* RT_TRUE when the callback ran in interrupt context */
};

static struct hostname_isr_result isr_result;
static char hostname_saved[RT_NAME_MAX]; /* hostname set before the test */
static rt_size_t hostname_saved_len;     /* length of the hostname set before the test */

/* Read the current hostname into a zeroed buffer. */
static int _hostname_get(char *name, rt_size_t len)
{
    rt_memset(name, 0, len);
    return gethostname(name, len);
}

/* Verify gethostname() reports the default hostname and refuses a buffer that is too small. */
static void _hostname_get_test(void)
{
    char name[RT_NAME_MAX];
    const rt_size_t len = sizeof(RT_HOSTNAME) - 1;

    /* the default hostname is reported with its terminator */
    rt_memset(name, 'x', sizeof(name));
    name[sizeof(name) - 1] = '\0';
    uassert_int_equal(gethostname(name, sizeof(name)), 0);
    uassert_str_equal(name, RT_HOSTNAME);
    uassert_int_equal(name[len], '\0');

    /* the buffer has to be one byte longer than the hostname */
    uassert_int_equal(gethostname(name, len + 1), 0);
    uassert_str_equal(name, RT_HOSTNAME);

    errno = 0;
    uassert_int_equal(gethostname(name, len), -1);
    uassert_int_equal(errno, ENAMETOOLONG);
    uassert_int_equal(gethostname(name, 0), -1);
    uassert_int_equal(errno, ENAMETOOLONG);

    errno = 0;
    uassert_int_equal(gethostname(RT_NULL, sizeof(name)), -1);
    uassert_int_equal(errno, EINVAL);
}

/* Verify sethostname() accepts valid names, including the longest one and both character limits. */
static void _hostname_set_test(void)
{
    char name[RT_NAME_MAX];
    char current[RT_NAME_MAX];

#if RT_NAME_MAX >= 6
    uassert_int_equal(sethostname("utest", 5), 0);
    _hostname_get(current, sizeof(current));
    uassert_str_equal(current, "utest");

    /* only the first len bytes of the name are taken */
    uassert_int_equal(sethostname("utest", 3), 0);
    _hostname_get(current, sizeof(current));
    uassert_str_equal(current, "ute");
#endif

#if RT_NAME_MAX >= 3
    /* '!' and '~' are the first and the last accepted characters */
    uassert_int_equal(sethostname("!~", 2), 0);
    _hostname_get(current, sizeof(current));
    uassert_str_equal(current, "!~");
#endif

    /* the longest name fills RT_NAME_MAX - 1 bytes and still gets its terminator */
    rt_memset(name, 'a', RT_NAME_MAX - 1);
    name[RT_NAME_MAX - 1] = '\0';
    uassert_int_equal(sethostname(name, RT_NAME_MAX - 1), 0);

    rt_memset(current, 'x', sizeof(current));
    current[RT_NAME_MAX - 1] = '\0';
    uassert_int_equal(gethostname(current, RT_NAME_MAX), 0);
    uassert_buf_equal(current, name, RT_NAME_MAX);
}

/* Verify sethostname() rejects invalid calls and keeps the current hostname. */
static void _hostname_set_invalid_test(void)
{
    char name[RT_NAME_MAX];
    char current[RT_NAME_MAX];
    char known[RT_NAME_MAX];
    char too_long[RT_NAME_MAX];

    /* start from a known name built for every RT_NAME_MAX */
    rt_memset(known, 'k', RT_NAME_MAX - 1);
    known[RT_NAME_MAX - 1] = '\0';
    uassert_int_equal(sethostname(known, RT_NAME_MAX - 1), 0);
    _hostname_get(current, sizeof(current));

    errno = 0;
    uassert_int_equal(sethostname(RT_NULL, 4), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("a", 0), -1);
    uassert_int_equal(errno, EINVAL);

    /* RT_NAME_MAX bytes do not leave room for the terminator */
    rt_memset(too_long, 'a', sizeof(too_long));
    errno = 0;
    uassert_int_equal(sethostname(too_long, RT_NAME_MAX), -1);
    uassert_int_equal(errno, ENAMETOOLONG);
    uassert_int_equal(sethostname(too_long, RT_NAME_MAX + 8), -1);
    uassert_int_equal(errno, ENAMETOOLONG);

    /* a space, a control character, DEL and a non-ASCII byte are all refused */
    errno = 0;
    uassert_int_equal(sethostname(" ", 1), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("\t", 1), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("\x7f", 1), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("\x80", 1), -1);
    uassert_int_equal(errno, EINVAL);

#if RT_NAME_MAX >= 4
    /* the same limits hold for characters inside a longer name */
    uassert_int_equal(sethostname("a b", 3), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("a\tb", 3), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("a\x7f", 2), -1);
    uassert_int_equal(errno, EINVAL);
    uassert_int_equal(sethostname("a\x80", 2), -1);
    uassert_int_equal(errno, EINVAL);
#endif

#if RT_NAME_MAX >= 5
    /* an accepted name of several characters is kept as reference, too */
    uassert_int_equal(sethostname("keep", 4), 0);
    _hostname_get(current, sizeof(current));
    uassert_str_equal(current, "keep");
#endif

    /* none of the rejected calls changed the hostname */
    _hostname_get(name, sizeof(name));
    uassert_str_equal(name, current);
}

/* Hard timer callback: record what sethostname() does in interrupt context. */
static void _hostname_timeout(void *parameter)
{
    isr_result.calls++;
    isr_result.in_isr = (rt_in_thread_context() == RT_FALSE);
    isr_result.ret = sethostname(HOSTNAME_ISR_VALUE, sizeof(HOSTNAME_ISR_VALUE) - 1);
    isr_result.err = errno;
}

/* Verify sethostname() is refused when it is called in interrupt context. */
static void _hostname_set_in_isr_test(void)
{
    rt_timer_t timer;
    char name[RT_NAME_MAX];
    char current[RT_NAME_MAX];

    _hostname_get(current, sizeof(current));
    rt_memset(&isr_result, 0, sizeof(isr_result));

    timer = rt_timer_create("hostname", _hostname_timeout, RT_NULL, 1, RT_TIMER_FLAG_PERIODIC);
    uassert_not_null(timer);
    if (timer == RT_NULL)
    {
        return;
    }

    uassert_int_equal(rt_timer_start(timer), RT_EOK);

    /* leave a few ticks so that the callback runs */
    rt_thread_mdelay(5);

    uassert_int_equal(rt_timer_stop(timer), RT_EOK);
    uassert_int_equal(rt_timer_delete(timer), RT_EOK);

    uassert_true(isr_result.calls > 0);
    uassert_true(isr_result.in_isr == RT_TRUE);
    uassert_int_equal(isr_result.ret, -1);
    uassert_int_equal(isr_result.err, EINVAL);

    /* the hostname is unchanged after the calls from interrupt context */
    _hostname_get(name, sizeof(name));
    uassert_str_equal(name, current);
}

static rt_err_t _utest_tc_init(void)
{
    /* keep the hostname set before the test to restore it afterwards */
    if (_hostname_get(hostname_saved, sizeof(hostname_saved)) != 0)
    {
        return -RT_ERROR;
    }
    hostname_saved_len = rt_strlen(hostname_saved);

    /* start from the configured default hostname whatever ran before */
    if (sethostname(RT_HOSTNAME, sizeof(RT_HOSTNAME) - 1) != 0)
    {
        return -RT_ERROR;
    }

    return RT_EOK;
}

static rt_err_t _utest_tc_cleanup(void)
{
    /* restore the hostname set before the test */
    if (hostname_saved_len > 0 && sethostname(hostname_saved, hostname_saved_len) != 0)
    {
        return -RT_ERROR;
    }

    return RT_EOK;
}

static void _testcase(void)
{
    UTEST_UNIT_RUN(_hostname_get_test);
    UTEST_UNIT_RUN(_hostname_set_test);
    UTEST_UNIT_RUN(_hostname_set_invalid_test);
    UTEST_UNIT_RUN(_hostname_set_in_isr_test);
}
UTEST_TC_EXPORT(_testcase, "components.posix.hostname", _utest_tc_init, _utest_tc_cleanup, 10);
