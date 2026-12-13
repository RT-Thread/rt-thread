/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * E907 master and C907 slave share one slot per direction.
 */

#include <rtthread.h>
#include <string.h>

#include "amp_mbox.h"
#include "drv_hw_msgbox.h"
#include "drv_amp_endpoint.h"

#define OA_MAGIC       0x0A11C0DFU
#define OA_LINK_IDLE   0U
#define OA_LINK_MASTER 1U
#define OA_LINK_UP     2U

/* Word offsets from OA_SHM_BASE */
#define OFF_MAGIC   0x00U
#define OFF_LINK    0x04U
#define OFF_NAME    0x08U /* 16 bytes */
#define OFF_M2S_SEQ 0x18U
#define OFF_M2S_LEN 0x1cU
#define OFF_M2S_PAY 0x20U /* 64 bytes */
#define OFF_S2M_ACK 0x60U

/* Keep C907's writes off the cache lines E907 updates after link-up. */
#define OFF_S2M_SEQ 0x80U
#define OFF_S2M_LEN 0x84U
#define OFF_S2M_PAY 0x88U /* 64 bytes */
#define OFF_M2S_ACK 0xc8U

static int g_is_master;
static uint32_t g_tx_seq;

static void oa_w32(uint32_t off, uint32_t v)
{
    amp_write(OA_SHM_BASE + off, v);
}

static uint32_t oa_r32(uint32_t off)
{
    return amp_read(OA_SHM_BASE + off);
}

static int oa_acked(uint32_t ack_off, uint32_t seq)
{
    return seq != 0 && oa_r32(ack_off) == seq;
}

static void oa_write_bytes(uint32_t off, const uint8_t *src, uint32_t len)
{
    uint32_t i;
    uint32_t addr = OA_SHM_BASE + off;

    for (i = 0; i < len; i += 4U)
    {
        uint32_t w = 0;
        uint32_t n = len - i;
        uint32_t b;

        if (n > 4U)
        {
            n = 4U;
        }
        for (b = 0; b < n; b++)
        {
            w |= ((uint32_t)src[i + b]) << (8U * b);
        }
        amp_write(addr + i, w);
    }
}

static void oa_read_bytes(uint32_t off, uint8_t *dst, uint32_t len)
{
    uint32_t i;
    uint32_t addr = OA_SHM_BASE + off;

    for (i = 0; i < len; i += 4U)
    {
        uint32_t w = amp_read(addr + i);
        uint32_t n = len - i;
        uint32_t b;

        if (n > 4U)
        {
            n = 4U;
        }
        for (b = 0; b < n; b++)
        {
            dst[i + b] = (uint8_t)((w >> (8U * b)) & 0xffU);
        }
    }
}

static void oa_clear_name(void)
{
    uint32_t i;

    for (i = 0; i < 16U; i += 4U)
    {
        oa_w32(OFF_NAME + i, 0);
    }
}

static int oa_wait_link(uint32_t local, uint32_t state, uint32_t spins)
{
    uint32_t tok;

    while (spins--)
    {
        /* Drain stale tokens too. Only the shared state proves readiness. */
        (void)rt_hw_msgbox_wait(local, &tok, 1000U);
        if (oa_r32(OFF_LINK) == state && oa_r32(OFF_MAGIC) == OA_MAGIC)
        {
            return 0;
        }
    }
    return -1;
}

void amp_endpoint_reset(void)
{
    /* Clear a previous boot's handshake before releasing C907. */
    oa_w32(OFF_LINK, OA_LINK_IDLE);
}

int amp_endpoint_master_start(uint32_t spins)
{
    static const uint8_t name[16] = OA_EPT_NAME;

    g_is_master = 1;
    g_tx_seq = 0;

    rt_hw_msgbox_clk_enable();

    oa_w32(OFF_LINK, OA_LINK_IDLE);
    oa_w32(OFF_M2S_SEQ, 0);
    oa_w32(OFF_S2M_SEQ, 0);
    oa_w32(OFF_M2S_ACK, 0);
    oa_w32(OFF_S2M_ACK, 0);
    oa_w32(OFF_M2S_LEN, 0);
    oa_w32(OFF_S2M_LEN, 0);
    oa_clear_name();
    oa_write_bytes(OFF_NAME, name, sizeof(name));
    oa_w32(OFF_MAGIC, OA_MAGIC);
    oa_w32(OFF_LINK, OA_LINK_MASTER);

    (void)rt_hw_msgbox_kick(MSGBOX_VIEW_C907, OA_EVT_LINK);
    return oa_wait_link(MSGBOX_VIEW_E907, OA_LINK_UP, spins);
}

