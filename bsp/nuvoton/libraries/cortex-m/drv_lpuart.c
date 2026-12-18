/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "drv_uart.h"
#if defined(RT_SERIAL_USING_DMA)
#include "drv_pdma.h"
#endif

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.lpuart"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#define CONFIG_LPUART_USE_IDLE_TIMER

#if defined(CONFIG_LPUART_USE_IDLE_TIMER)
#define CONFIG_LPPDMA_USE_IT             (NU_PDMA_EVENT_TRANSFER_DONE)
#define CONFIG_LPUART_USE_RXDMA_IT       (LPUART_INTEN_RLSIEN_Msk | LPUART_INTEN_RXPDMAEN_Msk | LPUART_INTEN_RXTOIEN_Msk | LPUART_INTEN_TOCNTEN_Msk)
#define CONFIG_LPUART_IDLE_TIMEOUT_VALUE (50)
#define CONFIG_LPPDMA_IDLE_TIMEOUT_VALUE (0)
#else
#define CONFIG_LPPDMA_USE_IT             (NU_PDMA_EVENT_TRANSFER_DONE | NU_PDMA_EVENT_TIMEOUT)
#define CONFIG_LPUART_USE_RXDMA_IT       (LPUART_INTEN_RLSIEN_Msk | LPUART_INTEN_RXPDMAEN_Msk)
#define CONFIG_LPPDMA_IDLE_TIMEOUT_VALUE (1000000 * 10 * (1 + psNuUart->dev.config.data_bits + (psNuUart->dev.config.stop_bits + 1)) / psNuUart->dev.config.baud_rate)
#endif

#define CONFIG_LPUART_USE_TXDMA_IT (LPUART_INTEN_TXPDMAEN_Msk)

#if defined(SYS_LPUART0RST)
#define NU_LPUART_RST(_idx) SYS_LPUART##_idx##RST
#else
#define NU_LPUART_RST(_idx) LPUART##_idx##_RST
#endif

#if defined(LPPDMA_IDX)
#define MAKE_PDMA_LPUART_TX(x) NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPUART##x##_TX)
#define MAKE_PDMA_LPUART_RX(x) NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPUART##x##_RX)
#else
#define MAKE_PDMA_LPUART_TX(x) LPPDMA_LPUART##x##_TX
#define MAKE_PDMA_LPUART_RX(x) LPPDMA_LPUART##x##_RX
#endif

/* Types / Structures ---------------------------------------------------------*/
enum
{
    LPUART_START = -1,
#if defined(BSP_USING_LPUART0)
    LPUART0_IDX,
#endif
    LPUART_CNT
};

struct nu_lpuart_rxbuf_ctx
{
    rt_uint8_t *pu8RxBuf;
    rt_uint32_t bufsize;
    rt_uint32_t put_index;
    rt_uint32_t reserved;
};
typedef struct nu_lpuart_rxbuf_ctx *nu_lpuart_rxbuf_ctx_t;

struct nu_lpuart
{
    rt_serial_t dev;
    char *name;
    LPUART_T *base;
    rt_uint32_t rst;
    IRQn_Type irqn;

#if defined(RT_SERIAL_USING_DMA)
    rt_uint32_t dma_flag;
    rt_int32_t pdma_perp_tx;
    rt_int32_t pdma_chanid_tx;

    rt_int32_t pdma_perp_rx;
    rt_int32_t pdma_chanid_rx;

    nu_pdma_desc_t pdma_rx_desc;
    struct nu_lpuart_rxbuf_ctx dmabuf;
#endif
};
typedef struct nu_lpuart *nu_lpuart_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_lpuart_configure(struct rt_serial_device *serial, struct serial_configure *cfg);
static rt_err_t nu_lpuart_control(struct rt_serial_device *serial, int cmd, void *arg);
static int nu_lpuart_send(struct rt_serial_device *serial, char c);
static int nu_lpuart_receive(struct rt_serial_device *serial);
static void nu_lpuart_isr(nu_lpuart_t psNuUart);

