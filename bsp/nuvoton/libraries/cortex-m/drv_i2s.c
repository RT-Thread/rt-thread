/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_i2s.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.i2s"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define DEFINE_NU_I2S(_idx)                       \
    {                                             \
        .m_module = {                             \
            .name = "sound" #_idx,                \
            .base = I2S##_idx,                    \
            .RstId = I2S##_idx##_RST,             \
        },                                        \
        .i2s_dais = {                             \
            [NU_I2S_DAI_PLAYBACK] = {             \
                .pdma_perp = PDMA_I2S##_idx##_TX, \
            },                                    \
            [NU_I2S_DAI_CAPTURE] = {              \
                .pdma_perp = PDMA_I2S##_idx##_RX, \
            }                                     \
        }                                         \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    I2S_START = -1,
#if defined(BSP_USING_I2S) || defined(BSP_USING_I2S0)
    I2S0_IDX,
#endif
#if defined(BSP_USING_I2S1)
    I2S1_IDX,
#endif
    I2S_CNT
};

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_i2s_getcaps(struct rt_audio_device *audio, struct rt_audio_caps *caps);
static rt_err_t nu_i2s_configure(struct rt_audio_device *audio, struct rt_audio_caps *caps);
static rt_err_t nu_i2s_init(struct rt_audio_device *audio);
static rt_err_t nu_i2s_start(struct rt_audio_device *audio, int stream);
static rt_err_t nu_i2s_stop(struct rt_audio_device *audio, int stream);
static void nu_i2s_buffer_info(struct rt_audio_device *audio, struct rt_audio_buf_info *info);

/* Static Variables ----------------------------------------------------------*/
static struct nu_i2s nu_i2s_arr[] = {
#if defined(BSP_USING_I2S) || defined(BSP_USING_I2S0)
    DEFINE_NU_I2S(0),
#endif
#if defined(BSP_USING_I2S1)
    DEFINE_NU_I2S(1),
#endif
};

/* Functions Implementation --------------------------------------------------*/
static void nu_pdma_i2s_rx_cb(void *pvUserData, rt_uint32_t u32EventFilter)
{
    nu_i2s_t psNuI2s = (nu_i2s_t)pvUserData;
    nu_i2s_dai_t psNuI2sDai;

    RT_ASSERT(psNuI2s != RT_NULL);
    psNuI2sDai = &psNuI2s->i2s_dais[NU_I2S_DAI_CAPTURE];

    if (u32EventFilter & NU_PDMA_EVENT_TRANSFER_DONE)
    {
        // Report a buffer ready.
        rt_uint8_t *pbuf_old = &psNuI2sDai->fifo[psNuI2sDai->fifo_block_idx * NU_I2S_DMA_BUF_BLOCK_SIZE];
        psNuI2sDai->fifo_block_idx = (psNuI2sDai->fifo_block_idx + 1) % NU_I2S_DMA_BUF_BLOCK_NUMBER;

        /* Invalidate D-Cache before upper layer reads DMA RX buffer. */
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, pbuf_old, NU_I2S_DMA_BUF_BLOCK_SIZE);

        /* Report upper layer. */
        rt_audio_rx_done(&psNuI2s->audio, pbuf_old, NU_I2S_DMA_BUF_BLOCK_SIZE);
    }
}

static void nu_pdma_i2s_tx_cb(void *pvUserData, rt_uint32_t u32EventFilter)
{
    nu_i2s_t psNuI2s = (nu_i2s_t)pvUserData;
    nu_i2s_dai_t psNuI2sDai;

    RT_ASSERT(psNuI2s != RT_NULL);
    psNuI2sDai = &psNuI2s->i2s_dais[NU_I2S_DAI_PLAYBACK];

    if (u32EventFilter & NU_PDMA_EVENT_TRANSFER_DONE)
    {
        rt_uint8_t *pbuf_cur = &psNuI2sDai->fifo[psNuI2sDai->fifo_block_idx * NU_I2S_DMA_BUF_BLOCK_SIZE];

        rt_audio_tx_complete(&psNuI2s->audio);
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, pbuf_cur, NU_I2S_DMA_BUF_BLOCK_SIZE);
        psNuI2sDai->fifo_block_idx = (psNuI2sDai->fifo_block_idx + 1) % NU_I2S_DMA_BUF_BLOCK_NUMBER;
    }
}

