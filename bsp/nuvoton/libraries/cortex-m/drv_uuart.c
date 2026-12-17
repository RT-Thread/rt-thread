/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#include "drv_pdma.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.uuart"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(RT_SERIAL_USING_DMA)

#if defined(BSP_USING_UUART0_TX_DMA)
#define UUART0_DMA_TX_INIT .pdma_perp_tx = PDMA_USCI0_TX,
#else
#define UUART0_DMA_TX_INIT .pdma_perp_tx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_UUART0_RX_DMA)
#define UUART0_DMA_RX_INIT .pdma_perp_rx = PDMA_USCI0_RX, \
                           .rx_write_offset = 0,
#else
#define UUART0_DMA_RX_INIT .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_UUART1_TX_DMA)
#define UUART1_DMA_TX_INIT .pdma_perp_tx = PDMA_USCI1_TX,
#else
#define UUART1_DMA_TX_INIT .pdma_perp_tx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_UUART1_RX_DMA)
#define UUART1_DMA_RX_INIT .pdma_perp_rx = PDMA_USCI1_RX, \
                           .rx_write_offset = 0,
#else
#define UUART1_DMA_RX_INIT .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#endif

#define DEFINE_NU_UUART(_idx, _rst, _irqn, _tx_init, _rx_init) \
    {                                                          \
        .m_module = {                                          \
            .name = "uuart" #_idx,                             \
            .base = UUART##_idx,                               \
            .RstId = _rst,                                     \
            .eIRQn = _irqn,                                    \
        },                                                     \
        _tx_init _rx_init                                      \
    }

