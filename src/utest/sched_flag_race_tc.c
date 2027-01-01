/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-28     Wil-Alex246  regression test for #12293
 */

#define __RT_KERNEL_SOURCE__
#include <rtthread.h>
#include "utest.h"

/*
 * Model the two stores on a private context. No timing window, target byte
 * offset, bit order or concurrent access to a live thread is required.
 */
static void _test_timer_stop_survives_switch_clear(void)
{
    struct rt_sched_thread_ctx ctx = { 0 };
    rt_uint8_t pending[sizeof(ctx)];
    rt_uint8_t cleared[sizeof(ctx)];
    rt_uint8_t *bytes = (rt_uint8_t *)&ctx;
    rt_size_t i;

    /* Identify the byte(s) written when the local CPU clears its request. */
    ctx.sched_flag_ttmr_set = 1;
    ctx.critical_switch_flag = 1;
    rt_memcpy(pending, &ctx, sizeof(ctx));
    ctx.critical_switch_flag = 0;
    rt_memcpy(cleared, &ctx, sizeof(ctx));

    /* A remote CPU stops the timer before the local write completes. */
    ctx.critical_switch_flag = 1;
    ctx.sched_flag_ttmr_set = 0;
    for (i = 0; i < sizeof(ctx); i++)
    {
        if (pending[i] != cleared[i])
        {
            bytes[i] = cleared[i];
        }
    }

    uassert_int_equal(ctx.critical_switch_flag, 0);
    uassert_int_equal(ctx.sched_flag_ttmr_set, 0);
}

static void _test_deferred_switch(void)
{
    rt_thread_t self = rt_thread_self();
    rt_base_t level;
    rt_uint8_t pending;

    level = rt_enter_critical();
    rt_schedule();
    pending = RT_SCHED_CTX(self).critical_switch_flag;
    rt_exit_critical_safe(level);

    uassert_int_equal(pending, 1);
    uassert_int_equal(RT_SCHED_CTX(self).critical_switch_flag, 0);
}

static void testcase(void)
{
    UTEST_UNIT_RUN(_test_timer_stop_survives_switch_clear);
    UTEST_UNIT_RUN(_test_deferred_switch);
}

UTEST_TC_EXPORT(testcase, "core.scheduler_flag_race", RT_NULL, RT_NULL, 10);
