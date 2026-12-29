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

#if defined(RT_USING_DFS_ROMFS)
static const rt_uint8_t _romfs_readme_txt[] =
    "RT-Thread ROMFS root.\r\n"
    "Writable paths are mounted separately on /sd0 and /udisk.\r\n";

static const struct romfs_dirent _romfs_root_dirent[] = {
    { ROMFS_DIRENT_DIR, "sd0", RT_NULL, 0 },
    { ROMFS_DIRENT_DIR, "udisk", RT_NULL, 0 },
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

#if defined(RT_USING_DFS_ROMFS)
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

    return RT_EOK;
}
INIT_ENV_EXPORT(filesystem_init);
#endif

#endif /* defined(RT_USING_DFS) */
