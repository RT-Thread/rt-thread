/*
 * Copyright (c) 2006-2026 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-23     AdelFetner   add regulator framework utest
 */

/**
 * Test Case Name: Regulator Framework Test
 *
 * Test Objectives:
 * - Verify a rail that is already on at boot is counted from its first consumer.
 * - Verify an always-on rail is not turned off by its consumers.
 * - Verify a shared rail stays on until its last consumer disables it.
 * - Verify a single consumer can turn a rail on, off and on again.
 * - Verify a rail stays on for a new consumer when the last one leaves at the same time.
 * - Verify a failed enable is reported and is not counted.
 * - Verify the testcase can run repeatedly using persistent simulated rails.
 *
 * Dependencies:
 * - Requires RT_UTEST_REGULATOR and RT_USING_REGULATOR.
 * - Uses simulated rails, so no regulator hardware is needed.
 */

#include <rtthread.h>
#include <rtdevice.h>
#include "utest.h"

#ifdef RT_UTEST_REGULATOR

struct regulator_tc_rail
{
    struct rt_regulator_node node;
    struct rt_regulator_param param;
    struct rt_device dev;

    rt_bool_t on;
    rt_err_t enable_result;
};

static struct regulator_tc_rail regulator_tc_rail = {
    .param.name = "tc_rail",
};

static struct regulator_tc_rail regulator_tc_always_on = {
    .param.name = "tc_always_on",
    .param.always_on = 1,
};

/* This consumer disables the rail right after the next check that finds it on. */
static struct rt_regulator *regulator_tc_leaving;

static rt_err_t regulator_tc_enable(struct rt_regulator_node *reg_np)
{
    struct regulator_tc_rail *rail = reg_np->priv;

    if (rail->enable_result == RT_EOK)
    {
        rail->on = RT_TRUE;
    }

    return rail->enable_result;
}

static rt_err_t regulator_tc_disable(struct rt_regulator_node *reg_np)
{
    struct regulator_tc_rail *rail = reg_np->priv;

    rail->on = RT_FALSE;

    return RT_EOK;
}

static rt_bool_t regulator_tc_is_enabled(struct rt_regulator_node *reg_np)
{
    struct regulator_tc_rail *rail = reg_np->priv;
    struct rt_regulator *leaving = regulator_tc_leaving;
    rt_bool_t on = rail->on;

    if (on && leaving)
    {
        regulator_tc_leaving = RT_NULL;
        rt_regulator_disable(leaving);
    }

    return on;
}

static const struct rt_regulator_ops regulator_tc_ops = {
    .enable = regulator_tc_enable,
    .disable = regulator_tc_disable,
    .is_enabled = regulator_tc_is_enabled,
};

static void regulator_tc_boot_on_test(void)
{
    struct rt_regulator *reg = rt_regulator_get(RT_NULL, "tc_rail");

    uassert_not_null(reg);

    /* The bootloader left the rail on, no consumer has enabled it yet. */
    regulator_tc_rail.on = RT_TRUE;

    uassert_int_equal(rt_regulator_enable(reg), RT_EOK);
    uassert_true(regulator_tc_rail.on);
    uassert_int_equal(rt_regulator_disable(reg), RT_EOK);
    uassert_false(regulator_tc_rail.on);

    rt_regulator_put(reg);
}

static void regulator_tc_always_on_test(void)
{
    struct rt_regulator *reg = rt_regulator_get(RT_NULL, "tc_always_on");

    uassert_not_null(reg);
    uassert_true(regulator_tc_always_on.on);

    uassert_int_equal(rt_regulator_enable(reg), RT_EOK);
    uassert_int_equal(rt_regulator_disable(reg), RT_EOK);
    uassert_int_equal(rt_regulator_disable(reg), RT_EOK);
    uassert_true(regulator_tc_always_on.on);

    rt_regulator_put(reg);
}

