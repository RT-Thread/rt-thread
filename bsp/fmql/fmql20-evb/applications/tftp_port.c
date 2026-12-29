/*
 * TFTP server for FMQL20 BSP (adapts lwIP tftp_server to RT-Thread DFS)
 *
 * 用法：
 *   msh /> tftp_server           启动 TFTP 服务器（端口 69）
 *   PC: tftp -i 192.168.75.11 put app.bin
 *       tftp -i 192.168.75.11 get app.bin
 * 文件读写使用 DFS 当前工作目录（默认 /，即 RAMFS）。
 */
#include <rtthread.h>
#include <dfs_posix.h>
#include <lwip/apps/tftp_server.h>

static struct tftp_context ctx;

static void *tftp_open(const char *fname, const char *mode, rt_uint8_t write)
{
    int fd = -1;

    if (rt_strcmp(mode, "octet") == 0)
    {
        if (write)
        {
            fd = open(fname, O_WRONLY | O_CREAT | O_TRUNC, 0);
        }
        else
        {
            fd = open(fname, O_RDONLY, 0);
        }
    }
    else
    {
        rt_kprintf("tftp: only octet mode is supported (%s)\n", mode);
    }

    return (void *)fd;
}

static int tftp_write(void *handle, struct pbuf *p)
{
    int fd = (int)handle;

    return write(fd, p->payload, p->len);
}

static void tftp_server(int argc, char **argv)
{
    ctx.open  = tftp_open;
    ctx.close = (void (*)(void *))close;
    ctx.read  = (int (*)(void *, void *, int))read;
    ctx.write = tftp_write;

    if (tftp_init(&ctx) == ERR_OK)
    {
        rt_kprintf("TFTP server started on port 69, root=/\n");
    }
    else
    {
        rt_kprintf("TFTP server start failed\n");
    }
}
MSH_CMD_EXPORT(tftp_server, start tftp server on port 69);
