/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.sdh"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(RT_USING_CACHE)
#define SDH_ALIGN_LEN 32
#else
#define SDH_ALIGN_LEN 4
#endif

#if !defined(SDH_BLOCK_SIZE)
#define SDH_BLOCK_SIZE 512UL
#endif

#define SDH_BUFF_SIZE SDH_BLOCK_SIZE

#define SDH_SetClock SDH_Set_clock

#define DEFINE_NU_SDH(_idx, _cachebuf)         \
    {                                          \
        .m_module = {                          \
            .name = "sdh" #_idx,               \
            .base = SDH##_idx,                 \
            .eIRQn = SDH##_idx##_IRQn,         \
            .RstId = SDH##_idx##_RST,          \
            .ModId = SDH##_idx##_MODULE,       \
        },                                     \
        .cachebuf = (rt_uint8_t *)(_cachebuf), \
    }

#define DEFINE_SDH_IRQ_HANDLER(_idx)              \
    void SDH##_idx##_IRQHandler(void)             \
    {                                             \
        rt_interrupt_enter();                     \
        nu_sdh_isr(&nu_sdh_arr[SDH##_idx##_IDX]); \
        rt_interrupt_leave();                     \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    SDH_START = -1,
#if defined(BSP_USING_SDH0)
    SDH0_IDX,
#endif
#if defined(BSP_USING_SDH1)
    SDH1_IDX,
#endif
    SDH_CNT
};

/* Types / Structures ---------------------------------------------------------*/
struct nu_sdh
{
    struct rt_mmcsd_host *host;
    const struct nu_module m_module;

    rt_uint8_t *cachebuf;
    rt_uint32_t u32CmdResp0;
    rt_uint32_t u32CmdResp1;
    rt_uint32_t u32CurClk;
    rt_tick_t LastNotice;
};
typedef struct nu_sdh *nu_sdh_t;

/* Static Function Prototypes ------------------------------------------------*/
static int SDH_SetBusWidth(SDH_T *sdh, rt_uint32_t bw);
static int SDH_GetBusStatus(SDH_T *sdh, rt_uint32_t mask);

/* Static Variables ----------------------------------------------------------*/
#if defined(BSP_USING_SDH0)
rt_align(SDH_ALIGN_LEN) static rt_uint32_t g_au32CacheBuf_SDH0[SDH_BUFF_SIZE / 4];
#endif
#if defined(BSP_USING_SDH1)
rt_align(SDH_ALIGN_LEN) static rt_uint32_t g_au32CacheBuf_SDH1[SDH_BUFF_SIZE / 4];
#endif

static struct nu_sdh nu_sdh_arr[] = {
#if defined(BSP_USING_SDH0)
    DEFINE_NU_SDH(0, g_au32CacheBuf_SDH0),
#endif
#if defined(BSP_USING_SDH1)
    DEFINE_NU_SDH(1, g_au32CacheBuf_SDH1),
#endif
}; /* struct nu_sdh nu_sdh_arr [] */

/* Functions Implementation --------------------------------------------------*/
static int SDH_SetBusWidth(SDH_T *sdh, rt_uint32_t bw)
{
    if (bw == 4)
    {
        sdh->CTL |= SDH_CTL_DBW_Msk;
    }
    else if (bw == 1)
    {
        sdh->CTL &= ~SDH_CTL_DBW_Msk;
    }
    else
    {
        goto exit_SDH_SetBusWidth;
    }

    return 0;

exit_SDH_SetBusWidth:

    return -1;
}

static int SDH_GetBusStatus(SDH_T *sdh, rt_uint32_t mask)
{
    int cnt = 0x100000;
    rt_uint32_t check_mask = (mask != 0) ? mask : SDH_INTSTS_DAT0STS_Msk;

    while (cnt-- > 0)
    {
        int clk_tout = 0x10000;
        sdh->CTL |= SDH_CTL_CLK8OEN_Msk;
        while ((sdh->CTL & SDH_CTL_CLK8OEN_Msk) && (clk_tout-- > 0))
        {
        }
        if (clk_tout < 0)
        {
            return -RT_ETIMEOUT;
        }

        if (SDH_GET_INT_FLAG(sdh, check_mask))
        {
            return RT_EOK;
        }
    }
    return -RT_ETIMEOUT;
}

static int SDH_GetCD(SDH_T *sdh)
{
    int i32CD = 0;
    if ((sdh->GCTL & SDH_GCTL_SDEN_Msk) == SDH_GCTL_SDEN_Msk)
    {
        if ((sdh->INTEN & SDH_INTEN_CDSRC_Msk) == SDH_INTEN_CDSRC_Msk) /* Card detect pin from GPIO */
        {
            i32CD = (sdh->INTSTS & SDH_INTSTS_CDSTS_Msk) ? 0 : 1;
        }
        else /* Card detect pin from DAT3 mode */
        {
            __IO rt_uint32_t i;

            sdh->CTL |= SDH_CTL_CLKKEEP_Msk;
            for (i = 0ul; i < 5000ul; i++)
            {
            }

            i32CD = ((sdh->INTSTS & SDH_INTSTS_CDSTS_Msk) == SDH_INTSTS_CDSTS_Msk) ? 1 : 0;
            sdh->CTL &= ~SDH_CTL_CLKKEEP_Msk;
        }
    }
    return i32CD;
}

#define NU_SDH_POLL_TIMEOUT (0x100000UL)

static void SDH_Enable(SDH_T *sdh)
{
    rt_uint32_t timeout;

    /* Reset sdh and its DMA engine at first. */
    sdh->DMACTL |= SDH_DMACTL_DMARST_Msk | SDH_DMACTL_DMAEN_Msk;
    timeout = NU_SDH_POLL_TIMEOUT;
    while (((sdh->DMACTL & SDH_DMACTL_DMARST_Msk) == SDH_DMACTL_DMARST_Msk) && (timeout-- > 0U))
    {
    }
    sdh->DMACTL = SDH_DMACTL_DMAEN_Msk;
    sdh->DMAINTSTS = SDH_DMAINTSTS_ABORTIF_Msk | SDH_DMAINTSTS_WEOTIF_Msk;

    sdh->GCTL = SDH_GCTL_GCTLRST_Msk;
    timeout = NU_SDH_POLL_TIMEOUT;
    while (((sdh->GCTL & SDH_GCTL_GCTLRST_Msk) == SDH_GCTL_GCTLRST_Msk) && (timeout-- > 0U))
    {
    }
    sdh->GINTSTS = SDH_GINTSTS_DTAIF_Msk;
    sdh->GCTL = SDH_GCTL_SDEN_Msk;

    sdh->CTL |= SDH_CTL_CTLRST_Msk;
    timeout = NU_SDH_POLL_TIMEOUT;
    while (((sdh->CTL & SDH_CTL_CTLRST_Msk) == SDH_CTL_CTLRST_Msk) && (timeout-- > 0U))
    {
    }

    SDH_CLR_INT_FLAG(sdh, 0xFFFFFFFFUL);

    sdh->INTEN |= SDH_INTEN_CDSRC_Msk | SDH_INTEN_CDIEN_Msk;
}

/**
  * @brief  This function get command responding.
  * @param  sdh   SDH instance
  * @param  cmd   rt_mmcsd_cmd
  * @retval none
  */
static void nu_sdh_sendcmd_done(SDH_T *sdh, struct rt_mmcsd_cmd *cmd)
{
    if (resp_type(cmd) == RESP_R2)
    {
        volatile rt_uint8_t *c = (volatile rt_uint8_t *)&sdh->FB[0];
        int i, j, tmp[5];

        for (i = 0, j = 0; j < 5; i += 4, j++)
        {
            tmp[j] = (*(c + i) << 24) | (*(c + i + 1) << 16) | (*(c + i + 2) << 8) | (*(c + i + 3));
        }
        for (i = 0; i < 4; i++)
        {
            cmd->resp[i] = ((tmp[i] & 0x00ffffff) << 8) |
                           ((tmp[i + 1] & 0xff000000) >> 24);
        }
    }
    else
    {
        cmd->resp[0] = (sdh->RESP0 << 8) | (sdh->RESP1 & 0xff);
        cmd->resp[1] = cmd->resp[2] = cmd->resp[3] = 0;
    }
}

/**
  * @brief  This function wait data-sending/receiving.
  * @param  sdh   SDH instance
  * @param  data  rt_mmcsd_data
  * @retval error code
  */
static int nu_sdh_xfer_data(SDH_T *sdh, struct rt_mmcsd_data *data)
{
    rt_tick_t start_tick = rt_tick_get();

    while (!SDH_GET_INT_FLAG(sdh, SDH_INTSTS_BLKDIF_Msk))
    {
        if (SDH_GET_INT_FLAG(sdh, SDH_INTSTS_DITOIF_Msk) ||
            (sdh->DMAINTSTS & SDH_DMAINTSTS_ABORTIF_Msk))
        {
            return -RT_EIO;
        }
        if ((rt_tick_get() - start_tick) > rt_tick_from_millisecond(5000))
        {
            return -RT_ETIMEOUT;
        }
    }

    SDH_CLR_INT_FLAG(sdh, SDH_INTSTS_BLKDIF_Msk);

    if (data->flags & DATA_DIR_WRITE)
    {
        start_tick = rt_tick_get();
        sdh->CTL |= SDH_CTL_CLKKEEP_Msk;

        while (!SDH_GET_INT_FLAG(sdh, SDH_INTSTS_DAT0STS_Msk))
        {
            if ((rt_tick_get() - start_tick) > rt_tick_from_millisecond(5000))
            {
                sdh->CTL &= ~SDH_CTL_CLKKEEP_Msk;
                return -RT_ETIMEOUT;
            }
        }

        sdh->CTL &= ~SDH_CTL_CLKKEEP_Msk;
    }

    return RT_EOK;
}

static int nu_sdh_wait_response(nu_sdh_t NuSdh, SDH_T *sdh, struct rt_mmcsd_cmd *cmd)
{
    rt_uint32_t wait_msk = (resp_type(cmd) == RESP_R2) ? SDH_CTL_R2EN_Msk : SDH_CTL_RIEN_Msk;
    rt_uint32_t timeout = NU_SDH_POLL_TIMEOUT;

    while (sdh->CTL & wait_msk)
    {
        if (SDH_GET_INT_FLAG(sdh, SDH_INTSTS_RTOIF_Msk) || (timeout-- == 0U))
        {
            return -RT_ETIMEOUT;
        }
    }

    if (resp_type(cmd) != RESP_R2)
    {
        if ((cmd->cmd_code == 5) &&
            (NuSdh->u32CmdResp0 == sdh->RESP0) &&
            (NuSdh->u32CmdResp1 == sdh->RESP1))
        {
            return -RT_EIO;
        }
        NuSdh->u32CmdResp0 = sdh->RESP0;
        NuSdh->u32CmdResp1 = sdh->RESP1;
    }

    nu_sdh_sendcmd_done(sdh, cmd);
    return RT_EOK;
}

static int nu_sdh_check_crc(SDH_T *sdh, struct rt_mmcsd_cmd *cmd)
{
    rt_uint32_t u32INTSTS;

    if (!SDH_GET_INT_FLAG(sdh, SDH_INTSTS_CRCIF_Msk))
    {
        return RT_EOK;
    }

    u32INTSTS = sdh->INTSTS;
    SDH_CLR_INT_FLAG(sdh, SDH_INTSTS_CRCIF_Msk);

    if ((resp_type(cmd) != RESP_R3) && ((u32INTSTS & SDH_INTSTS_CRC7_Msk) == 0U))
    {
        LOG_E("CRC7 error! (resp_type=%d)", resp_type(cmd));
        return -RT_EIO;
    }

    if ((u32INTSTS & SDH_INTSTS_CRC16_Msk) == 0U)
    {
        LOG_E("CRC16 error! (resp_type=%d)", resp_type(cmd));
        return -RT_EIO;
    }

    return RT_EOK;
}

/**
  * @brief  This function send command and wait its response.
  * @param  host  rt_mmcsd_host
  * @param  cmd   rt_mmcsd_cmd
  * @param  data  rt_mmcsd_data
  * @retval error code
  */
static int nu_sdh_sendcmd(struct rt_mmcsd_host *host, struct rt_mmcsd_cmd *cmd, struct rt_mmcsd_data *data)
{
    int ret;
    nu_sdh_t NuSdh = (nu_sdh_t)host->private_data;
    SDH_T *sdh = (SDH_T *)NuSdh->m_module.base;
    rt_uint32_t timeout;
    rt_uint32_t ctl = 0, tout = 0;

    if (host->io_cfg.bus_width == MMCSD_BUS_WIDTH_4)
    {
        ctl |= SDH_CTL_DBW_Msk;
    }
    else if (host->io_cfg.bus_width != MMCSD_BUS_WIDTH_1)
    {
        return -RT_EINVAL;
    }

    sdh->DMACTL |= SDH_DMACTL_DMARST_Msk | SDH_DMACTL_DMAEN_Msk;
    timeout = NU_SDH_POLL_TIMEOUT;
    while (((sdh->DMACTL & SDH_DMACTL_DMARST_Msk) == SDH_DMACTL_DMARST_Msk) && (timeout-- > 0U))
    {
    }

    sdh->DMACTL = SDH_DMACTL_DMAEN_Msk;
    sdh->DMAINTSTS = SDH_DMAINTSTS_ABORTIF_Msk | SDH_DMAINTSTS_WEOTIF_Msk;

    if (resp_type(cmd) != RESP_NONE)
    {
        ctl |= (resp_type(cmd) == RESP_R2) ? SDH_CTL_R2EN_Msk : SDH_CTL_RIEN_Msk;
        tout = 0xFFFFU;
    }
    ctl |= ((9U << SDH_CTL_SDNWR_Pos) | (1U << SDH_CTL_BLKCNT_Pos));
    ctl |= ((cmd->cmd_code << SDH_CTL_CMDCODE_Pos) | SDH_CTL_COEN_Msk);

    if (data != RT_NULL)
    {
        if ((data->blksize == 0) || (data->blksize > 0x200) || (data->blks == 0) || (data->blks >= 256))
        {
            LOG_E("SD invalid block transfer: blksize=%u, blks=%u", data->blksize, data->blks);
            return -RT_EINVAL;
        }

        sdh->BLEN = data->blksize - 1;
        ctl = (ctl & ~SDH_CTL_BLKCNT_Msk) | (data->blks << SDH_CTL_BLKCNT_Pos);
        if (data->flags & DATA_DIR_READ)
        {
            tout = 0xFFFFFFU;
            ctl |= SDH_CTL_DIEN_Msk;
            sdh->DMASA = (rt_uint32_t)data->buf;
        }
        else if (data->flags & DATA_DIR_WRITE)
        {
            ctl |= SDH_CTL_DOEN_Msk;
            sdh->DMASA = (rt_uint32_t)data->buf;
        }
    }

    SDH_CLR_INT_FLAG(sdh, SDH_INTSTS_RTOIF_Msk);
    sdh->TOUT = tout;
    sdh->CMDARG = cmd->arg;
    sdh->CTL = ctl;

    timeout = NU_SDH_POLL_TIMEOUT;
    while (((sdh->CTL & SDH_CTL_COEN_Msk) == SDH_CTL_COEN_Msk) && (timeout-- > 0U))
    {
    }
    if (timeout == 0U)
    {
        ret = -RT_ETIMEOUT;
        goto exit_nu_sdh_sendcmd;
    }

    if (resp_type(cmd) != RESP_NONE)
    {
        ret = nu_sdh_wait_response(NuSdh, sdh, cmd);
        if (ret != RT_EOK)
        {
            goto exit_nu_sdh_sendcmd;
        }
    }

    if (data != RT_NULL)
    {
        ret = nu_sdh_xfer_data(sdh, data);
        if (ret != RT_EOK)
        {
            goto exit_nu_sdh_sendcmd;
        }

        ret = SDH_GetBusStatus(sdh, 0);
        if (ret != RT_EOK)
        {
            LOG_E("ERROR: Busy %d", ret);
            ret = -RT_EBUSY;
            goto exit_nu_sdh_sendcmd;
        }
    }

    ret = nu_sdh_check_crc(sdh, cmd);
    if (ret != RT_EOK)
    {
        goto exit_nu_sdh_sendcmd;
    }

    return RT_EOK;

exit_nu_sdh_sendcmd:

    LOG_D("[%s %d] cmdid=%d err=%d", __func__, __LINE__, cmd->cmd_code, ret);

    cmd->resp[0] = cmd->resp[1] = cmd->resp[2] = cmd->resp[3] = 0;
    sdh->TOUT = 0;
    SDH_Enable(sdh);

    return ret;
}

/**
  * @brief  This function send request.
  * @param  host  rt_mmcsd_host
  * @param  req   request
  * @retval None
  */
static void nu_sdh_request(struct rt_mmcsd_host *host, struct rt_mmcsd_req *req)
{
    nu_sdh_t NuSdh;
    SDH_T *sdh;

    RT_ASSERT(host);
    RT_ASSERT(req);

    NuSdh = (nu_sdh_t)host->private_data;
    sdh = (SDH_T *)NuSdh->m_module.base;

    if (!SDH_GetCD(sdh)) // card is not present
    {
        LOG_E("Card is not present");
        req->cmd->err = -RT_EIO;
        goto exit_nu_sdh_request;
    }

    if (req->cmd != RT_NULL)
    {
        struct rt_mmcsd_cmd *cmd = req->cmd;
        struct rt_mmcsd_data *data = req->data;

        LOG_D("[%s%s%s%s%s]REQ: CMD:%d ARG:0x%08x RESP_TYPE:%d rw:%c addr:%08x, blks:%d, blksize:%d datalen:%d",
              (host->card == RT_NULL) ? "Unknown" : "",
              (host->card) && (host->card->card_type == CARD_TYPE_MMC) ? "MMC" : "",
              (host->card) && (host->card->card_type == CARD_TYPE_SD) ? "SD" : "",
              (host->card) && (host->card->card_type == CARD_TYPE_SDIO) ? "SDIO" : "",
              (host->card) && (host->card->card_type == CARD_TYPE_SDIO_COMBO) ? "SDIO_COMBO" : "",
              cmd->cmd_code,
              cmd->arg,
              resp_type(cmd),
              data ? (data->flags & DATA_DIR_WRITE ? 'w' : 'r') : '-',
              data ? data->buf : 0,
              data ? data->blks : 0,
              data ? data->blksize : 0,
              data ? data->blks * data->blksize : 0);

        if (data != RT_NULL)
        {
            rt_uint32_t size;
            rt_int32_t IsNonaligned = 0;
            rt_uint32_t *org_data_buf = data->buf;

            size = data->blksize * data->blks;

            RT_ASSERT(org_data_buf);

            IsNonaligned = ((((rt_uint32_t)data->buf & (SDH_ALIGN_LEN - 1)) != 0) ||
                            ((size & (SDH_ALIGN_LEN - 1)) != 0))
                               ? 1
                               : 0;
            if (IsNonaligned)
            {
                if (size > SDH_BUFF_SIZE)
                {
                    cmd->err = -RT_EINVAL;
                    goto exit_nu_sdh_request;
                }
                data->buf = (rt_uint32_t *)NuSdh->cachebuf;
                if (data->flags & DATA_DIR_WRITE)
                {
                    LOG_D("Un-aligned, prepare into cache buf(%d)", size);
                    rt_memcpy(data->buf, org_data_buf, size);
                }
            }
#if defined(RT_USING_CACHE)
            rt_uint32_t cache_size = RT_ALIGN(size, SDH_ALIGN_LEN);
            if (data->flags & DATA_DIR_WRITE)
            {
                rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)data->buf, cache_size);
            }
            else
            {
                rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)data->buf, cache_size);
            }

            cmd->err = nu_sdh_sendcmd(host, cmd, data);

            if (data->flags & DATA_DIR_READ)
            {
                rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, (void *)data->buf, cache_size);
            }
