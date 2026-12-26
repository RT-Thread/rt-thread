/*
 * Copyright (c) 2006-2023, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author        Notes
 * 2012-04-25     weety         first version
 * 2014-08-03     bernard       fix some compiling warning
 * 2021-04-20     RiceChen      added support for bus clock control
 */

#include <rtdevice.h>

#if defined(RT_USING_POSIX_DEVIO) && defined(RT_USING_DFS_V2)
#include <dfs_file.h>

#if defined(RT_USING_LWP) && defined(ARCH_MM_MMU)
#include <lwp.h>
#include <lwp_user_mm.h>

/* Maximum number of messages accepted from user space in one transfer */
#define I2C_USER_MAX_MSGS 42
/* Maximum total payload bytes accepted from user space in one transfer */
#define I2C_USER_MAX_BYTES (64 * 1024)
#endif /* RT_USING_LWP && ARCH_MM_MMU */
#endif /* RT_USING_POSIX_DEVIO && RT_USING_DFS_V2 */

#define DBG_TAG               "I2C"
#ifdef RT_I2C_DEBUG
#define DBG_LVL               DBG_LOG
#else
#define DBG_LVL               DBG_INFO
#endif
#include <rtdbg.h>

static rt_ssize_t i2c_bus_device_read(rt_device_t dev,
                                     rt_off_t    pos,
                                     void       *buffer,
                                     rt_size_t   count)
{
    rt_uint16_t addr;
    rt_uint16_t flags;
    struct rt_i2c_bus_device *bus = (struct rt_i2c_bus_device *)dev->user_data;

    RT_ASSERT(bus != RT_NULL);
    RT_ASSERT(buffer != RT_NULL);

    LOG_D("I2C bus dev [%s] reading %u bytes.", dev->parent.name, count);

    addr = pos & 0xffff;
    flags = (pos >> 16) & 0xffff;

    return rt_i2c_master_recv(bus, addr, flags, (rt_uint8_t *)buffer, count);
}

static rt_ssize_t i2c_bus_device_write(rt_device_t dev,
                                      rt_off_t    pos,
                                      const void *buffer,
                                      rt_size_t   count)
{
    rt_uint16_t addr;
    rt_uint16_t flags;
    struct rt_i2c_bus_device *bus = (struct rt_i2c_bus_device *)dev->user_data;

    RT_ASSERT(bus != RT_NULL);
    RT_ASSERT(buffer != RT_NULL);

    LOG_D("I2C bus dev [%s] writing %u bytes.", dev->parent.name, count);

    addr = pos & 0xffff;
    flags = (pos >> 16) & 0xffff;

    return rt_i2c_master_send(bus, addr, flags, (const rt_uint8_t *)buffer, count);
}

static rt_err_t i2c_bus_device_control(rt_device_t dev,
                                       int         cmd,
                                       void       *args)
{
    rt_err_t ret;
    struct rt_i2c_priv_data *priv_data;
    struct rt_i2c_bus_device *bus = (struct rt_i2c_bus_device *)dev->user_data;

    RT_ASSERT(bus != RT_NULL);

    switch (cmd)
    {
    /* set 10-bit addr mode */
    case RT_I2C_DEV_CTRL_10BIT:
        bus->flags |= RT_I2C_ADDR_10BIT;
        break;
    case RT_I2C_DEV_CTRL_TIMEOUT:
        bus->timeout = *(rt_uint32_t *)args;
        break;
    case RT_I2C_DEV_CTRL_RW:
        priv_data = (struct rt_i2c_priv_data *)args;
        ret = rt_i2c_transfer(bus, priv_data->msgs, priv_data->number);
        if (ret < 0)
        {
            return -RT_EIO;
        }
        break;
    default:
        return rt_i2c_control(bus, cmd, args);
    }

    return RT_EOK;
}

#if defined(RT_USING_POSIX_DEVIO) && defined(RT_USING_DFS_V2)

#if defined(RT_USING_LWP) && defined(ARCH_MM_MMU)
static rt_err_t i2c_user_get_u32(void *args, rt_uint32_t *value)
{
    if (args == RT_NULL || !lwp_user_accessable(args, sizeof(*value)) ||
        lwp_get_from_user(value, args, sizeof(*value)) != sizeof(*value))
    {
        return -RT_EFAULT;
    }

    return RT_EOK;
}

