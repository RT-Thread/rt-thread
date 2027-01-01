/*
 * FMQL20 GMAC0 驱动（Cadence GEM，lwIP eth_device）
 *
 * 与裸机 LwIP 工程（FM_QL_bsp/gmacps_v2_0）对齐的关键点：
 *   1. 寄存器是 Cadence GEM 布局：MCR 0x00 / MFF 0x04 / GAR 0x10 / GDR 0x14 /
 *      MII_STS 0xD8，DMA 在 +0x1000（BMR 0x00 / TPD 0x04 / RDLA 0x0C / TDLA 0x10 /
 *      SR 0x14 / OMR 0x18）；
 *   2. DMA 描述符是 4 个字（RDES0/RDES1/BUF1/BUF2），字段按大端存放；
 *   3. MDIO 用 GAR 的 PA[15:11]/GR[10:6]/CR[5:2]/GB[0]/GW[1]，不是 Zynq 的 MAN 布局；
 *   4. PHY 复位脚由 BSP_GEM0_PHY_RESET_PIN 指定，不操作其他 GPIO；
 *   5. 链路/速度/双工从 GMAC_MII_STS 读取，再回写 MCR。
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <rthw.h>
#include <rtthread.h>
#include <rtdevice.h>
#include <netif/ethernetif.h>

#include "board.h"
#include "drv_gem.h"

#ifdef BSP_USING_GEM0

#define GEM_MCR          0x000
#define GEM_MFF          0x004
#define GEM_GAR          0x010
#define GEM_GDR          0x014
#define GEM_MII_STS      0x0D8
#define GEM_MAR0_LO      0x040
#define GEM_MAR0_HI      0x044

#define GEM_DMA          0x1000
#define DMA_BMR          0x00
#define DMA_TPD          0x04
#define DMA_RDLA         0x0C
#define DMA_TDLA         0x10
#define DMA_OMR          0x18

#define MCR_RE           (1u << 2)
#define MCR_TE           (1u << 3)
#define MCR_ACS          (1u << 7)
#define MCR_DM           (1u << 11)
#define MCR_FES          (1u << 14)
#define MCR_PS           (1u << 15)

#define MFF_PM           (1u << 4)

#define MII_LNKSTS       (1u << 3)
#define MII_LNKSPEED     (3u << 1)
#define MII_LNKMOD       (1u << 0)

#define OMR_SR           (1u << 1)
#define OMR_OSF          (1u << 2)
#define OMR_RFA_2K       (1u << 9)
#define OMR_RFD_2K       (1u << 11)
#define OMR_ST           (1u << 13)
#define OMR_TSF          (1u << 21)
#define OMR_RSF          (1u << 25)

#define RDES0_OWN        (1u << 31)
#define RDES0_FL         (0x3FFFu << 16)
#define RDES0_FS         (1u << 9)
#define RDES0_LS         (1u << 8)
#define RDES1_RER        (1u << 25)

#define TDES0_OWN        (1u << 31)
#define TDES1_IC         (1u << 31)
#define TDES1_LS         (1u << 30)
#define TDES1_FS         (1u << 29)
#define TDES1_TER        (1u << 25)

#define GEM_RX_DESC_NUM  16
#define GEM_TX_DESC_NUM  8
#define GEM_BUF_SIZE     1600

#define BE(x)            ((rt_uint32_t)(x))   /* 该 IP 描述符为小端（IAR 定义了 __LITTLE_ENDIAN__，裸机并未交换） */
#define DSB()            __asm volatile ("dsb" ::: "memory")

struct gem_desc
{
    volatile rt_uint32_t d0;
    volatile rt_uint32_t d1;
    volatile rt_uint32_t b1;
    volatile rt_uint32_t b2;
};

struct fmql_gem
{
    struct eth_device parent;
    rt_ubase_t base;
    int irq;
    int phy_addr;
    struct gem_desc *rx_desc;
    struct gem_desc *tx_desc;
    rt_uint8_t *rx_buf;
    rt_uint8_t *tx_buf;
    rt_uint32_t rx_idx;
    rt_uint32_t tx_idx;
    rt_bool_t link_up;
    rt_uint32_t speed;
    rt_bool_t full_duplex;
    rt_uint32_t txclk_base;
    rt_uint32_t txclk_current;

