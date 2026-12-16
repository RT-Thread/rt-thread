/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG                 "drv.lpi2c"
#define DBG_TAG                 LOG_TAG
#include "drv_log.h"

#define NU_LPI2C_MASTER_STATUS_START                       0x08UL
#define NU_LPI2C_MASTER_STATUS_REPEAT_START                0x10UL
#define NU_LPI2C_MASTER_STATUS_TRANSMIT_ADDRESS_ACK        0x18UL
#define NU_LPI2C_MASTER_STATUS_TRANSMIT_DATA_ACK           0x28UL
#define NU_LPI2C_MASTER_STATUS_RECEIVE_ADDRESS_ACK         0x40UL
#define NU_LPI2C_MASTER_STATUS_RECEIVE_DATA_ACK            0x50UL
#define NU_LPI2C_MASTER_STATUS_RECEIVE_DATA_NACK           0x58UL
#define NU_LPI2C_MASTER_STATUS_BUS_RELEASED                0xF8UL

/* Types / Structures ---------------------------------------------------------*/
enum
{
    LPI2C_START = -1,
#if defined(BSP_USING_LPI2C0)
    LPI2C0_IDX,
#endif
    LPI2C_CNT
};

struct nu_lpi2c_bus
{
    struct rt_i2c_bus_device parent;
    LPI2C_T *base;
    char *name;
};
typedef struct nu_lpi2c_bus *nu_lpi2c_bus_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_ssize_t nu_lpi2c_mst_xfer(struct rt_i2c_bus_device *bus,
                                    struct rt_i2c_msg msgs[],
                                    rt_uint32_t num);
static rt_err_t nu_lpi2c_bus_control(struct rt_i2c_bus_device *bus,
                                     int i32Cmd,
                                     void *pvArg);

/* Static Variables ----------------------------------------------------------*/
static struct nu_lpi2c_bus nu_lpi2c_arr[] =
{
#if defined(BSP_USING_LPI2C0)
    { .base = LPI2C0, .name = "lpi2c0", },
#endif
};

static const struct rt_i2c_bus_device_ops nu_lpi2c_ops =
{
    .master_xfer     = nu_lpi2c_mst_xfer,
    .slave_xfer      = RT_NULL,
    .i2c_bus_control = nu_lpi2c_bus_control
};

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_lpi2c_bus_control(struct rt_i2c_bus_device *bus, int i32Cmd, void *pvArg)
{
    nu_lpi2c_bus_t nu_i2c;
    rt_ubase_t uctrl_arg = (rt_ubase_t)pvArg;

    RT_ASSERT(bus);
    nu_i2c = (nu_lpi2c_bus_t)bus;

    switch (i32Cmd)
    {
    case RT_I2C_DEV_CTRL_CLK:
        LPI2C_SetBusClockFreq(nu_i2c->base, (rt_uint32_t)uctrl_arg);
        break;
    default:
        return -RT_EIO;
    }

    return RT_EOK;
}

static inline rt_err_t nu_lpi2c_wait_ready_with_timeout(nu_lpi2c_bus_t bus)
{
    rt_tick_t start = rt_tick_get();

    while (!(bus->base->CTL0 & LPI2C_CTL0_SI_Msk))
    {
        if ((rt_tick_get() - start) > bus->parent.timeout)
        {
            LOG_E("lpi2c: timeout!");
            return -RT_ETIMEOUT;
        }
    }

    return RT_EOK;
}

static inline rt_err_t nu_lpi2c_send_data(nu_lpi2c_bus_t nu_i2c, rt_uint8_t data)
{
    LPI2C_SET_DATA(nu_i2c->base, data);
    LPI2C_SET_CONTROL_REG(nu_i2c->base, LPI2C_CTL_SI);
    return nu_lpi2c_wait_ready_with_timeout(nu_i2c);
}

static rt_err_t nu_lpi2c_send_address(nu_lpi2c_bus_t nu_i2c, struct rt_i2c_msg *msg)
{
    rt_uint16_t flags = msg->flags;
    rt_uint16_t ignore_nack = msg->flags & RT_I2C_IGNORE_NACK;
    rt_uint8_t addr1;
    rt_err_t ret;

    if (flags & RT_I2C_ADDR_10BIT)
    {
        return -RT_EINVAL;
    }

    /* 7-bit addr */
    addr1 = (rt_uint8_t)(msg->addr << 1);
    if (flags & RT_I2C_RD)
    {
        addr1 |= 1;
    }

    /* Send device address */
    ret = nu_lpi2c_send_data(nu_i2c, addr1);
    if (ret != RT_EOK)
    {
        return -RT_EIO;
    }

    if ((LPI2C_GET_STATUS(nu_i2c->base) !=
         ((flags & RT_I2C_RD) ? NU_LPI2C_MASTER_STATUS_RECEIVE_ADDRESS_ACK : NU_LPI2C_MASTER_STATUS_TRANSMIT_ADDRESS_ACK)) &&
        !ignore_nack)
    {
        LOG_E("sending address failed");
        return -RT_EIO;
    }

    return RT_EOK;
}