int amp_endpoint_slave_start(uint32_t spins)
{
    uint8_t name[16];

    g_is_master = 0;
    g_tx_seq = 0;

    rt_hw_msgbox_clk_enable();

    if (oa_wait_link(MSGBOX_VIEW_C907, OA_LINK_MASTER, spins) != 0)
    {
        return -1;
    }

    oa_read_bytes(OFF_NAME, name, 16U);
    if (name[0] == 0)
    {
        return -3;
    }

    oa_w32(OFF_LINK, OA_LINK_UP);
    (void)rt_hw_msgbox_kick(MSGBOX_VIEW_E907, OA_EVT_LINK_ACK);
    return 0;
}

int amp_endpoint_send(const void *data, uint32_t len, uint32_t spins)
{
    uint32_t ack = g_is_master ? OFF_M2S_ACK : OFF_S2M_ACK;
    uint32_t peer = g_is_master ? MSGBOX_VIEW_C907 : MSGBOX_VIEW_E907;
    uint32_t local = g_is_master ? MSGBOX_VIEW_E907 : MSGBOX_VIEW_C907;
    uint32_t tok;

    if (!data || len == 0 || len > OA_PAYLOAD_MAX)
    {
        return -1;
    }

    /* A timeout is retryable only before publication. */
    while (g_tx_seq && !oa_acked(ack, g_tx_seq))
    {
        if (!spins--)
        {
            return -3;
        }
        (void)rt_hw_msgbox_wait(local, &tok, 1000U);
    }

    if (++g_tx_seq == 0)
    {
        g_tx_seq = 1;
    }
    oa_w32(g_is_master ? OFF_M2S_LEN : OFF_S2M_LEN, len);
    oa_write_bytes(g_is_master ? OFF_M2S_PAY : OFF_S2M_PAY, (const uint8_t *)data, len);
    oa_w32(g_is_master ? OFF_M2S_SEQ : OFF_S2M_SEQ, g_tx_seq);
    (void)rt_hw_msgbox_kick(peer, OA_EVT_QUEUE | (g_tx_seq << 8));
    return 0;
}

int amp_endpoint_recv(void *data, uint32_t *len, uint32_t spins)
{
    uint32_t ack = g_is_master ? OFF_S2M_ACK : OFF_M2S_ACK;
    uint32_t local = g_is_master ? MSGBOX_VIEW_E907 : MSGBOX_VIEW_C907;
    uint32_t peer = g_is_master ? MSGBOX_VIEW_C907 : MSGBOX_VIEW_E907;
    uint32_t tok;
    uint32_t seq;
    uint32_t n;

    if (!data || !len)
    {
        return -1;
    }

    while (spins--)
    {
        /* A stale or unrelated token must not hide a published frame. */
        (void)rt_hw_msgbox_wait(local, &tok, 1000U);
        seq = oa_r32(g_is_master ? OFF_S2M_SEQ : OFF_M2S_SEQ);
        if (!seq || oa_acked(ack, seq))
        {
            continue;
        }
        n = oa_r32(g_is_master ? OFF_S2M_LEN : OFF_M2S_LEN);
        if (!n || n > OA_PAYLOAD_MAX)
        {
            return -2;
        }
        oa_read_bytes(g_is_master ? OFF_S2M_PAY : OFF_M2S_PAY, (uint8_t *)data, n);
        /* Leave the request pending until its echo owns the reply slot. */
        if (!g_is_master && amp_endpoint_send(data, n, spins) != 0)
        {
            return -3;
        }
        *len = n;
        oa_w32(ack, seq);
        (void)rt_hw_msgbox_kick(peer, OA_EVT_QUEUE_ACK | (seq << 8));
        return 0;
    }
    return -3;
}

int amp_endpoint_echo_once(uint32_t spins)
{
    uint8_t buf[OA_PAYLOAD_MAX];
    uint32_t len = 0;

    if (amp_endpoint_recv(buf, &len, spins) != 0)
    {
        return -1;
    }
    return 0;
}