    rt_uint32_t tx_ok;
    rt_uint32_t tx_timeout;
    rt_uint32_t rx_ok;
    rt_uint32_t rx_drop;
    rt_uint32_t dma_sr;
};

static struct fmql_gem gem0;
static rt_uint8_t gem_mac[6] = { 0x5a, 0x01, 0x02, 0x03, 0x04, 0x05 };

rt_inline void gem_wr(struct fmql_gem *gem, rt_uint32_t reg, rt_uint32_t val)
{
    HWREG32(gem->base + reg) = val;
}

rt_inline rt_uint32_t gem_rd(struct fmql_gem *gem, rt_uint32_t reg)
{
    return HWREG32(gem->base + reg);
}

static void gem_phy_hw_reset(void)
{
#if BSP_GEM0_PHY_RESET_PIN >= 0
    /* Set the latch high before enabling output; leave every other pin alone. */
    rt_pin_write(BSP_GEM0_PHY_RESET_PIN, PIN_HIGH);
    rt_pin_mode(BSP_GEM0_PHY_RESET_PIN, PIN_MODE_OUTPUT);
    rt_thread_mdelay(10);
    rt_pin_write(BSP_GEM0_PHY_RESET_PIN, PIN_LOW);
    rt_thread_mdelay(200);
    rt_pin_write(BSP_GEM0_PHY_RESET_PIN, PIN_HIGH);
    rt_thread_mdelay(10);
#endif
}

/* ---------------- MDIO（Cadence GEM GAR/GDR） ---------------- */
#define GAR_GB        (1u)
#define GAR_GW        (1u << 1)
#define MDIO_CSR_CLK  5

static rt_bool_t gem_mdio_wait_idle(struct fmql_gem *gem)
{
    rt_uint32_t timeout = 10000;

    while ((gem_rd(gem, GEM_GAR) & GAR_GB) && --timeout)
    {
        rt_thread_mdelay(1);
    }
    return timeout != 0;
}

static rt_uint16_t gem_mdio_read(struct fmql_gem *gem, rt_uint8_t phy, rt_uint8_t reg)
{
    if (!gem_mdio_wait_idle(gem))
    {
        return 0xFFFF;
    }
    gem_wr(gem, GEM_GAR, ((rt_uint32_t)phy << 11) | ((rt_uint32_t)reg << 6) |
                         (MDIO_CSR_CLK << 2) | GAR_GB);
    if (!gem_mdio_wait_idle(gem))
    {
        return 0xFFFF;
    }
    return (rt_uint16_t)(gem_rd(gem, GEM_GDR) & 0xFFFF);
}

static void gem_mdio_write(struct fmql_gem *gem, rt_uint8_t phy, rt_uint8_t reg, rt_uint16_t val)
{
    if (!gem_mdio_wait_idle(gem))
    {
        return;
    }
    gem_wr(gem, GEM_GDR, val);
    gem_wr(gem, GEM_GAR, ((rt_uint32_t)phy << 11) | ((rt_uint32_t)reg << 6) |
                         (MDIO_CSR_CLK << 2) | GAR_GB | GAR_GW);
    (void)gem_mdio_wait_idle(gem);
}

/* ---------------- PHY ---------------- */
static int gem_phy_scan(struct fmql_gem *gem)
{
    int addr;

    for (addr = 0; addr < 32; addr++)
    {
        rt_uint16_t id1 = gem_mdio_read(gem, addr, 2);
        rt_uint16_t id2 = gem_mdio_read(gem, addr, 3);

        if ((id1 != 0xFFFF && id1 != 0x0000) || (id2 != 0xFFFF && id2 != 0x0000))
        {
            rt_kprintf("[gem] PHY at %d (id %04x:%04x)\n", addr, id1, id2);
            return addr;
        }
    }
    return -1;
}

/* 与裸机 Lwip 完全一致的最小 PHY 初始化：
 * 裸机虽然把 phy_device 写成 PHY_RTL8211，但板子上实际是 YT8521，
 * RTL8211 的页/扩展寄存器写法在 YT8521 上不生效；真正起作用的只有：
 *   GPIO 硬复位 -> BMCR 软复位 -> BMCR=0x0340 重启自协商(1000/full) -> 等 link
 * 之前我们额外写 YT8521 扩展 0xA001/0xA003，反而把 RGMII 时序改坏，这里去掉。
 */
