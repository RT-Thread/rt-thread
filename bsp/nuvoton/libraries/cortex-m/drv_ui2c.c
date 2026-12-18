/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.ui2c"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define SLV_10BIT_ADDR (0x1E << 2)
#define DEFINE_NU_UI2C(_idx, _rst) \
    {                              \
        .m_module = {              \
            .base = UI2C##_idx,    \
            .name = "ui2c" #_idx,  \
            .RstId = _rst,         \
        },                         \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    UI2C_START = -1,
#if defined(BSP_USING_UI2C0)
    UI2C0_IDX,
#endif
#if defined(BSP_USING_UI2C1)
    UI2C1_IDX,
#endif
    UI2C_CNT
};

struct nu_ui2c
{
    struct rt_i2c_bus_device parent;
    const struct nu_module m_module;
};
typedef struct nu_ui2c *nu_ui2c_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_ssize_t nu_ui2c_mst_xfer(struct rt_i2c_bus_device *bus, struct rt_i2c_msg msgs[], rt_uint32_t num);
static rt_err_t nu_ui2c_control(struct rt_i2c_bus_device *bus, int cmd, void *args);

/* Static Variables ----------------------------------------------------------*/
static struct nu_ui2c nu_ui2c_arr[] = {
#if defined(BSP_USING_UI2C0)
    DEFINE_NU_UI2C(0, USCI0_RST),
#endif
#if defined(BSP_USING_UI2C1)
    DEFINE_NU_UI2C(1, USCI1_RST),
#endif
};

static const struct rt_i2c_bus_device_ops nu_ui2c_ops = {
    .master_xfer = nu_ui2c_mst_xfer,
    .slave_xfer = RT_NULL,
    .i2c_bus_control = nu_ui2c_control,
};

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_ui2c_control(struct rt_i2c_bus_device *bus, int cmd, void *args)
{
    nu_ui2c_t psNuUi2c = (nu_ui2c_t)bus;
    RT_ASSERT(bus);

    switch (cmd)
    {
    case RT_I2C_DEV_CTRL_CLK:
        UI2C_SetBusClockFreq((UI2C_T *)psNuUi2c->m_module.base, (rt_uint32_t)(rt_ubase_t)args);
        break;
    default:
        return -RT_EIO;
    }

    return RT_EOK;
}

static rt_err_t nu_ui2c_wait_ready_with_timeout(nu_ui2c_t psNuUi2c)
{
    rt_tick_t start = rt_tick_get();
    rt_uint32_t u32ProtSts;
    while ((u32ProtSts = UI2C_GET_PROT_STATUS((UI2C_T *)psNuUi2c->m_module.base) &
                         (UI2C_PROTSTS_STARIF_Msk |
                          UI2C_PROTSTS_ACKIF_Msk |
                          UI2C_PROTSTS_NACKIF_Msk |
                          UI2C_PROTSTS_STORIF_Msk)) == 0)
    {
        if ((rt_tick_get() - start) > psNuUi2c->parent.timeout)
        {
            LOG_E("timeout! (%d - %d > %d) ProtSts=0x%08x", rt_tick_get(), start, psNuUi2c->parent.timeout, u32ProtSts);
            return -RT_ETIMEOUT;
        }
    }

    return RT_EOK;
}

static rt_err_t nu_ui2c_send_data(nu_ui2c_t psNuUi2c, rt_uint8_t data)
{
    UI2C_SET_DATA((UI2C_T *)psNuUi2c->m_module.base, data);
    UI2C_SET_CONTROL_REG((UI2C_T *)psNuUi2c->m_module.base, UI2C_CTL_PTRG);

    return nu_ui2c_wait_ready_with_timeout(psNuUi2c);
}

static rt_err_t nu_ui2c_send_address(nu_ui2c_t psNuUi2c,
                                     struct rt_i2c_msg *msg)
{
    rt_uint16_t flags = msg->flags;
    rt_uint16_t ignore_nack = msg->flags & RT_I2C_IGNORE_NACK;
    rt_uint8_t addr1, addr2;
    rt_err_t ret;

