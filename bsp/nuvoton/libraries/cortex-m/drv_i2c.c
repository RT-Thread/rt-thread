/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.i2c"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define DEFINE_NU_I2C(_idx)      \
    {                            \
        .m_module = {            \
            .base = I2C##_idx,   \
            .name = "i2c" #_idx, \
        },                       \
    }

#define NU_I2C_MASTER_STATUS_START                        0x08UL
#define NU_I2C_MASTER_STATUS_REPEAT_START                 0x10UL
#define NU_I2C_MASTER_STATUS_TRANSMIT_ADDRESS_ACK         0x18UL
#define NU_I2C_MASTER_STATUS_TRANSMIT_ADDRESS_NACK        0x20UL
#define NU_I2C_MASTER_STATUS_TRANSMIT_DATA_ACK            0x28UL
#define NU_I2C_MASTER_STATUS_TRANSMIT_DATA_NACK           0x30UL
#define NU_I2C_MASTER_STATUS_ARBITRATION_LOST             0x38UL
#define NU_I2C_MASTER_STATUS_RECEIVE_ADDRESS_ACK          0x40UL
#define NU_I2C_MASTER_STATUS_RECEIVE_ADDRESS_NACK         0x48UL
#define NU_I2C_MASTER_STATUS_RECEIVE_DATA_ACK             0x50UL
#define NU_I2C_MASTER_STATUS_RECEIVE_DATA_NACK            0x58UL
#define NU_I2C_MASTER_STATUS_BUS_ERROR                    0x00UL
#define NU_I2C_SLAVE_STATUS_TRANSMIT_REPEAT_START_OR_STOP 0xA0UL
#define NU_I2C_SLAVE_STATUS_TRANSMIT_ADDRESS_ACK          0xA8UL
#define NU_I2C_SLAVE_STATUS_TRANSMIT_DATA_ACK             0xB8UL
#define NU_I2C_SLAVE_STATUS_TRANSMIT_DATA_NACK            0xC0UL
#define NU_I2C_SLAVE_STATUS_TRANSMIT_LAST_DATA_ACK        0xC8UL
#define NU_I2C_SLAVE_STATUS_RECEIVE_ADDRESS_ACK           0x60UL
#define NU_I2C_SLAVE_STATUS_RECEIVE_ARBITRATION_LOST      0x68UL
#define NU_I2C_SLAVE_STATUS_RECEIVE_DATA_ACK              0x80UL
#define NU_I2C_SLAVE_STATUS_RECEIVE_DATA_NACK             0x88UL

#define NU_I2C_SLAVE_GC_ADDRESS_ACK                       0x70UL
#define NU_I2C_SLAVE_GC_ARBITRATION_LOST                  0x78UL
#define NU_I2C_SLAVE_GC_DATA_ACK                          0x90UL
#define NU_I2C_SLAVE_GC_DATA_NACK                         0x98UL
#define NU_I2C_SLAVE_GC_ADDRESS_TRANSMIT_ARBITRATION_LOST 0xB0UL
#define NU_I2C_STATUS_BUS_RELEASED                        0xF8UL
#define NU_I2C_MASTER_STATUS_BUS_RELEASED                 NU_I2C_STATUS_BUS_RELEASED
#define NU_I2C_SLAVE_STATUS_BUS_RELEASED                  NU_I2C_STATUS_BUS_RELEASED

/* Types / Structures ---------------------------------------------------------*/
enum
{
    I2C_START = -1,
#if defined(BSP_USING_I2C0)
    I2C0_IDX,
#endif
#if defined(BSP_USING_I2C1)
    I2C1_IDX,
#endif
#if defined(BSP_USING_I2C2)
    I2C2_IDX,
#endif
#if defined(BSP_USING_I2C3)
    I2C3_IDX,
#endif
#if defined(BSP_USING_I2C4)
    I2C4_IDX,
#endif
    I2C_CNT
};

struct nu_i2c_bus
{
    struct rt_i2c_bus_device parent;
    const struct nu_module m_module;
};
typedef struct nu_i2c_bus *nu_i2c_bus_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_ssize_t nu_i2c_mst_xfer(struct rt_i2c_bus_device *bus, struct rt_i2c_msg msgs[], rt_uint32_t num);
static rt_err_t nu_i2c_bus_control(struct rt_i2c_bus_device *bus, int i32Cmd, void *pvArg);

/* Static Variables ----------------------------------------------------------*/
static struct nu_i2c_bus nu_i2c_arr[] = {
#if defined(BSP_USING_I2C0)
    DEFINE_NU_I2C(0),
#endif
#if defined(BSP_USING_I2C1)
    DEFINE_NU_I2C(1),
#endif
#if defined(BSP_USING_I2C2)
    DEFINE_NU_I2C(2),
#endif
#if defined(BSP_USING_I2C3)
    DEFINE_NU_I2C(3),
#endif
#if defined(BSP_USING_I2C4)
    DEFINE_NU_I2C(4),
#endif
};