static void gem_phy_init(struct fmql_gem *gem)
{
    rt_uint16_t v;
    int timeout = 3000;

    /* 软复位 */
    gem_mdio_write(gem, gem->phy_addr, 0x00, 0x8000);
    do
    {
        v = gem_mdio_read(gem, gem->phy_addr, 0x00);
        if ((v & 0x8000) == 0)
        {
            break;
        }
        rt_thread_mdelay(1);
    } while (--timeout);

    /* 自协商广告：10/100（ANA）+ 1000BASE-T FD/HD（reg9），
     * 再写 BMCR=0x1340（AN enable + restart + 1000 + full）。
     * 注意 0x0340 不含 bit12（AN enable），会导致自协商被关闭、link 起不来。 */
    gem_mdio_write(gem, gem->phy_addr, 0x04, 0x1DE1);
    gem_mdio_write(gem, gem->phy_addr, 0x09, 0x0300);
    gem_mdio_write(gem, gem->phy_addr, 0x00, 0x1340);

    timeout = 3000;
    while (timeout--)
    {
        v = gem_mdio_read(gem, gem->phy_addr, 0x01);
        if (v & 0x0004)
        {
            rt_kprintf("[gem] PHY link up (BMCR=0x%04x)\n",
                       gem_mdio_read(gem, gem->phy_addr, 0x00));
            return;
        }
        rt_thread_mdelay(1);
    }
    rt_kprintf("[gem] PHY link timeout\n");
}

/*
 * GEM 发送时钟：1000M 使用 FSBL 留下的分频值，100M 乘 5，10M 乘 50。
 * 以 FSBL 值为基准计算，不能每次从已经改过的寄存器重新取基准。
 */
static rt_err_t gem_set_tx_clock(struct fmql_gem *gem, rt_uint32_t speed)
{
    volatile rt_uint32_t *slcr = (volatile rt_uint32_t *)FMQL20_SLCR_BASE;
    rt_uint32_t v, factor, target;

    if (speed == 1000)
    {
        factor = 1;
    }
    else if (speed == 100)
    {
        factor = 5;
    }
    else if (speed == 10)
    {
        factor = 50;
    }
    else
    {
        return -RT_EINVAL;
    }

    target = gem->txclk_base * factor;
    if (target == 0 || target > 0x3F)
    {
        return -RT_EINVAL;
    }
    if (target == gem->txclk_current)
    {
        return RT_EOK;
    }

    slcr[0x008 / 4] = 0xDF0D767B;
    v = slcr[0x268 / 4];
    v = (v & ~(0x3Fu << 9)) | (target << 9);
    slcr[0x268 / 4] = v;
    slcr[0x004 / 4] = 0xDF0D767B;
    gem->txclk_current = target;
    return RT_EOK;
}

