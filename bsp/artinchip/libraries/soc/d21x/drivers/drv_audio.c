/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <rtdevice.h>
#include <drivers/dev_audio.h>
#include "aic_soc.h"
#include "gpdma.h"

/* D21x User Manual 9.8. Stereo FIFO, left channel to DSPK1. */
#define AUDIO_BASE    0x18610000UL
#define TX_MIXER      (AUDIO_BASE + 0x1c)
#define TX_DVC        (AUDIO_BASE + 0x20)
#define TX_PLAYBACK   (AUDIO_BASE + 0x24)
#define TX_SDM        (AUDIO_BASE + 0x28)
#define TX_PWM        (AUDIO_BASE + 0x2c)
#define TX_FIFO       (AUDIO_BASE + 0x34)
#define FIFO_ENABLE   (AUDIO_BASE + 0x38)
#define FIFO_STATUS   (AUDIO_BASE + 0x3c)
#define TX_DATA       (AUDIO_BASE + 0x48)
#define FADE_CTRL     (AUDIO_BASE + 0x58)
#define FADE_VOLUME   (AUDIO_BASE + 0x5c)
#define GLOBAL_CTRL   (AUDIO_BASE + 0x60)
#define TX_DRQ        (1U << 7)
#define TX_ENABLE     (1U << 1)
#define FIFO_FLUSH    (1U << 31)
#define FIFO_SPACE(v) (((v) >> 16) & 0xffU)
#define DMA_CHANNEL   2U
/* Split one full write across both descriptors so priming the ring
 * does not insert silence between the first two blocks. */
#define PERIOD_BYTES (RT_AUDIO_REPLAY_MP_BLOCK_SIZE / 2)

/* Each DMA period must own whole cache lines. */
#if PERIOD_BYTES < 256 || RT_AUDIO_REPLAY_MP_BLOCK_SIZE % (2 * AIC_CACHE_LINE) || PERIOD_BYTES > 16384
#error "Select a 128-byte aligned replay block size between 512 and 32768"
#endif

static struct rt_audio_device codec;
static rt_base_t pa_pin;
static const rt_uint32_t rates[] = { 48000, 32000, 24000, 16000, 12000, 8000 };
static rt_uint32_t rate_index;
static int volume = 85;

enum playback_state
{
    PLAYBACK_IDLE,
    PLAYBACK_STARTING,
    PLAYBACK_RUNNING,
    PLAYBACK_DRAINING,
    PLAYBACK_FAILED,
    PLAYBACK_STOPPING,
};

static volatile enum playback_state playback;
static struct rt_completion period_done;
static struct rt_timer replay_timer;
static rt_tick_t last_period;
static rt_tick_t period_timeout;
static rt_uint32_t completed;
static rt_err_t dma_error;
rt_align(AIC_CACHE_LINE) static struct dma_task tasks[2];
rt_align(AIC_CACHE_LINE) static rt_uint8_t samples[2 * PERIOD_BYTES];

static void set_volume(int value)
{
    /* DVC4 gain: zero mutes, 0xa0 is unity, 0.75 dB per step. */
    volume = value;
    aic_write32(TX_DVC, ((value * 160U / 100U) << 24) | (1U << 1));
}

static rt_err_t codec_getcaps(struct rt_audio_device *audio, struct rt_audio_caps *caps)
{
    if (!caps)
    {
        return -RT_EINVAL;
    }
    if (caps->main_type == AUDIO_TYPE_QUERY)
    {
        caps->udata.mask = AUDIO_TYPE_OUTPUT | AUDIO_TYPE_MIXER;
    }
    else if (caps->main_type == AUDIO_TYPE_MIXER)
    {
        if (caps->sub_type == AUDIO_MIXER_QUERY)
        {
            caps->udata.mask = AUDIO_MIXER_VOLUME;
        }
        else if (caps->sub_type == AUDIO_MIXER_VOLUME)
        {
            caps->udata.value = volume;
        }
        else
        {
            return -RT_EINVAL;
        }
    }
    else if (caps->main_type == AUDIO_TYPE_OUTPUT)
    {
        switch (caps->sub_type)
        {
        case AUDIO_DSP_PARAM:
            caps->udata.config.samplerate = rates[rate_index];
            caps->udata.config.channels = 2;
            caps->udata.config.samplebits = 16;
            break;
        case AUDIO_DSP_SAMPLERATE:
            caps->udata.value = rates[rate_index];
            break;
        case AUDIO_DSP_CHANNELS:
            caps->udata.value = 2;
            break;
        case AUDIO_DSP_SAMPLEBITS:
            caps->udata.value = 16;
            break;
        default:
            return -RT_EINVAL;
        }
    }
    else
    {
        return -RT_EINVAL;
    }
    return RT_EOK;
}

