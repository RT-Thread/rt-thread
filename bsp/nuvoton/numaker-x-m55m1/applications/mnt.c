/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>
#include "board.h"

#undef LOG_TAG
#define LOG_TAG "mnt"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(RT_USING_DFS)
#include <dfs_fs.h>
#if defined(RT_USING_DFS_RAMFS)
#include "dfs_ramfs.h"
#endif
#if defined(RT_USING_DFS_ROMFS)
#include <dfs_romfs.h>
#endif

#if defined(RT_USING_DFS_ROMFS)
static const rt_uint8_t _romfs_readme_txt[] =
    "RT-Thread ROMFS root.\r\n"
    "Writable paths are mounted separately on /sd0, /udisk, and /hyperram.\r\n";

static const struct romfs_dirent _romfs_root_dirent[] = {
    { ROMFS_DIRENT_DIR, "sd0", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "udisk", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "hyperram", RT_NULL, 0 },
    { ROMFS_DIRENT_FILE, "readme.txt", _romfs_readme_txt, sizeof(_romfs_readme_txt) - 1 },
};

const struct romfs_dirent romfs_root = {
    ROMFS_DIRENT_DIR,
    "/",
    (const rt_uint8_t *)_romfs_root_dirent,
    sizeof(_romfs_root_dirent) / sizeof(_romfs_root_dirent[0])
};
#endif

#ifdef RT_USING_DFS_MNTTABLE
const struct dfs_mount_tbl mount_table[] = {
#if defined(RT_USING_DFS_ROMFS)
/* "/" romfs is mounted in INIT_ENV_EXPORT(filesystem_init). */
#if defined(BSP_USING_SDH0)
    { "sd0", "/sd0", "elm", 0, RT_NULL },
#endif
#endif
    { RT_NULL },
};
#endif

#if defined(RT_USING_DFS_ROMFS)
#if defined(RT_USING_DFS_RAMFS) && defined(BOARD_USING_EXTERNAL_HYPERRAM) && defined(BSP_USING_SPIM0)
#include "nu_spim_hyper.h"
extern rt_bool_t nu_hyperram_is_ready(void);

static rt_err_t mount_ramfs(const char *mount_point, rt_uint8_t *pool, rt_size_t size)
{
    struct dfs_ramfs *ramfs;

    ramfs = dfs_ramfs_create(pool, size);
    if (ramfs == RT_NULL)
    {
        LOG_E("failed to create ramfs for %s", mount_point);
        return -RT_ENOMEM;
    }

    if (dfs_mount(RT_NULL, mount_point, "ram", 0, (const void *)ramfs) != 0)
    {
        LOG_E("failed to mount ramfs on %s", mount_point);
        return -RT_ERROR;
    }

    LOG_I("ramfs mounted on \"%s\".", mount_point);
    return RT_EOK;
}
#endif

static int filesystem_init(void)
{
    if (dfs_filesystem_lookup("/") == RT_NULL)
    {
        if (dfs_mount(RT_NULL, "/", "rom", 0, (const void *)&romfs_root) != 0)
        {
            LOG_E("failed to mount romfs on \"/\"");
            return -RT_ERROR;
        }
        LOG_I("romfs mounted on \"/\".");
    }

#if defined(RT_USING_DFS_RAMFS) && defined(BOARD_USING_EXTERNAL_HYPERRAM) && defined(BSP_USING_SPIM0)
    if (nu_hyperram_is_ready())
    {
        if (mount_ramfs("/hyperram", (rt_uint8_t *)SPIM_HYPER_DMM0_ADDR, BOARD_USING_HYPERRAM_SIZE) != RT_EOK)
        {
            LOG_W("skip /hyperram ramfs mount.");
        }
    }
    else
    {
        LOG_E("HyperRAM not ready; skip mounting /hyperram.");
    }
#endif

    return RT_EOK;
}
INIT_ENV_EXPORT(filesystem_init);

#elif defined(PKG_USING_RAMDISK) && defined(BOARD_USING_EXTERNAL_HYPERRAM) && defined(BSP_USING_SPIM0)
#include <sys/stat.h>
#include "nu_spim_hyper.h"

