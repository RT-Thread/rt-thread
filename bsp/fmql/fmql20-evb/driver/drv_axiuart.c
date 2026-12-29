/*
 * FMQL20 PL 侧带 FIFO 的 AXI UART 驱动（RT-Thread serial v1）
 *
 * 寄存器映射（基地址默认 0x43C00200，由 PL 逻辑决定）：
 *   0x00  WO  波特率分频：写入 100000000 / baud_rate
 *   0x04  WO  校验：0=NONE，1=EVEN，2=ODD
 *   0x0C  RO  接收 FIFO 中当前字节数
 *   0x10  RO  读取接收数据（每读一次取走 1 字节）
 *   0x20  WO  发送数据（写 1 字节）
 *
 * 设计说明：
 *   1. PL 侧未提供中断线（或未接入 PS 的 F2P），因此接收采用「轮询线程」：
 *      每 BSP_AXIUART_POLL_MS 毫秒读一次 0x0C，把字节搬进软件环形缓冲，
 *      再通过 rt_hw_serial_isr(RT_SERIAL_EVENT_RX_IND) 通知框架。
 *   2. 发送直接写 0x20，不做流控（寄存器表未提供 TX 满标志）；
 *      控制台输出量小，实测足够；大流量发送需 PL 侧补状态位。
 *   3. 环形缓冲 + 软件取字节，避免依赖"读 0x10 后 0x0C 是否自动递减"的硬件细节。
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>

#include "board.h"
#include "drv_axiuart.h"

#ifdef BSP_USING_AXIUART

#ifndef BSP_AXIUART_BASE
#define BSP_AXIUART_BASE        0x43C00200UL
#endif
#ifndef BSP_AXIUART_CLK
#define BSP_AXIUART_CLK         100000000UL
#endif
#ifndef BSP_AXIUART_POLL_MS
#define BSP_AXIUART_POLL_MS     5
#endif
#ifndef BSP_AXIUART_RB_SIZE
#define BSP_AXIUART_RB_SIZE     256
#endif

#define AXIUART_REG_BAUD        0x00
#define AXIUART_REG_PARITY      0x04
#define AXIUART_REG_RXCNT       0x0C
#define AXIUART_REG_RXDATA      0x10
#define AXIUART_REG_TXDATA      0x20

#define AXIUART_PARITY_NONE     0
#define AXIUART_PARITY_EVEN     1
#define AXIUART_PARITY_ODD      2

struct fmql_axiuart
{
    struct rt_serial_device serial;
    rt_ubase_t base;
    rt_uint32_t clk;
    rt_uint32_t div;                 /* 已写入的波特率分频（该寄存器只写，读回恒为 0） */
    volatile rt_bool_t rx_on;

    rt_uint8_t rb[BSP_AXIUART_RB_SIZE];
    volatile rt_uint16_t rb_head;    /* 写入位置（轮询线程） */
    volatile rt_uint16_t rb_tail;    /* 读出位置（getc）   */
};

static struct fmql_axiuart g_axiuart =
{
    .base  = BSP_AXIUART_BASE,
    .clk   = BSP_AXIUART_CLK,
    .rx_on = RT_TRUE,
};

rt_inline void axiuart_wr(rt_ubase_t base, rt_uint32_t reg, rt_uint32_t val)
{
    HWREG32(base + reg) = val;
}

rt_inline rt_uint32_t axiuart_rd(rt_ubase_t base, rt_uint32_t reg)
{
    return HWREG32(base + reg);
}

rt_inline rt_uint32_t axiuart_parity_map(rt_uint32_t parity)
{
    switch (parity)
    {
    case PARITY_EVEN: return AXIUART_PARITY_EVEN;
    case PARITY_ODD:  return AXIUART_PARITY_ODD;
    default:          return AXIUART_PARITY_NONE;
    }
}

/* ---------------- serial ops ---------------- */
static rt_err_t axiuart_configure(struct rt_serial_device *serial,
                                  struct serial_configure *cfg)
{
    struct fmql_axiuart *uart = (struct fmql_axiuart *)serial;
    rt_uint32_t div;

    RT_ASSERT(cfg != RT_NULL);

    if (cfg->baud_rate == 0)
    {
        return -RT_EINVAL;
    }

    div = uart->clk / cfg->baud_rate;
    if (div == 0)
    {
        div = 1;
    }

    uart->div = div;
    axiuart_wr(uart->base, AXIUART_REG_BAUD, div);
    axiuart_wr(uart->base, AXIUART_REG_PARITY, axiuart_parity_map(cfg->parity));

    return RT_EOK;
}

static rt_err_t axiuart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    struct fmql_axiuart *uart = (struct fmql_axiuart *)serial;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        uart->rx_on = RT_FALSE;
        break;

    case RT_DEVICE_CTRL_SET_INT:
        uart->rx_on = RT_TRUE;
        break;

    case RT_DEVICE_CTRL_CONFIG:
        if (arg != RT_NULL)
        {
            axiuart_configure(serial, (struct serial_configure *)arg);
        }
        break;

    default:
        break;
    }

    return RT_EOK;
}