#else
            cmd->err = nu_sdh_sendcmd(host, cmd, data);
#endif

            if (!cmd->err && IsNonaligned)
            {
                if (data->flags & DATA_DIR_READ)
                {
                    LOG_D("Un-aligned, restore from cache buf(%d)", size);
                    rt_memcpy(org_data_buf, data->buf, size);
                }
            }
            data->buf = org_data_buf;

            LOG_HEX("data.dest", 16, (void *)data->buf, size);
        }
        else
        {
            cmd->err = nu_sdh_sendcmd(host, cmd, RT_NULL);
        }

        if (resp_type(cmd) != RESP_NONE)
        {
            LOG_HEX("cmd->resp", 16, (void *)&cmd->resp[0], 16);
        }
    }

    if (req->stop != RT_NULL)
    {
        struct rt_mmcsd_cmd *stop = req->stop;

        stop->err = nu_sdh_sendcmd(host, stop, RT_NULL);

        if (resp_type(stop) != RESP_NONE)
        {
            LOG_HEX("stop->resp", 16, (void *)&stop->resp[0], 16);
        }
    }

exit_nu_sdh_request:

    mmcsd_req_complete(host);
}

/**
  * @brief  This function config.
  * @param  host    rt_mmcsd_host
  * @param  io_cfg  rt_mmcsd_io_cfg
  * @retval None
  */
