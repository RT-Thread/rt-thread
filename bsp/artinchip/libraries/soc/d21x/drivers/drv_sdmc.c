/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <drivers/dev_mmcsd_core.h>
#include <drivers/misc.h>
#include <riscv_timer.h>
#include "aic_soc.h"
#include "aic_cmu_reg.h"
#include "aic_dma_cache.h"

/* D21x User Manual 8.1.6. SDMC1 uses its own descriptor DMA engine. */
#define SDMC_BASE    0x10450000UL
#define BLOCKS       (SDMC_BASE + 0x000)
#define BLOCK_SIZE   (SDMC_BASE + 0x004)
#define ARGUMENT     (SDMC_BASE + 0x008)
#define COMMAND      (SDMC_BASE + 0x00c)
#define RESPONSE(n)  (SDMC_BASE + 0x010 + 4 * (n))
#define TIMEOUT_CFG  (SDMC_BASE + 0x020)
#define STATUS       (SDMC_BASE + 0x02c)
#define CONTROL      (SDMC_BASE + 0x030)
#define CLOCK_CFG    (SDMC_BASE + 0x034)
#define BUS_CFG      (SDMC_BASE + 0x038)
#define IRQ_MASK     (SDMC_BASE + 0x03c)
#define RAW_STATUS   (SDMC_BASE + 0x044)
#define FIFO_CFG     (SDMC_BASE + 0x048)
#define DMA_CFG      (SDMC_BASE + 0x080)
#define DMA_BASE_PTR (SDMC_BASE + 0x088)
#define DMA_STATUS   (SDMC_BASE + 0x08c)
#define DMA_MASK     (SDMC_BASE + 0x090)
#define DELAY_CFG    (SDMC_BASE + 0x104)
#define FIFO_DATA    (SDMC_BASE + 0x200)
#define FIFO_EMPTY   (1U << 2)

#define CMD_START      (1U << 31)
#define CMD_HOLD       (1U << 29)
#define CMD_CLOCK      (1U << 21)
#define CMD_INIT       (1U << 15)
#define CMD_STOP       (1U << 14)
#define CMD_WAIT       (1U << 13)
#define CMD_WRITE      (1U << 10)
#define CMD_DATA       (1U << 9)
#define CMD_CRC        (1U << 8)
#define CMD_LONG       (1U << 7)
#define CMD_RESP       (1U << 6)
#define SDMC_CARD_BUSY (1U << 9)
#define CLK_ENABLE     (1U << 0)
#define WIDTH_4        (1U << 28)
#define USE_IDMA       (1U << 25)
#define HW_RSTN        (1U << 3)
#define RESET_CORE     (1U << 0)
#define RESET_FIFO     (1U << 1)
#define RESET_DMA      (1U << 2)
#define CMD_DONE       (1U << 2)
#define DATA_DONE      (1U << 3)
#define START_BIT_ERR  (1U << 13)
#define CMD_ERRORS     0x1142U   /* Lock, response timeout, response CRC and response error */
#define IRQ_TIMEOUT    (7U << 8) /* Response, data read and host timeout */
#define IRQ_ERRORS     0xb8c2U   /* End/start bit, lock, FIFO, CRC and response errors */
#define DMA_RESET      (1U << 0)
#define DMA_ENABLE     (1U << 7)
#define DMA_FIXED      (1U << 1)
#define DMA_CARD_ERROR (1U << 5)
#define DMA_NO_DESC    (1U << 4)
#define DMA_BUS_ERROR  (1U << 2)
#define DMA_ERRORS     (DMA_CARD_ERROR | DMA_NO_DESC | DMA_BUS_ERROR)
#define DMA_W1C        (DMA_ERRORS | (3U << 8) | 3U) /* Summary, errors and RX/TX done */
#define CMD_DATA_W1C   0xfffeU                       /* Leave card detect and SDIO events alone */
#define DESC_ERROR     (1U << 30)
#define DESC_OWN       (1U << 31)
#define DESC_CHAIN     (1U << 4)
#define DESC_FIRST     (1U << 3)
#define DESC_LAST      (1U << 2)
#define MAX_BYTES      4096U

/* The MMC core serializes requests per host. Keep the descriptor and payload
 * on separate cache lines. */
struct sdmc_desc
{
    rt_uint32_t flags;
    rt_uint32_t length;
    rt_uint32_t buffer;
    rt_uint32_t next;
    rt_uint8_t padding[AIC_CACHE_LINE - 16];
};