static int i2c_user_control(rt_device_t dev, int cmd, void *args)
{
    switch (cmd)
    {
    case RT_I2C_DEV_CTRL_10BIT:
        return (int)rt_device_control(dev, cmd, RT_NULL);

    case RT_I2C_DEV_CTRL_TIMEOUT:
    case RT_I2C_DEV_CTRL_CLK:
    case RT_I2C_CTRL_SET_MAX_HZ:
    {
        rt_err_t err;
        rt_uint32_t value;

        err = i2c_user_get_u32(args, &value);
        if (err != RT_EOK)
        {
            return (int)err;
        }

        return (int)rt_device_control(dev, cmd, &value);
    }

    case RT_I2C_DEV_CTRL_RW:
    {
        struct rt_i2c_priv_data priv;
        struct rt_i2c_priv_data kpriv;
        struct rt_i2c_msg *kmsgs = RT_NULL;
        rt_uint8_t **ubufs = RT_NULL;
        rt_size_t i, count, total = 0, staged = 0;
        int result = (int)-RT_EFAULT;

        if (args == RT_NULL || !lwp_user_accessable(args, sizeof(priv)) ||
            lwp_get_from_user(&priv, args, sizeof(priv)) != sizeof(priv))
        {
            return (int)-RT_EFAULT;
        }

        count = priv.number;
        if (count == 0 || count > I2C_USER_MAX_MSGS)
        {
            return (int)-RT_EINVAL;
        }

        if (priv.msgs == RT_NULL ||
            !lwp_user_accessable(priv.msgs, count * sizeof(*kmsgs)))
        {
            return (int)-RT_EFAULT;
        }

        kmsgs = rt_calloc(count, sizeof(*kmsgs));
        ubufs = rt_calloc(count, sizeof(*ubufs));
        if (kmsgs == RT_NULL || ubufs == RT_NULL)
        {
            result = (int)-RT_ENOMEM;
            goto out;
        }

        if (lwp_get_from_user(kmsgs, priv.msgs, count * sizeof(*kmsgs)) !=
            count * sizeof(*kmsgs))
        {
            result = (int)-RT_EFAULT;
            goto out;
        }

        /* Validate all user buffers and bound the staged kernel memory first */
        for (i = 0; i < count; i++)
        {
            struct rt_i2c_msg *msg = &kmsgs[i];
            rt_size_t size = msg->len;

            if (size > I2C_USER_MAX_BYTES - total)
            {
                result = (int)-RT_EINVAL;
                goto out;
            }
            total += size;

            ubufs[i] = msg->buf;
            if (size > 0 && (ubufs[i] == RT_NULL || !lwp_user_accessable(ubufs[i], size)))
            {
                result = (int)-RT_EFAULT;
                goto out;
            }
        }

        for (i = 0; i < count; i++)
        {
            struct rt_i2c_msg *msg = &kmsgs[i];
            rt_uint8_t *kbuf;
            rt_size_t size = msg->len;

            kbuf = rt_malloc(size ? size : 1);
            if (kbuf == RT_NULL)
            {
                result = (int)-RT_ENOMEM;
                goto out;
            }

            msg->buf = kbuf;
            staged = i + 1;

            if (size == 0)
            {
                kbuf[0] = 0;
            }
            else if (msg->flags & RT_I2C_RD)
            {
                rt_memset(kbuf, 0, size);
            }
            else if (lwp_get_from_user(kbuf, ubufs[i], size) != size)
            {
                result = (int)-RT_EFAULT;
                goto out;
            }
        }

        kpriv.msgs = kmsgs;
        kpriv.number = count;

        result = (int)rt_device_control(dev, RT_I2C_DEV_CTRL_RW, &kpriv);
        if (result != (int)RT_EOK)
        {
            goto out;
        }

        for (i = 0; i < count; i++)
        {
            struct rt_i2c_msg *msg = &kmsgs[i];

            if ((msg->flags & RT_I2C_RD) && msg->len > 0 &&
                lwp_put_to_user(ubufs[i], msg->buf, msg->len) != msg->len)
            {
                result = (int)-RT_EFAULT;
                goto out;
            }
        }

    out:
        if (kmsgs != RT_NULL)
        {
            for (i = 0; i < staged; i++)
            {
                rt_free(kmsgs[i].buf);
            }
            rt_free(kmsgs);
        }
        rt_free(ubufs);

        return result;
    }

    default:
        return (int)-RT_ENOSYS;
    }
}
#endif /* RT_USING_LWP && ARCH_MM_MMU */

static int i2c_bus_fops_ioctl(struct dfs_file *fd, int cmd, void *args)
{
    rt_device_t device = (rt_device_t)fd->vnode->data;

#if defined(RT_USING_LWP) && defined(ARCH_MM_MMU)
    if (lwp_self() != RT_NULL)
    {
        return i2c_user_control(device, cmd, args);
    }
#endif

    return (int)rt_device_control(device, cmd, args);
}

static const struct dfs_file_ops i2c_bus_fops = {
    .ioctl = i2c_bus_fops_ioctl,
};
#endif /* RT_USING_POSIX_DEVIO && RT_USING_DFS_V2 */

#ifdef RT_USING_DEVICE_OPS
const static struct rt_device_ops i2c_ops =
{
    RT_NULL,
    RT_NULL,
    RT_NULL,
    i2c_bus_device_read,
    i2c_bus_device_write,
    i2c_bus_device_control
};
#endif

rt_err_t rt_i2c_bus_device_device_init(struct rt_i2c_bus_device *bus,
                                       const char               *name)
{
    struct rt_device *device;
    RT_ASSERT(bus != RT_NULL);

    device = &bus->parent;

    device->user_data = bus;

    /* set device type */
    device->type    = RT_Device_Class_I2CBUS;
    /* initialize device interface */
#ifdef RT_USING_DEVICE_OPS
    device->ops     = &i2c_ops;
#else
    device->init    = RT_NULL;
    device->open    = RT_NULL;
    device->close   = RT_NULL;
    device->read    = i2c_bus_device_read;
    device->write   = i2c_bus_device_write;
    device->control = i2c_bus_device_control;
#endif

    /* register to device manager */
    rt_device_register(device, name, RT_DEVICE_FLAG_RDWR);

#if defined(RT_USING_POSIX_DEVIO) && defined(RT_USING_DFS_V2)
    /* user space ioctl arguments need copy-in/copy-out marshalling */
    device->fops = &i2c_bus_fops;
#endif

    return RT_EOK;
}