static rt_err_t nu_i2s_pdma_sc_config(nu_i2s_t psNuI2s, E_NU_I2S_DAI dai)
{
    rt_err_t result = RT_EOK;
    I2S_T *i2s_base;
    nu_i2s_dai_t psNuI2sDai;
    int i;
    rt_uint32_t u32Src, u32Dst;
    nu_pdma_cb_handler_t pfm_pdma_cb;
    struct nu_pdma_chn_cb sChnCB;

    RT_ASSERT(psNuI2s != RT_NULL);

    /* Get base address of i2s register */
    i2s_base = (I2S_T *)psNuI2s->m_module.base;
    psNuI2sDai = &psNuI2s->i2s_dais[dai];

    switch ((int)dai)
    {
    case NU_I2S_DAI_PLAYBACK:
        pfm_pdma_cb = nu_pdma_i2s_tx_cb;
        u32Src = (rt_uint32_t)&psNuI2sDai->fifo[0];
        u32Dst = (rt_uint32_t)&i2s_base->TXFIFO;
        break;

    case NU_I2S_DAI_CAPTURE:
        pfm_pdma_cb = nu_pdma_i2s_rx_cb;
        u32Src = (rt_uint32_t)&i2s_base->RXFIFO;
        u32Dst = (rt_uint32_t)&psNuI2sDai->fifo[0];
        break;

    default:
        return -RT_EINVAL;
    }
    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = pfm_pdma_cb;
    sChnCB.m_pvUserData = (void *)psNuI2s;

    nu_pdma_filtering_set(psNuI2sDai->pdma_chanid, NU_PDMA_EVENT_TRANSFER_DONE);
    result = nu_pdma_callback_register(psNuI2sDai->pdma_chanid, &sChnCB);

    RT_ASSERT(result == RT_EOK);

    for (i = 0; i < NU_I2S_DMA_BUF_BLOCK_NUMBER; i++)
    {
        /* Setup dma descriptor entry */
        result = nu_pdma_desc_setup(psNuI2sDai->pdma_chanid,                                                          // Channel ID
                                    psNuI2sDai->pdma_descs[i],                                                        // this descriptor
                                    32,                                                                               // 32-bits
                                    (dai == NU_I2S_DAI_PLAYBACK) ? u32Src + (i * NU_I2S_DMA_BUF_BLOCK_SIZE) : u32Src, //Memory or RXFIFO
                                    (dai == NU_I2S_DAI_PLAYBACK) ? u32Dst : u32Dst + (i * NU_I2S_DMA_BUF_BLOCK_SIZE), //TXFIFO or Memory
                                    (rt_int32_t)NU_I2S_DMA_BUF_BLOCK_SIZE / 4,                                        // Transfer count
                                    psNuI2sDai->pdma_descs[(i + 1) % NU_I2S_DMA_BUF_BLOCK_NUMBER],                    // Next descriptor
                                    0);                                                                               // Interrupt assert when every SG-table done.
        RT_ASSERT(result == RT_EOK);
    }
    result = nu_pdma_sg_transfer(psNuI2sDai->pdma_chanid, psNuI2sDai->pdma_descs[0], 0);
    RT_ASSERT(result == RT_EOK);

    return result;
}

static rt_bool_t nu_i2s_capacity_check(struct rt_audio_configure *pconfig)
{
    switch (pconfig->samplebits)
    {
    case 8:
    case 16:
    case 24:
    case 32:
        break;
    default:
        goto exit_nu_i2s_capacity_check;
    }

    switch (pconfig->channels)
    {
    case 1:
    case 2:
        break;
    default:
        goto exit_nu_i2s_capacity_check;
    }

    return RT_TRUE;

exit_nu_i2s_capacity_check:

    return RT_FALSE;
}