static void gem_update_link(struct fmql_gem *gem)
{
    rt_uint32_t sts = gem_rd(gem, GEM_MII_STS);
    rt_uint32_t mcr, speed;
    rt_bool_t full_duplex;
    rt_bool_t up = (sts & MII_LNKSTS) ? RT_TRUE : RT_FALSE;

    if (!up)
    {
        if (gem->link_up)
        {
            mcr = gem_rd(gem, GEM_MCR);
            gem_wr(gem, GEM_MCR, mcr & ~(MCR_RE | MCR_TE | MCR_DM | MCR_FES | MCR_PS));
            DSB();
            if (gem_set_tx_clock(gem, 1000) != RT_EOK)
            {
                rt_kprintf("[gem] failed to restore TX clock\n");
            }
            gem->link_up = RT_FALSE;
            gem->speed = 0;
            gem->full_duplex = RT_FALSE;
            rt_kprintf("[gem] link down\n");
            eth_device_linkchange(&gem->parent, RT_FALSE);
        }
        return;
    }

    switch ((sts & MII_LNKSPEED) >> 1)
    {
    case 2:  speed = 1000; break;
    case 1:  speed = 100;  break;
    default: speed = 10;   break;
    }
    full_duplex = (sts & MII_LNKMOD) ? RT_TRUE : RT_FALSE;
    if (gem->link_up && gem->speed == speed && gem->full_duplex == full_duplex)
    {
        return;
    }

    /* 先停收发，按新速率调整 GEM 时钟，再重新配置 MCR */
    mcr = gem_rd(gem, GEM_MCR);
    gem_wr(gem, GEM_MCR, mcr & ~(MCR_RE | MCR_TE));
    DSB();
    if (gem_set_tx_clock(gem, speed) != RT_EOK)
    {
        gem->link_up = RT_FALSE;
        gem->speed = 0;
        gem->full_duplex = RT_FALSE;
        rt_kprintf("[gem] no valid TX clock divider for %uM (base=%u)\n",
                   speed, gem->txclk_base);
        eth_device_linkchange(&gem->parent, RT_FALSE);
        return;
    }

    mcr = gem_rd(gem, GEM_MCR);
    mcr &= ~(MCR_FES | MCR_PS | MCR_DM);
    if (speed == 100)
    {
        mcr |= MCR_FES | MCR_PS;
    }
    else if (speed == 10)
    {
        mcr |= MCR_PS;
    }
    if (full_duplex)
    {
        mcr |= MCR_DM;
    }
    mcr |= MCR_RE | MCR_TE | MCR_ACS;
    gem_wr(gem, GEM_MCR, mcr);
    gem->speed = speed;
    gem->full_duplex = full_duplex;

    if (!gem->link_up)
    {
        gem->link_up = RT_TRUE;
        rt_kprintf("[gem] link up: %uM %s duplex\n", gem->speed,
                   gem->full_duplex ? "full" : "half");
        eth_device_linkchange(&gem->parent, RT_TRUE);
    }
}

static void gem_dma_reset(struct fmql_gem *gem)
{
    rt_uint32_t t = 1000;

    gem_wr(gem, GEM_DMA + DMA_BMR, 1);
    while ((gem_rd(gem, GEM_DMA + DMA_BMR) & 1) && --t)
    {
        rt_thread_mdelay(1);
    }
}

static void gem_init_rx_desc(struct fmql_gem *gem)
{
    int i;

    for (i = 0; i < GEM_RX_DESC_NUM; i++)
    {
        gem->rx_desc[i].d0 = BE(RDES0_OWN);
        gem->rx_desc[i].d1 = BE(GEM_BUF_SIZE | (GEM_BUF_SIZE << 11) |
                                ((i == (GEM_RX_DESC_NUM - 1)) ? RDES1_RER : 0));
        gem->rx_desc[i].b1 = BE((rt_uint32_t)(gem->rx_buf + 2 * i * GEM_BUF_SIZE));
        gem->rx_desc[i].b2 = BE((rt_uint32_t)(gem->rx_buf + (2 * i + 1) * GEM_BUF_SIZE));
    }
}

static void gem_init_tx_desc(struct fmql_gem *gem)
{
    int i;

    for (i = 0; i < GEM_TX_DESC_NUM; i++)
    {
        gem->tx_desc[i].d0 = 0;
        gem->tx_desc[i].d1 = BE(GEM_BUF_SIZE | (GEM_BUF_SIZE << 11) |
                                ((i == (GEM_TX_DESC_NUM - 1)) ? TDES1_TER : 0));
        gem->tx_desc[i].b1 = BE((rt_uint32_t)(gem->tx_buf + i * GEM_BUF_SIZE));
        gem->tx_desc[i].b2 = 0;
    }
}

static void gem_set_mac_addr(struct fmql_gem *gem, const rt_uint8_t *mac)
{
    /* Cadence GEM 的 MAR0 是 {MAH, MAL}：0x40=高 16 位+使能，0x44=低 32 位。
     * 之前把 LO/HI 写反了，导致 MAC 过滤把单播回包全丢掉——广播能收（532 帧），
     * PC 的 ARP 应答（单播）收不到，所以 ping 不通。 */
    gem_wr(gem, 0x40, mac[5] << 8 | mac[4] | (1u << 31));   /* MAH + AE */
    gem_wr(gem, 0x44, mac[3] << 24 | mac[2] << 16 | mac[1] << 8 | mac[0]); /* MAL */
}