#define DEFINE_UUART_IRQ_HANDLER(_idx)                  \
    void USCI##_idx##_IRQHandler(void)                  \
    {                                                   \
        rt_interrupt_enter();                           \
                                                        \
        nu_uuart_isr(&nu_uuart_arr[UUART##_idx##_IDX]); \
                                                        \
        rt_interrupt_leave();                           \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    UUART_START = -1,
#if defined(BSP_USING_UUART0)
    UUART0_IDX,
#endif
#if defined(BSP_USING_UUART1)
    UUART1_IDX,
#endif
    UUART_CNT
};

struct nu_uuart
{
    rt_serial_t dev;
    const struct nu_module m_module;
#if defined(RT_SERIAL_USING_DMA)
    rt_uint32_t dma_flag;
    rt_int32_t pdma_perp_tx;
    rt_int32_t pdma_chanid_tx;

    rt_int32_t pdma_perp_rx;
    rt_int32_t pdma_chanid_rx;
    rt_int32_t rx_write_offset;
    rt_int32_t rxdma_trigger_len;
    rt_uint8_t *rxdma_buf;

    nu_pdma_desc_t pdma_rx_desc;
#endif
};
typedef struct nu_uuart *nu_uuart_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_uuart_configure(struct rt_serial_device *serial, struct serial_configure *cfg);
static rt_err_t nu_uuart_control(struct rt_serial_device *serial, int cmd, void *arg);
static int nu_uuart_send(struct rt_serial_device *serial, char c);
static int nu_uuart_receive(struct rt_serial_device *serial);
static void nu_uuart_isr(nu_uuart_t serial);
#if defined(RT_SERIAL_USING_DMA)
static rt_ssize_t nu_uuart_dma_transmit(struct rt_serial_device *serial, rt_uint8_t *buf, rt_size_t size, int direction);
static void nu_pdma_uuart_rx_cb(void *pvOwner, rt_uint32_t u32Events);
static void nu_pdma_uuart_tx_cb(void *pvOwner, rt_uint32_t u32Events);
#endif

/* Static Variables ----------------------------------------------------------*/
static const struct rt_uart_ops nu_uuart_ops = {
    .configure = nu_uuart_configure,
    .control = nu_uuart_control,
    .putc = nu_uuart_send,
    .getc = nu_uuart_receive,
#if defined(RT_SERIAL_USING_DMA)
    .dma_transmit = nu_uuart_dma_transmit
#else
    .dma_transmit = RT_NULL
#endif
};

static const struct serial_configure nu_uuart_default_config =
    RT_SERIAL_CONFIG_DEFAULT;

static struct nu_uuart nu_uuart_arr[] = {
#if defined(BSP_USING_UUART0)
    DEFINE_NU_UUART(0, USCI0_RST, USCI0_IRQn,
#if defined(RT_SERIAL_USING_DMA)
                    UUART0_DMA_TX_INIT,
                    UUART0_DMA_RX_INIT
#else
                    ,
#endif
                    ),
#endif

#if defined(BSP_USING_UUART1)
    DEFINE_NU_UUART(1, USCI1_RST, USCI1_IRQn,
#if defined(RT_SERIAL_USING_DMA)
                    UUART1_DMA_TX_INIT,
                    UUART1_DMA_RX_INIT
#else
                    ,
#endif
                    ),
#endif
}; /* uuart nu_uuart */

/* Functions Implementation --------------------------------------------------*/
#if defined(BSP_USING_UUART0)
DEFINE_UUART_IRQ_HANDLER(0)
#endif

#if defined(BSP_USING_UUART1)
DEFINE_UUART_IRQ_HANDLER(1)
#endif

/**
 * All UUART interrupt service routine
 */
static void nu_uuart_isr(nu_uuart_t serial)
{
    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)((nu_uuart_t)serial)->m_module.base;

    /* Get interrupt event */
    rt_uint32_t u32IntSts = uuart_base->PROTSTS;
    rt_uint32_t u32FIFOSts = uuart_base->BUFSTS;

    if (u32IntSts & (UUART_PROTSTS_PARITYERR_Msk | UUART_PROTSTS_FRMERR_Msk | UUART_PROTSTS_BREAK_Msk))
    {
        uuart_base->PROTSTS = (UUART_PROTSTS_PARITYERR_Msk | UUART_PROTSTS_FRMERR_Msk | UUART_PROTSTS_BREAK_Msk);
        return;
    }
    if (u32IntSts & UUART_PROTSTS_RXENDIF_Msk)
    {
        rt_hw_serial_isr(&serial->dev, RT_SERIAL_EVENT_RX_IND);
    }
    uuart_base->PROTSTS = u32IntSts;
    uuart_base->BUFSTS = u32FIFOSts;
}

/**
 * Configure uuart port
 */
static rt_err_t nu_uuart_configure(struct rt_serial_device *serial, struct serial_configure *cfg)
{
    rt_err_t ret = RT_EOK;
    rt_uint32_t uuart_word_len = 0;
    rt_uint32_t uuart_stop_bit = 0;
    rt_uint32_t uuart_parity = 0;
    RT_ASSERT(serial);
    RT_ASSERT(cfg);

    /* Check baud rate */
    RT_ASSERT(cfg->baud_rate);

    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)((nu_uuart_t)serial)->m_module.base;

    /* Check word len */
    switch (cfg->data_bits)
    {
    case DATA_BITS_5:
        LOG_W("Unsupported data length");
        ret = -RT_EINVAL;
        goto exit_nu_uuart_configure;

    case DATA_BITS_6:
        uuart_word_len = UUART_WORD_LEN_6;
        break;

    case DATA_BITS_7:
        uuart_word_len = UUART_WORD_LEN_7;
        break;

    case DATA_BITS_8:
        uuart_word_len = UUART_WORD_LEN_8;
        break;

    default:
        LOG_W("Unsupported data length");
        ret = -RT_EINVAL;
        goto exit_nu_uuart_configure;
    }
    switch (cfg->stop_bits)
    {
    case STOP_BITS_1:
        uuart_stop_bit = UUART_STOP_BIT_1;
        break;

    case STOP_BITS_2:
        uuart_stop_bit = UUART_STOP_BIT_2;
        break;

    default:
        LOG_W("Unsupported stop bit");
        ret = -RT_EINVAL;
        goto exit_nu_uuart_configure;
    }
    switch (cfg->parity)
    {
    case PARITY_NONE:
        uuart_parity = UUART_PARITY_NONE;
        break;

    case PARITY_ODD:
        uuart_parity = UUART_PARITY_ODD;
        break;

    case PARITY_EVEN:
        uuart_parity = UUART_PARITY_EVEN;
        break;

    default:
        LOG_W("Unsupported parity");
        ret = -RT_EINVAL;
        goto exit_nu_uuart_configure;
    }
    SYS_ResetModule(((nu_uuart_t)serial)->m_module.RstId);

    /* Open UUart and set UUART baud rate */
    UUART_Open(uuart_base, cfg->baud_rate);

    /* Set line configuration. */
    UUART_SetLine_Config(uuart_base, 0, uuart_word_len, uuart_parity, uuart_stop_bit);

    /* Enable NVIC interrupt. */
    NVIC_EnableIRQ(((nu_uuart_t)serial)->m_module.eIRQn);

exit_nu_uuart_configure:

    if (ret != RT_EOK)
    {
        UUART_Close(uuart_base);
    }

    return ret;
}
#if defined(RT_SERIAL_USING_DMA)
static rt_err_t nu_pdma_uuart_rx_config(struct rt_serial_device *serial, rt_uint8_t *pu8Buf, rt_int32_t i32TriggerLen)
{
    rt_err_t result = RT_EOK;
    struct nu_pdma_chn_cb sChnCB;
    nu_uuart_t psNuUUart = (nu_uuart_t)serial;

    /* Get base address of uart register */
    UUART_T *uuart_base = (UUART_T *)psNuUUart->m_module.base;

    /* Register ISR callback function */
    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_uuart_rx_cb;
    sChnCB.m_pvUserData = (void *)serial;

    nu_pdma_filtering_set(psNuUUart->pdma_chanid_rx, NU_PDMA_EVENT_TRANSFER_DONE | NU_PDMA_EVENT_TIMEOUT);
    result = nu_pdma_callback_register(psNuUUart->pdma_chanid_rx, &sChnCB);

    if (result != RT_EOK)
    {
        goto exit_nu_pdma_uuart_rx_config;
    }

    psNuUUart->rxdma_buf = pu8Buf;
    if (serial->config.bufsz == 0)
    {
        result = nu_pdma_transfer(((nu_uuart_t)serial)->pdma_chanid_rx,
                                  8,
                                  (rt_uint32_t)&uuart_base->RXDAT,
                                  (rt_uint32_t)pu8Buf,
                                  i32TriggerLen,
                                  1000); //Idle-timeout, 1ms
        if (result != RT_EOK)
        {
            goto exit_nu_pdma_uuart_rx_config;
        }
    }
    else
    {
        /* For Serial RX FIFO - Single buffer recycle SG trigger */
        /* Link to next */
        nu_pdma_desc_t next = psNuUUart->pdma_rx_desc;

        result = nu_pdma_desc_setup(psNuUUart->pdma_chanid_rx,
                                    psNuUUart->pdma_rx_desc,
                                    8,
                                    (rt_uint32_t)&uuart_base->RXDAT,
                                    (rt_uint32_t)pu8Buf,
                                    i32TriggerLen,
                                    next,
                                    0);
        if (result != RT_EOK)
        {
            goto exit_nu_pdma_uuart_rx_config;
        }
        result = nu_pdma_sg_transfer(psNuUUart->pdma_chanid_rx, psNuUUart->pdma_rx_desc, 1000);
        if (result != RT_EOK)
        {
            goto exit_nu_pdma_uuart_rx_config;
        }
    }
    UUART_EnableInt(uuart_base, UUART_RLS_INT_MASK);
    UUART_PDMA_ENABLE(uuart_base, UUART_PDMACTL_RXPDMAEN_Msk | UUART_PDMACTL_PDMAEN_Msk);

exit_nu_pdma_uuart_rx_config:

    return result;
}