#if defined(RT_SERIAL_USING_DMA)
static rt_ssize_t nu_lpuart_dma_transmit(struct rt_serial_device *serial, rt_uint8_t *buf, rt_size_t size, int direction);
static void nu_pdma_lpuart_rx_cb(void *pvOwner, rt_uint32_t u32Events);
static void nu_pdma_lpuart_tx_cb(void *pvOwner, rt_uint32_t u32Events);
#endif

/* Static Variables ----------------------------------------------------------*/
static const struct rt_uart_ops nu_lpuart_ops = {
    .configure = nu_lpuart_configure,
    .control = nu_lpuart_control,
    .putc = nu_lpuart_send,
    .getc = nu_lpuart_receive,
#if defined(RT_SERIAL_USING_DMA)
    .dma_transmit = nu_lpuart_dma_transmit
#else
    .dma_transmit = RT_NULL
#endif
};

static const struct serial_configure nu_lpuart_default_config = RT_SERIAL_CONFIG_DEFAULT;

#if defined(RT_SERIAL_USING_DMA)
#define MAKE_LPUART_INSTANCE(x, t, r) \
    {                                 \
        .name = "lpuart" #x,          \
        .base = LPUART##x,            \
        .rst = NU_LPUART_RST(x),      \
        .irqn = LPUART##x##_IRQn,     \
        .pdma_perp_tx = t,            \
        .pdma_perp_rx = r,            \
    },
#else
#define MAKE_LPUART_INSTANCE(x, t, r) \
    {                                 \
        .name = "lpuart" #x,          \
        .base = LPUART##x,            \
        .rst = NU_LPUART_RST(x),      \
        .irqn = LPUART##x##_IRQn,     \
    },
#endif

static struct nu_lpuart nu_lpuart_arr[] = {
#if defined(BSP_USING_LPUART0)
    MAKE_LPUART_INSTANCE(0,
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_USING_LPUART0_TX_DMA) && defined(LPPDMA_LPUART0_TX)
                         MAKE_PDMA_LPUART_TX(0),
#else
                         NU_PDMA_UNUSED,
#endif
#if defined(RT_SERIAL_USING_DMA) && defined(BSP_USING_LPUART0_RX_DMA) && defined(LPPDMA_LPUART0_RX)
                         MAKE_PDMA_LPUART_RX(0)
#else
                         NU_PDMA_UNUSED
#endif
                             )
#endif
};

/* Functions Implementation --------------------------------------------------*/
#if defined(BSP_USING_LPUART0)
void LPUART0_IRQHandler(void)
{
    rt_interrupt_enter();
    nu_lpuart_isr(&nu_lpuart_arr[LPUART0_IDX]);
    rt_interrupt_leave();
}
#endif

static void nu_lpuart_isr(nu_lpuart_t psNuUart)
{
    LPUART_T *base = psNuUart->base;
    rt_uint32_t u32IntSts = base->INTSTS;
    rt_uint32_t u32FIFOSts = base->FIFOSTS;

#if defined(RT_SERIAL_USING_DMA)
    if (u32IntSts & LPUART_INTSTS_HWRLSIF_Msk)
    {
        base->FIFO |= LPUART_FIFO_RXRST_Msk;
        base->FIFOSTS = (LPUART_FIFOSTS_BIF_Msk | LPUART_FIFOSTS_FEF_Msk | LPUART_FIFOSTS_PEF_Msk);
        return;
    }

#if defined(CONFIG_LPUART_USE_IDLE_TIMER)
    if (u32IntSts & LPUART_INTSTS_HWTOIF_Msk)
    {
        nu_pdma_lpuart_rx_cb((void *)psNuUart, NU_PDMA_EVENT_TIMEOUT);
        base->INTSTS = u32IntSts;
        return;
    }
#endif
#endif

    if (u32IntSts & (LPUART_INTSTS_RDAINT_Msk | LPUART_INTSTS_RXTOINT_Msk))
    {
        rt_hw_serial_isr(&psNuUart->dev, RT_SERIAL_EVENT_RX_IND);
    }

    base->INTSTS = u32IntSts;
    base->FIFOSTS = u32FIFOSts;
}

