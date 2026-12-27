/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <interrupt.h>
#include <drivers/misc.h>
#include "aic_soc.h"

/* D21x User Manual 11.6.5. Each CAN register occupies one byte per word. */
#define CAN_MODE        0x00
#define CAN_CMD         0x04
#define CAN_STATUS      0x08
#define CAN_INTR        0x0c
#define CAN_INTEN       0x10
#define CAN_BTR0        0x18
#define CAN_BTR1        0x1c
#define CAN_ERRCODE     0x30
#define CAN_RX_ERRORS   0x38
#define CAN_TX_ERRORS   0x3c
#define CAN_BUF(i)      (0x40 + 4 * (i))
#define MODE_RESET      (1U << 0)
#define MODE_LISTEN     (1U << 1)
#define MODE_SELF_TEST  (1U << 2)
#define MODE_SINGLE     (1U << 3)
#define CMD_TX          (1U << 0)
#define CMD_ABORT       (1U << 1)
#define CMD_RELEASE     (1U << 2)
#define CMD_CLEAR_OVF   (1U << 3)
#define CMD_SELF_RX     (1U << 4)
#define STATUS_RX_READY (1U << 0)
#define STATUS_TX_FREE  (1U << 2)
#define STATUS_TX_OK    (1U << 3)
#define STATUS_WARNING  (1U << 6)
#define STATUS_BUS_OFF  (1U << 7)
#define IRQ_RX          (1U << 0)
#define IRQ_TX          (1U << 1)
#define IRQ_OVF         (1U << 3)
#define IRQ_BUS_ERROR   (1U << 7)
#define ERR_DIR_RX      (1U << 5)
#define FRAME_RTR       (1U << 6)
#define FRAME_EXT       (1U << 7)

struct aic_can
{
    struct rt_can_device dev;
    rt_ubase_t base;
    int irq;
    const char *name;
    rt_uint32_t filter_code;
    rt_uint32_t filter_mask;
    rt_bool_t extended;
    rt_bool_t transmitting;
};

static struct aic_can ports[] = {
#ifdef BSP_USING_CAN0
    { .base = AIC_CAN_BASE(0), .irq = 88, .name = "can0" },
#endif
#ifdef BSP_USING_CAN1
    { .base = AIC_CAN_BASE(1), .irq = 89, .name = "can1" },
#endif
};

/* D21x User Manual 11.6.3.6. In reset the first eight buffer words
 * hold RXCODE and RXMASK, MSB first. A set RXMASK bit ignores a bit. */
static void can_program_filter(struct aic_can *port)
{
    for (int i = 0; i < 4; i++)
    {
        unsigned int shift = 24 - 8 * i;

        aic_write32(port->base + CAN_BUF(i), (port->filter_code >> shift) & 0xff);
        aic_write32(port->base + CAN_BUF(i + 4), (~port->filter_mask >> shift) & 0xff);
    }
}

/* Reset discards unread frames and can interrupt a pending send. */
static rt_bool_t can_busy(struct aic_can *port, rt_uint32_t mode)
{
    if (mode & MODE_RESET)
    {
        return RT_FALSE;
    }
    return port->transmitting || (aic_read32(port->base + CAN_STATUS) &
                                  (STATUS_TX_FREE | STATUS_RX_READY)) != STATUS_TX_FREE;
}