/* ---------------- lwIP 设备回调 ---------------- */
static rt_err_t gem_eth_init(rt_device_t dev)
{
    return RT_EOK;
}

static rt_err_t gem_eth_open(rt_device_t dev, rt_uint16_t oflag)
{
    return RT_EOK;
}

static rt_err_t gem_eth_close(rt_device_t dev)
{
    return RT_EOK;
}

static rt_err_t gem_eth_control(rt_device_t dev, int cmd, void *args)
{
    if (cmd == NIOCTL_GADDR)
    {
        if (args != RT_NULL)
        {
            rt_memcpy(args, gem_mac, 6);
        }
        return RT_EOK;
    }
    return -RT_ERROR;
}

#ifdef RT_USING_DEVICE_OPS
static const struct rt_device_ops gem_dev_ops =
{
    gem_eth_init,
    gem_eth_open,
    gem_eth_close,
    RT_NULL,
    RT_NULL,
    gem_eth_control
};
#endif

static struct pbuf *gem_eth_rx(rt_device_t dev)
{
    struct fmql_gem *gem = (struct fmql_gem *)dev;
    rt_uint32_t i;

    {
        static rt_bool_t once = RT_FALSE;
        if (!once)
        {
            once = RT_TRUE;
            rt_kprintf("[gem] rx call idx=%u d0=%08x\n",
                       gem->rx_idx, gem->rx_desc[gem->rx_idx].d0);
        }
    }

    for (i = 0; i < GEM_RX_DESC_NUM; i++)
    {
        rt_uint32_t idx = gem->rx_idx;
        struct gem_desc *d = &gem->rx_desc[idx];
        rt_uint32_t d0 = BE(d->d0);

        if (d0 & RDES0_OWN)
        {
            gem->rx_idx = (idx + 1) % GEM_RX_DESC_NUM;
            continue;
        }

        if ((d0 & RDES0_FS) && (d0 & RDES0_LS))
        {
            rt_uint32_t len = (d0 & RDES0_FL) >> 16;

            if (len > 0 && len <= GEM_BUF_SIZE)
            {
                struct pbuf *p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);

                if (p != RT_NULL)
                {
                    pbuf_take(p, (const void *)BE(d->b1), len);

                    {
                        static rt_bool_t dumped = RT_FALSE;
                        const rt_uint8_t *f = (const rt_uint8_t *)BE(d->b1);
                        /* 只在收到"发给本机 MAC"的单播帧时打印一次，便于确认 ARP 应答 */
                        if (!dumped && rt_memcmp(f, gem_mac, 6) == 0)
                        {
                            dumped = RT_TRUE;
                            rt_kprintf("[gem] rx frame len=%u type=%02x%02x "
                                       "dst=%02x:%02x:%02x:%02x:%02x:%02x "
                                       "src=%02x:%02x:%02x:%02x:%02x:%02x\n",
                                       len, f[12], f[13],
                                       f[0],f[1],f[2],f[3],f[4],f[5],
                                       f[6],f[7],f[8],f[9],f[10],f[11]);
                        }
                    }

                    d->d1 = BE(GEM_BUF_SIZE | (GEM_BUF_SIZE << 11) |
                               ((idx == (GEM_RX_DESC_NUM - 1)) ? RDES1_RER : 0));
                    d->d0 = BE(RDES0_OWN);

                    gem->rx_ok++;
                    gem->rx_idx = (idx + 1) % GEM_RX_DESC_NUM;
                    return p;
                }
            }
        }

        d->d1 = BE(GEM_BUF_SIZE | (GEM_BUF_SIZE << 11) |
                   ((idx == (GEM_RX_DESC_NUM - 1)) ? RDES1_RER : 0));
        d->d0 = BE(RDES0_OWN);
        gem->rx_drop++;
        gem->rx_idx = (idx + 1) % GEM_RX_DESC_NUM;
    }

    return RT_NULL;
}