static void nu_sdh_iocfg(struct rt_mmcsd_host *host, struct rt_mmcsd_io_cfg *io_cfg)
{
    nu_sdh_t NuSdh;
    rt_uint32_t clk;
    SDH_T *sdh;

    RT_ASSERT(host);
    RT_ASSERT(io_cfg);

    NuSdh = (nu_sdh_t)host->private_data;
    sdh = (SDH_T *)NuSdh->m_module.base;
    clk = io_cfg->clock;

    LOG_D("[%s]clk:%d width(%d):%s%s%s power:%s%s%s",
          NuSdh->m_module.name,
          clk,
          io_cfg->bus_width,
          (io_cfg->bus_width) == MMCSD_BUS_WIDTH_8 ? "8" : "",
          (io_cfg->bus_width) == MMCSD_BUS_WIDTH_4 ? "4" : "",
          (io_cfg->bus_width) == MMCSD_BUS_WIDTH_1 ? "1" : "",
          io_cfg->power_mode == MMCSD_POWER_OFF ? "OFF" : "",
          io_cfg->power_mode == MMCSD_POWER_UP ? "UP" : "",
          io_cfg->power_mode == MMCSD_POWER_ON ? "ON" : "");

    /* Clock */
    if (clk > host->freq_max)
    {
        clk = host->freq_max;
    }

    if (clk < host->freq_min)
    {
        clk = host->freq_min;
    }

    LOG_D("[%s] ExceptedFreq: %d kHz", NuSdh->m_module.name, clk / 1000);
    if (NuSdh->u32CurClk != (clk / 1000))
    {
        SDH_SetClock(sdh, clk / 1000);
        NuSdh->u32CurClk = (clk / 1000);
    }

    switch (io_cfg->power_mode)
    {
    case MMCSD_POWER_UP:
        if (clk <= 400000)
        {
            /* power ON 74 clock */
            {
                rt_uint32_t timeout = NU_SDH_POLL_TIMEOUT;

                sdh->CTL |= SDH_CTL_CLK74OEN_Msk;
                while (((sdh->CTL & SDH_CTL_CLK74OEN_Msk) == SDH_CTL_CLK74OEN_Msk) && (timeout-- > 0U))
                {
                }
            }
        }
        break;

    case MMCSD_POWER_ON:
        break;

    case MMCSD_POWER_OFF:
        break;

    default:
        break;
    }
    switch ((io_cfg->bus_width))
    {
    case MMCSD_BUS_WIDTH_1:
        SDH_SetBusWidth(sdh, 1);
        break;

    case MMCSD_BUS_WIDTH_4:
        SDH_SetBusWidth(sdh, 4);
        break;

    case MMCSD_BUS_WIDTH_8:
    default:
        break;
    }
}