static void nu_pdma_uuart_rx_cb(void *pvOwner, rt_uint32_t u32Events)
{
    rt_size_t recv_len = 0;
    rt_int32_t xferred = 0;
    rt_size_t transferred_rxbyte = 0;
    struct rt_serial_device *serial = (struct rt_serial_device *)pvOwner;
    nu_uuart_t psNuUUart = (nu_uuart_t)serial;
    RT_ASSERT(serial);

    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)psNuUUart->m_module.base;

    if (psNuUUart->rxdma_trigger_len <= 0)
    {
        return;
    }

    xferred = nu_pdma_transferred_byte_get(psNuUUart->pdma_chanid_rx, psNuUUart->rxdma_trigger_len);
    if (xferred >= 0)
    {
        transferred_rxbyte = (rt_size_t)xferred;
    }

    if (u32Events & (NU_PDMA_EVENT_TRANSFER_DONE | NU_PDMA_EVENT_TIMEOUT))
    {
        if (u32Events & NU_PDMA_EVENT_TRANSFER_DONE)
        {
            transferred_rxbyte = (rt_size_t)psNuUUart->rxdma_trigger_len;
        }
        else if ((u32Events & NU_PDMA_EVENT_TIMEOUT) && !UUART_GET_RX_EMPTY(uuart_base))
        {
            return;
        }

        if (transferred_rxbyte >= (rt_size_t)psNuUUart->rx_write_offset)
        {
            recv_len = transferred_rxbyte - (rt_size_t)psNuUUart->rx_write_offset;
        }
        else
        {
            recv_len = (rt_size_t)psNuUUart->rxdma_trigger_len - (rt_size_t)psNuUUart->rx_write_offset + transferred_rxbyte;
        }

        psNuUUart->rx_write_offset = (rt_int32_t)(transferred_rxbyte % (rt_size_t)psNuUUart->rxdma_trigger_len);
    }

    if ((serial->config.bufsz == 0) && (u32Events & NU_PDMA_EVENT_TRANSFER_DONE))
    {
        recv_len = (rt_size_t)psNuUUart->rxdma_trigger_len;
    }

    if (recv_len)
    {
#if defined(RT_USING_CACHE)
        if (psNuUUart->rxdma_buf != RT_NULL)
        {
            rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE,
                                 (void *)psNuUUart->rxdma_buf,
                                 (int)psNuUUart->rxdma_trigger_len);
        }
