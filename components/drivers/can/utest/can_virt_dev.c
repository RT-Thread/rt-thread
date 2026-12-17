/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-16     yu830        add virtual software CAN/CAN-FD loopback controller for utest
 */

#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>
#include <drivers/dev_can.h>
#include "utest.h"

#ifdef RT_UTEST_CAN_VIRT_DEV

#ifndef RT_UTEST_CAN_VIRT_DEV_NAME
#define RT_UTEST_CAN_VIRT_DEV_NAME "can_virt"
#endif

#define CAN_VIRT_RX_RING_SIZE 32U

struct can_virt_device
{
    struct rt_can_device dev;
    struct rt_can_msg rx_ring[CAN_VIRT_RX_RING_SIZE];
    rt_uint32_t rx_head;
    rt_uint32_t rx_tail;
    rt_uint32_t rx_count;
    rt_uint32_t int_mask;
    rt_bool_t started;
};

static struct can_virt_device can_virt_dev;

static rt_bool_t can_virt_is_valid_baud(rt_uint32_t baud)
{
    switch (baud)
    {
    case CAN1MBaud:
    case CAN800kBaud:
    case CAN500kBaud:
    case CAN250kBaud:
    case CAN125kBaud:
    case CAN100kBaud:
    case CAN50kBaud:
    case CAN20kBaud:
    case CAN10kBaud:
        return RT_TRUE;
    default:
        return RT_FALSE;
    }
}

static rt_err_t can_virt_configure(struct rt_can_device *can, struct can_configure *cfg)
{
    struct can_virt_device *virt;
    rt_base_t level;

    RT_ASSERT(can != RT_NULL);
    RT_ASSERT(cfg != RT_NULL);

    if (!can_virt_is_valid_baud(cfg->baud_rate))
    {
        return -RT_EINVAL;
    }

    if (cfg->mode != RT_CAN_MODE_NORMAL &&
        cfg->mode != RT_CAN_MODE_LISTEN &&
        cfg->mode != RT_CAN_MODE_LOOPBACK &&
        cfg->mode != RT_CAN_MODE_LOOPBACKANLISTEN)
    {
        return -RT_EINVAL;
    }

    virt = (struct can_virt_device *)can->parent.user_data;
    RT_ASSERT(virt != RT_NULL);

    level = rt_hw_local_irq_disable();
    can->config = *cfg;
    virt->rx_head = 0U;
    virt->rx_tail = 0U;
    virt->rx_count = 0U;
    virt->started = RT_TRUE;
    rt_hw_local_irq_enable(level);

    return RT_EOK;
}

static rt_err_t can_virt_control(struct rt_can_device *can, int cmd, void *arg)
{
    struct can_virt_device *virt;
    rt_ubase_t argval;
    rt_base_t level;

    RT_ASSERT(can != RT_NULL);
    virt = (struct can_virt_device *)can->parent.user_data;
    RT_ASSERT(virt != RT_NULL);

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        argval = (rt_ubase_t)arg;
        level = rt_hw_local_irq_disable();
        virt->int_mask &= ~(rt_uint32_t)argval;
        rt_hw_local_irq_enable(level);
        return RT_EOK;

    case RT_DEVICE_CTRL_SET_INT:
        argval = (rt_ubase_t)arg;
        level = rt_hw_local_irq_disable();
        virt->int_mask |= (rt_uint32_t)argval;
        rt_hw_local_irq_enable(level);
        return RT_EOK;

    case RT_CAN_CMD_SET_FILTER:
        return -RT_ENOSYS;

    case RT_CAN_CMD_SET_MODE:
        argval = (rt_ubase_t)arg;
        if (argval != RT_CAN_MODE_NORMAL &&
            argval != RT_CAN_MODE_LISTEN &&
            argval != RT_CAN_MODE_LOOPBACK &&
            argval != RT_CAN_MODE_LOOPBACKANLISTEN)
        {
            return -RT_EINVAL;
        }
        can->config.mode = (rt_uint32_t)argval;
        return RT_EOK;

    case RT_CAN_CMD_SET_BAUD:
        argval = (rt_ubase_t)arg;
        if (!can_virt_is_valid_baud((rt_uint32_t)argval))
        {
            return -RT_EINVAL;
        }
        can->config.baud_rate = (rt_uint32_t)argval;
        return RT_EOK;

    case RT_CAN_CMD_SET_PRIV:
        argval = (rt_ubase_t)arg;
        if (argval != RT_CAN_MODE_PRIV && argval != RT_CAN_MODE_NOPRIV)
        {
            return -RT_EINVAL;
        }
        can->config.privmode = (rt_uint32_t)argval;
        return RT_EOK;

#ifdef RT_CAN_USING_CANFD
    case RT_CAN_CMD_SET_CANFD:
        argval = (rt_ubase_t)arg;
        can->config.enable_canfd = argval ? 1U : 0U;
        return RT_EOK;

    case RT_CAN_CMD_SET_BAUD_FD:
        argval = (rt_ubase_t)arg;
        if (argval == 0U || argval > 10000000U)
        {
            return -RT_EINVAL;
        }
        can->config.baud_rate_fd = (rt_uint32_t)argval;
        return RT_EOK;
#endif

    case RT_CAN_CMD_START:
        argval = (rt_ubase_t)arg;
        level = rt_hw_local_irq_disable();
        virt->started = argval ? RT_TRUE : RT_FALSE;
        if (!virt->started)
        {
            virt->rx_head = 0U;
            virt->rx_tail = 0U;
            virt->rx_count = 0U;
        }
        rt_hw_local_irq_enable(level);
        return RT_EOK;

    case RT_CAN_CMD_GET_STATUS:
        if (arg == RT_NULL)
        {
            return -RT_EINVAL;
        }
        rt_memcpy(arg, &can->status, sizeof(can->status));
        return RT_EOK;

    default:
        return -RT_ENOSYS;
    }
}

