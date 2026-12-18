/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-04     Dongly       the first version
 */

#include <rtthread.h>
#include <errno.h>

RT_STATIC_ASSERT(hostname_length, sizeof(RT_HOSTNAME) > 1 &&
                                      sizeof(RT_HOSTNAME) <= RT_NAME_MAX);

static char system_hostname[RT_NAME_MAX] = RT_HOSTNAME;
static size_t hostname_len = sizeof(RT_HOSTNAME) - 1;
static RT_DEFINE_SPINLOCK(hostname_lock);

int gethostname(char *name, size_t len)
{
    rt_base_t level;

    if (name == RT_NULL)
    {
        errno = EINVAL;
        return -1;
    }

    level = rt_spin_lock_irqsave(&hostname_lock);
    if (len <= hostname_len)
    {
        rt_spin_unlock_irqrestore(&hostname_lock, level);
        errno = ENAMETOOLONG;
        return -1;
    }
    rt_memcpy(name, system_hostname, hostname_len + 1);
    rt_spin_unlock_irqrestore(&hostname_lock, level);
    return 0;
}

rt_weak void rt_hostname_changed(const char *name, rt_size_t len)
{
    /* Weak hook called after sethostname() succeeds (e.g. from the msh
     * `hostname xxx` command). Override it in a BSP or application to
     * persist the new hostname to flash or another non-volatile medium. */
    RT_UNUSED(name);
    RT_UNUSED(len);
}

int sethostname(const char *name, size_t len)
{
    rt_base_t level;
    size_t index;

    if (!rt_in_thread_context() || name == RT_NULL || len == 0)
    {
        errno = EINVAL;
        return -1;
    }
    if (len >= RT_NAME_MAX)
    {
        errno = ENAMETOOLONG;
        return -1;
    }
    for (index = 0; index < len; index++)
    {
        if ((unsigned char)name[index] < 0x21 || (unsigned char)name[index] > 0x7e)
        {
            errno = EINVAL;
            return -1;
        }
    }

    level = rt_spin_lock_irqsave(&hostname_lock);
    rt_memcpy(system_hostname, name, len);
    system_hostname[len] = '\0';
    hostname_len = len;
    rt_spin_unlock_irqrestore(&hostname_lock, level);
    rt_hostname_changed(name, len);
    return 0;
}

#if defined(RT_USING_FINSH) && defined(RT_USING_HOSTNAME_MSH)
#include <finsh.h>

static int hostname(int argc, char **argv)
{
    char name[RT_NAME_MAX];

    if (argc == 1 && gethostname(name, sizeof(name)) == 0)
    {
        rt_kprintf("%s\n", name);
        return 0;
    }
    if (argc == 2)
    {
        if (sethostname(argv[1], rt_strlen(argv[1])) == 0)
        {
            return 0;
        }
        rt_kprintf("hostname: error %d\n", errno);
        return -1;
    }
    rt_kprintf("Usage: hostname [name]\n");
    return -1;
}
MSH_CMD_EXPORT(hostname, Get or set the system hostname.);
#endif