void nu_lpuart_set_rs485aud(struct rt_serial_device *serial, rt_bool_t bRTSActiveLowLevel)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    LPUART_T *base;

    RT_ASSERT(serial);
    base = psNuUart->base;

    LPUART_SelectRS485Mode(base, LPUART_ALTCTL_RS485AUD_Msk, 0);

    if (bRTSActiveLowLevel)
    {
        base->MODEM |= LPUART_MODEM_RTSACTLV_Msk;
    }
    else
    {
        base->MODEM &= ~LPUART_MODEM_RTSACTLV_Msk;
    }

    LOG_I("Set %s to RS-485 AUD function mode. ActiveLowLevel-%s", psNuUart->name, bRTSActiveLowLevel ? "YES" : "NO");
}

static rt_err_t nu_lpuart_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    rt_err_t ret = RT_EOK;
    rt_uint32_t uart_word_len = 0, uart_stop_bit = 0, uart_parity = 0;
    LPUART_T *base;

    RT_ASSERT(serial);
    RT_ASSERT(cfg);
    RT_ASSERT(cfg->baud_rate != 0);

    base = psNuUart->base;

    switch (cfg->data_bits)
    {
    case DATA_BITS_5:
        uart_word_len = LPUART_WORD_LEN_5;
        break;
    case DATA_BITS_6:
        uart_word_len = LPUART_WORD_LEN_6;
        break;
    case DATA_BITS_7:
        uart_word_len = LPUART_WORD_LEN_7;
        break;
    case DATA_BITS_8:
        uart_word_len = LPUART_WORD_LEN_8;
        break;
    default:
        LOG_E("Unsupported data length.");
        ret = -RT_EINVAL;
        goto exit_nu_lpuart_configure;
    }

    switch (cfg->stop_bits)
    {
    case STOP_BITS_1:
        uart_stop_bit = LPUART_STOP_BIT_1;
        break;
    case STOP_BITS_2:
        uart_stop_bit = LPUART_STOP_BIT_2;
        break;
    default:
        LOG_E("Unsupported stop bit.");
        ret = -RT_EINVAL;
        goto exit_nu_lpuart_configure;
    }

    switch (cfg->parity)
    {
    case PARITY_NONE:
        uart_parity = LPUART_PARITY_NONE;
        break;
    case PARITY_ODD:
        uart_parity = LPUART_PARITY_ODD;
        break;
    case PARITY_EVEN:
        uart_parity = LPUART_PARITY_EVEN;
        break;
    default:
        LOG_E("Unsupported parity.");
        ret = -RT_EINVAL;
        goto exit_nu_lpuart_configure;
    }

    SYS_ResetModule(psNuUart->rst);
    LPUART_Open(base, cfg->baud_rate);

    LPUART_SetLineConfig(base, 0, uart_word_len, uart_parity, uart_stop_bit);

    NVIC_EnableIRQ(psNuUart->irqn);

exit_nu_lpuart_configure:
    if (ret != RT_EOK)
    {
        LPUART_Close(base);
    }

    return ret;
}

#if defined(RT_SERIAL_USING_DMA)
static void nu_pdma_lpuart_rxbuf_free(nu_lpuart_t psNuUart)
{
    struct rt_serial_device *serial = (struct rt_serial_device *)psNuUart;

#if defined(RT_USING_CACHE)
    if ((serial->config.bufsz > 0) && psNuUart->dmabuf.pu8RxBuf)
    {
        rt_free_align(psNuUart->dmabuf.pu8RxBuf);
    }
#else
    (void)serial;
#endif

    psNuUart->dmabuf.pu8RxBuf = RT_NULL;
    psNuUart->dmabuf.bufsize = 0;
    psNuUart->dmabuf.put_index = 0;
}

