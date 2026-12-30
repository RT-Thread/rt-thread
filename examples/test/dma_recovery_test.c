/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Host-only harness; run with dma_recovery_test.py, not the BSP build. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int rt_err_t;
typedef int rt_bool_t;
typedef uint32_t rt_uint32_t;

#define RT_EOK                             0
#define RT_EINVAL                          22
#define RT_EIO                             5
#define RT_ETIMEOUT                        110
#define RT_TRUE                            1
#define RT_FALSE                           0
#define RT_BIT(n)                          (1U << (n))
#define RT_HW_CACHE_FLUSH                  0
#define LOG_D(...)                         ((void)0)
#define LOG_E(...)                         ((void)0)
#define rt_container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#define HWREG32(address)                   (*(volatile rt_uint32_t *)(address))

struct rt_dma_chan;
struct dma_ops
{
    rt_err_t (*start)(struct rt_dma_chan *chan);
    rt_err_t (*stop)(struct rt_dma_chan *chan);
};

struct rt_dma_controller
{
    const struct dma_ops *ops;
};

struct rt_dma_chan
{
    struct rt_dma_controller *ctrl;
    rt_err_t prep_err;
};

struct pl330_chan
{
    struct rt_dma_chan parent;
    void *microcode;
    unsigned microcode_len;
    uint32_t microcode_dma;
    rt_bool_t start_logged;
};

struct pl330
{
    struct rt_dma_controller parent;
    unsigned char *regs;
    rt_bool_t mode_ns;
    struct pl330_chan chans[1];
};

#define raw_to_pl330(ctrl) rt_container_of(ctrl, struct pl330, parent)

static unsigned lock_depth;
static unsigned delay_count;
static unsigned stop_after;
static unsigned stop_calls;
static unsigned start_calls;
static unsigned flushes;
static volatile uint32_t *channel_status;

static void dma_lock(struct rt_dma_controller *ctrl)
{
    (void)ctrl;
    assert(lock_depth++ == 0);
}

static void dma_unlock(struct rt_dma_controller *ctrl)
{
    (void)ctrl;
    assert(--lock_depth == 0);
}

static void rt_hw_us_delay(unsigned us)
{
    assert(us == 1);
    if (++delay_count == stop_after)
    {
        *channel_status = 0;
    }
}

static void rt_hw_cpu_relax(void)
{
    /* A busy debug unit is not expected in these fixtures. */
    assert(0);
}

static void rt_hw_cpu_dcache_ops(int operation, void *buffer, unsigned length)
{
    (void)operation;
    (void)buffer;
    (void)length;
    assert(*channel_status == 0);
    ++flushes;
}

/* Generated from the checked-out sources by dma_recovery_test.py. */
#include "dma_recovery_source.h"

static rt_err_t start_channel(struct rt_dma_chan *chan)
{
    assert(lock_depth == 1);
    ++start_calls;
    return pl330_dma_start(chan);
}

static rt_err_t stop_channel(struct rt_dma_chan *chan)
{
    assert(lock_depth == 1);
    ++stop_calls;
    return pl330_dma_stop(chan);
}

static const struct dma_ops ops = { start_channel, stop_channel };
static uint32_t registers[0xe00 / sizeof(uint32_t)];
static struct pl330 controller;

static struct rt_dma_chan *reset_fixture(uint32_t state)
{
    memset(registers, 0, sizeof(registers));
    memset(&controller, 0, sizeof(controller));
    controller.parent.ops = &ops;
    controller.regs = (unsigned char *)registers;
    controller.chans[0].parent.ctrl = &controller.parent;
    controller.chans[0].microcode_dma = 0x1000;
    /* Debug logging is outside the behavior under test. */
    controller.chans[0].start_logged = RT_TRUE;
    channel_status = &registers[PL330_REG_CSR(0) / sizeof(uint32_t)];
    *channel_status = state;
    lock_depth = delay_count = stop_calls = start_calls = flushes = 0;
    stop_after = 0;
    return &controller.chans[0].parent;
}