#endif
        rt_hw_serial_isr(&psNuUUart->dev, RT_SERIAL_EVENT_RX_DMADONE | (recv_len << 8));
    }
}

static rt_err_t nu_pdma_uuart_tx_config(struct rt_serial_device *serial)
{
    struct nu_pdma_chn_cb sChnCB;
    RT_ASSERT(serial);

    /* Register ISR callback function */
    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_uuart_tx_cb;
    sChnCB.m_pvUserData = (void *)serial;

    nu_pdma_filtering_set(((nu_uuart_t)serial)->pdma_chanid_tx, NU_PDMA_EVENT_TRANSFER_DONE);
    return nu_pdma_callback_register(((nu_uuart_t)serial)->pdma_chanid_tx, &sChnCB);
}

static void nu_pdma_uuart_tx_cb(void *pvOwner, rt_uint32_t u32Events)
{
    nu_uuart_t psNuUUart = (nu_uuart_t)pvOwner;

    RT_ASSERT(psNuUUart);

    // Stop DMA TX transfer
    UUART_PDMA_DISABLE((UUART_T *)psNuUUart->m_module.base, UUART_PDMACTL_TXPDMAEN_Msk);

    if (u32Events & NU_PDMA_EVENT_TRANSFER_DONE)
    {
        rt_hw_serial_isr(&psNuUUart->dev, RT_SERIAL_EVENT_TX_DMADONE);
    }
}

/**
 * UUart DMA transfer
 */
static rt_ssize_t nu_uuart_dma_transmit(struct rt_serial_device *serial, rt_uint8_t *buf, rt_size_t size, int direction)
{
    rt_err_t result = RT_EOK;
    nu_uuart_t psNuUUart = (nu_uuart_t)serial;

    RT_ASSERT(serial);
    RT_ASSERT(buf);

    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)psNuUUart->m_module.base;
    if (direction == RT_SERIAL_DMA_TX)
    {
        result = nu_pdma_transfer(psNuUUart->pdma_chanid_tx,
                                  8,
                                  (rt_uint32_t)buf,
                                  (rt_uint32_t)&uuart_base->TXDAT,
                                  size,
                                  0); // wait-forever
        if (result == RT_EOK)
        {
            // Start DMA TX transfer
            UUART_PDMA_ENABLE(uuart_base, UUART_PDMACTL_TXPDMAEN_Msk | UUART_PDMACTL_PDMAEN_Msk);
        }
    }
    else if (direction == RT_SERIAL_DMA_RX)
    {
        UUART_DisableInt(uuart_base, UUART_RLS_INT_MASK);
        UUART_PDMA_DISABLE(uuart_base, UUART_PDMACTL_RXPDMAEN_Msk);
        // If config.bufsz = 0, serial will trigger once.
        psNuUUart->rxdma_trigger_len = size;
        psNuUUart->rx_write_offset = 0;
        result = nu_pdma_uuart_rx_config(serial, buf, size);
    }
    else
    {
        result = -RT_EINVAL;
    }

    return result;
}