static rt_err_t can_set_filter(struct aic_can *port, struct rt_can_filter_config *filter)
{
    struct rt_can_filter_item *item;
    rt_uint32_t mode, shift, id_mask;
    rt_base_t level;

    if (!filter || filter->count != 1 || !filter->items)
    {
        return -RT_EINVAL;
    }
    /* The core allocates the filter table on open. */
    if (!port->dev.parent.ref_count)
    {
        return -RT_EBUSY;
    }
    item = filter->items;
    id_mask = item->ide ? RT_CAN_EXT_ID_MASK : RT_CAN_STD_ID_MASK;
    if (item->hdr_bank < -1 || item->hdr_bank > 0 || item->rxfifo != CAN_RX_FIFO0 ||
        item->mode != RT_CAN_MODE_MASK || ((item->id | item->mask) & ~id_mask))
    {
        return -RT_EINVAL;
    }

    level = rt_hw_interrupt_disable();
    mode = aic_read32(port->base + CAN_MODE);
    /* Changing a live bank also leaves the core's callback bound to the
     * old filter. Require an explicit detach before replacing it. */
    if ((filter->actived && port->filter_mask) ||
        can_busy(port, mode))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    aic_write32(port->base + CAN_MODE, MODE_RESET | MODE_SINGLE);
    if (!(aic_read32(port->base + CAN_MODE) & MODE_RESET))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EIO;
    }
    /* Compare ID and RTR only. Ignore both SFF data bytes. */
    shift = item->ide ? 3 : 21;
    port->filter_code = ((rt_uint32_t)item->id << shift) | ((rt_uint32_t)item->rtr << (shift - 1));
    port->filter_mask = filter->actived ? (item->mask << shift) | (1U << (shift - 1)) : 0;
    port->extended = item->ide;
    item->hdr_bank = 0;
    can_program_filter(port);
    aic_write32(port->base + CAN_MODE, mode | MODE_SINGLE);
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t can_configure(struct rt_can_device *can, struct can_configure *cfg)
{
    struct aic_can *port = rt_container_of(can, struct aic_can, dev);
    rt_ubase_t base = port->base;
    rt_uint32_t mode = MODE_SINGLE;
    rt_uint32_t div;
    rt_base_t level;

    /* APB1 / (2 * div), 12 quanta per bit: sync 1, TS1 9, TS2 2. */
    if (!cfg || !cfg->baud_rate || 1000000U % cfg->baud_rate ||
        cfg->sndboxnumber != 1 || cfg->privmode || cfg->mode > RT_CAN_MODE_LOOPBACK)
    {
        return -RT_EINVAL;
    }
#ifdef RT_CAN_USING_CANFD
    if (cfg->enable_canfd || cfg->use_bit_timing)
    {
        return -RT_EINVAL;
    }
#endif
    div = 1000000U / cfg->baud_rate;
    if (div > 64)
    {
        return -RT_EINVAL;
    }
    if (cfg->mode == RT_CAN_MODE_LISTEN)
    {
        mode |= MODE_LISTEN;
    }
    if (cfg->mode == RT_CAN_MODE_LOOPBACK)
    {
        mode |= MODE_SELF_TEST;
    }

    level = rt_hw_interrupt_disable();
    if (can_busy(port, aic_read32(base + CAN_MODE)))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    aic_write32(base + CAN_MODE, MODE_RESET);
    if (!(aic_read32(base + CAN_MODE) & MODE_RESET))
    {
        rt_hw_interrupt_enable(level);
        return -RT_EIO;
    }
    port->transmitting = RT_FALSE;
    aic_write32(base + CAN_INTEN, aic_read32(base + CAN_INTEN) & ~IRQ_BUS_ERROR);
    aic_write32(base + CAN_MODE, MODE_RESET | mode);
    aic_write32(base + CAN_BTR0, div - 1);
    aic_write32(base + CAN_BTR1, (1U << 4) | 8U);
    can_program_filter(port);
    aic_write32(base + CAN_MODE, mode);
    can->config.mode = cfg->mode;
    can->config.baud_rate = cfg->baud_rate;
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_err_t can_control(struct rt_can_device *can, int cmd, void *arg)
{
    struct aic_can *port = rt_container_of(can, struct aic_can, dev);
    rt_ubase_t base = port->base;
    rt_ubase_t value = (rt_ubase_t)arg;
    struct can_configure cfg = can->config;
    rt_uint32_t mask;
    rt_uint32_t status;
    rt_uint32_t enabled;
    rt_base_t level;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_SET_INT:
    case RT_DEVICE_CTRL_CLR_INT:
        if (value == RT_DEVICE_FLAG_INT_RX)
        {
            mask = IRQ_RX | IRQ_OVF;
        }
        else if (value == RT_DEVICE_FLAG_INT_TX)
        {
            mask = cmd == RT_DEVICE_CTRL_SET_INT ? IRQ_TX : IRQ_TX | IRQ_BUS_ERROR;
        }
        else
        {
            return -RT_ENOSYS;
        }
        level = rt_hw_interrupt_disable();
        enabled = aic_read32(base + CAN_INTEN);
        enabled = cmd == RT_DEVICE_CTRL_SET_INT ? enabled | mask : enabled & ~mask;
        aic_write32(base + CAN_INTEN, enabled);
        rt_hw_interrupt_enable(level);
        return RT_EOK;
    case RT_CAN_CMD_SET_FILTER:
        return can_set_filter(port, arg);
    case RT_CAN_CMD_SET_BAUD:
        if (value > RT_UINT32_MAX)
        {
            return -RT_EINVAL;
        }
        cfg.baud_rate = value;
        return can_configure(can, &cfg);
    case RT_CAN_CMD_SET_MODE:
        if (value > RT_CAN_MODE_LOOPBACK)
        {
            return -RT_EINVAL;
        }
        cfg.mode = value;
        return can_configure(can, &cfg);
    case RT_CAN_CMD_START:
        if (value)
        {
            return can_configure(can, &cfg);
        }
        level = rt_hw_interrupt_disable();
        aic_write32(base + CAN_INTEN, aic_read32(base + CAN_INTEN) & ~IRQ_BUS_ERROR);
        aic_write32(base + CAN_MODE, MODE_RESET);
        /* Explicit stop cancels the mailbox, including a timed-out send.
         * On last close the core has already freed the TX queue. */
        if (port->transmitting)
        {
            port->transmitting = RT_FALSE;
            if (can->can_tx)
            {
                rt_hw_can_isr(can, RT_CAN_EVENT_TX_FAIL);
            }
        }
        if (!can->parent.ref_count)
        {
            /* The core freed its filter table. Re-run device init on the
             * next open to leave reset with an accept-all hardware bank. */
            port->filter_code = 0;
            port->filter_mask = 0;
            port->extended = RT_FALSE;
            can->parent.flag &= ~RT_DEVICE_FLAG_ACTIVATED;
        }
        rt_hw_interrupt_enable(level);
        return RT_EOK;
    case RT_CAN_CMD_GET_STATUS:
        if (!arg)
        {
            return -RT_EINVAL;
        }
        level = rt_hw_interrupt_disable();
        can->status.rcverrcnt = aic_read32(base + CAN_RX_ERRORS);
        can->status.snderrcnt = aic_read32(base + CAN_TX_ERRORS);
        /* Bus-off forces TEC back to 127, so CAN_STAT takes precedence
         * over the passive threshold (D21x User Manual 11.6). */
        status = aic_read32(base + CAN_STATUS);
        if (status & STATUS_BUS_OFF)
        {
            can->status.errcode = BUSOFF;
        }
        else if (can->status.rcverrcnt >= 128 || can->status.snderrcnt >= 128)
        {
            can->status.errcode = ERRPASSIVE;
        }
        else
        {
            can->status.errcode = (status & STATUS_WARNING) ? ERRWARNING : NORMAL;
        }
        *(struct rt_can_status *)arg = can->status;
        rt_hw_interrupt_enable(level);
        return RT_EOK;
    default:
        return -RT_ENOSYS;
    }
}