/**
  * @brief  This function detect sdcard.
  * @param  host    rt_mmcsd_host
  * @retval card detection status
  */
static rt_int32_t nu_sdh_card_detect(struct rt_mmcsd_host *host)
{
    nu_sdh_t NuSdh;
    RT_ASSERT(host);

    NuSdh = (nu_sdh_t)host->private_data;
    SDH_T *sdh = (SDH_T *)NuSdh->m_module.base;

    LOG_D("try to detect device");
    return SDH_GetCD(sdh);
}

static void nu_sdh_isr(nu_sdh_t NuSdh)
{
    SDH_T *sdh = (SDH_T *)NuSdh->m_module.base;
    rt_uint32_t isr = sdh->INTSTS;

    /* card detected */
    if (isr & SDH_INTSTS_CDIF_Msk)
    {
        rt_tick_t cur_tick = rt_tick_get();
        rt_tick_t diff_tick;

        /* ready to change */
        if (cur_tick >= NuSdh->LastNotice)
        {
            diff_tick = (cur_tick - NuSdh->LastNotice);
        }
        else
        {
            diff_tick = ((rt_tick_t)-1) - NuSdh->LastNotice + cur_tick;
        }

        if (!NuSdh->LastNotice || (diff_tick > (RT_TICK_PER_SECOND / 5))) // Debounce 200ms
        {
            NuSdh->LastNotice = cur_tick;

            if (NuSdh->host != RT_NULL)
            {
                mmcsd_change(NuSdh->host);
            }
        }
        SDH_CLR_INT_FLAG(sdh, SDH_INTSTS_CDIF_Msk);
    }
}