static int nu_hw_uuart_dma_allocate(nu_uuart_t psNuUUart)
{
    RT_ASSERT(psNuUUart);

    psNuUUart->pdma_chanid_tx = NU_PDMA_UNUSED;
    psNuUUart->pdma_chanid_rx = NU_PDMA_UNUSED;

    /* Allocate UUART_TX nu_dma channel */
    if (psNuUUart->pdma_perp_tx != NU_PDMA_UNUSED)
    {
        psNuUUart->pdma_chanid_tx = nu_pdma_channel_allocate(psNuUUart->pdma_perp_tx);
        if (psNuUUart->pdma_chanid_tx >= 0)
        {
            psNuUUart->dma_flag |= RT_DEVICE_FLAG_DMA_TX;
        }
    }
    if (psNuUUart->pdma_perp_rx != NU_PDMA_UNUSED)
    {
        psNuUUart->pdma_chanid_rx = nu_pdma_channel_allocate(psNuUUart->pdma_perp_rx);
        if (psNuUUart->pdma_chanid_rx >= 0)
        {
            rt_err_t ret = nu_pdma_sgtbls_allocate(psNuUUart->pdma_chanid_rx, &psNuUUart->pdma_rx_desc, 1);
            if (ret == RT_EOK)
            {
                psNuUUart->dma_flag |= RT_DEVICE_FLAG_DMA_RX;
            }
            else
            {
                nu_pdma_channel_free(psNuUUart->pdma_chanid_rx);
                psNuUUart->pdma_chanid_rx = NU_PDMA_UNUSED;
            }
        }
    }

    LOG_I("%s DMA channels: TX=%d, RX=%d", psNuUUart->m_module.name, psNuUUart->pdma_chanid_tx, psNuUUart->pdma_chanid_rx);
    if (psNuUUart->pdma_rx_desc != RT_NULL)
    {
        LOG_I("%s DMA RX DESC@%p", psNuUUart->m_module.name, psNuUUart->pdma_rx_desc);
    }

    return RT_EOK;
}
#endif

/**
 * UUart interrupt control
 */
static rt_err_t nu_uuart_control(struct rt_serial_device *serial, int cmd, void *arg)
{
    nu_uuart_t psNuUUart = (nu_uuart_t)serial;
    rt_err_t result = RT_EOK;
    rt_ubase_t ctrl_arg = (rt_ubase_t)arg;

    RT_ASSERT(serial);

    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)psNuUUart->m_module.base;

    switch (cmd)
    {
    case RT_DEVICE_CTRL_CLR_INT:
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX) /* Disable INT-RX */
        {
            UUART_DisableInt(uuart_base, UUART_RXEND_INT_MASK);
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_DMA_RX) /* Disable DMA-RX */
        {
            /* Disable Receive Line interrupt & Stop DMA RX transfer. */
#if defined(RT_SERIAL_USING_DMA)
            if (psNuUUart->pdma_chanid_rx >= 0)
            {
                nu_pdma_channel_terminate(psNuUUart->pdma_chanid_rx);
            }
            UUART_PDMA_DISABLE(uuart_base, UUART_PDMACTL_RXPDMAEN_Msk);
            UUART_DisableInt(uuart_base, UUART_RLS_INT_MASK);
#endif
        }
        break;

    case RT_DEVICE_CTRL_SET_INT:
        if (ctrl_arg == RT_DEVICE_FLAG_INT_RX) /* Enable INT-RX */
        {
            UUART_EnableInt(uuart_base, UUART_RXEND_INT_MASK);
        }
        break;