#if defined(BSP_USING_I2C)
static const struct rt_i2c_bus_device_ops nu_i2c_ops = {
    .master_xfer = nu_i2c_mst_xfer,
    .slave_xfer = RT_NULL,
    .i2c_bus_control = nu_i2c_bus_control
};
#endif

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_i2c_bus_control(struct rt_i2c_bus_device *bus, int i32Cmd, void *pvArg)
{
    nu_i2c_bus_t nu_i2c;
    rt_ubase_t uctrl_arg = (rt_ubase_t)pvArg;

    RT_ASSERT(bus);
    nu_i2c = (nu_i2c_bus_t)bus;

    switch (i32Cmd)
    {
    case RT_I2C_DEV_CTRL_CLK:
        I2C_SetBusClockFreq((I2C_T *)nu_i2c->m_module.base, (rt_uint32_t)uctrl_arg);
        break;
    default:
        return -RT_EIO;
    }

    return RT_EOK;
}

static inline rt_err_t nu_i2c_wait_ready_with_timeout(nu_i2c_bus_t bus)
{
    rt_tick_t start = rt_tick_get();

    while (!(((I2C_T *)bus->m_module.base)->CTL0 & I2C_CTL0_SI_Msk))
    {
        if ((rt_tick_get() - start) > bus->parent.timeout)
        {
            LOG_E("i2c: timeout!");
            return -RT_ETIMEOUT;
        }
    }

    return RT_EOK;
}

static inline rt_err_t nu_i2c_send_data(nu_i2c_bus_t nu_i2c, rt_uint8_t data)
{
    I2C_SET_DATA((I2C_T *)nu_i2c->m_module.base, data);
    I2C_SET_CONTROL_REG((I2C_T *)nu_i2c->m_module.base, I2C_CTL_SI);
    return nu_i2c_wait_ready_with_timeout(nu_i2c);
}

static rt_err_t nu_i2c_send_address(nu_i2c_bus_t nu_i2c,
                                    struct rt_i2c_msg *msg)
{
    rt_uint16_t flags = msg->flags;
    rt_uint16_t ignore_nack = msg->flags & RT_I2C_IGNORE_NACK;
    rt_uint8_t addr1, addr2;
    rt_err_t ret;

    if (flags & RT_I2C_ADDR_10BIT)
    {
        ((I2C_T *)nu_i2c->m_module.base)->CTL1 |= I2C_CTL1_ADDR10EN_Msk;
        addr1 = 0xf0 | ((msg->addr >> 7) & 0x06);
        addr2 = msg->addr & 0xff;

        LOG_D("address1: %d, address2: %d", addr1, addr2);

        ret = nu_i2c_send_data(nu_i2c, addr1);
        if (ret != RT_EOK) /* for timeout condition */
        {
            return -RT_EIO;
        }

        if ((I2C_GET_STATUS((I2C_T *)nu_i2c->m_module.base) != NU_I2C_MASTER_STATUS_TRANSMIT_ADDRESS_ACK) && !ignore_nack)
        {
            LOG_E("NACK: sending first address failed");

            return -RT_EIO;
        }

        ret = nu_i2c_send_data(nu_i2c, addr2);
        if (ret != RT_EOK) /* for timeout condition */
        {
            return -RT_EIO;
        }

        if ((I2C_GET_STATUS((I2C_T *)nu_i2c->m_module.base) != NU_I2C_MASTER_STATUS_TRANSMIT_ADDRESS_ACK) && !ignore_nack)
        {
            LOG_E("NACK: sending second address failed");

            return -RT_EIO;
        }

        if (flags & RT_I2C_RD)
        {
            LOG_D("send repeated START signal");

            I2C_SET_CONTROL_REG((I2C_T *)nu_i2c->m_module.base, I2C_CTL_STA_SI);
            ret = nu_i2c_wait_ready_with_timeout(nu_i2c);
            if (ret != RT_EOK) /* for timeout condition */
            {
                return -RT_EIO;
            }

            if ((I2C_GET_STATUS((I2C_T *)nu_i2c->m_module.base) != NU_I2C_MASTER_STATUS_REPEAT_START) && !ignore_nack)
            {
                //LOG_E("sending repeated START failed");

                return -RT_EIO;
            }

            addr1 |= 0x01;

            ret = nu_i2c_send_data(nu_i2c, addr1);
            if (ret != RT_EOK) /* for timeout condition */
            {
                return -RT_EIO;
            }

            if ((I2C_GET_STATUS((I2C_T *)nu_i2c->m_module.base) != NU_I2C_MASTER_STATUS_RECEIVE_ADDRESS_ACK) && !ignore_nack)
            {
                LOG_E("NACK: sending read address failed");

                return -RT_EIO;
            }
        }
    }
    else
    {
        /* 7-bit addr */
        addr1 = msg->addr << 1;
        if (flags & RT_I2C_RD)
        {
            addr1 |= 1;
        }

        /* Send device address */
        ret = nu_i2c_send_data(nu_i2c, addr1); /* Send Address */
        if (ret != RT_EOK)                     /* for timeout condition */
        {
            return -RT_EIO;
        }

        if ((I2C_GET_STATUS((I2C_T *)nu_i2c->m_module.base) != ((flags & RT_I2C_RD) ? NU_I2C_MASTER_STATUS_RECEIVE_ADDRESS_ACK : NU_I2C_MASTER_STATUS_TRANSMIT_ADDRESS_ACK)) && !ignore_nack)
        {
            //LOG_E("sending address failed");
            return -RT_EIO;
        }
    }

