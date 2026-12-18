/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtthread.h>

#undef LOG_TAG
#define LOG_TAG "mnt"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(RT_USING_DFS)
#include <dfs_fs.h>
#if defined(RT_USING_DFS_ROMFS)
#include <dfs_romfs.h>
#endif

#if defined(RT_USING_FAL)
#include <fal.h>
#endif

#if defined(RT_USING_DFS_ROMFS)
static const rt_uint8_t _romfs_readme_txt[] =
    "RT-Thread ROMFS root.\r\n"
    "Writable paths are mounted separately on /sd0, /udisk, and /sf.\r\n";

static const struct romfs_dirent _romfs_root_dirent[] = {
    { ROMFS_DIRENT_DIR, "sd0", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "udisk", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "sf", RT_NULL, 0 },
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

#if defined(RT_USING_DFS_ROMFS) || (defined(RT_USING_FAL) && defined(FAL_USING_SFUD_PORT) && defined(BOARD_USING_QSPI_FLASH))
#define PARTITION_NAME_FILESYSTEM "filesystem"
#if defined(RT_USING_DFS_ROMFS)
#define MOUNT_POINT_SPIFLASH0 "/sf"
#else
#define MOUNT_POINT_SPIFLASH0 "/"
#endif

static int filesystem_init(void)
{
    rt_err_t result = RT_EOK;

#if defined(RT_USING_FAL)
    extern int fal_init_check(void);
    if (!fal_init_check())
    {
        if (fal_init() < 0)
        {
            LOG_E("FAL init failed.");
        }
    }
#endif

#if defined(RT_USING_DFS_ROMFS)
    if (dfs_filesystem_lookup("/") == RT_NULL)
    {
        if (dfs_mount(RT_NULL, "/", "rom", 0, (const void *)&romfs_root) != 0)
        {
            LOG_E("failed to mount romfs on \"/\"");
            return -RT_ERROR;
        }
        LOG_I("romfs mounted on \"/\".");
    }
#endif

#if defined(RT_USING_FAL) && defined(FAL_USING_SFUD_PORT) && defined(BOARD_USING_QSPI_FLASH)
    if (rt_device_find(FAL_USING_NOR_FLASH_DEV_NAME) != RT_NULL)
    {
        struct rt_device *nor_flash = fal_blk_device_create(PARTITION_NAME_FILESYSTEM);
        if (nor_flash == RT_NULL)
        {
            LOG_E("Failed to create block device for %s.", PARTITION_NAME_FILESYSTEM);
            result = -RT_ERROR;
        }
        else if (dfs_mount(nor_flash->parent.name, MOUNT_POINT_SPIFLASH0, "elm", 0, RT_NULL) != 0)
        {
            LOG_E("Failed to mount elm on %s.", MOUNT_POINT_SPIFLASH0);
            LOG_E("Try to execute 'mkfs -t elm %s' first, then reboot.", PARTITION_NAME_FILESYSTEM);
            result = -RT_ERROR;
        }
        else
        {
            LOG_I("mount %s with elmfat type: ok", PARTITION_NAME_FILESYSTEM);
        }
    }
    else
    {
        LOG_W("QSPI Flash device '%s' not found; skip mounting %s.", FAL_USING_NOR_FLASH_DEV_NAME, MOUNT_POINT_SPIFLASH0);
    }
#endif

    return result;
}
INIT_ENV_EXPORT(filesystem_init);
#endif

#endif /* defined(RT_USING_DFS) */