#if defined(BSP_USING_SDH0)
DEFINE_SDH_IRQ_HANDLER(0)
#endif

#if defined(BSP_USING_SDH1)
DEFINE_SDH_IRQ_HANDLER(1)
#endif

/**
  * @brief  This function update sdh interrupt.
  * @param  host    rt_mmcsd_host
  * @param  enable
  * @retval None
  */
void nu_sdh_irq_update(struct rt_mmcsd_host *host, rt_int32_t enable)
{
    nu_sdh_t NuSdh = (nu_sdh_t)host->private_data;
    SDH_T *sdh = (SDH_T *)NuSdh->m_module.base;

    if (enable)
    {
        LOG_D("Enable %s irq", NuSdh->m_module.name);
        SDH_ENABLE_INT(sdh, SDH_INTEN_CDIEN_Msk);
    }
    else
    {
        LOG_D("Disable %s irq", NuSdh->m_module.name);
        SDH_DISABLE_INT(sdh, SDH_INTEN_CDIEN_Msk);
    }
}

static const struct rt_mmcsd_host_ops ops = {
    nu_sdh_request,
    nu_sdh_iocfg,
    nu_sdh_card_detect,
    nu_sdh_irq_update,
};

/**
  * @brief  This function create mmcsd host.
  * @param  sdh  nu_sdh_t
  * @retval nuvton
  */