static rt_err_t gem_eth_tx(rt_device_t dev, struct pbuf *p)
{
    struct fmql_gem *gem = (struct fmql_gem *)dev;
    struct gem_desc *d;
    rt_uint32_t idx = gem->tx_idx;
    rt_uint32_t len;
    rt_uint32_t timeout = 10000;

    if (p == RT_NULL || p->tot_len > GEM_BUF_SIZE)
    {
        return -RT_ERROR;
    }

    d = &gem->tx_desc[idx];
    while ((BE(d->d0) & TDES0_OWN) && --timeout)
    {
        rt_thread_mdelay(1);
    }
    if (timeout == 0)
    {
        gem->tx_timeout++;
        return -RT_ETIMEOUT;
    }

    len = pbuf_copy_partial(p, gem->tx_buf + idx * GEM_BUF_SIZE, p->tot_len, 0);
    d->b1 = BE((rt_uint32_t)(gem->tx_buf + idx * GEM_BUF_SIZE));
    d->b2 = 0;
    d->d1 = BE(len | TDES1_FS | TDES1_LS | TDES1_IC |
               ((idx == (GEM_TX_DESC_NUM - 1)) ? TDES1_TER : 0));
    d->d0 = BE(TDES0_OWN);
    DSB();

    if (gem->tx_ok == 0)
    {
        rt_kprintf("[gem] txdbg idx=%u len=%u d0=%08x d1=%08x b1=%08x tdla=%08x\n",
                   idx, len, d->d0, d->d1, d->b1,
                   gem_rd(gem, GEM_DMA + DMA_TDLA));
    }

    /* 清 DMA 粘滞状态（TU/ETI 等），并给 ST 一个 0->1 边沿，
       让发送进程从 "TU 挂起/停止" 状态重新启动 */
    gem_wr(gem, GEM_DMA + 0x14, 0xFFFFFFFF);
    gem_wr(gem, GEM_DMA + DMA_TDLA, (rt_uint32_t)gem->tx_desc);
    DSB();
    {
        rt_uint32_t omr = gem_rd(gem, GEM_DMA + DMA_OMR);
        gem_wr(gem, GEM_DMA + DMA_OMR, omr & ~OMR_ST);
        DSB();
        gem_wr(gem, GEM_DMA + DMA_OMR, (omr & ~OMR_ST) | OMR_ST);
        DSB();
    }
    rt_kprintf("[gem] tx start tdla=%08x ctxdes=%08x omr=%08x\n",
               gem_rd(gem, GEM_DMA + DMA_TDLA),
               gem_rd(gem, GEM_DMA + 0x48),
               gem_rd(gem, GEM_DMA + DMA_OMR));

    gem->tx_idx = (idx + 1) % GEM_TX_DESC_NUM;
    gem->tx_ok++;
    gem_wr(gem, GEM_DMA + DMA_TPD, 1);

    /* 5ms 后看 DMA 有没有把 OWN 清掉：清掉=发出去了；仍为 1=发送进程没动 */
    rt_thread_mdelay(5);
    if (BE(d->d0) & TDES0_OWN)
    {
        rt_kprintf("[gem] tx stuck idx=%u d0=%08x d1=%08x\n", idx, d->d0, d->d1);
        rt_kprintf("[gem]   sr=%08x omr=%08x tdla=%08x ctxdes=%08x ctxbuf=%08x\n",
                   gem_rd(gem, GEM_DMA + 0x14),
                   gem_rd(gem, GEM_DMA + 0x18),
                   gem_rd(gem, GEM_DMA + 0x10),
                   gem_rd(gem, GEM_DMA + 0x48),
                   gem_rd(gem, GEM_DMA + 0x50));
    }
    else
    {
        rt_kprintf("[gem] tx done idx=%u len=%u\n", idx, len);
    }

    return RT_EOK;
}

static void gem_rx_poll_thread(void *param)
{
    struct fmql_gem *gem = (struct fmql_gem *)param;

    while (1)
    {
        rt_uint32_t sr = gem_rd(gem, GEM_DMA + 0x14);

        if (sr & ((1u << 7) | (1u << 8)))     /* RU / RPS：接收停了 */
        {
            static rt_uint32_t restarts = 0;
            gem_wr(gem, GEM_DMA + 0x14, (1u << 7) | (1u << 8));
            gem_wr(gem, GEM_DMA + DMA_RDLA, (rt_uint32_t)gem->rx_desc);
            DSB();
            {
                rt_uint32_t omr = gem_rd(gem, GEM_DMA + DMA_OMR);
                gem_wr(gem, GEM_DMA + DMA_OMR, omr | OMR_SR);
            }
            restarts++;
            if (restarts <= 5)
            {
                rt_kprintf("[gem] rx restart (sr=%08x, n=%u)\n", sr, restarts);
            }
        }

        /* 无条件唤醒 lwIP 的 erx 线程（无帧时它取到 NULL 会继续睡），
           避免因 OWN 位判断/时序问题导致协议栈永远收不到包 */
        eth_device_ready(&gem->parent);
        rt_thread_mdelay(1);
    }
}

