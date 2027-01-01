/*
 * lwIP TFTP server filesystem callbacks for the FMQL20-EVB BSP.
 *
 * The protocol implementation is the upstream lwIP TFTP server.  These
 * adapters translate its POSIX-like callbacks to RT-Thread DFS without
 * casting libc functions to incompatible function-pointer types.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rtthread.h>
#include <dfs_posix.h>
#include <string.h>
#include <limits.h>
#include <lwip/apps/tftp_server.h>

#ifdef BSP_USING_TFTP_SERVER

/* lwIP keeps the pointer passed to tftp_init(), so the callbacks must stay valid. */
static struct tftp_context tftp_ctx;

/* fd 0 is valid, so store fd + 1 and reserve NULL for a failed open. */
static void *tftp_to_handle(int fd)
{
    return (void *)(rt_ubase_t)(fd + 1);
}

static int tftp_to_fd(void *handle)
{
    return (int)((rt_ubase_t)handle - 1);
}

static void *tftp_open(const char *fname, const char *mode, u8_t write)
{
    int fd;

    if (fname == RT_NULL || mode == RT_NULL || strcmp(mode, "octet") != 0)
    {
        return RT_NULL;
    }

    if (write)
    {
        fd = open(fname, O_WRONLY | O_CREAT | O_TRUNC, 0);
    }
    else
    {
        fd = open(fname, O_RDONLY, 0);
    }

    return (fd < 0) ? RT_NULL : tftp_to_handle(fd);
}

static void tftp_close(void *handle)
{
    if (handle != RT_NULL)
    {
        close(tftp_to_fd(handle));
    }
}

static int tftp_read(void *handle, void *buf, int bytes)
{
    ssize_t got;

    if (handle == RT_NULL || buf == RT_NULL || bytes < 0)
    {
        return -1;
    }

    got = read(tftp_to_fd(handle), buf, (rt_size_t)bytes);
    if (got < 0 || got > INT_MAX)
    {
        return -1;
    }
    return (int)got;
}

static int tftp_write(void *handle, struct pbuf *p)
{
    struct pbuf *q;
    int fd;

    if (handle == RT_NULL || p == RT_NULL)
    {
        return -1;
    }
    fd = tftp_to_fd(handle);

    /* lwIP may hand over a chain and the filesystem may accept a short write. */
    for (q = p; q != RT_NULL; q = q->next)
    {
        rt_size_t sent = 0;

        while (sent < q->len)
        {
            ssize_t n = write(fd, (const rt_uint8_t *)q->payload + sent,
                              q->len - sent);
            if (n <= 0)
            {
                return -1;
            }
            sent += (rt_size_t)n;
        }
    }
    return (int)p->tot_len;
}

static int tftp_server(void)
{
    err_t err;

    rt_memset(&tftp_ctx, 0, sizeof(tftp_ctx));
    tftp_ctx.open  = tftp_open;
    tftp_ctx.close = tftp_close;
    tftp_ctx.read  = tftp_read;
    tftp_ctx.write = tftp_write;

    err = tftp_init(&tftp_ctx);
    if (err != ERR_OK)
    {
        rt_kprintf("[tftp] init failed: %d\n", err);
        return -1;
    }
    rt_kprintf("[tftp] server started, octet mode only\n");
    return 0;
}
INIT_APP_EXPORT(tftp_server);

#endif /* BSP_USING_TFTP_SERVER */