static rt_err_t nu_lpi2c_recv_bytes(nu_lpi2c_bus_t nu_i2c, struct rt_i2c_msg *msg, rt_bool_t is_last_msg)
{
    rt_uint32_t cnt_data;

    for (cnt_data = 0; cnt_data < msg->len; cnt_data++)
    {
        rt_bool_t send_nack = is_last_msg && (cnt_data == (msg->len - 1U));
        rt_uint32_t expected_sts = send_nack ? NU_LPI2C_MASTER_STATUS_RECEIVE_DATA_NACK
                                             : NU_LPI2C_MASTER_STATUS_RECEIVE_DATA_ACK;

        LPI2C_SET_CONTROL_REG(nu_i2c->base, send_nack ? LPI2C_CTL_SI : LPI2C_CTL_SI_AA);
        if (nu_lpi2c_wait_ready_with_timeout(nu_i2c) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        if (LPI2C_GET_STATUS(nu_i2c->base) != expected_sts)
        {
            return -RT_EIO;
        }
        msg->buf[cnt_data] = (rt_uint8_t)LPI2C_GET_DATA(nu_i2c->base);
    }

    return RT_EOK;
}

static rt_err_t nu_lpi2c_send_bytes(nu_lpi2c_bus_t nu_i2c, struct rt_i2c_msg *msg, rt_bool_t ignore_nack)
{
    rt_uint32_t cnt_data;

    for (cnt_data = 0; cnt_data < msg->len; cnt_data++)
    {
        if (nu_lpi2c_send_data(nu_i2c, msg->buf[cnt_data]) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        if ((LPI2C_GET_STATUS(nu_i2c->base) != NU_LPI2C_MASTER_STATUS_TRANSMIT_DATA_ACK) && !ignore_nack)
        {
            return -RT_EIO;
        }
    }

    return RT_EOK;
}

static rt_ssize_t nu_lpi2c_mst_xfer(struct rt_i2c_bus_device *bus,
                                    struct rt_i2c_msg msgs[],
                                    rt_uint32_t num)
{
    struct rt_i2c_msg *msg;
    nu_lpi2c_bus_t nu_i2c;
    rt_size_t i = 0;
    rt_err_t ret;

    RT_ASSERT(bus != RT_NULL);
    RT_ASSERT(msgs != RT_NULL);
    if (num == 0)
    {
        return 0;
    }

    nu_i2c = (nu_lpi2c_bus_t)bus;

    LPI2C_SET_CONTROL_REG(nu_i2c->base, LPI2C_CTL_STA_SI);
    if (nu_lpi2c_wait_ready_with_timeout(nu_i2c) != RT_EOK)
    {
        rt_set_errno(-RT_ETIMEOUT);
        return 0;
    }
    if (LPI2C_GET_STATUS(nu_i2c->base) != NU_LPI2C_MASTER_STATUS_START)
    {
        LOG_E("Send START Failed");
        return 0;
    }

    for (i = 0; i < num; i++)
    {
        rt_bool_t ignore_nack;

        msg = &msgs[i];
        ignore_nack = (msg->flags & RT_I2C_IGNORE_NACK) ? RT_TRUE : RT_FALSE;

        if (!(msg->flags & RT_I2C_NO_START))
        {
            if (i > 0)
            {
                LPI2C_SET_CONTROL_REG(nu_i2c->base, LPI2C_CTL_STA_SI);
                if ((nu_lpi2c_wait_ready_with_timeout(nu_i2c) != RT_EOK) ||
                    (LPI2C_GET_STATUS(nu_i2c->base) != NU_LPI2C_MASTER_STATUS_REPEAT_START))
                {
                    i = 0;
                    goto exit_stop;
                }
            }

            if ((nu_lpi2c_send_address(nu_i2c, msg) != RT_EOK) && !ignore_nack)
            {
                i = 0;
                LOG_E("Send Address Fail");
                goto exit_stop;
            }
        }

        if (msg->flags & RT_I2C_RD)
        {
            ret = nu_lpi2c_recv_bytes(nu_i2c, msg, (i == (num - 1U)) ? RT_TRUE : RT_FALSE);
        }
        else
        {
            ret = nu_lpi2c_send_bytes(nu_i2c, msg, ignore_nack);
        }
        if (ret != RT_EOK)
        {
            i = 0;
            goto exit_stop;
        }
    }

exit_stop:
    LPI2C_STOP(nu_i2c->base);

    if (LPI2C_GET_STATUS(nu_i2c->base) != NU_LPI2C_MASTER_STATUS_BUS_RELEASED)
    {
        i = 0;
    }

    nu_i2c->base->CTL1 = 0;
    return (rt_ssize_t)i;
}

static int rt_hw_lpi2c_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (LPI2C_START + 1); i < LPI2C_CNT; i++)
    {
        LPI2C_Close(nu_lpi2c_arr[i].base);
        LPI2C_Open(nu_lpi2c_arr[i].base, 100000);

        nu_lpi2c_arr[i].parent.ops = &nu_lpi2c_ops;

        ret = rt_i2c_bus_device_register(&nu_lpi2c_arr[i].parent, nu_lpi2c_arr[i].name);
        RT_ASSERT(ret == RT_EOK);
    }

    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_lpi2c_init);