static void gem_link_thread(void *param)
{
    struct fmql_gem *gem = (struct fmql_gem *)param;

    while (1)
    {
        gem_update_link(gem);
        rt_thread_mdelay(1000);
    }
}

int rt_hw_gem_init(void)
{
    struct fmql_gem *gem = &gem0;
    rt_uint8_t *dma = (rt_uint8_t *)&__dma_start;
    rt_thread_t tid;

    gem->base = FMQL20_GMAC0_BASE;
    gem->irq  = FMQL20_GMAC0_IRQ;
    {
        volatile rt_uint32_t *slcr = (volatile rt_uint32_t *)FMQL20_SLCR_BASE;
        slcr[0x008 / 4] = 0xDF0D767B;
        gem->txclk_base = (slcr[0x268 / 4] >> 9) & 0x3F;
        slcr[0x004 / 4] = 0xDF0D767B;
        gem->txclk_current = gem->txclk_base;
    }

    /* RX 描述符放 0x0F000000，TX 描述符放 4KB 对齐的 0x0F001000，
       避免 TX 描述符列表地址/对齐引起 DMA 取错 */
    gem->rx_desc = (struct gem_desc *)(dma);
    gem->tx_desc = (struct gem_desc *)(dma + 0x1000);
    gem->rx_buf  = dma + 0x2000;
    gem->tx_buf  = gem->rx_buf + 2 * GEM_RX_DESC_NUM * GEM_BUF_SIZE;

    if ((rt_ubase_t)gem->tx_buf + GEM_TX_DESC_NUM * GEM_BUF_SIZE > (rt_ubase_t)&__dma_end)
    {
        rt_kprintf("[gem] DMA pool too small\n");
        return -1;
    }

    gem_phy_hw_reset();

    if (BSP_GEM0_PHY_ADDR >= 0)
    {
        gem->phy_addr = BSP_GEM0_PHY_ADDR;
        rt_kprintf("[gem] using configured PHY address %d\n", gem->phy_addr);
    }
    else
    {
        gem->phy_addr = gem_phy_scan(gem);
    }
    if (gem->phy_addr < 0)
    {
        rt_kprintf("[gem] no PHY found (check MDIO/MDC)\n");
        return -1;
    }

    gem_phy_init(gem);

    gem_set_mac_addr(gem, gem_mac);
    gem_wr(gem, GEM_MFF, MFF_PM);

    gem_dma_reset(gem);
    gem_init_rx_desc(gem);
    gem_init_tx_desc(gem);
    gem_wr(gem, GEM_DMA + DMA_RDLA, (rt_uint32_t)gem->rx_desc);
    gem_wr(gem, GEM_DMA + DMA_TDLA, (rt_uint32_t)gem->tx_desc);

    gem_wr(gem, GEM_DMA + DMA_BMR, (32u << 8));
    gem_wr(gem, GEM_DMA + DMA_OMR,
           OMR_OSF | OMR_RSF | OMR_TSF | OMR_RFA_2K | OMR_RFD_2K);
    gem_wr(gem, GEM_DMA + 0x14, 0xFFFFFFFF);      /* 清 RX/TX 粘滞状态 */
    gem_wr(gem, GEM_DMA + DMA_RDLA, (rt_uint32_t)gem->rx_desc);
    DSB();
    gem_wr(gem, GEM_DMA + DMA_OMR,
           OMR_OSF | OMR_RSF | OMR_TSF | OMR_RFA_2K | OMR_RFD_2K | OMR_SR);

    /* MAC 的速率/双工位等到第一次 link up 时按实际协商结果设置。 */
    gem_wr(gem, GEM_MCR, MCR_ACS);
    gem->speed = 0;
    gem->full_duplex = RT_FALSE;

#ifdef RT_USING_DEVICE_OPS
    gem->parent.parent.ops = &gem_dev_ops;
#else
    gem->parent.parent.init    = gem_eth_init;
    gem->parent.parent.open    = gem_eth_open;
    gem->parent.parent.close   = gem_eth_close;
    gem->parent.parent.control = gem_eth_control;
#endif
    gem->parent.parent.user_data = gem_mac;
    gem->parent.eth_rx = gem_eth_rx;
    gem->parent.eth_tx = gem_eth_tx;

    eth_device_init(&gem->parent, "e0");

    tid = rt_thread_create("gemrx", gem_rx_poll_thread, gem, 2048, 20, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }

    tid = rt_thread_create("gemlink", gem_link_thread, gem, 2048, 20, 10);
    if (tid != RT_NULL)
    {
        rt_thread_startup(tid);
    }

    return 0;
}