static rt_err_t nu_i2s_dai_setup(nu_i2s_t psNuI2s, struct rt_audio_configure *pconfig)
{
    rt_err_t result = RT_EOK;
    nu_acodec_ops_t pNuACodecOps = RT_NULL;
    RT_ASSERT(psNuI2s->AcodecOps != RT_NULL);
    pNuACodecOps = psNuI2s->AcodecOps;
    rt_uint32_t real_samplerate;

    /* Open I2S */
    if (nu_i2s_capacity_check(pconfig) == RT_TRUE)
    {
        /* Reset audio codec */
        if (pNuACodecOps->nu_acodec_reset)
        {
            result = pNuACodecOps->nu_acodec_reset();
        }

        if (result != RT_EOK)
        {
            goto exit_nu_i2s_dai_setup;
        }

        /* Setup audio codec */
        if (pNuACodecOps->nu_acodec_init == RT_NULL)
        {
            result = -RT_ENOSYS;
            goto exit_nu_i2s_dai_setup;
        }
        result = pNuACodecOps->nu_acodec_init();
        if (result != RT_EOK)
        {
            goto exit_nu_i2s_dai_setup;
        }

        /* Setup acodec samplerate/samplebit/channel */
        if (pNuACodecOps->nu_acodec_dsp_control == RT_NULL)
        {
            result = -RT_ENOSYS;
            goto exit_nu_i2s_dai_setup;
        }
        result = pNuACodecOps->nu_acodec_dsp_control(pconfig);
        if (result != RT_EOK)
        {
            goto exit_nu_i2s_dai_setup;
        }

        real_samplerate = I2S_Open((I2S_T *)psNuI2s->m_module.base,
                                   (psNuI2s->AcodecOps->role == NU_ACODEC_ROLE_MASTER) ? I2S_MODE_SLAVE : I2S_MODE_MASTER,
                                   pconfig->samplerate,
                                   (((pconfig->samplebits / 8) - 1) << I2S_CTL0_DATWIDTH_Pos),
                                   (pconfig->channels == 1) ? I2S_ENABLE_MONO : I2S_DISABLE_MONO,
                                   I2S_FORMAT_I2S);
        LOG_I("Open I2S.");

        /* Open I2S0 interface and set to slave mode, stereo channel, I2S format */
        if (pconfig->samplerate != real_samplerate)
        {
            LOG_W("Real sample rate: %d Hz != preferred sample rate: %d Hz", real_samplerate, pconfig->samplerate);
        }
        I2S_EnableMCLK((I2S_T *)psNuI2s->m_module.base, 12000000);

        /* Set unmute */
        if (pNuACodecOps->nu_acodec_mixer_control)
        {
            pNuACodecOps->nu_acodec_mixer_control(AUDIO_MIXER_MUTE, RT_FALSE);
        }
    }
    else
    {
        result = -RT_EINVAL;
    }

exit_nu_i2s_dai_setup:

    return result;
}

static rt_err_t nu_i2s_getcaps(struct rt_audio_device *audio, struct rt_audio_caps *caps)
{
    rt_err_t result = RT_EOK;
    nu_i2s_t psNuI2s;
    nu_acodec_ops_t pNuACodecOps = RT_NULL;

    RT_ASSERT(audio != RT_NULL);
    RT_ASSERT(caps != RT_NULL);

    psNuI2s = (nu_i2s_t)audio;

    RT_ASSERT(psNuI2s->AcodecOps != RT_NULL);

    pNuACodecOps = psNuI2s->AcodecOps;

    switch (caps->main_type)
    {
    case AUDIO_TYPE_QUERY:
        switch (caps->sub_type)
        {
        case AUDIO_TYPE_QUERY:
            caps->udata.mask = AUDIO_TYPE_INPUT | AUDIO_TYPE_OUTPUT | AUDIO_TYPE_MIXER;
            break;
        default:
            result = -RT_ERROR;
            break;
        }
        break;

    case AUDIO_TYPE_MIXER:

        if (pNuACodecOps->nu_acodec_mixer_query)
        {
            switch (caps->sub_type)
            {
            case AUDIO_MIXER_QUERY:
                return pNuACodecOps->nu_acodec_mixer_query(AUDIO_MIXER_QUERY, &caps->udata.mask);

            default:
                return pNuACodecOps->nu_acodec_mixer_query(caps->sub_type, (rt_uint32_t *)&caps->udata.value);
            }
        }

        result = -RT_ERROR;
        break;

    case AUDIO_TYPE_INPUT:
    case AUDIO_TYPE_OUTPUT:

        switch (caps->sub_type)
        {
        case AUDIO_DSP_PARAM:
            caps->udata.config.channels = psNuI2s->config.channels;
            caps->udata.config.samplebits = psNuI2s->config.samplebits;
            caps->udata.config.samplerate = psNuI2s->config.samplerate;
            break;
        case AUDIO_DSP_SAMPLERATE:
            caps->udata.config.samplerate = psNuI2s->config.samplerate;
            break;
        case AUDIO_DSP_CHANNELS:
            caps->udata.config.channels = psNuI2s->config.channels;
            break;
        case AUDIO_DSP_SAMPLEBITS:
            caps->udata.config.samplebits = psNuI2s->config.samplebits;
            break;
        default:
            result = -RT_ERROR;
            break;
        }
        break;

    default:
        result = -RT_ERROR;
        break;
    }

    return result;
}