    return RT_EOK;
}

static rt_err_t nu_i2c_recv_bytes(nu_i2c_bus_t nu_i2c, struct rt_i2c_msg *msg, rt_bool_t is_last_msg)
{
    I2C_T *base = (I2C_T *)nu_i2c->m_module.base;
    rt_uint32_t cnt_data;

    for (cnt_data = 0; cnt_data < msg->len; cnt_data++)
    {
        rt_bool_t send_nack = is_last_msg && (cnt_data == (msg->len - 1U));
        rt_uint32_t expected_sts = send_nack ? NU_I2C_MASTER_STATUS_RECEIVE_DATA_NACK
                                             : NU_I2C_MASTER_STATUS_RECEIVE_DATA_ACK;

        I2C_SET_CONTROL_REG(base, send_nack ? I2C_CTL_SI : I2C_CTL_SI_AA);
        if (nu_i2c_wait_ready_with_timeout(nu_i2c) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        if (I2C_GET_STATUS(base) != expected_sts)
        {
            return -RT_EIO;
        }
        msg->buf[cnt_data] = (rt_uint8_t)I2C_GET_DATA(base);
    }

    return RT_EOK;
}

static rt_err_t nu_i2c_send_bytes(nu_i2c_bus_t nu_i2c, struct rt_i2c_msg *msg, rt_bool_t ignore_nack)
{
    I2C_T *base = (I2C_T *)nu_i2c->m_module.base;
    rt_uint32_t cnt_data;

    for (cnt_data = 0; cnt_data < msg->len; cnt_data++)
    {
        if (nu_i2c_send_data(nu_i2c, msg->buf[cnt_data]) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        if ((I2C_GET_STATUS(base) != NU_I2C_MASTER_STATUS_TRANSMIT_DATA_ACK) && !ignore_nack)
        {
            return -RT_EIO;
        }
    }

    return RT_EOK;
}

static rt_ssize_t nu_i2c_mst_xfer(struct rt_i2c_bus_device *bus,
                                  struct rt_i2c_msg msgs[],
                                  rt_uint32_t num)
{
    struct rt_i2c_msg *msg;
    nu_i2c_bus_t nu_i2c;
    I2C_T *base;
    rt_size_t i;
    rt_err_t ret;

    RT_ASSERT(bus != RT_NULL);
    RT_ASSERT(msgs != RT_NULL);
    if (num == 0)
    {
        return 0;
    }

    nu_i2c = (nu_i2c_bus_t)bus;
    base = (I2C_T *)nu_i2c->m_module.base;

    I2C_SET_CONTROL_REG(base, I2C_CTL_STA_SI);
    if (nu_i2c_wait_ready_with_timeout(nu_i2c) != RT_EOK)
    {
        rt_set_errno(-RT_ETIMEOUT);
        return 0;
    }
    if (I2C_GET_STATUS(base) != NU_I2C_MASTER_STATUS_START)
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
                I2C_SET_CONTROL_REG(base, I2C_CTL_STA_SI);
                if ((nu_i2c_wait_ready_with_timeout(nu_i2c) != RT_EOK) ||
                    (I2C_GET_STATUS(base) != NU_I2C_MASTER_STATUS_REPEAT_START))
                {
                    i = 0;
                    goto exit_stop;
                }
            }

            if ((nu_i2c_send_address(nu_i2c, msg) != RT_EOK) && !ignore_nack)
            {
                i = 0;
                goto exit_stop;
            }
        }

        if (msg->flags & RT_I2C_RD)
        {
            ret = nu_i2c_recv_bytes(nu_i2c, msg, (i == (num - 1U)) ? RT_TRUE : RT_FALSE);
        }
        else
        {
            ret = nu_i2c_send_bytes(nu_i2c, msg, ignore_nack);
        }
        if (ret != RT_EOK)
        {
            i = 0;
            goto exit_stop;
        }
    }

exit_stop:
    I2C_STOP(base);

    if (I2C_GET_STATUS(base) != NU_I2C_MASTER_STATUS_BUS_RELEASED)
    {
        LOG_W("I2C bus not released after STOP");
        i = 0;
    }

    base->CTL1 = 0; /* clear all sub modes like 10 bit mode */
    return i;
}

static int rt_hw_i2c_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (I2C_START + 1); i < I2C_CNT; i++)
    {
        /* Reset and initial IP engine. */
        I2C_Close((I2C_T *)nu_i2c_arr[i].m_module.base);
        I2C_Open((I2C_T *)nu_i2c_arr[i].m_module.base, 100000);

        nu_i2c_arr[i].parent.ops = &nu_i2c_ops;

        ret = rt_i2c_bus_device_register(&nu_i2c_arr[i].parent, nu_i2c_arr[i].m_module.name);
        RT_ASSERT(RT_EOK == ret);
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_i2c_init);