static int gem(int argc, char **argv)
{
    struct fmql_gem *g = &gem0;

    rt_kprintf("base     : 0x%08x\n", (rt_uint32_t)g->base);
    rt_kprintf("phy      : %d\n", g->phy_addr);
    rt_kprintf("link     : %s, %uM %s\n", g->link_up ? "up" : "down",
               g->speed, g->full_duplex ? "full" : "half");
    rt_kprintf("mii_sts  : 0x%08x\n", (rt_uint32_t)gem_rd(g, GEM_MII_STS));
    rt_kprintf("mcr      : 0x%08x\n", (rt_uint32_t)gem_rd(g, GEM_MCR));
    rt_kprintf("dma_sr   : 0x%08x\n", (rt_uint32_t)gem_rd(g, GEM_DMA + 0x14));
    rt_kprintf("rdla     : 0x%08x\n", (rt_uint32_t)gem_rd(g, GEM_DMA + 0x0C));
    rt_kprintf("mar0_hi  : 0x%08x  mar0_lo: 0x%08x\n",
               (rt_uint32_t)gem_rd(g, 0x40), (rt_uint32_t)gem_rd(g, 0x44));
    rt_kprintf("crxdes   : 0x%08x\n", (rt_uint32_t)gem_rd(g, GEM_DMA + 0x4C));
    rt_kprintf("crxbuf   : 0x%08x\n", (rt_uint32_t)gem_rd(g, GEM_DMA + 0x54));
    rt_kprintf("rxd0     : %08x %08x %08x %08x\n",
               g->rx_desc[0].d0, g->rx_desc[0].d1, g->rx_desc[0].b1, g->rx_desc[0].b2);
    rt_kprintf("rxd1     : %08x %08x %08x %08x\n",
               g->rx_desc[1].d0, g->rx_desc[1].d1, g->rx_desc[1].b1, g->rx_desc[1].b2);
    rt_kprintf("tx_ok    : %u\n", g->tx_ok);
    rt_kprintf("tx_time  : %u\n", g->tx_timeout);
    rt_kprintf("rx_ok    : %u\n", g->rx_ok);
    rt_kprintf("rx_drop  : %u\n", g->rx_drop);
    if (g->phy_addr >= 0)
    {
        rt_kprintf("phy ctrl : 0x%04x\n", gem_mdio_read(g, g->phy_addr, 0));
        rt_kprintf("phy stat : 0x%04x\n", gem_mdio_read(g, g->phy_addr, 1));
        rt_kprintf("phy ana  : 0x%04x\n", gem_mdio_read(g, g->phy_addr, 4));
        rt_kprintf("phy lpa  : 0x%04x\n", gem_mdio_read(g, g->phy_addr, 5));
        rt_kprintf("phy 1000c: 0x%04x\n", gem_mdio_read(g, g->phy_addr, 9));
        rt_kprintf("phy 1000s: 0x%04x\n", gem_mdio_read(g, g->phy_addr, 10));
    }

    return 0;
}
MSH_CMD_EXPORT(gem, show GMAC0 status: gem);

INIT_APP_EXPORT(rt_hw_gem_init);

#endif /* BSP_USING_GEM0 */