static rt_err_t nu_i2s_configure(struct rt_audio_device *audio, struct rt_audio_caps *caps)
{
    rt_err_t result = RT_EOK;
    nu_i2s_t psNuI2s;
    nu_acodec_ops_t pNuACodecOps = RT_NULL;
    int stream = -1;

    RT_ASSERT(audio != RT_NULL);
    RT_ASSERT(caps != RT_NULL);

    psNuI2s = (nu_i2s_t)audio;

    RT_ASSERT(psNuI2s->AcodecOps != RT_NULL);
    pNuACodecOps = psNuI2s->AcodecOps;

    switch (caps->main_type)
    {
    case AUDIO_TYPE_MIXER:
        if (pNuACodecOps->nu_acodec_mixer_control)
        {
            pNuACodecOps->nu_acodec_mixer_control(caps->sub_type, caps->udata.value);
        }
        break;

    case AUDIO_TYPE_INPUT:
        stream = AUDIO_STREAM_RECORD;
    case AUDIO_TYPE_OUTPUT:
    {
        rt_bool_t bNeedReset = RT_FALSE;

        if (stream < 0)
        {
            stream = AUDIO_STREAM_REPLAY;
        }

        switch (caps->sub_type)
        {
        case AUDIO_DSP_PARAM:
            if (rt_memcmp(&psNuI2s->config, &caps->udata.config, sizeof(struct rt_audio_configure)) != 0)
            {
                rt_memcpy(&psNuI2s->config, &caps->udata.config, sizeof(struct rt_audio_configure));
                bNeedReset = RT_TRUE;
            }
            break;
        case AUDIO_DSP_SAMPLEBITS:
            if (psNuI2s->config.samplebits != caps->udata.config.samplebits)
            {
                psNuI2s->config.samplebits = caps->udata.config.samplebits;
                bNeedReset = RT_TRUE;
            }
            break;
        case AUDIO_DSP_CHANNELS:
            if (psNuI2s->config.channels != caps->udata.config.channels)
            {
                psNuI2s->config.channels = caps->udata.config.channels;
                bNeedReset = RT_TRUE;
            }
            break;
        case AUDIO_DSP_SAMPLERATE:
            if (psNuI2s->config.samplerate != caps->udata.config.samplerate)
            {
                psNuI2s->config.samplerate = caps->udata.config.samplerate;
                bNeedReset = RT_TRUE;
            }
            break;
        default:
            result = -RT_ERROR;
            break;
        }

        if (bNeedReset)
        {
            return nu_i2s_start(audio, stream);
        }
    }
    break;
    default:
        result = -RT_ERROR;
        break;
    }

    return result;
}

static rt_err_t nu_i2s_init(struct rt_audio_device *audio)
{
    rt_err_t result = RT_EOK;
    nu_i2s_t psNuI2s;

    RT_ASSERT(audio != RT_NULL);

    psNuI2s = (nu_i2s_t)audio;

    /* Reset this module */
    SYS_ResetModule(psNuI2s->m_module.RstId);

    return result;
}