static void regulator_tc_shared_test(void)
{
    struct rt_regulator *first = rt_regulator_get(RT_NULL, "tc_rail");
    struct rt_regulator *second = rt_regulator_get(RT_NULL, "tc_rail");

    uassert_not_null(first);
    uassert_not_null(second);

    uassert_int_equal(rt_regulator_enable(first), RT_EOK);
    uassert_int_equal(rt_regulator_enable(second), RT_EOK);
    uassert_true(regulator_tc_rail.on);

    /* The second consumer still needs the rail. */
    uassert_int_equal(rt_regulator_disable(first), RT_EOK);
    uassert_true(regulator_tc_rail.on);

    uassert_int_equal(rt_regulator_disable(second), RT_EOK);
    uassert_false(regulator_tc_rail.on);

    rt_regulator_put(first);
    rt_regulator_put(second);
}

static void regulator_tc_single_test(void)
{
    struct rt_regulator *reg = rt_regulator_get(RT_NULL, "tc_rail");

    uassert_not_null(reg);

    for (int i = 0; i < 2; ++i)
    {
        uassert_int_equal(rt_regulator_enable(reg), RT_EOK);
        uassert_true(regulator_tc_rail.on);
        uassert_int_equal(rt_regulator_disable(reg), RT_EOK);
        uassert_false(regulator_tc_rail.on);
    }

    rt_regulator_put(reg);
}

static void regulator_tc_concurrent_disable_test(void)
{
    struct rt_regulator *first = rt_regulator_get(RT_NULL, "tc_rail");
    struct rt_regulator *second = rt_regulator_get(RT_NULL, "tc_rail");

    uassert_not_null(first);
    uassert_not_null(second);

    uassert_int_equal(rt_regulator_enable(first), RT_EOK);

    /* As on another CPU: the first consumer leaves while the second one enables. */
    regulator_tc_leaving = first;
    uassert_int_equal(rt_regulator_enable(second), RT_EOK);
    uassert_true(regulator_tc_rail.on);

    uassert_int_equal(rt_regulator_disable(second), RT_EOK);
    uassert_false(regulator_tc_rail.on);

    rt_regulator_put(first);
    rt_regulator_put(second);
}

static void regulator_tc_enable_error_test(void)
{
    struct rt_regulator *reg = rt_regulator_get(RT_NULL, "tc_rail");

    uassert_not_null(reg);

    regulator_tc_rail.enable_result = -RT_EIO;
    uassert_int_equal(rt_regulator_enable(reg), -RT_EIO);
    uassert_false(regulator_tc_rail.on);

    /* The failed call must not need a disable of its own. */
    regulator_tc_rail.enable_result = RT_EOK;
    uassert_int_equal(rt_regulator_enable(reg), RT_EOK);
    uassert_true(regulator_tc_rail.on);
    uassert_int_equal(rt_regulator_disable(reg), RT_EOK);
    uassert_false(regulator_tc_rail.on);

    rt_regulator_put(reg);
}

static rt_err_t regulator_tc_register(struct regulator_tc_rail *rail)
{
    rail->node.dev = &rail->dev;
    rail->node.ops = &regulator_tc_ops;
    rail->node.param = &rail->param;
    rail->node.supply_name = rail->param.name;
    rail->node.priv = rail;

    return rt_regulator_register(&rail->node);
}

static int regulator_tc_device_init(void)
{
    rt_err_t result = regulator_tc_register(&regulator_tc_rail);

    if (result != RT_EOK)
    {
        return result;
    }

    return regulator_tc_register(&regulator_tc_always_on);
}
INIT_DEVICE_EXPORT(regulator_tc_device_init);

static rt_err_t utest_tc_init(void)
{
    regulator_tc_rail.enable_result = RT_EOK;
    regulator_tc_leaving = RT_NULL;

    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    return RT_EOK;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(regulator_tc_boot_on_test);
    UTEST_UNIT_RUN(regulator_tc_always_on_test);
    UTEST_UNIT_RUN(regulator_tc_shared_test);
    UTEST_UNIT_RUN(regulator_tc_single_test);
    UTEST_UNIT_RUN(regulator_tc_concurrent_disable_test);
    UTEST_UNIT_RUN(regulator_tc_enable_error_test);
}

UTEST_TC_EXPORT(testcase, "components.drivers.regulator.framework",
                utest_tc_init, utest_tc_cleanup, 10);

#endif /* RT_UTEST_REGULATOR */
