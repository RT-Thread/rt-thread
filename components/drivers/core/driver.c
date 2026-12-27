/*
 * Copyright (c) 2006-2023, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include <drivers/core/bus.h>

#if defined(RT_USING_POSIX_DEVIO)
#include <rtdevice.h> /* for wqueue_init */
#endif

/**
 * @brief Register a driver with the bus specified in its bus member.
 *
 * @param drv The driver to register.
 * @retval RT_EOK The driver was registered.
 * @retval -RT_EINVAL The driver does not specify a bus.
 */
rt_err_t rt_driver_register(rt_driver_t drv)
{
    rt_err_t ret;
    struct rt_bus *bus = RT_NULL;

    RT_ASSERT(drv != RT_NULL);

    if (drv->bus)
    {
        bus = drv->bus;
        ret = rt_bus_add_driver(bus, drv);
    }
    else
    {
        ret = -RT_EINVAL;
    }

    return ret;
}
RTM_EXPORT(rt_driver_register);

/**
 * @brief Unregister a driver from its bus.
 *
 * @param drv A driver previously registered with a bus.
 * @retval RT_EOK The driver was unregistered.
 * @retval -RT_EBUSY The driver is still referenced by a device.
 */
rt_err_t rt_driver_unregister(rt_driver_t drv)
{
    rt_err_t ret;

    ret = rt_bus_remove_driver(drv);

    return ret;
}
RTM_EXPORT(rt_driver_unregister);