static rt_err_t codec_configure(struct rt_audio_device *audio, struct rt_audio_caps *caps)
{
    rt_uint32_t rate;

    if (!caps)
    {
        return -RT_EINVAL;
    }
    if (caps->main_type == AUDIO_TYPE_MIXER && caps->sub_type == AUDIO_MIXER_VOLUME &&
        caps->udata.value >= 0 && caps->udata.value <= 100)
    {
        set_volume(caps->udata.value);
        return RT_EOK;
    }
    if (caps->main_type != AUDIO_TYPE_OUTPUT)
    {
        return -RT_EINVAL;
    }
    if (playback != PLAYBACK_IDLE || audio->replay->activated)
    {
        return -RT_EBUSY;
    }

    switch (caps->sub_type)
    {
    case AUDIO_DSP_CHANNELS:
        return caps->udata.value == 2 ? RT_EOK : -RT_EINVAL;
    case AUDIO_DSP_SAMPLEBITS:
        return caps->udata.value == 16 ? RT_EOK : -RT_EINVAL;
    case AUDIO_DSP_PARAM:
        if (caps->udata.config.channels != 2 || caps->udata.config.samplebits != 16)
        {
            return -RT_EINVAL;
        }
        rate = caps->udata.config.samplerate;
        break;
    case AUDIO_DSP_SAMPLERATE:
        rate = caps->udata.value;
        break;
    default:
        return -RT_EINVAL;
    }
    for (rt_uint32_t i = 0; i < sizeof(rates) / sizeof(rates[0]); i++)
    {
        if (rates[i] == rate)
        {
            rate_index = i;
            return RT_EOK;
        }
    }
    return -RT_EINVAL;
}

static void codec_buffer_info(struct rt_audio_device *audio, struct rt_audio_buf_info *info)
{
    info->buffer = samples;
    info->block_size = PERIOD_BYTES;
    info->block_count = 2;
    info->total_size = sizeof(samples);
}

static rt_ssize_t codec_transmit(struct rt_audio_device *audio, const void *data, void *rx, rt_size_t size)
{
    if (playback != PLAYBACK_FAILED)
    {
        aic_dma_clean((void *)data, size);
    }
    return size;
}

/* Called with interrupts masked. Stop DRQ and mute immediately. Only the
 * thread calling codec_stop may wait for DMA to relinquish the ring. */
static void playback_fail(rt_err_t error)
{
    /* DMA may still own both periods. Drain queued blocks into a private
     * buffer until the audio core acknowledges the stop request. */
    static rt_uint8_t sink[512];
    struct rt_audio_buf_info *info = &codec.replay->buf_info;
    rt_bool_t draining = playback == PLAYBACK_DRAINING;

    dma_error = error;
    playback = PLAYBACK_FAILED;
    aic_write32(FIFO_ENABLE, 0);
    rt_pin_write(pa_pin, PIN_HIGH);
    aic_write32(GLOBAL_CTRL, 0);
    aic_dma_cancel(DMA_CHANNEL);
    info->buffer = sink;
    info->block_size = sizeof(sink);
    info->block_count = 1;
    info->total_size = sizeof(sink);
    if (draining)
    {
        rt_completion_done(&period_done);
    }
}