static rt_err_t nu_pdma_lpuart_rx_config(nu_lpuart_t psNuUart, rt_uint8_t *pu8Buf, rt_int32_t i32TriggerLen)
{
    struct rt_serial_device *serial = (struct rt_serial_device *)psNuUart;
    rt_err_t result = RT_EOK;
    struct nu_pdma_chn_cb sChnCB;
    LPUART_T *base = psNuUart->base;

    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_lpuart_rx_cb;
    sChnCB.m_pvUserData = (void *)psNuUart;

    nu_pdma_filtering_set(psNuUart->pdma_chanid_rx, CONFIG_LPPDMA_USE_IT);
    result = nu_pdma_callback_register(psNuUart->pdma_chanid_rx, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_lpuart_rx_config;
    }

    if (serial->config.bufsz == 0)
    {
        psNuUart->dmabuf.bufsize = i32TriggerLen;
        psNuUart->dmabuf.put_index = 0;
        psNuUart->dmabuf.pu8RxBuf = pu8Buf;

        result = nu_pdma_transfer(psNuUart->pdma_chanid_rx,
                                  8,
                                  (rt_uint32_t)&base->DAT,
                                  (rt_uint32_t)pu8Buf,
                                  i32TriggerLen,
                                  CONFIG_LPPDMA_IDLE_TIMEOUT_VALUE);
        if (result != RT_EOK)
        {
            goto exit_nu_pdma_lpuart_rx_config;
        }
    }
    else
    {
        struct rt_serial_rx_fifo *rx_fifo = (struct rt_serial_rx_fifo *)serial->serial_rx;

#if defined(RT_USING_CACHE)
        nu_pdma_lpuart_rxbuf_free(psNuUart);
        psNuUart->dmabuf.pu8RxBuf = rt_malloc_align(RT_ALIGN(i32TriggerLen, 32), 32);
        if (psNuUart->dmabuf.pu8RxBuf == RT_NULL)
        {
            LOG_E("Failed to allocate dma memory %d.", i32TriggerLen);
            result = -RT_ENOMEM;
            goto exit_nu_pdma_lpuart_rx_config;
        }
        rx_fifo->buffer = (rt_uint8_t *)psNuUart->dmabuf.pu8RxBuf;
        rt_memset(rx_fifo->buffer, 0, i32TriggerLen);
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, rx_fifo->buffer, RT_ALIGN(i32TriggerLen, 32));
#else
        psNuUart->dmabuf.pu8RxBuf = rx_fifo->buffer;
#endif
        psNuUart->dmabuf.bufsize = i32TriggerLen;
        psNuUart->dmabuf.put_index = 0;

        result = nu_pdma_desc_setup(psNuUart->pdma_chanid_rx,
                                    psNuUart->pdma_rx_desc,
                                    8,
                                    (rt_uint32_t)&base->DAT,
                                    (rt_uint32_t)rx_fifo->buffer,
                                    i32TriggerLen,
                                    psNuUart->pdma_rx_desc,
                                    0);
        if (result != RT_EOK)
        {
            goto exit_nu_pdma_lpuart_rx_config;
        }

        result = nu_pdma_sg_transfer(psNuUart->pdma_chanid_rx, psNuUart->pdma_rx_desc, CONFIG_LPPDMA_IDLE_TIMEOUT_VALUE);
        if (result != RT_EOK)
        {
            goto exit_nu_pdma_lpuart_rx_config;
        }
    }

#if defined(CONFIG_LPUART_USE_IDLE_TIMER)
    LPUART_SetTimeoutCnt(base, CONFIG_LPUART_IDLE_TIMEOUT_VALUE);
    LPUART_BUS_IDLE_TIMEOUT_ENABLE(base);
#endif

    LPUART_ENABLE_INT(base, CONFIG_LPUART_USE_RXDMA_IT);

