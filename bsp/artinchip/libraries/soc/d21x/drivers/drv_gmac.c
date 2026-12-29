/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <netif/ethernetif.h>
#include <riscv_timer.h>
#include <interrupt.h>
#include "aic_soc.h"
#include "aic_dma_cache.h"

/* D21x User Manual, GMAC0 and SYSCFG. Enhanced descriptors are chained
 * explicitly so each descriptor and each packet owns whole cache lines. */
#define GMAC_BASE      0x10280000UL
#define SYSCFG_GMAC0   0x18000410UL
#define RMII_EXTERNAL  (1U << 1)
#define MAC_CFG        (GMAC_BASE + 0x00)
#define DMA_CFG        (GMAC_BASE + 0x04)
#define DMA_STATUS     (GMAC_BASE + 0x0c)
#define DMA_IEN        (GMAC_BASE + 0x10)
#define MAC_TX         (GMAC_BASE + 0x1c)
#define MAC_RX         (GMAC_BASE + 0x20)
#define DMA_TX         (GMAC_BASE + 0x24)
#define DMA_RX         (GMAC_BASE + 0x28)
#define MAC_FILTER     (GMAC_BASE + 0x40)
#define MAC_HIGH       (GMAC_BASE + 0x50)
#define MAC_LOW        (GMAC_BASE + 0x54)
#define MII_CMD        (GMAC_BASE + 0x90)
#define MII_DATA       (GMAC_BASE + 0x94)
#define TX_BASE        (GMAC_BASE + 0xb0)
#define RX_BASE        (GMAC_BASE + 0xb4)
#define MAC_RESET      (1U << 0)
#define SPEED_10       (2U << 1)
#define SPEED_100      (3U << 1)
#define FULL_DUPLEX    (1U << 4)
#define DMA_ENHANCED   (1U << 9)
#define DMA_START      (1U << 0)
#define TX_DMA_STATE   (7U << 20)
#define TX_FLUSH       (1U << 4)
#define TX_STORE       (1U << 5)
#define TX_POLL        (1U << 7)
#define RX_STORE       (1U << 3)
#define RX_POLL        (1U << 9)
#define RX_IRQ         (1U << 6)
#define RX_UNAVAILABLE (1U << 7)
#define IRQ_ABNORMAL   (1U << 15)
#define IRQ_NORMAL     (1U << 16)
#define MDIO_BUSY      (1U << 0)
#define MDIO_DIV124    (5U << 2)
#define DESC_OWN       (1U << 31)
#define DESC_ERROR     (1U << 15)
#define TX_FIRST       (1U << 28)
#define TX_LAST        (1U << 29)
#define TX_CHAIN       (1U << 20)
#define RX_CHAIN       (1U << 14)
#define RX_FIRST       (1U << 9)
#define RX_LAST        (1U << 8)
#define RX_COUNT       8U
#define FRAME_SIZE     1536U
#define PHY_BMSR       1U
#define PHY_ID1        2U
#define PHY_ID2        3U
#define PHY_ADVERTISE  4U
#define PHY_PARTNER    5U
#define PHY_ADDR       1U
#define PHY_LINK       (1U << 2)
#define PHY_NEGOTIATED (1U << 5)
#define PHY_100_FULL   (1U << 8)
#define PHY_100_HALF   (1U << 7)
#define PHY_10_FULL    (1U << 6)

/* DMA0_INT_STS (11.2.5.4): bits 14:13 and 10:0 are W1C. Include the
 * captured summary flags as in the vendor driver, excluding reserved
 * bits and the DMA state fields. */
#define DMA_IRQ_ACK (IRQ_NORMAL | IRQ_ABNORMAL | (3U << 13) | 0x7ffU)

struct gmac_frame
{
    rt_uint32_t status;
    rt_uint32_t control;
    rt_uint32_t addr;
    rt_uint32_t next;
    rt_uint32_t extended[4];
    rt_uint8_t padding[AIC_CACHE_LINE - 32];
    rt_uint8_t data[FRAME_SIZE];
};