/* The audio core waits for an empty queue before it calls stop. Detect
 * missing IRQs here, independently of the completion used for draining. */
static void replay_check(void *param)
{
    rt_base_t level = rt_hw_interrupt_disable();

    if (playback == PLAYBACK_RUNNING && rt_tick_get() - last_period >= period_timeout)
    {
        playback_fail(-RT_ETIMEOUT);
    }
    if (playback == PLAYBACK_FAILED && (codec.replay->event || rt_data_queue_len(&codec.replay->queue)))
    {
        /* A soft timer can wake the closing thread halfway through the
         * audio core's completion callback. Finish before it resumes. */
        rt_enter_critical();
        rt_hw_interrupt_enable(level);
        codec.replay->pos = 0;
        rt_audio_tx_complete(&codec);
        rt_exit_critical();
        return;
    }
    rt_hw_interrupt_enable(level);
}

static void dma_complete(rt_uint32_t channel, rt_err_t result)
{
    rt_uint32_t count;

    if (playback != PLAYBACK_RUNNING && playback != PLAYBACK_DRAINING)
    {
        return;
    }
    if (result != RT_EOK)
    {
        playback_fail(result);
        return;
    }
    /* A missed task interrupt breaks the ping-pong order. Never refill
     * a potentially active period. Unsigned subtraction handles wrap. */
    count = aic_dma_completed(channel);
    if (count - completed != 1U)
    {
        playback_fail(-RT_EIO);
        return;
    }
    completed = count;
    last_period = rt_tick_get();
    if (playback == PLAYBACK_DRAINING)
    {
        rt_completion_done(&period_done);
    }
    else
    {
        rt_audio_tx_complete(&codec);
    }
}

static rt_err_t codec_start(struct rt_audio_device *audio, int stream)
{
    rt_base_t level = rt_hw_interrupt_disable();
    rt_err_t ret = -RT_EBUSY;

    if (playback != PLAYBACK_IDLE)
    {
        rt_hw_interrupt_enable(level);
        return -RT_EBUSY;
    }
    playback = PLAYBACK_STARTING;
    rt_completion_init(&period_done);
    /* Four periods of signed 16-bit stereo plus scheduling margin. */
    period_timeout = rt_tick_from_millisecond(PERIOD_BYTES * 1000U / rates[rate_index] + 100U);
    if (!aic_dma_active(DMA_CHANNEL))
    {
        rt_hw_interrupt_enable(level);
        codec_buffer_info(audio, &audio->replay->buf_info);
        audio->replay->pos = 0;
        rt_audio_tx_complete(audio);
        rt_audio_tx_complete(audio);
        /* Enable both playback channels, zero on underrun, 64 free words. */
        aic_write32(TX_PLAYBACK, 0x300U | (7U << 4) | (rate_index << 1));
        aic_write32(TX_FIFO, FIFO_FLUSH | (64U << 8) | (1U << 2) | 3U);
        level = rt_hw_interrupt_disable();
        ret = aic_dma_start(DMA_CHANNEL, tasks, DMA_DST_REQUEST, dma_complete);
    }
    if (ret == RT_EOK)
    {
        completed = aic_dma_completed(DMA_CHANNEL);
        last_period = rt_tick_get();
        playback = PLAYBACK_RUNNING;
        aic_write32(FIFO_ENABLE, TX_DRQ);
        aic_write32(GLOBAL_CTRL, TX_ENABLE);
        rt_pin_write(pa_pin, PIN_LOW);
    }
    else
    {
        /* The core marks replay active even if start returns an error. */
        playback_fail(ret);
    }
    rt_timer_start(&replay_timer);
    rt_hw_interrupt_enable(level);
    return ret;
}

