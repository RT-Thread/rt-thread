/*
 * TCP 服务示例（lwIP netconn，端口 5000）
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rtthread.h>
#include <rtdevice.h>

#ifdef RT_USING_LWIP

#include <lwip/api.h>
#include <lwip/ip_addr.h>

#define NET_SRV_PORT        5000
#define NET_SRV_PRIORITY    12
#define NET_SRV_STACK       4096

static volatile rt_bool_t g_srv_run = RT_FALSE;
static rt_thread_t g_srv_tid = RT_NULL;

static void net_server_thread(void *param)
{
    struct netconn *srv = netconn_new(NETCONN_TCP);

    if (srv == RT_NULL)
    {
        rt_kprintf("[net] netconn_new failed\n");
        g_srv_run = RT_FALSE;
        g_srv_tid = RT_NULL;
        return;
    }

    netconn_set_recvtimeout(srv, 1000);

    if (netconn_bind(srv, IP_ADDR_ANY, NET_SRV_PORT) != ERR_OK)
    {
        rt_kprintf("[net] bind %d failed\n", NET_SRV_PORT);
        netconn_delete(srv);
        g_srv_run = RT_FALSE;
        g_srv_tid = RT_NULL;
        return;
    }

    netconn_listen(srv);
    rt_kprintf("[net] listening on %d\n", NET_SRV_PORT);

    while (g_srv_run)
    {
        struct netconn *cli = RT_NULL;

        if (netconn_accept(srv, &cli) != ERR_OK || cli == RT_NULL)
        {
            continue;
        }

        rt_kprintf("[net] client connected\n");
        netconn_set_recvtimeout(cli, 500);

        while (g_srv_run)
        {
            struct netbuf *buf = RT_NULL;
            char tx[64];
            int n;

            if (netconn_recv(cli, &buf) == ERR_OK && buf != RT_NULL)
            {
                void *data;
                u16_t len;

                netbuf_data(buf, &data, &len);
                if (len > 0 && len < 64)
                {
                    char cmd[64];

                    rt_memcpy(cmd, data, len);
                    cmd[len] = '\0';
                    rt_kprintf("[net] recv: %s", cmd);

                    if (!rt_strncmp(cmd, "set ", 4))
                    {
                        netconn_write(cli, "ok\r\n", 4, NETCONN_COPY);
                    }
                    else if (!rt_strncmp(cmd, "stat", 4))
                    {
                        netconn_write(cli, "status: running\r\n", 17, NETCONN_COPY);
                    }
                    else
                    {
                        netconn_write(cli, "unknown\r\n", 9, NETCONN_COPY);
                    }
                }
                netbuf_delete(buf);
            }

            {
                rt_size_t total = 0, used = 0, max_used = 0;
                rt_memory_info(&total, &used, &max_used);
                n = rt_snprintf(tx, sizeof(tx),
                                "FMQL20 RT-Thread tick=%u heap_free=%u\r\n",
                                (rt_uint32_t)rt_tick_get(),
                                (rt_uint32_t)(total - used));
            }
            if (netconn_write(cli, tx, n, NETCONN_COPY) != ERR_OK)
            {
                break;
            }

            rt_thread_mdelay(500);
        }

        netconn_close(cli);
        netconn_delete(cli);
        rt_kprintf("[net] client disconnected\n");
    }

    netconn_close(srv);
    netconn_delete(srv);
    g_srv_tid = RT_NULL;
}

static int netsrv(int argc, char **argv)
{
    if (argc < 2)
    {
        rt_kprintf("usage: netsrv start|stop\n");
        return 0;
    }

    if (!rt_strcmp(argv[1], "start"))
    {
        if (g_srv_tid == RT_NULL)
        {
            g_srv_run = RT_TRUE;
            g_srv_tid = rt_thread_create("netsrv", net_server_thread, RT_NULL,
                                         NET_SRV_STACK, NET_SRV_PRIORITY, 10);
            if (g_srv_tid == RT_NULL)
            {
                rt_kprintf("create netsrv failed\n");
                g_srv_run = RT_FALSE;
                return -1;
            }
            rt_thread_startup(g_srv_tid);
        }
        rt_kprintf("netsrv started\n");
    }
    else if (!rt_strcmp(argv[1], "stop"))
    {
        g_srv_run = RT_FALSE;
        rt_kprintf("netsrv stopping...\n");
    }

    return 0;
}
MSH_CMD_EXPORT(netsrv, tcp server demo: netsrv start|stop);

#endif /* RT_USING_LWIP */