exit_nu_pdma_lpuart_rx_config:
    if ((result != RT_EOK) && (serial->config.bufsz != 0))
    {
        nu_pdma_lpuart_rxbuf_free(psNuUart);
    }
    return result;
}

static void nu_pdma_lpuart_rx_cb(void *pvOwner, rt_uint32_t u32Events)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)pvOwner;
    struct rt_serial_device *serial = (struct rt_serial_device *)psNuUart;
    rt_size_t recv_len = 0;
    rt_int32_t xferred = 0;
    rt_uint32_t dma_put_index = 0;
    LPUART_T *base;
    nu_lpuart_rxbuf_ctx_t psNuRxBufCtx;

    RT_ASSERT(psNuUart);
    base = psNuUart->base;
    psNuRxBufCtx = &psNuUart->dmabuf;

    if (psNuRxBufCtx->bufsize == 0)
    {
        return;
    }

    xferred = nu_pdma_transferred_byte_get(psNuUart->pdma_chanid_rx, psNuRxBufCtx->bufsize);
    if (xferred >= 0)
    {
        dma_put_index = (rt_uint32_t)xferred;
    }
    if (u32Events & (NU_PDMA_EVENT_TRANSFER_DONE | NU_PDMA_EVENT_TIMEOUT))
    {
        if (u32Events & NU_PDMA_EVENT_TRANSFER_DONE)
        {
            dma_put_index = psNuRxBufCtx->bufsize;
        }
        else if ((u32Events & NU_PDMA_EVENT_TIMEOUT) && !LPUART_GET_RX_EMPTY(base))
        {
            return;
        }

        if (dma_put_index >= psNuRxBufCtx->put_index)
        {
            recv_len = dma_put_index - psNuRxBufCtx->put_index;
        }
        else
        {
            recv_len = psNuRxBufCtx->bufsize - psNuRxBufCtx->put_index + dma_put_index;
        }
        if (recv_len > 0)
        {
            psNuRxBufCtx->put_index = dma_put_index % psNuRxBufCtx->bufsize;
        }
    }

    if ((serial->config.bufsz == 0) && (u32Events & NU_PDMA_EVENT_TRANSFER_DONE))
    {
        recv_len = psNuRxBufCtx->bufsize;
    }

    if (recv_len > 0)
    {
#if defined(RT_USING_CACHE)
        if (psNuRxBufCtx->pu8RxBuf != RT_NULL)
        {
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, psNuRxBufCtx->pu8RxBuf, RT_ALIGN(psNuRxBufCtx->bufsize, 32));
        }
#endif
        rt_hw_serial_isr(&psNuUart->dev, RT_SERIAL_EVENT_RX_DMADONE | (recv_len << 8));
    }
}

static rt_err_t nu_pdma_lpuart_tx_config(nu_lpuart_t psNuUart)
{
    struct nu_pdma_chn_cb sChnCB;
    RT_ASSERT(psNuUart);

    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_lpuart_tx_cb;
    sChnCB.m_pvUserData = (void *)psNuUart;

    nu_pdma_filtering_set(psNuUart->pdma_chanid_tx, NU_PDMA_EVENT_TRANSFER_DONE);
    return nu_pdma_callback_register(psNuUart->pdma_chanid_tx, &sChnCB);
}

static void nu_pdma_lpuart_tx_cb(void *pvOwner, rt_uint32_t u32Events)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)pvOwner;
    RT_ASSERT(psNuUart);

    LPUART_DISABLE_INT(psNuUart->base, CONFIG_LPUART_USE_TXDMA_IT);

    if (u32Events & NU_PDMA_EVENT_TRANSFER_DONE)
    {
        rt_hw_serial_isr(&psNuUart->dev, RT_SERIAL_EVENT_TX_DMADONE);
    }
}