extern rt_bool_t nu_hyperram_is_ready(void);
extern rt_err_t ramdisk_init(const char *dev_name, rt_uint8_t *disk_addr, rt_size_t block_size, rt_size_t num_block);

#define DEF_RAMDISK_SIZE (1U * 1024U * 1024U)

static int ramdisk_device_init(void)
{
    rt_err_t result;

    if (!nu_hyperram_is_ready() || (BOARD_USING_HYPERRAM_SIZE < DEF_RAMDISK_SIZE))
    {
        LOG_E("HyperRAM unavailable for ramdisk.");
        return -RT_ERROR;
    }

    result = ramdisk_init(RAMDISK_NAME, (rt_uint8_t *)SPIM_HYPER_DMM0_ADDR, 512, DEF_RAMDISK_SIZE / 512U);
    if (result != RT_EOK)
    {
        LOG_E("ramdisk_init failed (%d).", result);
        return result;
    }

    return RT_EOK;
}
INIT_DEVICE_EXPORT(ramdisk_device_init);

/* Recursive mkdir */
static int mkdir_p(const char *dir, const mode_t mode)
{
    int ret = -RT_ERROR;
    char *tmp = RT_NULL;
    char *p = RT_NULL;
    struct stat sb;
    rt_size_t len;

    if ((dir == RT_NULL) || (dir[0] == '\0'))
    {
        goto exit_mkdir_p;
    }

    len = rt_strlen(dir);
    tmp = rt_strdup(dir);
    if (tmp == RT_NULL)
    {
        ret = -RT_ENOMEM;
        goto exit_mkdir_p;
    }

    if ((len > 1U) && (tmp[len - 1U] == '/'))
    {
        tmp[len - 1U] = '\0';
        len--;
    }

    if (stat(tmp, &sb) == 0)
    {
        if (S_ISDIR(sb.st_mode))
        {
            ret = RT_EOK;
            goto exit_mkdir_p;
        }
    }

    for (p = tmp + 1; (rt_size_t)(p - tmp) <= len; p++)
    {
        if ((*p == '/') || ((rt_size_t)(p - tmp) == len))
        {
            *p = '\0';

            if (stat(tmp, &sb) != 0)
            {
                if (mkdir(tmp, mode) < 0)
                {
                    goto exit_mkdir_p;
                }
            }
            else if (!S_ISDIR(sb.st_mode))
            {
                goto exit_mkdir_p;
            }
            if ((rt_size_t)(p - tmp) != len)
            {
                *p = '/';
            }
        }
    }

    ret = RT_EOK;

exit_mkdir_p:
    if (tmp != RT_NULL)
    {
        rt_free(tmp);
    }

    return ret;
}

static int filesystem_init(void)
{
    rt_err_t result = RT_EOK;

    if (rt_device_find(RAMDISK_NAME) == RT_NULL)
    {
        LOG_E("cannot find %s device", RAMDISK_NAME);
        return -RT_ERROR;
    }

    if (dfs_mkfs("elm", RAMDISK_NAME) != 0)
    {
        LOG_E("Failed to format %s", RAMDISK_NAME);
        return -RT_ERROR;
    }

    if (dfs_mount(RAMDISK_NAME, MOUNT_POINT_RAMDISK0, "elm", 0, RT_NULL) == 0)
    {
        LOG_I("ramdisk mounted on \"%s\".", MOUNT_POINT_RAMDISK0);

        mkdir_p("/mnt", 0777);
        mkdir_p("/cache", 0777);
        mkdir_p("/download", 0777);
        mkdir_p("/mnt/ram_usbd", 0777);
        mkdir_p("/mnt/filesystem", 0777);
        mkdir_p("/mnt/sd0", 0777);
        mkdir_p("/mnt/sd0p0", 0777);
        mkdir_p("/mnt/sd0p1", 0777);
        mkdir_p("/mnt/udisk", 0777);
    }
    else
    {
        LOG_E("Failed to mount %s", RAMDISK_NAME);
        result = -RT_ERROR;
    }

    return result;
}
INIT_ENV_EXPORT(filesystem_init);
#endif

#endif /* defined(RT_USING_DFS) */