static rt_err_t nu_i2s_start(struct rt_audio_device *audio, int stream)
{
    nu_i2s_t psNuI2s;

    RT_ASSERT(audio != RT_NULL);

    psNuI2s = (nu_i2s_t)audio;

    /* Restart all: I2S and codec. */
    nu_i2s_stop(audio, stream);
    if (nu_i2s_dai_setup(psNuI2s, &psNuI2s->config) != RT_EOK)
    {
        return -RT_ERROR;
    }

    switch (stream)
    {
    case AUDIO_STREAM_REPLAY:
    {
        rt_err_t ret;

        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH,
                             psNuI2s->i2s_dais[NU_I2S_DAI_PLAYBACK].fifo,
                             NU_I2S_DMA_FIFO_SIZE);
        ret = nu_i2s_pdma_sc_config(psNuI2s, NU_I2S_DAI_PLAYBACK);
        if (ret != RT_EOK)
        {
            return ret;
        }

        /* Start TX DMA */
        I2S_ENABLE_TXDMA((I2S_T *)psNuI2s->m_module.base);

        /* Enable I2S Tx function */
        I2S_ENABLE_TX((I2S_T *)psNuI2s->m_module.base);

        LOG_I("Start replay.");
    }
    break;

    case AUDIO_STREAM_RECORD:
    {
        rt_err_t ret = nu_i2s_pdma_sc_config(psNuI2s, NU_I2S_DAI_CAPTURE);
        if (ret != RT_EOK)
        {
            return ret;
        }

        /* Start RX DMA */
        I2S_ENABLE_RXDMA((I2S_T *)psNuI2s->m_module.base);

        /* Enable I2S Rx function */
        I2S_ENABLE_RX((I2S_T *)psNuI2s->m_module.base);

        LOG_I("Start record.");
    }
    break;

    default:
        return -RT_ERROR;
    }

    return RT_EOK;
}

static rt_err_t nu_i2s_stop(struct rt_audio_device *audio, int stream)
{
    nu_i2s_t psNuI2s;
    nu_i2s_dai_t psNuI2sDai = RT_NULL;

    RT_ASSERT(audio != RT_NULL);

    psNuI2s = (nu_i2s_t)audio;

    switch (stream)
    {
    case AUDIO_STREAM_REPLAY:
        psNuI2sDai = &psNuI2s->i2s_dais[NU_I2S_DAI_PLAYBACK];

        // Disable TX
        I2S_DISABLE_TXDMA((I2S_T *)psNuI2s->m_module.base);
        I2S_DISABLE_TX((I2S_T *)psNuI2s->m_module.base);

        LOG_I("Stop replay.");
        break;

    case AUDIO_STREAM_RECORD:
        psNuI2sDai = &psNuI2s->i2s_dais[NU_I2S_DAI_CAPTURE];

        // Disable RX
        I2S_DISABLE_RXDMA((I2S_T *)psNuI2s->m_module.base);
        I2S_DISABLE_RX((I2S_T *)psNuI2s->m_module.base);

        LOG_I("Stop record.");
        break;

    default:
        return -RT_EINVAL;
    }
    nu_pdma_channel_terminate(psNuI2sDai->pdma_chanid);

    /* Close I2S */
    if (!(((I2S_T *)psNuI2s->m_module.base)->CTL0 & (I2S_CTL0_TXEN_Msk | I2S_CTL0_RXEN_Msk)))
    {
        I2S_DisableMCLK((I2S_T *)psNuI2s->m_module.base);
        I2S_Close((I2S_T *)psNuI2s->m_module.base);
        LOG_I("Close I2S.");
    }
    rt_memset((void *)psNuI2sDai->fifo, 0, NU_I2S_DMA_FIFO_SIZE);
    psNuI2sDai->fifo_block_idx = 0;

    return RT_EOK;
}

static void nu_i2s_buffer_info(struct rt_audio_device *audio, struct rt_audio_buf_info *info)
{
    nu_i2s_t psNuI2s;

    RT_ASSERT(audio != RT_NULL);
    RT_ASSERT(info != RT_NULL);

    psNuI2s = (nu_i2s_t)audio;

    info->buffer = (rt_uint8_t *)psNuI2s->i2s_dais[NU_I2S_DAI_PLAYBACK].fifo;
    info->total_size = NU_I2S_DMA_FIFO_SIZE;
    info->block_size = NU_I2S_DMA_BUF_BLOCK_SIZE;
    info->block_count = NU_I2S_DMA_BUF_BLOCK_NUMBER;

    LOG_D("info->buffer=%08x", (rt_uint32_t)info->buffer);
    LOG_D("info->total_size=%d", (rt_uint32_t)info->total_size);
    LOG_D("info->block_size=%d", (rt_uint32_t)info->block_size);
    LOG_D("info->block_count=%d", (rt_uint32_t)info->block_count);

    return;
}