static rt_ssize_t can_send(struct rt_can_device *can, const void *buf, rt_uint32_t box)
{
    struct aic_can *port = rt_container_of(can, struct aic_can, dev);
    rt_ubase_t base = port->base;
    const struct rt_can_msg *msg = buf;
    rt_uint32_t id;
    rt_uint32_t enabled;
    rt_uint32_t pos = 1;
    rt_base_t level;

    if (box || msg->len > 8 || (!msg->ide && msg->id > 0x7ff))
    {
        return -RT_EINVAL;
    }
#ifdef RT_CAN_USING_CANFD
    if (msg->fd_frame)
    {
        return -RT_EINVAL;
    }
#endif
    level = rt_hw_interrupt_disable();
    if (port->transmitting || (aic_read32(base + CAN_MODE) & (MODE_RESET | MODE_LISTEN)) ||
        (aic_read32(base + CAN_STATUS) & (STATUS_TX_FREE | STATUS_BUS_OFF)) != STATUS_TX_FREE)
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    /* Both identifier formats are left-aligned, most significant byte first. */
    id = (rt_uint32_t)msg->id << (msg->ide ? 3 : 21);
    while (pos <= (msg->ide ? 4 : 2))
    {
        aic_write32(base + CAN_BUF(pos), id >> 24);
        id <<= 8;
        pos++;
    }
    if (!msg->rtr)
    {
        for (int i = 0; i < msg->len; i++)
        {
            aic_write32(base + CAN_BUF(pos + i), msg->data[i]);
        }
    }
    aic_write32(base + CAN_BUF(0), msg->len | (msg->ide ? FRAME_EXT : 0) |
                                       (msg->rtr ? FRAME_RTR : 0));
    /* ERRB also fires on receive errors. Arm it only for an outstanding
     * transmission so a faulty RX line cannot continuously interrupt. */
    enabled = aic_read32(base + CAN_INTEN);
    if (enabled & IRQ_TX)
    {
        port->transmitting = RT_TRUE;
        aic_write32(base + CAN_INTEN, enabled | IRQ_BUS_ERROR);
    }
    aic_write32(base + CAN_CMD, can->config.mode == RT_CAN_MODE_LOOPBACK ? CMD_SELF_RX : CMD_TX);
    rt_hw_interrupt_enable(level);
    return RT_EOK;
}