static rt_ssize_t nu_lpuart_dma_transmit(struct rt_serial_device *serial, rt_uint8_t *buf, rt_size_t size, int direction)
{
    rt_err_t result = RT_EOK;
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    LPUART_T *base;

    RT_ASSERT(serial);
    RT_ASSERT(buf);

    base = psNuUart->base;
    if (direction == RT_SERIAL_DMA_TX)
    {
#if defined(RT_USING_CACHE)
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)buf, size);
#endif
        result = nu_pdma_transfer(psNuUart->pdma_chanid_tx,
                                  8,
                                  (rt_uint32_t)buf,
                                  (rt_uint32_t)&base->DAT,
                                  size,
                                  0);
        if (result == RT_EOK)
        {
            LPUART_ENABLE_INT(base, CONFIG_LPUART_USE_TXDMA_IT);
        }
    }
    else if (direction == RT_SERIAL_DMA_RX)
    {
        LPUART_DISABLE_INT(base, CONFIG_LPUART_USE_RXDMA_IT);
        result = nu_pdma_lpuart_rx_config(psNuUart, buf, size);
    }
    else
    {
        result = -RT_ERROR;
    }

    return result;
}

static int nu_hw_lpuart_dma_allocate(nu_lpuart_t psNuUart)
{
    RT_ASSERT(psNuUart);

    psNuUart->pdma_chanid_tx = -1;
    psNuUart->pdma_chanid_rx = -1;

    if (psNuUart->pdma_perp_tx != NU_PDMA_UNUSED)
    {
        psNuUart->pdma_chanid_tx = nu_pdma_channel_allocate(psNuUart->pdma_perp_tx);
        if (psNuUart->pdma_chanid_tx >= 0)
        {
            psNuUart->dma_flag |= RT_DEVICE_FLAG_DMA_TX;
        }
    }

    if (psNuUart->pdma_perp_rx != NU_PDMA_UNUSED)
    {
        psNuUart->pdma_chanid_rx = nu_pdma_channel_allocate(psNuUart->pdma_perp_rx);
        if (psNuUart->pdma_chanid_rx >= 0)
        {
            rt_err_t ret = nu_pdma_sgtbls_allocate(psNuUart->pdma_chanid_rx, &psNuUart->pdma_rx_desc, 1);
            if (ret == RT_EOK)
            {
                psNuUart->dma_flag |= RT_DEVICE_FLAG_DMA_RX;
            }
            else
            {
                nu_pdma_channel_free(psNuUart->pdma_chanid_rx);
                psNuUart->pdma_chanid_rx = -1;
            }
        }
    }

    return RT_EOK;
}
#endif /* RT_SERIAL_USING_DMA */

static rt_err_t nu_lpuart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    rt_err_t result = RT_EOK;
    rt_ubase_t ctrl_arg = (rt_ubase_t)arg;
    LPUART_T *base;

    RT_ASSERT(serial);
    base = psNuUart->base;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX)
        {
            LPUART_DISABLE_INT(base, LPUART_INTEN_RDAIEN_Msk | LPUART_INTEN_RXTOIEN_Msk | LPUART_INTEN_TOCNTEN_Msk);
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_DMA_RX)
        {
#if defined(RT_SERIAL_USING_DMA)
            if (psNuUart->dma_flag & RT_DEVICE_FLAG_DMA_RX)
            {
                nu_pdma_channel_terminate(psNuUart->pdma_chanid_rx);
                nu_pdma_lpuart_rxbuf_free(psNuUart);
            }
            LPUART_DISABLE_INT(base, CONFIG_LPUART_USE_RXDMA_IT);
#if defined(CONFIG_LPUART_USE_IDLE_TIMER)
            LPUART_BUS_IDLE_TIMEOUT_DISABLE(base);
#endif
#endif
        }
        break;

    case RT_DEVICE_CTRL_SET_INT:
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX)
        {
            LPUART_ENABLE_INT(base, LPUART_INTEN_RDAIEN_Msk | LPUART_INTEN_RXTOIEN_Msk | LPUART_INTEN_TOCNTEN_Msk);
        }
        break;