static rt_err_t codec_stop(struct rt_audio_device *audio, int stream)
{
    rt_err_t result = RT_EOK;
    rt_base_t level = rt_hw_interrupt_disable();

    if (playback == PLAYBACK_RUNNING)
    {
        /* The core signalled empty while refilling one half with silence.
         * Wait for the other half before disabling peripheral requests. */
        playback = PLAYBACK_DRAINING;
        rt_hw_interrupt_enable(level);
        result = rt_completion_wait(&period_done, period_timeout);
        level = rt_hw_interrupt_disable();
    }
    if (playback == PLAYBACK_FAILED)
    {
        result = dma_error;
    }
    playback = PLAYBACK_STOPPING;
    rt_timer_stop(&replay_timer);
    aic_write32(FIFO_ENABLE, 0);
    rt_hw_interrupt_enable(level);

    if (aic_dma_stop(DMA_CHANNEL) != RT_EOK && result == RT_EOK)
    {
        result = -RT_ETIMEOUT;
    }
    if (result == RT_EOK)
    {
        for (int retry = 0; retry < 20 && FIFO_SPACE(aic_read32(FIFO_STATUS)) < 128; retry++)
        {
            rt_thread_mdelay(1);
        }
        if (FIFO_SPACE(aic_read32(FIFO_STATUS)) < 128)
        {
            result = -RT_ETIMEOUT;
        }
    }
    rt_pin_write(pa_pin, PIN_HIGH);
    aic_write32(GLOBAL_CTRL, 0);
    playback = PLAYBACK_IDLE;
    return result;
}

static struct rt_audio_ops codec_ops = {
    .getcaps = codec_getcaps,
    .configure = codec_configure,
    .buffer_info = codec_buffer_info,
    .transmit = codec_transmit,
    .start = codec_start,
    .stop = codec_stop,
};

static int codec_init(void)
{
    rt_err_t result;

    pa_pin = rt_pin_get(BSP_AUDIO_PA_PIN);
    if (pa_pin < 0)
    {
        return -RT_EINVAL;
    }
    /* Preload the inactive level before enabling the output driver. */
    rt_pin_write(pa_pin, PIN_HIGH);
    rt_pin_mode(pa_pin, PIN_MODE_OUTPUT);
    rt_pin_write(pa_pin, PIN_HIGH);
    result = aic_audio_clock_enable();
    if (result != RT_EOK)
    {
        return result;
    }
    /* D21x User Manual 9.8.6.21-22. Ramp DSPK1 to unity in 4 ms
     * (128 units per 16 us). DVC4 controls the user volume. */
    aic_write32(FADE_VOLUME, (0x7fffU << 16) | 0x7fffU);
    aic_write32(FADE_CTRL, (128U << 16) | (4U << 12) | (1U << 2) | 1U);
    aic_write32(TX_MIXER, (1U << 8) | (1U << 1));
    set_volume(volume);
    aic_write32(TX_SDM, aic_read32(TX_SDM) | (1U << 1));
    aic_write32(TX_PWM, aic_read32(TX_PWM) | (1U << 4) | (1U << 7) | (1U << 3));
    for (int i = 0; i < 2; i++)
    {
        /* SDRAM to codec TX request 14, fixed destination, 32-bit words. */
        tasks[i].cfg = 1U | (2U << 9) | (14U << 16) | (1U << 24) | (2U << 25);
        tasks[i].src = (rt_ubase_t)&samples[i * PERIOD_BYTES];
        tasks[i].dst = TX_DATA;
        tasks[i].len = PERIOD_BYTES;
        tasks[i].next = (rt_ubase_t)&tasks[1 - i];
    }
    aic_dma_clean(tasks, sizeof(tasks));
    rt_timer_init(&replay_timer, "sndmon", replay_check, RT_NULL, rt_tick_from_millisecond(5), RT_TIMER_FLAG_PERIODIC);
    codec.ops = &codec_ops;
    result = rt_audio_register(&codec, "sound0", RT_DEVICE_FLAG_WRONLY | RT_DEVICE_FLAG_STANDALONE, RT_NULL);
    if (result != RT_EOK)
    {
        rt_timer_detach(&replay_timer);
        if (rt_device_find("sound0") == &codec.parent)
        {
            rt_device_unregister(&codec.parent);
        }
    }
    return result;
}
INIT_COMPONENT_EXPORT(codec_init);