    if (flags & RT_I2C_ADDR_10BIT)
    {
        UI2C_ENABLE_10BIT_ADDR_MODE((UI2C_T *)psNuUi2c->m_module.base);
        /* Init Send 10-bit Addr */
        addr1 = ((msg->addr >> 8) | SLV_10BIT_ADDR) << 1;
        addr2 = msg->addr & 0xff;

        LOG_D("addr1: %d, addr2: %d", addr1, addr2);

        ret = nu_ui2c_send_data(psNuUi2c, addr1);
        if (ret != RT_EOK) //for timeout condition
        {
            return -RT_EIO;
        }

        if (((UI2C_GET_PROT_STATUS((UI2C_T *)psNuUi2c->m_module.base) & UI2C_PROTSTS_ACKIF_Msk) != UI2C_PROTSTS_ACKIF_Msk) && !ignore_nack)
        {
            LOG_E("NACK: sending first addr");

            return -RT_EIO;
        }
        UI2C_CLR_PROT_INT_FLAG((UI2C_T *)psNuUi2c->m_module.base, UI2C_PROTSTS_ACKIF_Msk | UI2C_PROTSTS_NACKIF_Msk);

        ret = nu_ui2c_send_data(psNuUi2c, addr2);
        if (ret != RT_EOK) //for timeout condition
        {
            return -RT_EIO;
        }

        if (((UI2C_GET_PROT_STATUS((UI2C_T *)psNuUi2c->m_module.base) & UI2C_PROTSTS_ACKIF_Msk) != UI2C_PROTSTS_ACKIF_Msk) && !ignore_nack)
        {
            LOG_E("NACK: sending second addr");

            return -RT_EIO;
        }
        UI2C_CLR_PROT_INT_FLAG((UI2C_T *)psNuUi2c->m_module.base, UI2C_PROTSTS_ACKIF_Msk | UI2C_PROTSTS_NACKIF_Msk);

        if (flags & RT_I2C_RD)
        {
            LOG_D("send repeated start condition");

            UI2C_SET_CONTROL_REG((UI2C_T *)psNuUi2c->m_module.base, (UI2C_CTL_PTRG | UI2C_CTL_STA));
            ret = nu_ui2c_wait_ready_with_timeout(psNuUi2c);
            if (ret != RT_EOK) //for timeout condition
            {
                return -RT_EIO;
            }

            if (((UI2C_GET_PROT_STATUS((UI2C_T *)psNuUi2c->m_module.base) & UI2C_PROTSTS_STARIF_Msk) != UI2C_PROTSTS_STARIF_Msk) && !ignore_nack)
            {
                LOG_E("sending repeated START fail");

                return -RT_EIO;
            }
            UI2C_CLR_PROT_INT_FLAG((UI2C_T *)psNuUi2c->m_module.base, UI2C_PROTSTS_STARIF_Msk);

            addr1 |= RT_I2C_RD;

            ret = nu_ui2c_send_data(psNuUi2c, addr1);
            if (ret != RT_EOK) //for timeout condition
            {
                return -RT_EIO;
            }

            if (((UI2C_GET_PROT_STATUS((UI2C_T *)psNuUi2c->m_module.base) & UI2C_PROTSTS_ACKIF_Msk) != UI2C_PROTSTS_ACKIF_Msk) && !ignore_nack)
            {
                LOG_E("NACK: sending repeated addr");
                return -RT_EIO;
            }
            UI2C_CLR_PROT_INT_FLAG((UI2C_T *)psNuUi2c->m_module.base, UI2C_PROTSTS_ACKIF_Msk | UI2C_PROTSTS_NACKIF_Msk);
        }
    }
    else
    {
        /* 7-bit addr */
        addr1 = msg->addr << 1;
        if (flags & RT_I2C_RD)
        {
            addr1 |= RT_I2C_RD;
        }

        /* Send device address */
        ret = nu_ui2c_send_data(psNuUi2c, addr1); /* Send Address */
        if (ret != RT_EOK)                        //for timeout condition
        {
            return -RT_EIO;
        }

        if (((UI2C_GET_PROT_STATUS((UI2C_T *)psNuUi2c->m_module.base) & UI2C_PROTSTS_ACKIF_Msk) != UI2C_PROTSTS_ACKIF_Msk) && !ignore_nack)
        {
            LOG_E("sending addr fail");
            return -RT_EIO;
        }
        UI2C_CLR_PROT_INT_FLAG((UI2C_T *)psNuUi2c->m_module.base, UI2C_PROTSTS_ACKIF_Msk | UI2C_PROTSTS_NACKIF_Msk);
    }

