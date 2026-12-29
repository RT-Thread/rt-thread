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
#if defined(RT_USING_DFS_RAMFS)
#include "dfs_ramfs.h"
#if defined(BOARD_USING_EXTERNAL_HYPERRAM)
#include "NuMicro.h"
#endif
#endif
#if defined(RT_USING_DFS_ROMFS)
#include <dfs_romfs.h>
#endif

#if defined(RT_USING_FAL)
#include <fal.h>
#endif

#if defined(RT_USING_DFS_ROMFS)
static const rt_uint8_t _romfs_readme_txt[] =
    "RT-Thread ROMFS root.\r\n"
    "Writable paths are mounted separately on /sd0, /udisk, /sf, and /hyperram.\r\n";

static const struct romfs_dirent _romfs_root_dirent[] = {
    { ROMFS_DIRENT_DIR, "sd0", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "udisk", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "sf", RT_NULL, 0 },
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
    { RT_NULL, "/", "rom", 0, (const void *)&romfs_root },
#if defined(BSP_USING_SDH0)
    { "sd0", "/sd0", "elm", 0, RT_NULL },
#endif
#else
#if defined(BSP_USING_SDH0)
    { "sd0", "/", "elm", 0, RT_NULL },
#endif
#endif
    { RT_NULL },
};
#endif

#if defined(RT_USING_DFS_RAMFS) && defined(BOARD_USING_EXTERNAL_HYPERRAM)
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

#if defined(RT_USING_DFS_ROMFS) || (defined(RT_USING_DFS_RAMFS) && defined(BOARD_USING_EXTERNAL_HYPERRAM))
/* Initialize the filesystem */
static int filesystem_init(void)
{
    rt_err_t result = RT_EOK;

#if defined(RT_USING_FAL)
    extern int fal_init_check(void);
    if (!fal_init_check())
    {
        fal_init();
    }
#endif

#if defined(RT_USING_DFS_ROMFS)
    if (dfs_filesystem_lookup("/") == RT_NULL)
    {
        if (dfs_mount(RT_NULL, "/", "rom", 0, (const void *)&romfs_root) != 0)
        {
            LOG_E("failed to mount romfs on \"/\"");
            result = -RT_ERROR;
            goto exit_filesystem_init;
        }
        LOG_I("romfs mounted on \"/\".");
    }

#if defined(RT_USING_FAL) && defined(FAL_USING_SFUD_PORT) && defined(BOARD_USING_QSPI_FLASH)
    if (rt_device_find(FAL_USING_NOR_FLASH_DEV_NAME) != RT_NULL)
    {
        struct rt_device *spi_flash = fal_blk_device_create("sf");

        if (spi_flash == RT_NULL)
        {
            LOG_E("Failed to create block device for sf.");
        }
        else if (dfs_mount(spi_flash->parent.name, "/sf", "elm", 0, RT_NULL) != 0)
        {
            LOG_E("Failed to mount elm on /sf.");
            LOG_E("Try to execute 'mkfs -t elm %s' first, then reboot.", "sf");
        }
        else
        {
            LOG_I("mount %s with elmfat type: ok", "sf");
        }
    }
    else
    {
        LOG_W("QSPI Flash device '%s' not found; skip mounting /sf.", FAL_USING_NOR_FLASH_DEV_NAME);
    }
#endif
#endif

#if defined(RT_USING_DFS_RAMFS) && defined(BOARD_USING_EXTERNAL_HYPERRAM)
    {
        rt_uint8_t *pool = (rt_uint8_t *)HYPERRAM_BASE;
        rt_size_t hyperram_size = BOARD_USING_HYPERRAM_SIZE;
#if defined(RT_USING_DFS_ROMFS)
        const char *hyperram_mnt = "/hyperram";
#else
        const char *hyperram_mnt = "/";
#endif

        result = mount_ramfs(hyperram_mnt, pool, hyperram_size);
        if (result != RT_EOK)
        {
            goto exit_filesystem_init;
        }
    }
#endif

exit_filesystem_init:

    return result;
}
INIT_ENV_EXPORT(filesystem_init);
#endif

#endif /* defined(RT_USING_DFS) */