#if defined(RT_SERIAL_USING_DMA)
    case RT_DEVICE_CTRL_CONFIG:
        if (ctrl_arg == RT_DEVICE_FLAG_DMA_RX) /* Configure and trigger DMA-RX */
        {
            struct rt_serial_rx_fifo *rx_fifo = (struct rt_serial_rx_fifo *)serial->serial_rx;
            psNuUUart->rxdma_trigger_len = serial->config.bufsz;
            psNuUUart->rx_write_offset = 0;
            result = nu_pdma_uuart_rx_config(serial, &rx_fifo->buffer[0], psNuUUart->rxdma_trigger_len); // Config & trigger
        }
        else if (ctrl_arg == RT_DEVICE_FLAG_DMA_TX) /* Configure DMA-TX */
        {
            result = nu_pdma_uuart_tx_config(serial);
        }
        break;
#endif

    case RT_DEVICE_CTRL_CLOSE:
        /* Disable NVIC interrupt. */
        NVIC_DisableIRQ(psNuUUart->m_module.eIRQn);
#if defined(RT_SERIAL_USING_DMA)
        UUART_DisableInt(uuart_base, UUART_RXEND_INT_MASK | UUART_RLS_INT_MASK);
        UUART_PDMA_DISABLE(uuart_base, UUART_PDMACTL_TXPDMAEN_Msk | UUART_PDMACTL_RXPDMAEN_Msk | UUART_PDMACTL_PDMAEN_Msk);

        if (psNuUUart->pdma_chanid_tx >= 0)
        {
            nu_pdma_channel_terminate(psNuUUart->pdma_chanid_tx);
        }
        if (psNuUUart->pdma_chanid_rx >= 0)
        {
            nu_pdma_channel_terminate(psNuUUart->pdma_chanid_rx);
        }
#endif

        /* Reset this module */
        SYS_ResetModule(psNuUUart->m_module.RstId);

        /* Close UUART port */
        UUART_Close(uuart_base);

        break;

    default:
        result = -RT_EINVAL;
        break;
    }
    return result;
}

/**
 * UUart put char
 */
static int nu_uuart_send(struct rt_serial_device *serial, char c)
{
    RT_ASSERT(serial);

    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)((nu_uuart_t)serial)->m_module.base;

    /* Waiting if TX-FIFO is full. */
    while (UUART_IS_TX_FULL(uuart_base));

    /* Put char into TX-FIFO */
    UUART_WRITE(uuart_base, c);

    return 1;
}

/**
 * UUart get char
 */
static int nu_uuart_receive(struct rt_serial_device *serial)
{
    RT_ASSERT(serial);

    /* Get base address of uuart register */
    UUART_T *uuart_base = (UUART_T *)((nu_uuart_t)serial)->m_module.base;

    /* Return failure if RX-FIFO is empty. */
    if (UUART_GET_RX_EMPTY(uuart_base))
    {
        return -1;
    }
    return UUART_READ(uuart_base);
}

/**
 * Hardware UUART Initialization
 */
static int rt_hw_uuart_init(void)
{
    int i;
    rt_uint32_t flag;
    rt_err_t ret = RT_EOK;

    for (i = (UUART_START + 1); i < UUART_CNT; i++)
    {
        flag = RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX;

        nu_uuart_arr[i].dev.ops = &nu_uuart_ops;
        nu_uuart_arr[i].dev.config = nu_uuart_default_config;
#if defined(RT_SERIAL_USING_DMA)
        nu_uuart_arr[i].dma_flag = 0;
        nu_uuart_arr[i].pdma_chanid_tx = NU_PDMA_UNUSED;
        nu_uuart_arr[i].pdma_chanid_rx = NU_PDMA_UNUSED;
        nu_hw_uuart_dma_allocate(&nu_uuart_arr[i]);
        flag |= nu_uuart_arr[i].dma_flag;
#endif

        ret = rt_hw_serial_register(&nu_uuart_arr[i].dev, nu_uuart_arr[i].m_module.name, flag, RT_NULL);
        RT_ASSERT(ret == RT_EOK);
    }

    return (int)ret;
}

INIT_DEVICE_EXPORT(rt_hw_uuart_init);