static struct rt_audio_ops nu_i2s_audio_ops = {
    .getcaps = nu_i2s_getcaps,
    .configure = nu_i2s_configure,

    .init = nu_i2s_init,
    .start = nu_i2s_start,
    .stop = nu_i2s_stop,
    .transmit = RT_NULL,
    .buffer_info = nu_i2s_buffer_info
};

static rt_err_t nu_hw_i2s_pdma_allocate(nu_i2s_dai_t psNuI2sDai)
{
    /* Allocate I2S nu_dma channel */
    if ((psNuI2sDai->pdma_chanid = nu_pdma_channel_allocate(psNuI2sDai->pdma_perp)) < 0)
    {
        goto nu_hw_i2s_pdma_allocate;
    }

    LOG_I("Allocate PDMA channel %d for I2S DAI %d", psNuI2sDai->pdma_chanid, psNuI2sDai->pdma_perp);

    return RT_EOK;

nu_hw_i2s_pdma_allocate:

    return -RT_ERROR;
}

int rt_hw_i2s_init(void)
{
    int i, j;
    rt_err_t ret = RT_EOK;
    nu_i2s_dai_t psNuI2sDai;

    for (j = (I2S_START + 1); j < I2S_CNT; j++)
    {
        for (i = 0; i < NU_I2S_DAI_CNT; i++)
        {
            rt_uint8_t *pu8ptr = rt_malloc_align(NU_I2S_DMA_FIFO_SIZE, 32);
            if (pu8ptr == RT_NULL)
            {
                LOG_E("Failed to allocate DMA FIFO for %s.", nu_i2s_arr[j].m_module.name);
                return -RT_ENOMEM;
            }
            psNuI2sDai = &nu_i2s_arr[j].i2s_dais[i];
            psNuI2sDai->fifo = pu8ptr;
            rt_memset(pu8ptr, 0, NU_I2S_DMA_FIFO_SIZE);
            LOG_D("psNuI2sDai->fifo=%08x", (rt_uint32_t)psNuI2sDai->fifo);

            psNuI2sDai->pdma_chanid = -1;
            psNuI2sDai->fifo_block_idx = 0;
            ret = nu_hw_i2s_pdma_allocate(psNuI2sDai);
            if (ret != RT_EOK)
            {
                LOG_E("Failed to allocate PDMA channel for %s (%d).", nu_i2s_arr[j].m_module.name, ret);
                return ret;
            }

            ret = nu_pdma_sgtbls_allocate(psNuI2sDai->pdma_chanid, &psNuI2sDai->pdma_descs[0], NU_I2S_DMA_BUF_BLOCK_NUMBER);
            if (ret != RT_EOK)
            {
                LOG_E("Failed to allocate PDMA SG table for %s (%d).", nu_i2s_arr[j].m_module.name, ret);
                return ret;
            }
            for (int k = 0; k < NU_I2S_DMA_BUF_BLOCK_NUMBER; k++)
            {
                LOG_D("nu_i2s_arr[%d].i2s_dais[%d].pdma_desc_addrs[%d]=%08x", j, i, k, (rt_uint32_t)psNuI2sDai->pdma_descs[k]);
            }
        }
        nu_i2s_arr[j].audio.ops = &nu_i2s_audio_ops;

        /* Register device, RW: it is with replay and record functions. */
        ret = rt_audio_register(&nu_i2s_arr[j].audio, nu_i2s_arr[j].m_module.name, RT_DEVICE_FLAG_RDWR, &nu_i2s_arr[j]);
        if (ret != RT_EOK)
        {
            LOG_E("Failed to register %s (%d).", nu_i2s_arr[j].m_module.name, ret);
            return ret;
        }
    }
    return RT_EOK;
}
INIT_DEVICE_EXPORT(rt_hw_i2s_init);