static rt_err_t can_virt_loopback_deliver(struct rt_can_device *can,
                                          struct can_virt_device *virt,
                                          const struct rt_can_msg *tx_msg)
{
    rt_base_t level;
    rt_bool_t rx_overflow = RT_FALSE;
    rt_bool_t deliver_rx = RT_FALSE;

    if (can->config.mode == RT_CAN_MODE_LOOPBACK ||
        can->config.mode == RT_CAN_MODE_LOOPBACKANLISTEN)
    {
        level = rt_hw_local_irq_disable();
        if (virt->rx_count < CAN_VIRT_RX_RING_SIZE)
        {
            struct rt_can_msg *slot = &virt->rx_ring[virt->rx_head];
            rt_memcpy(slot, tx_msg, sizeof(*slot));
            slot->hdr_index = 0;
            virt->rx_head = (virt->rx_head + 1U) % CAN_VIRT_RX_RING_SIZE;
            virt->rx_count++;
            deliver_rx = (virt->int_mask & RT_DEVICE_FLAG_INT_RX) != 0U;
        }
        else
        {
            rx_overflow = RT_TRUE;
        }
        rt_hw_local_irq_enable(level);

        if (rx_overflow)
        {
            rt_hw_can_isr(can, RT_CAN_EVENT_RXOF_IND | (0U << 8));
        }
        else if (deliver_rx)
        {
            rt_hw_can_isr(can, RT_CAN_EVENT_RX_IND | (0U << 8));
        }
    }

    return RT_EOK;
}

static rt_ssize_t can_virt_sendmsg(struct rt_can_device *can, const void *buf, rt_uint32_t boxno)
{
    struct can_virt_device *virt;
    const struct rt_can_msg *tx_msg;

    RT_ASSERT(can != RT_NULL);
    RT_ASSERT(buf != RT_NULL);

    virt = (struct can_virt_device *)can->parent.user_data;
    RT_ASSERT(virt != RT_NULL);

    if (!virt->started)
    {
        return -RT_ERROR;
    }

    if (boxno >= can->config.sndboxnumber)
    {
        return -RT_EINVAL;
    }

    tx_msg = (const struct rt_can_msg *)buf;
    can_virt_loopback_deliver(can, virt, tx_msg);

    if (virt->int_mask & RT_DEVICE_FLAG_INT_TX)
    {
        rt_hw_can_isr(can, RT_CAN_EVENT_TX_DONE | (boxno << 8));
    }

    return RT_EOK;
}

static rt_ssize_t can_virt_sendmsg_nonblocking(struct rt_can_device *can, const void *buf)
{
    struct can_virt_device *virt;
    const struct rt_can_msg *tx_msg;

    RT_ASSERT(can != RT_NULL);
    RT_ASSERT(buf != RT_NULL);

    virt = (struct can_virt_device *)can->parent.user_data;
    RT_ASSERT(virt != RT_NULL);

    if (!virt->started)
    {
        return -RT_ERROR;
    }

    tx_msg = (const struct rt_can_msg *)buf;
    can_virt_loopback_deliver(can, virt, tx_msg);

    return RT_EOK;
}

static rt_ssize_t can_virt_recvmsg(struct rt_can_device *can, void *buf, rt_uint32_t fifo)
{
    struct can_virt_device *virt;
    rt_base_t level;

    RT_ASSERT(can != RT_NULL);
    RT_ASSERT(buf != RT_NULL);

    if (fifo != 0U)
    {
        return -1;
    }

    virt = (struct can_virt_device *)can->parent.user_data;
    RT_ASSERT(virt != RT_NULL);

    level = rt_hw_local_irq_disable();
    if (virt->rx_count == 0U)
    {
        rt_hw_local_irq_enable(level);
        return -1;
    }

    rt_memcpy(buf, &virt->rx_ring[virt->rx_tail], sizeof(struct rt_can_msg));
    virt->rx_tail = (virt->rx_tail + 1U) % CAN_VIRT_RX_RING_SIZE;
    virt->rx_count--;
    rt_hw_local_irq_enable(level);

    return sizeof(struct rt_can_msg);
}