#if defined(RT_SERIAL_USING_DMA)
    case RT_DEVICE_CTRL_CONFIG:
        if (ctrl_arg == RT_DEVICE_FLAG_DMA_RX)
        {
            struct rt_serial_rx_fifo *rx_fifo = (struct rt_serial_rx_fifo *)serial->serial_rx;
            result = nu_pdma_lpuart_rx_config(psNuUart, rx_fifo->buffer, serial->config.bufsz);
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_DMA_TX)
        {
            result = nu_pdma_lpuart_tx_config(psNuUart);
        }
        break;
#endif

    case RT_DEVICE_CTRL_CLOSE:
        NVIC_DisableIRQ(psNuUart->irqn);
#if defined(RT_SERIAL_USING_DMA)
#if defined(CONFIG_LPUART_USE_IDLE_TIMER)
        LPUART_BUS_IDLE_TIMEOUT_DISABLE(base);
#endif
        LPUART_DISABLE_INT(base, LPUART_INTEN_RLSIEN_Msk | LPUART_INTEN_RXPDMAEN_Msk | LPUART_INTEN_TXPDMAEN_Msk);
        if (psNuUart->dma_flag != 0)
        {
            if (psNuUart->pdma_chanid_tx >= 0)
            {
                nu_pdma_channel_terminate(psNuUart->pdma_chanid_tx);
            }
            if (psNuUart->pdma_chanid_rx >= 0)
            {
                nu_pdma_channel_terminate(psNuUart->pdma_chanid_rx);
            }
            nu_pdma_lpuart_rxbuf_free(psNuUart);
        }
#endif
        LPUART_Close(base);
        break;

    default:
        result = -RT_EINVAL;
        break;
    }

    return result;
}

static int nu_lpuart_send(struct rt_serial_device *serial, char c)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    LPUART_T *base;

    RT_ASSERT(serial);
    base = psNuUart->base;

    while (LPUART_IS_TX_FULL(base));
    LPUART_WRITE(base, c);

    return 1;
}

static int nu_lpuart_receive(struct rt_serial_device *serial)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    LPUART_T *base;

    RT_ASSERT(serial);
    base = psNuUart->base;

    if (LPUART_GET_RX_EMPTY(base))
    {
        return -1;
    }

    return LPUART_READ(base);
}

#define NU_LPUART_MODEM_LOOPBACK_Msk (0x10UL)

void nu_lpuart_set_loopback(struct rt_serial_device *serial, rt_bool_t bOn)
{
    nu_lpuart_t psNuUart = (nu_lpuart_t)serial;
    LPUART_T *base;

    RT_ASSERT(serial);
    base = psNuUart->base;

    if (bOn)
    {
        base->MODEM |= NU_LPUART_MODEM_LOOPBACK_Msk;
    }
    else
    {
        base->MODEM &= ~NU_LPUART_MODEM_LOOPBACK_Msk;
    }
}

static int rt_hw_lpuart_init(void)
{
    int i;
    rt_uint32_t flag;
    rt_err_t ret = RT_EOK;

    for (i = (LPUART_START + 1); i < LPUART_CNT; i++)
    {
        flag = RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX;

        nu_lpuart_arr[i].dev.ops = &nu_lpuart_ops;
        nu_lpuart_arr[i].dev.config = nu_lpuart_default_config;

#if defined(RT_SERIAL_USING_DMA)
        nu_lpuart_arr[i].dma_flag = 0;
        nu_hw_lpuart_dma_allocate(&nu_lpuart_arr[i]);
        flag |= nu_lpuart_arr[i].dma_flag;
        rt_memset(&nu_lpuart_arr[i].dmabuf, 0, sizeof(struct nu_lpuart_rxbuf_ctx));
#endif

        ret = rt_hw_serial_register(&nu_lpuart_arr[i].dev, nu_lpuart_arr[i].name, flag, RT_NULL);
        RT_ASSERT(ret == RT_EOK);
    }

    return ret;
}
INIT_DEVICE_EXPORT(rt_hw_lpuart_init);