static rt_ssize_t can_recv(struct rt_can_device *can, void *buf, rt_uint32_t fifo)
{
    struct aic_can *port = rt_container_of(can, struct aic_can, dev);
    rt_ubase_t base = port->base;
    struct rt_can_msg *msg = buf;
    rt_uint32_t info;
    rt_uint32_t id = 0;
    rt_uint32_t pos = 1;

    if (!(aic_read32(base + CAN_STATUS) & STATUS_RX_READY))
    {
        return -RT_EEMPTY;
    }
    info = aic_read32(base + CAN_BUF(0));
    /* SFF and EFF share the same comparison bits without an IDE bit. */
    if (port->filter_mask && !!(info & FRAME_EXT) != port->extended)
    {
        aic_write32(base + CAN_CMD, CMD_RELEASE);
        return -RT_EEMPTY;
    }
    rt_memset(msg, 0, sizeof(*msg));
#ifdef RT_CAN_USING_HDR
    msg->hdr_index = 0; /* The core indexes the only acceptance bank. */
#else
    msg->hdr_index = -1;
#endif
    msg->ide = !!(info & FRAME_EXT);
    msg->rtr = !!(info & FRAME_RTR);
    msg->len = rt_min(info & 0xfU, 8U);
    while (pos <= (msg->ide ? 4 : 2))
    {
        id = (id << 8) | aic_read32(base + CAN_BUF(pos));
        pos++;
    }
    msg->id = id >> (msg->ide ? 3 : 5);
    if (!msg->rtr)
    {
        for (int i = 0; i < msg->len; i++)
        {
            msg->data[i] = aic_read32(base + CAN_BUF(pos + i));
        }
    }
    aic_write32(base + CAN_CMD, CMD_RELEASE);
    return RT_EOK;
}

static void can_isr(int vector, void *param)
{
    struct aic_can *port = param;
    rt_ubase_t base = port->base;
    /* CAN_INTR is read-to-clear except for RX, which stays asserted
     * until CMD_RELEASE drains the FIFO (D21x manual 11.6.3.4). */
    rt_uint32_t pending = aic_read32(base + CAN_INTR);
    rt_uint32_t enabled = aic_read32(base + CAN_INTEN);
    rt_uint32_t active = pending & enabled;

    /* Reading the capture register also releases it for the next error,
     * even when ERRB was masked. RX errors leave pending TX armed. */
    if ((pending & IRQ_BUS_ERROR) && (aic_read32(base + CAN_ERRCODE) & ERR_DIR_RX))
    {
        active &= ~IRQ_BUS_ERROR;
    }
    /* Finish the captured TX event before invoking an RX callback that
     * may stop or reconfigure the controller. */
    if (port->transmitting && (active & (IRQ_TX | IRQ_BUS_ERROR)))
    {
        int event = RT_CAN_EVENT_TX_FAIL;

        aic_write32(base + CAN_INTEN, enabled & ~IRQ_BUS_ERROR);
        port->transmitting = RT_FALSE;
        if (!(active & IRQ_TX))
        {
            aic_write32(base + CAN_CMD, CMD_ABORT);
        }
        else if (aic_read32(base + CAN_STATUS) & STATUS_TX_OK)
        {
            event = RT_CAN_EVENT_TX_DONE;
        }
        rt_hw_can_isr(&port->dev, event);
    }

    if (active & IRQ_OVF)
    {
        aic_write32(base + CAN_CMD, CMD_CLEAR_OVF);
        port->dev.status.dropedrcvpkg++;
    }
    if (active & IRQ_RX)
    {
        rt_hw_can_isr(&port->dev, RT_CAN_EVENT_RX_IND);
    }
}

static const struct rt_can_ops can_ops = {
    .configure = can_configure,
    .control = can_control,
    .sendmsg = can_send,
    .recvmsg = can_recv,
};

static int aic_can_init(void)
{
    rt_size_t i;
    rt_err_t ret;

    for (i = 0; i < RT_ARRAY_SIZE(ports); i++)
    {
        struct aic_can *port = &ports[i];

        port->dev.config.baud_rate = CAN500kBaud;
        port->dev.config.msgboxsz = RT_CANMSG_BOX_SZ;
        port->dev.config.sndboxnumber = 1;
        port->dev.config.ticks = RT_TICK_PER_SECOND;
#ifdef RT_CAN_USING_HDR
        port->dev.config.maxhdr = 1;
#endif
        aic_write32(port->base + CAN_INTEN, 0);
        aic_write32(port->base + CAN_MODE, MODE_RESET);
        ret = rt_hw_can_register(&port->dev, port->name, &can_ops, RT_NULL);
        if (ret != RT_EOK)
        {
            return ret;
        }
        rt_hw_interrupt_install(IRQ_PLIC(port->irq), can_isr, port, port->name);
        rt_hw_interrupt_umask(IRQ_PLIC(port->irq));
    }
    return RT_EOK;
}
INIT_DEVICE_EXPORT(aic_can_init);