rt_align(AIC_CACHE_LINE) static struct gmac_frame rx[RX_COUNT];
rt_align(AIC_CACHE_LINE) static struct gmac_frame tx;
static rt_uint32_t rx_index;
static struct eth_device eth;
static volatile rt_bool_t link_up;
static volatile rt_bool_t retry_rx;
static rt_bool_t tx_recovery_pending;
static const rt_uint8_t mac[] = {
    0x02,
    0xd2,
    0x13,
    BSP_GMAC0_MAC_SUFFIX >> 16,
    (BSP_GMAC0_MAC_SUFFIX >> 8) & 0xff,
    BSP_GMAC0_MAC_SUFFIX & 0xff,
};

static rt_err_t gmac_wait(rt_ubase_t reg, rt_uint32_t mask)
{
    rt_uint64_t start = riscv_timer_rdtime();

    while (aic_read32(reg) & mask)
    {
        if (riscv_timer_rdtime() - start >= BSP_CLINT_FREQ / 10)
        {
            return -RT_ETIMEOUT;
        }
    }
    return RT_EOK;
}

static int phy_read(rt_uint32_t reg)
{
    /* A timed-out MDIO command may still own the data register. */
    if (gmac_wait(MII_CMD, MDIO_BUSY) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_write32(MII_CMD, (PHY_ADDR << 11) | (reg << 6) | MDIO_DIV124 | MDIO_BUSY);
    if (gmac_wait(MII_CMD, MDIO_BUSY) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    return aic_read32(MII_DATA) & 0xffff;
}

static void gmac_link(void *arg)
{
    rt_bool_t notify = RT_FALSE;

    while (1)
    {
        int status = phy_read(PHY_BMSR);
        rt_bool_t linked;

        /* BMSR latches link loss until read. While up, keep that first
         * sample so even a short disconnect forces speed renegotiation.
         * While down, discard a stale low before checking for carrier. */
        if (!link_up && status >= 0 && !(status & PHY_LINK))
        {
            status = phy_read(PHY_BMSR);
        }
        linked = status >= 0 && status != 0xffff &&
                 (status & PHY_LINK) && (status & PHY_NEGOTIATED);

        if (linked && !link_up)
        {
            int local = phy_read(PHY_ADVERTISE);
            int peer = phy_read(PHY_PARTNER);
            int common = local & peer;
            rt_uint32_t mode = SPEED_10;

            if (local < 0 || peer < 0 || local == 0xffff || peer == 0xffff)
            {
                rt_thread_mdelay(500);
                continue;
            }
            if (common & (PHY_100_FULL | PHY_100_HALF))
            {
                mode = SPEED_100;
            }
            if ((common & PHY_100_FULL) || (mode == SPEED_10 && (common & PHY_10_FULL)))
            {
                mode |= FULL_DUPLEX;
            }
            aic_write32(MAC_CFG, mode);
        }
        if (linked != link_up)
        {
            link_up = linked;
            notify = RT_TRUE;
        }
        /* A full RX mailbox can leave the receive notice latched. A link
         * notification also makes the Ethernet thread drain the RX ring. */
        if (retry_rx)
        {
            retry_rx = RT_FALSE;
            notify = RT_TRUE;
        }
        if (notify && eth_device_linkchange(&eth, linked) == RT_EOK)
        {
            notify = RT_FALSE;
        }
        rt_thread_mdelay(500);
    }
}

static rt_err_t gmac_control(rt_device_t dev, int cmd, void *arg)
{
    if (cmd != NIOCTL_GADDR || !arg)
    {
        return -RT_EINVAL;
    }
    rt_memcpy(arg, mac, sizeof(mac));
    return RT_EOK;
}

/* Stop only TX. DMA0_INT_STS[22:20] must report stopped before the CPU
 * can reclaim an owned descriptor (D21x User Manual 11.2.5.4, 11.2.5.10). */
static rt_err_t gmac_recover_tx(void)
{
    aic_write32(DMA_TX, TX_STORE);
    if (gmac_wait(DMA_STATUS, TX_DMA_STATE) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_write32(DMA_TX, TX_STORE | TX_FLUSH);
    if (gmac_wait(DMA_TX, TX_FLUSH) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_dma_complete(&tx, AIC_CACHE_LINE);
    tx.status = 0;
    aic_dma_prepare(&tx, AIC_CACHE_LINE);
    aic_write32(TX_BASE, (rt_ubase_t)&tx);
    return RT_EOK;
}

static rt_err_t gmac_send(struct pbuf *p)
{
    rt_uint64_t start;

    /* DHCP can issue a packet during eth_device_init(), before the MAC
     * and PHY are ready. Keep the TX descriptor with the CPU until link up. */
    if (!link_up)
    {
        return -RT_EBUSY;
    }
    if (!p || !p->tot_len || p->tot_len > FRAME_SIZE)
    {
        return -RT_EINVAL;
    }
    if (tx_recovery_pending)
    {
        if (gmac_recover_tx() != RT_EOK)
        {
            return -RT_EBUSY;
        }
        tx_recovery_pending = RT_FALSE;
    }
    aic_dma_complete(&tx, AIC_CACHE_LINE);
    if (tx.status & DESC_OWN)
    {
        return -RT_EBUSY;
    }
    if (pbuf_copy_partial(p, tx.data, p->tot_len, 0) != p->tot_len)
    {
        return -RT_EIO;
    }
    aic_dma_prepare(tx.data, p->tot_len);
    tx.control = p->tot_len;
    tx.status = DESC_OWN | TX_CHAIN | TX_FIRST | TX_LAST;
    aic_dma_prepare(&tx, AIC_CACHE_LINE);
    aic_write32(DMA_TX, DMA_START | TX_STORE | TX_POLL);
    start = riscv_timer_rdtime();
    do
    {
        aic_dma_complete(&tx, AIC_CACHE_LINE);
        if (!(tx.status & DESC_OWN))
        {
            return tx.status & DESC_ERROR ? -RT_EIO : RT_EOK;
        }
    } while (riscv_timer_rdtime() - start < BSP_CLINT_FREQ / 10);
    tx_recovery_pending = gmac_recover_tx() != RT_EOK;
    return -RT_ETIMEOUT;
}

static rt_err_t gmac_tx(rt_device_t dev, struct pbuf *p)
{
    static rt_atomic_t busy;
    rt_err_t ret;

    /* Direct lwIP callers share one descriptor, including during recovery. */
    if (rt_atomic_exchange(&busy, 1))
    {
        return -RT_EBUSY;
    }
    ret = gmac_send(p);
    rt_atomic_store(&busy, 0);
    return ret;
}

static struct pbuf *gmac_rx(rt_device_t dev)
{
    for (int i = 0; i < RX_COUNT; i++)
    {
        struct gmac_frame *frame = &rx[rx_index];
        struct pbuf *p = RT_NULL;
        rt_uint32_t len;

        aic_dma_complete(frame, AIC_CACHE_LINE);
        if (frame->status & DESC_OWN)
        {
            break;
        }
        len = (frame->status >> 16) & 0x3fff;
        if ((frame->status & (RX_FIRST | RX_LAST | DESC_ERROR)) == (RX_FIRST | RX_LAST) &&
            len >= 14 && len <= FRAME_SIZE)
        {
            aic_dma_complete(frame->data, len);
            p = pbuf_alloc(PBUF_RAW, len, PBUF_POOL);
            if (p && pbuf_take(p, frame->data, len) != ERR_OK)
            {
                pbuf_free(p);
                p = RT_NULL;
            }
        }
        frame->status = DESC_OWN;
        aic_dma_prepare(frame, AIC_CACHE_LINE);
        rx_index = (rx_index + 1) % RX_COUNT;
        aic_write32(DMA_RX, DMA_START | RX_STORE | RX_POLL);
        if (p)
        {
            return p;
        }
    }
    return RT_NULL;
}

static void gmac_isr(int vector, void *param)
{
    rt_uint32_t pending = aic_read32(DMA_STATUS);

    /* Clear all captured causes before PLIC completion, including TX and
     * early RX events sharing the summary. TX polls descriptor ownership. */
    aic_write32(DMA_STATUS, pending & DMA_IRQ_ACK);
    if (pending & (RX_IRQ | RX_UNAVAILABLE))
    {
        if (eth_device_ready(&eth) != RT_EOK)
        {
            retry_rx = RT_TRUE;
        }
    }
}

#ifdef RT_USING_DEVICE_OPS
static const struct rt_device_ops gmac_ops = {
    .control = gmac_control,
};
#endif

static int aic_gmac_init(void)
{
    rt_base_t reset = rt_pin_get(BSP_GMAC0_RESET_PIN);
    rt_thread_t link;
    rt_err_t ret;

    if (reset < 0)
    {
        return -RT_EINVAL;
    }
    aic_write32(SYSCFG_GMAC0, (aic_read32(SYSCFG_GMAC0) & ~7U) | RMII_EXTERNAL);
    aic_write32(MAC_CFG, MAC_RESET);
    if (gmac_wait(MAC_CFG, MAC_RESET) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    /* Reset the RTL8201F after the MAC has completed its soft reset. */
    rt_pin_mode(reset, PIN_MODE_OUTPUT);
    rt_pin_write(reset, PIN_LOW);
    rt_thread_mdelay(50);
    rt_pin_write(reset, PIN_HIGH);
    rt_thread_mdelay(50);
    aic_write32(MII_CMD, MDIO_DIV124);
    /* RTL8201F revision is encoded in the low nibble of PHYID2. */
    if (phy_read(PHY_ID1) != 0x001c || (phy_read(PHY_ID2) & 0xfff0) != 0xc810)
    {
        return -RT_EIO;
    }
    link = rt_thread_create("ethlink", gmac_link, RT_NULL, 2048, RT_THREAD_PRIORITY_MAX - 3, 10);
    if (!link)
    {
        return -RT_ENOMEM;
    }
    for (int i = 0; i < RX_COUNT; i++)
    {
        rx[i].status = DESC_OWN;
        rx[i].control = RX_CHAIN | FRAME_SIZE;
        rx[i].addr = (rt_ubase_t)rx[i].data;
        rx[i].next = (rt_ubase_t)&rx[(i + 1) % RX_COUNT];
    }
    tx.addr = (rt_ubase_t)tx.data;
    tx.next = (rt_ubase_t)&tx;
    aic_dma_prepare(rx, sizeof(rx));
    aic_dma_prepare(&tx, sizeof(tx));
    aic_write32(MAC_LOW, mac[0] | (mac[1] << 8) | (mac[2] << 16) | ((rt_uint32_t)mac[3] << 24));
    aic_write32(MAC_HIGH, mac[4] | (mac[5] << 8));
    aic_write32(MAC_FILTER, 1U << 4); /* Pass multicast to lwIP. */
    aic_write32(DMA_CFG, DMA_ENHANCED | (8U << 10));
    aic_write32(TX_BASE, (rt_ubase_t)&tx);
    aic_write32(RX_BASE, (rt_ubase_t)rx);
    eth.eth_rx = gmac_rx;
    eth.eth_tx = gmac_tx;
#ifdef RT_USING_DEVICE_OPS
    eth.parent.ops = &gmac_ops;
#else
    eth.parent.control = gmac_control;
#endif
    ret = eth_device_init(&eth, "e0");
    if (ret != RT_EOK)
    {
        rt_thread_delete(link);
        return ret;
    }
    rt_hw_interrupt_install(IRQ_PLIC(39), gmac_isr, RT_NULL, "gmac0");
    rt_hw_interrupt_umask(IRQ_PLIC(39));
    aic_write32(DMA_IEN, RX_IRQ | RX_UNAVAILABLE | IRQ_NORMAL | IRQ_ABNORMAL);
    aic_write32(MAC_RX, 7); /* Enable RX and strip padding and FCS. */
    aic_write32(MAC_TX, 1);
    aic_write32(DMA_RX, DMA_START | RX_STORE);
    return rt_thread_startup(link);
}
INIT_COMPONENT_EXPORT(aic_gmac_init);