static void test_prep_error(void)
{
    const rt_err_t errors[] = { -RT_EIO, -RT_ETIMEOUT, -RT_EINVAL };

    assert(rt_dma_chan_stop(NULL) == -RT_EINVAL);
    for (unsigned i = 0; i < sizeof(errors) / sizeof(errors[0]); ++i)
    {
        struct rt_dma_chan *chan = reset_fixture(PL330_CS_WFP);

        chan->prep_err = errors[i];
        stop_after = 2;
        assert(rt_dma_chan_stop(chan) == RT_EOK);
        assert(stop_calls == 1 && delay_count == 2 && lock_depth == 0);
        assert(chan->prep_err == errors[i]);
        assert(rt_dma_chan_start(chan) == errors[i] && start_calls == 0);
        assert(registers[PL330_REG_DBGINST0 / 4] ==
               ((PL330_CMD_DMAKILL << 16) | RT_BIT(0)));
        assert(registers[PL330_REG_INTCLR / 4] == RT_BIT(0));
    }
}

static void test_fault_reuse(void)
{
    const uint32_t faults[] = { PL330_CS_FAULT, PL330_CS_FLTCMP };

    for (unsigned i = 0; i < sizeof(faults) / sizeof(faults[0]); ++i)
    {
        struct rt_dma_chan *chan = reset_fixture(faults[i]);

        /* Preparation fails before KILL, without allowing reuse. */
        chan->prep_err = pl330_wait_stopped(&controller, controller.chans, RT_FALSE);
        assert(chan->prep_err == -RT_EIO && delay_count == 0);
        stop_after = 2;
        assert(rt_dma_chan_stop(chan) == RT_EOK);
        assert(*channel_status == PL330_CS_STOP && delay_count == 2);
        assert(rt_dma_chan_start(chan) == -RT_EIO && start_calls == 0);

        /* A successful subsequent preparation makes the channel reusable. */
        chan->prep_err = pl330_wait_stopped(&controller, controller.chans, RT_FALSE);
        assert(rt_dma_chan_start(chan) == RT_EOK);
        assert(start_calls == 1 && flushes == 1);
        assert(registers[PL330_REG_DBGINST0 / 4] == (PL330_CMD_DMAGO << 16));
        assert(registers[PL330_REG_DBGINST1 / 4] == 0x1000);
    }
}

static void test_timeout(void)
{
    struct rt_dma_chan *chan = reset_fixture(PL330_CS_FAULT);

    chan->prep_err = -RT_EIO;
    assert(rt_dma_chan_stop(chan) == -RT_ETIMEOUT);
    assert(delay_count == PL330_STOP_TIMEOUT_US && stop_calls == 1);
    assert(*channel_status == PL330_CS_FAULT && flushes == 0);
    /* Even if preparation is marked successful, a fault blocks DMAGO. */
    chan->prep_err = RT_EOK;
    assert(rt_dma_chan_start(chan) == -RT_EIO && flushes == 0);
}

static void test_wait_reuse(void)
{
    struct rt_dma_chan *chan = reset_fixture(PL330_CS_EXEC);

    stop_after = 3;
    assert(rt_dma_chan_start(chan) == RT_EOK);
    assert(delay_count == 3 && flushes == 1);
    reset_fixture(PL330_CS_WFP);
    assert(pl330_wait_stopped(&controller, controller.chans, RT_FALSE) == -RT_ETIMEOUT);
    assert(delay_count == PL330_STOP_TIMEOUT_US && flushes == 0);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (!strcmp(argv[1], "prep-error"))
    {
        test_prep_error();
    }
    else if (!strcmp(argv[1], "fault-reuse"))
    {
        test_fault_reuse();
    }
    else if (!strcmp(argv[1], "timeout"))
    {
        test_timeout();
    }
    else
    {
        assert(!strcmp(argv[1], "wait-reuse"));
        test_wait_reuse();
    }
    puts("PASS");
    return 0;
}
