/*
 * Copyright (c) 2006-2026 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-23     AdelFetner   add SDIO card supply utest
 */

/**
 * Test Case Name: SDIO Card Supply Test
 *
 * Test Objectives:
 * - Verify powering up a card turns on a card supply that is off, once.
 * - Verify powering off a card turns off a card supply that was on at boot.
 *
 * Test Environment:
 * - Uses simulated rails, so no SD card or regulator hardware is needed.
 */

#include <rtthread.h>
#include <rtdevice.h>
#include "utest.h"
#include "../dev_sdio_dm.h"

#ifdef RT_UTEST_SDIO_REGULATOR

#define SDIO_REGULATOR_TC_VDD_32_33 20
#define SDIO_REGULATOR_TC_VDD_33_34 21

struct sdio_regulator_tc_rail
{
    struct rt_regulator_node node;
    struct rt_regulator_param param;
    struct rt_device dev;

    rt_bool_t on;
    int enable_calls;
};

static struct sdio_regulator_tc_rail sdio_regulator_tc_rails[] = {
    { .param.name = "tc_vmmc_off" },
    { .param.name = "tc_vmmc_on" },
};

static rt_err_t sdio_regulator_tc_enable(struct rt_regulator_node *reg_np)
{
    struct sdio_regulator_tc_rail *rail = reg_np->priv;

    rail->on = RT_TRUE;
    rail->enable_calls++;

    return RT_EOK;
}

static rt_err_t sdio_regulator_tc_disable(struct rt_regulator_node *reg_np)
{
    ((struct sdio_regulator_tc_rail *)reg_np->priv)->on = RT_FALSE;

    return RT_EOK;
}

static rt_bool_t sdio_regulator_tc_is_enabled(struct rt_regulator_node *reg_np)
{
    return ((struct sdio_regulator_tc_rail *)reg_np->priv)->on;
}

static const struct rt_regulator_ops sdio_regulator_tc_ops = {
    .enable = sdio_regulator_tc_enable,
    .disable = sdio_regulator_tc_disable,
    .is_enabled = sdio_regulator_tc_is_enabled,
};

static int sdio_regulator_tc_register(void)
{
    for (int i = 0; i < RT_ARRAY_SIZE(sdio_regulator_tc_rails); ++i)
    {
        struct sdio_regulator_tc_rail *rail = &sdio_regulator_tc_rails[i];

        rail->node.supply_name = rail->param.name;
        rail->node.ops = &sdio_regulator_tc_ops;
        rail->node.param = &rail->param;
        rail->node.dev = &rail->dev;
        rail->node.priv = rail;
        rt_regulator_register(&rail->node);
    }

    return 0;
}
INIT_DEVICE_EXPORT(sdio_regulator_tc_register);

static void sdio_regulator_tc_set_ocr(void)
{
    for (int i = 0; i < RT_ARRAY_SIZE(sdio_regulator_tc_rails); ++i)
    {
        struct rt_mmcsd_host host = { 0 };
        struct sdio_regulator_tc_rail *rail = &sdio_regulator_tc_rails[i];
        struct rt_regulator *vmmc = rt_regulator_get(RT_NULL, rail->param.name);
        rt_bool_t on_at_boot = i == 1;

        uassert_not_null(vmmc);
        rail->on = on_at_boot;
        rail->enable_calls = 0;

        /* Power up, then the core selects the voltage of the card. */
        uassert_int_equal(sdio_regulator_set_ocr(&host, vmmc, SDIO_REGULATOR_TC_VDD_33_34), RT_EOK);
        uassert_true(rail->on);
        uassert_int_equal(sdio_regulator_set_ocr(&host, vmmc, SDIO_REGULATOR_TC_VDD_32_33), RT_EOK);
        uassert_int_equal(rail->enable_calls, on_at_boot ? 0 : 1);

        uassert_int_equal(sdio_regulator_set_ocr(&host, vmmc, 0), RT_EOK);
        if (on_at_boot)
        {
            uassert_false(rail->on);
        }

        rt_regulator_put(vmmc);
    }
}

static rt_err_t utest_tc_init(void)
{
    return RT_EOK;
}

static rt_err_t utest_tc_cleanup(void)
{
    return RT_EOK;
}

static void testcase(void)
{
    UTEST_UNIT_RUN(sdio_regulator_tc_set_ocr);
}

UTEST_TC_EXPORT(testcase, "components.drivers.sdio.regulator",
                utest_tc_init, utest_tc_cleanup, 10);

#endif /* RT_UTEST_SDIO_REGULATOR */