static int axiuart_putc(struct rt_serial_device *serial, char c)
{
    struct fmql_axiuart *uart = (struct fmql_axiuart *)serial;

    axiuart_wr(uart->base, AXIUART_REG_TXDATA, (rt_uint8_t)c);

    return 1;
}

static int axiuart_getc(struct rt_serial_device *serial)
{
    struct fmql_axiuart *uart = (struct fmql_axiuart *)serial;
    rt_uint16_t tail = uart->rb_tail;

    if (tail == uart->rb_head)
    {
        return -1;
    }

    uart->rb_tail = (rt_uint16_t)((tail + 1) % BSP_AXIUART_RB_SIZE);

    return uart->rb[tail];
}

static const struct rt_uart_ops axiuart_ops =
{
    .configure    = axiuart_configure,
    .control      = axiuart_control,
    .putc         = axiuart_putc,
    .getc         = axiuart_getc,
    .dma_transmit = RT_NULL,
};

/* ---------------- 接收轮询线程 ---------------- */
static void axiuart_rx_poll(void)
{
    struct fmql_axiuart *uart = &g_axiuart;
    rt_uint32_t n, i;
    rt_bool_t got = RT_FALSE;

    n = axiuart_rd(uart->base, AXIUART_REG_RXCNT);
    if (n > BSP_AXIUART_RB_SIZE)
    {
        n = BSP_AXIUART_RB_SIZE;      /* 一次最多搬一圈，防止异常值 */
    }

    for (i = 0; i < n; i++)
    {
        rt_uint16_t next = (rt_uint16_t)((uart->rb_head + 1) % BSP_AXIUART_RB_SIZE);
        rt_uint8_t byte;

        if (next == uart->rb_tail)
        {
            break;                     /* 软件缓冲满，丢弃剩余（控制台场景可接受） */
        }

        byte = (rt_uint8_t)(axiuart_rd(uart->base, AXIUART_REG_RXDATA) & 0xFF);
        uart->rb[uart->rb_head] = byte;
        uart->rb_head = next;
        got = RT_TRUE;
    }

    /* 设备未 open（或未以 INT_RX 打开）时 serial_rx 还是 NULL，
     * 此时调用 rt_hw_serial_isr 会触发 (rx_fifo != RT_NULL) 断言。
     * 控制台/msh 打开设备后框架会分配 rx fifo，这里再通知即可。 */
    if (got && uart->rx_on && uart->serial.serial_rx != RT_NULL)
    {
        rt_hw_serial_isr(&uart->serial, RT_SERIAL_EVENT_RX_IND);
    }
}

static void axiuart_rx_thread(void *param)
{
    while (1)
    {
        if (g_axiuart.rx_on)
        {
            axiuart_rx_poll();
        }
        rt_thread_mdelay(BSP_AXIUART_POLL_MS);
    }
}

static int axiuart_start(void)
{
    rt_thread_t tid = rt_thread_create("axiuart", axiuart_rx_thread, RT_NULL,
                                       2048, 5, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }
    else
    {
        rt_kprintf("[axiuart] create rx thread failed\n");
    }

    rt_kprintf("[axiuart] base=0x%08x clk=%u baud=%u div=%u\n",
               (rt_uint32_t)g_axiuart.base, g_axiuart.clk,
               g_axiuart.serial.config.baud_rate, g_axiuart.div);

    return 0;
}
INIT_COMPONENT_EXPORT(axiuart_start);

/* ---------------- 初始化 ---------------- */
void rt_hw_axiuart_init(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    config.baud_rate = BAUD_RATE_115200;
    config.parity    = PARITY_NONE;

    g_axiuart.serial.ops    = &axiuart_ops;
    g_axiuart.serial.config = config;

    rt_hw_serial_register(&g_axiuart.serial, BSP_AXIUART_NAME,
                          RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX,
                          &g_axiuart);

    axiuart_configure(&g_axiuart.serial, &g_axiuart.serial.config);

    /* 注意：此函数在 rt_console_set_device() 之前调用，不能 rt_kprintf */
}

/* ---------------- msh 调试命令 ---------------- */
static int axiuart(int argc, char **argv)
{
    rt_uint32_t cnt = axiuart_rd(g_axiuart.base, AXIUART_REG_RXCNT);

    rt_kprintf("base    : 0x%08x\n", (rt_uint32_t)g_axiuart.base);
    rt_kprintf("clk     : %u Hz\n", g_axiuart.clk);
    rt_kprintf("baud    : %u (div=%u)\n", g_axiuart.serial.config.baud_rate,
               g_axiuart.div);
    rt_kprintf("parity  : %u\n", axiuart_rd(g_axiuart.base, AXIUART_REG_PARITY));
    rt_kprintf("hw rxcnt: %u\n", cnt);
    rt_kprintf("sw ring : head=%u tail=%u\n", g_axiuart.rb_head, g_axiuart.rb_tail);
    rt_kprintf("rx_on   : %d\n", g_axiuart.rx_on);

    return 0;
}
MSH_CMD_EXPORT(axiuart, show AXI UART status: axiuart);

#endif /* BSP_USING_AXIUART */