void nu_sdh_host_init(nu_sdh_t sdh)
{
    struct rt_mmcsd_host *host = mmcsd_alloc_host();
    RT_ASSERT(host);

    /* set host default attributes */
    host->ops = &ops;
    host->freq_min = 300 * 1000;
    host->freq_max = 48 * 1000 * 1000;
    host->valid_ocr = VDD_26_27 | VDD_27_28 | VDD_28_29 | VDD_29_30 | VDD_30_31 | VDD_31_32 | VDD_32_33 | VDD_33_34;

    host->flags = MMCSD_BUSWIDTH_4 | MMCSD_MUTBLKWRITE | MMCSD_SUP_HIGHSPEED;

    host->max_seg_size = SDH_BUFF_SIZE;
    host->max_dma_segs = 1;
    host->max_blk_size = SDH_BLOCK_SIZE;
    host->max_blk_count = (SDH_BUFF_SIZE / SDH_BLOCK_SIZE);

    /* link up host and sdio */
    host->private_data = sdh;
    sdh->host = host;

    /* Enable DMA engine at first. */
    SDH_Enable((SDH_T *)sdh->m_module.base);

    /* Install ISR. */
    NVIC_EnableIRQ(sdh->m_module.eIRQn);

    /* ready to change */
    //mmcsd_change(host);
}

