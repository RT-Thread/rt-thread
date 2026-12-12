/*
 * Copyright (c) 2006-2024, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author        Notes
 * 2012-04-25     weety         first version
 * 2021-04-20     RiceChen      added support for bus control api
 * 2024-06-23     wdfk-prog     Add max_hz setting
 */

#include <rtdevice.h>

#define DBG_TAG               "I2C"
#ifdef RT_I2C_DEBUG
#define DBG_LVL               DBG_LOG
#else
#define DBG_LVL               DBG_INFO
#endif
#include <rtdbg.h>

rt_err_t rt_i2c_bus_device_register(struct rt_i2c_bus_device *bus,
                                    const char               *bus_name)
{
    rt_err_t res = RT_EOK;

    rt_mutex_init(&bus->lock, "i2c_lock", RT_IPC_FLAG_PRIO);

    if (bus->timeout == 0) bus->timeout = RT_TICK_PER_SECOND;

    res = rt_i2c_bus_device_device_init(bus, bus_name);

    LOG_D("I2C bus [%s] registered", bus_name);

#ifdef RT_USING_DM
    if (!res)
    {
        i2c_bus_scan_clients(bus);
    }
#endif

    return res;
}

struct rt_i2c_bus_device *rt_i2c_bus_device_find(const char *bus_name)
{
    struct rt_i2c_bus_device *bus;
    rt_device_t dev = rt_device_find(bus_name);
    if (dev == RT_NULL || dev->type != RT_Device_Class_I2CBUS)
    {
        LOG_E("I2C bus %s not exist", bus_name);

        return RT_NULL;
    }

    bus = (struct rt_i2c_bus_device *)dev->user_data;

    return bus;
}

rt_ssize_t rt_i2c_transfer(struct rt_i2c_bus_device *bus,
                          struct rt_i2c_msg         msgs[],
                          rt_uint32_t               num)
{
    rt_ssize_t ret;
    rt_err_t err;

    if (bus->ops->master_xfer)
    {
#ifdef RT_I2C_DEBUG
        for (ret = 0; ret < num; ret++)
        {
            LOG_D("msgs[%d] %c, addr=0x%02x, len=%d", ret,
                  (msgs[ret].flags & RT_I2C_RD) ? 'R' : 'W',
                  msgs[ret].addr, msgs[ret].len);
        }
#endif
        err = rt_mutex_take(&bus->lock, RT_WAITING_FOREVER);
        if (err != RT_EOK)
        {
            return (rt_ssize_t)err;
        }
        ret = bus->ops->master_xfer(bus, msgs, num);
        err = rt_mutex_release(&bus->lock);
        if (err != RT_EOK)
        {
            return (rt_ssize_t)err;
        }
        return ret;
    }
    else
    {
        LOG_E("I2C bus operation not supported");
        return -RT_EINVAL;
    }
}

rt_err_t rt_i2c_control(struct rt_i2c_bus_device *bus,
                        int                       cmd,
                        void                      *args)
{
    rt_err_t ret = RT_EOK;
    rt_err_t err;

    /* Serialize configuration and explicit recovery with transfers. */
    err = rt_mutex_take(&bus->lock, RT_WAITING_FOREVER);
    if (err != RT_EOK)
    {
        return err;
    }

    switch (cmd)
    {
        case RT_I2C_CTRL_SET_MAX_HZ:
        {
            if (args == RT_NULL)
            {
                ret = -RT_ERROR;
                break;
            }

            rt_uint32_t max_hz = *(rt_uint32_t *)args;
            if(max_hz > 0)
            {
                bus->config.max_hz = max_hz;
            }
            else
            {
                ret = -RT_ERROR;
            }
            break;
        }
        default:
        {
            if(bus->ops->i2c_bus_control)
            {
                ret = bus->ops->i2c_bus_control(bus, cmd, args);
            }
            else
            {
                LOG_E("I2C bus operation not supported");
                ret = -RT_EINVAL;
            }
            break;
        }
    }
    err = rt_mutex_release(&bus->lock);
    if (err != RT_EOK)
    {
        return err;
    }
    return ret;
}

rt_err_t rt_i2c_bus_clear(const struct rt_i2c_bus_clear_ops *ops, rt_uint32_t delay_us)
{
    rt_int32_t scl;
    rt_int32_t sda;
    rt_uint8_t pulse;
    rt_err_t result = -RT_EIO;

    if (ops == RT_NULL || !ops->get_scl || !ops->get_sda ||
        !ops->set_scl || !ops->set_sda || !ops->udelay)
    {
        return -RT_ENOSYS;
    }

    /* Use at least standard-mode timing for the recovery pulses and STOP. */
    delay_us = delay_us < 5 ? 5 : delay_us;
    ops->set_sda(ops->ctx, 1);
    ops->set_scl(ops->ctx, 1);
    ops->udelay(delay_us);
    scl = ops->get_scl(ops->ctx);
    if (scl <= 0)
    {
        return scl == 0 ? -RT_EBUSY : -RT_EIO;
    }
    sda = ops->get_sda(ops->ctx);
    if (sda != 0)
    {
        return sda > 0 ? RT_EOK : -RT_EIO;
    }

    /* UM10204 section 3.1.16. Try a STOP on every high phase, finishing
     * immediately when SDA releases to limit clocks into an incomplete write.
     */
    for (pulse = 0; pulse < 9; pulse++)
    {
        ops->set_scl(ops->ctx, 0);
        ops->udelay(delay_us);
        if (ops->get_scl(ops->ctx) != 0)
        {
            break;
        }
        ops->set_sda(ops->ctx, 0);
        ops->udelay(delay_us);
        ops->set_scl(ops->ctx, 1);
        ops->udelay(delay_us);
        scl = ops->get_scl(ops->ctx);
        if (scl <= 0)
        {
            result = scl == 0 ? -RT_EBUSY : -RT_EIO;
            break;
        }
        ops->set_sda(ops->ctx, 1);
        ops->udelay(delay_us);
        scl = ops->get_scl(ops->ctx);
        if (scl <= 0)
        {
            result = scl == 0 ? -RT_EBUSY : -RT_EIO;
            break;
        }
        sda = ops->get_sda(ops->ctx);
        if (sda > 0)
        {
            return RT_EOK;
        }
        if (sda < 0)
        {
            break;
        }
    }

    ops->set_sda(ops->ctx, 1);
    ops->set_scl(ops->ctx, 1);
    return result;
}

rt_ssize_t rt_i2c_master_send(struct rt_i2c_bus_device *bus,
                             rt_uint16_t               addr,
                             rt_uint16_t               flags,
                             const rt_uint8_t         *buf,
                             rt_uint32_t               count)
{
    rt_ssize_t ret;
    struct rt_i2c_msg msg;

    msg.addr  = addr;
    msg.flags = flags;
    msg.len   = count;
    msg.buf   = (rt_uint8_t *)buf;

    ret = rt_i2c_transfer(bus, &msg, 1);

    return (ret == 1) ? count : ret;
}

rt_ssize_t rt_i2c_master_recv(struct rt_i2c_bus_device *bus,
                             rt_uint16_t               addr,
                             rt_uint16_t               flags,
                             rt_uint8_t               *buf,
                             rt_uint32_t               count)
{
    rt_ssize_t ret;
    struct rt_i2c_msg msg;
    RT_ASSERT(bus != RT_NULL);

    msg.addr   = addr;
    msg.flags  = flags | RT_I2C_RD;
    msg.len    = count;
    msg.buf    = buf;

    ret = rt_i2c_transfer(bus, &msg, 1);

    return (ret == 1) ? count : ret;
}
