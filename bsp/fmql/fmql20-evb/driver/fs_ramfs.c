/*
 * 在 DDR 上创建 RAMFS 并挂载为根目录 "/"
 *
 * DDR 可用范围 0x00100000 ~ 0x3FFFFFFF；这里固定使用 0x0F200000 起的 8 MB：
 *   0x0F000000 ~ 0x0F100000  GMAC DMA 非缓存池（drv_gem.c 使用）
 *   0x0F200000 ~ 0x0FA00000  RAMFS（本文件使用，NORMAL 可缓存）
 */
#include <rtthread.h>
#include <dfs_fs.h>
#include <dfs_ramfs.h>

#define RAMFS_BASE      0x0F200000UL
#define RAMFS_SIZE      (8UL * 1024 * 1024)

static int fs_ramfs_init(void)
{
    struct dfs_ramfs *ramfs;

    ramfs = dfs_ramfs_create((rt_uint8_t *)RAMFS_BASE, RAMFS_SIZE);
    if (ramfs == RT_NULL)
    {
        rt_kprintf("[fs] create ramfs failed\n");
        return -1;
    }

    if (dfs_mount(RT_NULL, "/", "ram", 0, ramfs) != 0)
    {
        rt_kprintf("[fs] mount ramfs at / failed\n");
        return -1;
    }

    rt_kprintf("[fs] ramfs mounted at / (base=0x%08x, %u MB)\n",
               (rt_uint32_t)RAMFS_BASE, (rt_uint32_t)(RAMFS_SIZE / 1024 / 1024));
    return 0;
}
INIT_ENV_EXPORT(fs_ramfs_init);