rt_align(AIC_CACHE_LINE) static struct sdmc_desc desc;
rt_align(AIC_CACHE_LINE) static rt_uint8_t bounce[MAX_BYTES];
static rt_uint32_t module_hz;
static rt_err_t clock_error;

static rt_err_t wait_clear(rt_ubase_t reg, rt_uint32_t mask)
{
    rt_uint64_t start = riscv_timer_rdtime();

    while (aic_read32(reg) & mask)
    {
        if (riscv_timer_rdtime() - start >= BSP_CLINT_FREQ)
        {
            return -RT_ETIMEOUT;
        }
    }
    return RT_EOK;
}

static rt_err_t sdmc_reset(rt_uint32_t mask)
{
    aic_write32(CONTROL, HW_RSTN | mask);
    if (wait_clear(CONTROL, mask) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_write32(DMA_CFG, DMA_RESET);
    return wait_clear(DMA_CFG, DMA_RESET);
}

static rt_err_t sdmc_clock(rt_uint32_t value)
{
    aic_write32(CLOCK_CFG, value);
    aic_write32(COMMAND, CMD_START | CMD_CLOCK | CMD_WAIT);
    if (wait_clear(COMMAND, CMD_START) != RT_EOK)
    {
        /* START locks CMD, CMDARG and CLKCTRL until CIF accepts the
         * command or CTRL_RESET clears it (8.1.3.1.1, 8.1.6.13). */
        sdmc_reset(RESET_CORE);
        return -RT_ETIMEOUT;
    }
    return RT_EOK;
}

static void sdmc_iocfg(struct rt_mmcsd_host *host, struct rt_mmcsd_io_cfg *cfg)
{
    rt_uint32_t div;

    clock_error = sdmc_clock(0);
    if (clock_error || !cfg->clock)
    {
        return;
    }
    /* External mux /1, drive at 270 degrees and sample at zero. */
    aic_write32(DELAY_CFG, (2U << 30) | (3U << 28));
    aic_write32(BUS_CFG, cfg->bus_width == MMCSD_BUS_WIDTH_4 ? WIDTH_4 : 0);
    div = (module_hz - 1) / cfg->clock / 2 + 1;
    if (div > 255)
    {
        clock_error = -RT_EINVAL;
        return;
    }
    clock_error = sdmc_clock(div << 8);
    if (!clock_error)
    {
        clock_error = sdmc_clock((div << 8) | CLK_ENABLE);
    }
}

/* SCR and SD status are shorter than a sector. In polling mode read
 * them directly from the FIFO, as in the D21x SDMC driver. */
static rt_bool_t sdmc_use_fifo(const struct rt_mmcsd_data *data)
{
    return data->flags == DATA_DIR_READ && data->blks * data->blksize < 512;
}

static rt_err_t sdmc_prepare(struct rt_mmcsd_data *data)
{
    rt_size_t len;

    if (!data->buf || !data->blksize || !data->blks || data->blksize > 512 ||
        data->blks > MAX_BYTES / data->blksize ||
        (data->flags != DATA_DIR_READ && data->flags != DATA_DIR_WRITE))
    {
        return -RT_EINVAL;
    }
    if (sdmc_reset(RESET_DMA | RESET_FIFO) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_write32(BLOCKS, data->blks);
    aic_write32(BLOCK_SIZE, data->blksize);
    if (sdmc_use_fifo(data))
    {
        return RT_EOK;
    }
    len = data->blks * data->blksize;
    if (data->flags & DATA_DIR_WRITE)
    {
        rt_memcpy(bounce, data->buf, len);
    }
    desc.flags = DESC_OWN | DESC_CHAIN | DESC_FIRST | DESC_LAST;
    desc.length = len;
    desc.buffer = (rt_ubase_t)bounce;
    desc.next = 0;
    aic_dma_prepare(bounce, len);
    aic_dma_prepare(&desc, sizeof(desc));
    aic_write32(DMA_STATUS, DMA_W1C);
    aic_write32(DMA_BASE_PTR, (rt_ubase_t)&desc);
    /* Reset the host DMA interface when switching from FIFO to IDMA. */
    aic_write32(CONTROL, HW_RSTN | USE_IDMA | RESET_DMA);
    if (wait_clear(CONTROL, RESET_DMA) != RT_EOK)
    {
        return -RT_ETIMEOUT;
    }
    aic_write32(DMA_CFG, DMA_ENABLE | DMA_FIXED);
    return RT_EOK;
}

static rt_err_t sdmc_wait(rt_uint32_t event, rt_uint32_t errors, rt_bool_t use_dma)
{
    rt_uint64_t start = riscv_timer_rdtime();

    do
    {
        rt_uint32_t raw = aic_read32(RAW_STATUS) & (event | errors);

        if (raw & IRQ_TIMEOUT)
        {
            return -RT_ETIMEOUT;
        }
        if ((raw & IRQ_ERRORS) || (use_dma && (aic_read32(DMA_STATUS) & DMA_ERRORS)))
        {
            return -RT_EIO;
        }
        if (!(raw & event))
        {
            continue;
        }
        if (!use_dma)
        {
            return RT_EOK;
        }
        /* With IDMA interrupts masked, poll descriptor writeback after
         * DATA_DONE. The payload is valid only once IDMA releases OWN. */
        aic_dma_complete(&desc, sizeof(desc));
        if (!(desc.flags & DESC_OWN))
        {
            return desc.flags & DESC_ERROR ? -RT_EIO : RT_EOK;
        }
    } while (riscv_timer_rdtime() - start < BSP_CLINT_FREQ);
    return -RT_ETIMEOUT;
}

static rt_err_t sdmc_command(struct rt_mmcsd_cmd *cmd, struct rt_mmcsd_data *data)
{
    rt_uint32_t flags = CMD_START | CMD_HOLD | cmd->cmd_code;
    rt_uint32_t resp = resp_type(cmd);
    rt_err_t ret;

    if (cmd->cmd_code == STOP_TRANSMISSION)
    {
        flags |= CMD_STOP;
    }
    else
    {
        if (wait_clear(STATUS, SDMC_CARD_BUSY) != RT_EOK)
        {
            return -RT_ETIMEOUT;
        }
        flags |= CMD_WAIT;
    }
    if (cmd->cmd_code == GO_IDLE_STATE)
    {
        flags |= CMD_INIT;
    }
    if (resp != RESP_NONE)
    {
        flags |= CMD_RESP;
        if (resp == RESP_R2)
        {
            flags |= CMD_LONG;
        }
        if (resp != RESP_R3 && resp != RESP_R4)
        {
            flags |= CMD_CRC;
        }
    }
    if (data)
    {
        ret = sdmc_prepare(data);
        if (ret != RT_EOK)
        {
            return ret;
        }
        flags |= CMD_DATA;
        if (data->flags & DATA_DIR_WRITE)
        {
            flags |= CMD_WRITE;
        }
    }
    aic_write32(RAW_STATUS, CMD_DATA_W1C);
    aic_write32(ARGUMENT, cmd->arg);
    aic_write32(COMMAND, flags);
    /* A data error can coincide with CMD_DONE. Leave it for sdmc_finish
     * so we still terminate an accepted multi-block command with CMD12. */
    ret = sdmc_wait(CMD_DONE, data ? CMD_ERRORS : IRQ_ERRORS | IRQ_TIMEOUT, RT_FALSE);
    if (ret != RT_EOK)
    {
        if (!data && (aic_read32(COMMAND) & CMD_START))
        {
            sdmc_reset(RESET_CORE);
        }
        return ret;
    }
    if (resp == RESP_R2)
    {
        for (int i = 0; i < 4; i++)
        {
            cmd->resp[i] = aic_read32(RESPONSE(3 - i));
        }
    }
    else if (resp != RESP_NONE)
    {
        cmd->resp[0] = aic_read32(RESPONSE(0));
    }
    if (resp == RESP_R1B)
    {
        return wait_clear(STATUS, SDMC_CARD_BUSY);
    }
    return RT_EOK;
}

static rt_err_t sdmc_read_fifo(rt_size_t len)
{
    rt_uint64_t start = riscv_timer_rdtime();
    rt_size_t offset = 0;

    while (offset < len)
    {
        rt_uint32_t raw = aic_read32(RAW_STATUS);
        if (raw & IRQ_ERRORS)
        {
            return -RT_EIO;
        }
        if ((raw & IRQ_TIMEOUT) || riscv_timer_rdtime() - start >= BSP_CLINT_FREQ)
        {
            return -RT_ETIMEOUT;
        }
        if (!(aic_read32(STATUS) & FIFO_EMPTY))
        {
            rt_uint32_t word = aic_read32(FIFO_DATA);
            rt_memcpy(bounce + offset, &word, rt_min(len - offset, sizeof(word)));
            offset += sizeof(word);
        }
    }
    return sdmc_wait(DATA_DONE, IRQ_ERRORS | IRQ_TIMEOUT, RT_FALSE);
}

static rt_err_t sdmc_finish_dma(struct rt_mmcsd_data *data, rt_size_t len)
{
    rt_err_t ret = sdmc_wait(DATA_DONE, IRQ_ERRORS | IRQ_TIMEOUT, RT_TRUE);

    if (ret != RT_EOK)
    {
        return ret;
    }
    if (data->flags & DATA_DIR_READ)
    {
        aic_dma_complete(bounce, len);
    }
    return RT_EOK;
}

static rt_err_t sdmc_finish(struct rt_mmcsd_data *data)
{
    rt_size_t len = data->blks * data->blksize;
    return sdmc_use_fifo(data) ? sdmc_read_fifo(len) : sdmc_finish_dma(data, len);
}

static void sdmc_request(struct rt_mmcsd_host *host, struct rt_mmcsd_req *req)
{
    struct rt_mmcsd_data *data = req->data;
    rt_err_t ret = clock_error;

    if (req->stop)
    {
        req->stop->err = RT_EOK;
    }
    if (!ret && req->sbc)
    {
        req->sbc->err = sdmc_command(req->sbc, RT_NULL);
        ret = req->sbc->err;
    }
    if (!ret)
    {
        ret = sdmc_command(req->cmd, data);
    }
    req->cmd->err = ret;
    if (data)
    {
        struct rt_mmcsd_cmd *stop = req->stop;
        struct rt_mmcsd_cmd abort = { .cmd_code = STOP_TRANSMISSION, .flags = RESP_R1B | CMD_AC };

        if (!ret)
        {
            ret = sdmc_finish(data);
            /* A start-bit error leaves even a single-block memory read
             * waiting for a stop command (D21x User Manual 8.1.3.3.5). */
            if (ret && !stop && req->cmd->cmd_code == READ_SINGLE_BLOCK &&
                (aic_read32(RAW_STATUS) & START_BIT_ERR))
            {
                stop = &abort;
            }
        }
        if (stop && !req->cmd->err)
        {
            stop->err = sdmc_command(stop, RT_NULL);
            if (!ret)
            {
                ret = stop->err;
            }
        }
        if (sdmc_reset(RESET_DMA | RESET_FIFO | (ret ? RESET_CORE : 0)) != RT_EOK && !ret)
        {
            ret = -RT_ETIMEOUT;
        }
        /* Publish the bounce buffer only after CMD12 and IDMA teardown. */
        data->err = ret;
        data->bytes_xfered = ret ? 0 : data->blks * data->blksize;
        if (!ret && (data->flags & DATA_DIR_READ))
        {
            rt_memcpy(data->buf, bounce, data->bytes_xfered);
        }
    }
    mmcsd_req_complete(host);
}

static const struct rt_mmcsd_host_ops sdmc_ops = {
    .request = sdmc_request,
    .set_iocfg = sdmc_iocfg,
};

static int aic_sdmc_init(void)
{
    struct rt_mmcsd_host *host;

    module_hz = aic_storage_clock_enable(AIC_CMU_SDMC1_REG, 100000000);
    if (!module_hz || sdmc_reset(RESET_CORE | RESET_DMA | RESET_FIFO) != RT_EOK)
    {
        return -RT_EIO;
    }
    aic_write32(IRQ_MASK, 0);
    aic_write32(DMA_MASK, 0);
    aic_write32(TIMEOUT_CFG, RT_UINT32_MAX);
    /* SDMC_FIFOCFG: eight-word bursts with the recommended RX/TX watermarks. */
    aic_write32(FIFO_CFG, (2U << 28) | (7U << 16) | 8U);
    host = mmcsd_alloc_host();
    if (!host)
    {
        return -RT_ENOMEM;
    }
    host->ops = &sdmc_ops;
    host->freq_min = 400000;
    host->freq_max = 25000000;
    host->valid_ocr = VDD_32_33 | VDD_33_34;
    host->flags = MMCSD_BUSWIDTH_4 | MMCSD_MUTBLKWRITE;
    host->max_seg_size = MAX_BYTES;
    host->max_dma_segs = 1;
    host->max_blk_size = 512;
    host->max_blk_count = MAX_BYTES / 512;
    mmcsd_change(host);
    return RT_EOK;
}
INIT_DEVICE_EXPORT(aic_sdmc_init);
