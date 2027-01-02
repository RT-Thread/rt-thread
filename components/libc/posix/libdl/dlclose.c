/*
 * Copyright (c) 2006-2024 RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2010-11-17     yi.qiu       first version
 */

#include <rtthread.h>
#include <rtm.h>

#include "dlmodule.h"

/**
 * @brief  close a dynamically loaded shared library.
 *
 * @param  handle the handle which identifies the shared library to be closed.
 * @return int it returns RT_TRUE on success.
 *
 * @note   This function is an API of POSIX standard, which is designed to decrease the reference count (nref) for a dynamically loaded module
 *         and destroy it if no references remain.
 */
int dlclose(void *handle)
{
    struct rt_dlmodule *module;
    struct rt_object_information *info;
    rt_base_t level;

    RT_ASSERT(handle != RT_NULL);

    module = (struct rt_dlmodule *)handle;

    info = rt_object_get_information(RT_Object_Class_Module);
    level = rt_spin_lock_irqsave(&info->spinlock);
    /* The executable's last reference belongs to its defunct thread. */
    if (!module->nref || module->stat == RT_DLMODULE_STAT_LOADING ||
        module->stat == RT_DLMODULE_STAT_DESTROYING ||
        (module->nref == 1 && module->main_thread))
    {
        rt_spin_unlock_irqrestore(&info->spinlock, level);
        return RT_FALSE;
    }
    if (--module->nref)
    {
        rt_spin_unlock_irqrestore(&info->spinlock, level);
        return RT_TRUE;
    }
    rt_spin_unlock_irqrestore(&info->spinlock, level);

    /* A zero count excludes dlopen while teardown may sleep. */
    if (dlmodule_destroy(module) != RT_EOK)
    {
        level = rt_spin_lock_irqsave(&info->spinlock);
        module->nref++;
        rt_spin_unlock_irqrestore(&info->spinlock, level);
        return RT_FALSE;
    }

    return RT_TRUE;
}
RTM_EXPORT(dlclose)