static int rt_hw_sdh_init(void)
{
    int i;

    for (i = (SDH_START + 1); i < SDH_CNT; i++)
    {
        CLK_EnableModuleClock(nu_sdh_arr[i].m_module.ModId);
        SYS_ResetModule(nu_sdh_arr[i].m_module.RstId);

        nu_sdh_host_init(&nu_sdh_arr[i]);
    }

    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_sdh_init);

void nu_sd_attach(void)
{
    int i;

    /* ready to change */
    for (i = (SDH_START + 1); i < SDH_CNT; i++)
    {
        if (nu_sdh_arr[i].host &&
            (SDH_GetCD((SDH_T *)nu_sdh_arr[i].m_module.base) || nu_sdh_arr[i].host->card))
        {
            mmcsd_change(nu_sdh_arr[i].host);
        }
    }
}
MSH_CMD_EXPORT(nu_sd_attach, attach card);

void nu_sd_regdump(void)
{
    int i;

    for (i = (SDH_START + 1); i < SDH_CNT; i++)
    {
        if (nu_sdh_arr[i].host)
        {
            LOG_HEX("sdh_reg", 16, (void *)nu_sdh_arr[i].m_module.base, sizeof(SDH_T));
        }
    }
}
MSH_CMD_EXPORT(nu_sd_regdump, dump sdh registers);