    return RT_EOK;
}

static rt_err_t nu_ui2c_recv_bytes(nu_ui2c_t psNuUi2c, struct rt_i2c_msg *msg, rt_bool_t is_last_msg)
{
    UI2C_T *base = (UI2C_T *)psNuUi2c->m_module.base;
    rt_uint32_t cnt_data;

    for (cnt_data = 0; cnt_data < msg->len; cnt_data++)
    {
        rt_bool_t send_nack = is_last_msg && (cnt_data == (msg->len - 1U));
        rt_uint32_t expected_flag = send_nack ? UI2C_PROTSTS_NACKIF_Msk : UI2C_PROTSTS_ACKIF_Msk;

        UI2C_SET_CONTROL_REG(base, send_nack ? UI2C_CTL_PTRG : (UI2C_CTL_PTRG | UI2C_CTL_AA));
        if (nu_ui2c_wait_ready_with_timeout(psNuUi2c) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        if ((UI2C_GET_PROT_STATUS(base) & expected_flag) != expected_flag)
        {
            return -RT_EIO;
        }
        UI2C_CLR_PROT_INT_FLAG(base, expected_flag);
        msg->buf[cnt_data] = (rt_uint8_t)UI2C_GET_DATA(base);
    }

    return RT_EOK;
}

static rt_err_t nu_ui2c_send_bytes(nu_ui2c_t psNuUi2c, struct rt_i2c_msg *msg, rt_bool_t ignore_nack)
{
    UI2C_T *base = (UI2C_T *)psNuUi2c->m_module.base;
    rt_uint32_t cnt_data;

    for (cnt_data = 0; cnt_data < msg->len; cnt_data++)
    {
        if (nu_ui2c_send_data(psNuUi2c, msg->buf[cnt_data]) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        if (((UI2C_GET_PROT_STATUS(base) & UI2C_PROTSTS_ACKIF_Msk) != UI2C_PROTSTS_ACKIF_Msk) && !ignore_nack)
        {
            return -RT_EIO;
        }
        UI2C_CLR_PROT_INT_FLAG(base, UI2C_PROTSTS_ACKIF_Msk | UI2C_PROTSTS_NACKIF_Msk);
    }

    return RT_EOK;
}

static rt_ssize_t nu_ui2c_mst_xfer(struct rt_i2c_bus_device *bus,
                                   struct rt_i2c_msg msgs[],
                                   rt_uint32_t num)
{
    struct rt_i2c_msg *msg;
    rt_size_t i = 0;
    rt_err_t ret;
    nu_ui2c_t psNuUi2c = (nu_ui2c_t)bus;
    UI2C_T *base;

    RT_ASSERT(bus);
    RT_ASSERT(msgs);
    if (num == 0)
    {
        return 0;
    }

    base = (UI2C_T *)psNuUi2c->m_module.base;

    /* Clear status */
    UI2C_CLR_PROT_INT_FLAG(base, UI2C_GET_PROT_STATUS(base));

    UI2C_SET_CONTROL_REG(base, UI2C_CTL_STA);
    if (nu_ui2c_wait_ready_with_timeout(psNuUi2c) != RT_EOK)
    {
        rt_set_errno(-RT_ETIMEOUT);
        goto fail_nu_ui2c_mst_xfer;
    }
    if ((UI2C_GET_PROT_STATUS(base) & UI2C_PROTSTS_STARIF_Msk) != UI2C_PROTSTS_STARIF_Msk)
    {
        LOG_E("Send START Fail");
        goto fail_nu_ui2c_mst_xfer;
    }
    UI2C_CLR_PROT_INT_FLAG(base, UI2C_PROTSTS_STARIF_Msk);

    for (i = 0; i < num; i++)
    {
        rt_bool_t ignore_nack;

        msg = &msgs[i];
        ignore_nack = (msg->flags & RT_I2C_IGNORE_NACK) ? RT_TRUE : RT_FALSE;

        if (!(msg->flags & RT_I2C_NO_START))
        {
            if (i > 0)
            {
                UI2C_SET_CONTROL_REG(base, (UI2C_CTL_PTRG | UI2C_CTL_STA));
                if ((nu_ui2c_wait_ready_with_timeout(psNuUi2c) != RT_EOK) ||
                    ((UI2C_GET_PROT_STATUS(base) & UI2C_PROTSTS_STARIF_Msk) != UI2C_PROTSTS_STARIF_Msk))
                {
                    i = 0;
                    LOG_E("Send repeat START Fail");
                    goto exit_stop;
                }
                UI2C_CLR_PROT_INT_FLAG(base, UI2C_PROTSTS_STARIF_Msk);
            }

            if ((nu_ui2c_send_address(psNuUi2c, msg) != RT_EOK) && !ignore_nack)
            {
                i = 0;
                goto exit_stop;
            }
        }

        if (msg->flags & RT_I2C_RD)
        {
            ret = nu_ui2c_recv_bytes(psNuUi2c, msg, (i == (num - 1U)) ? RT_TRUE : RT_FALSE);
        }
        else
        {
            ret = nu_ui2c_send_bytes(psNuUi2c, msg, ignore_nack);
        }
        if (ret != RT_EOK)
        {
            i = 0;
            goto exit_stop;
        }
    }
exit_stop:
    UI2C_SET_CONTROL_REG(base, (UI2C_CTL_PTRG | UI2C_CTL_STO));
    if (nu_ui2c_wait_ready_with_timeout(psNuUi2c) != RT_EOK)
    {
        rt_set_errno(-RT_ETIMEOUT);
        goto fail_nu_ui2c_mst_xfer;
    }
    if ((UI2C_GET_PROT_STATUS(base) & UI2C_PROTSTS_STORIF_Msk) != UI2C_PROTSTS_STORIF_Msk)
    {
        i = 0;
        LOG_E("Send STOP Fail");
    }

    UI2C_CLR_PROT_INT_FLAG((UI2C_T *)psNuUi2c->m_module.base, UI2C_PROTSTS_STORIF_Msk);
    UI2C_SET_CONTROL_REG((UI2C_T *)psNuUi2c->m_module.base, UI2C_CTL_PTRG);
    UI2C_DISABLE_10BIT_ADDR_MODE((UI2C_T *)psNuUi2c->m_module.base); /*clear all sub modes like 10 bit mode*/

    return i;

fail_nu_ui2c_mst_xfer:

    return 0;
}
int rt_hw_ui2c_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (UI2C_START + 1); i < UI2C_CNT; i++)
    {
        /* Reset and initial IP engine. */
        SYS_ResetModule(nu_ui2c_arr[i].m_module.RstId);
        UI2C_Close((UI2C_T *)nu_ui2c_arr[i].m_module.base);
        UI2C_Open((UI2C_T *)nu_ui2c_arr[i].m_module.base, 100000);
        nu_ui2c_arr[i].parent.ops = &nu_ui2c_ops;

        ret = rt_i2c_bus_device_register(&nu_ui2c_arr[i].parent, nu_ui2c_arr[i].m_module.name);
        RT_ASSERT(RT_EOK == ret);
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_ui2c_init);