static const struct rt_can_ops can_virt_ops = {
    .configure = can_virt_configure,
    .control = can_virt_control,
    .sendmsg = can_virt_sendmsg,
    .recvmsg = can_virt_recvmsg,
    .sendmsg_nonblocking = can_virt_sendmsg_nonblocking,
};

static int can_virt_dev_init(void)
{
    struct can_configure cfg = CANDEFAULTCONFIG;

    rt_memset(&can_virt_dev, 0, sizeof(can_virt_dev));
    cfg.msgboxsz = CAN_VIRT_RX_RING_SIZE;
    cfg.sndboxnumber = 3;
    cfg.mode = RT_CAN_MODE_NORMAL;
    cfg.privmode = RT_CAN_MODE_NOPRIV;
    cfg.ticks = 50;
#ifdef RT_CAN_USING_HDR
    cfg.maxhdr = 14;
#endif
#ifdef RT_CAN_USING_CANFD
    cfg.enable_canfd = 1;
    cfg.baud_rate_fd = 2000000;
#endif
    can_virt_dev.dev.config = cfg;

    return rt_hw_can_register(&can_virt_dev.dev, RT_UTEST_CAN_VIRT_DEV_NAME, &can_virt_ops, &can_virt_dev);
}
INIT_BOARD_EXPORT(can_virt_dev_init);

static void can_virt_stop_restart_test(void)
{
    rt_device_t dev;
    struct rt_can_msg tx_msg;
    struct rt_can_msg rx_msg;
    struct rt_can_filter_config filter_cfg;
    rt_err_t ret;
    rt_ssize_t n;

    dev = rt_device_find(RT_UTEST_CAN_VIRT_DEV_NAME);
    uassert_not_null(dev);
    if (dev == RT_NULL)
    {
        return;
    }

    ret = rt_device_open(dev, RT_DEVICE_FLAG_INT_TX | RT_DEVICE_FLAG_INT_RX);
    uassert_int_equal(ret, RT_EOK);
    if (ret != RT_EOK)
    {
        return;
    }

    uassert_int_equal(rt_device_control(dev, RT_CAN_CMD_SET_MODE, (void *)RT_CAN_MODE_LOOPBACK), RT_EOK);

    /* Unsupported filter configuration must return -RT_ENOSYS. */
    rt_memset(&filter_cfg, 0, sizeof(filter_cfg));
    uassert_int_equal(rt_device_control(dev, RT_CAN_CMD_SET_FILTER, &filter_cfg), -RT_ENOSYS);

    rt_memset(&tx_msg, 0, sizeof(tx_msg));
    tx_msg.id = 0x123;
    tx_msg.ide = RT_CAN_STDID;
    tx_msg.rtr = RT_CAN_DTR;
    tx_msg.len = 4;
    tx_msg.data[0] = 0xAA;
    tx_msg.data[1] = 0x55;
    tx_msg.data[2] = 0x11;
    tx_msg.data[3] = 0x22;

    /* Stop controller: both blocking and non-blocking sends must fail without loopback RX. */
    uassert_int_equal(rt_device_control(dev, RT_CAN_CMD_START, (void *)0), RT_EOK);
    uassert_int_equal(can_virt_sendmsg(&can_virt_dev.dev, &tx_msg, 0), -RT_ERROR);
    uassert_int_equal(can_virt_sendmsg_nonblocking(&can_virt_dev.dev, &tx_msg), -RT_ERROR);
    rt_memset(&rx_msg, 0, sizeof(rx_msg));
    rx_msg.hdr_index = -1;
    uassert_int_equal(rt_device_read(dev, 0, &rx_msg, sizeof(rx_msg)), 0);

    /* Restart controller: loopback TX/RX must succeed again. */
    uassert_int_equal(rt_device_control(dev, RT_CAN_CMD_START, (void *)1), RT_EOK);
    n = rt_device_write(dev, 0, &tx_msg, sizeof(tx_msg));
    uassert_int_equal(n, (rt_ssize_t)sizeof(tx_msg));

    rt_memset(&rx_msg, 0, sizeof(rx_msg));
    rx_msg.hdr_index = -1;
    n = rt_device_read(dev, 0, &rx_msg, sizeof(rx_msg));
    uassert_int_equal(n, (rt_ssize_t)sizeof(rx_msg));
    uassert_int_equal(rx_msg.id, tx_msg.id);
    uassert_int_equal(rx_msg.len, tx_msg.len);
    uassert_buf_equal(rx_msg.data, tx_msg.data, 4);

    rt_device_close(dev);
}

static void can_virt_ctrl_testcase(void)
{
    UTEST_UNIT_RUN(can_virt_stop_restart_test);
}

UTEST_TC_EXPORT(can_virt_ctrl_testcase,
                "components.drivers.can.virt_ctrl",
                RT_NULL,
                RT_NULL,
                10);

#endif /* RT_UTEST_CAN_VIRT_DEV */
