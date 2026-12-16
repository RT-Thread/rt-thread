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
#define LOG_TAG "drv.uspi"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#ifndef NU_SPI_USE_PDMA_MIN_THRESHOLD
    #define NU_SPI_USE_PDMA_MIN_THRESHOLD (128)
#endif

#if defined(BSP_USING_USPI_PDMA)
#if defined(BSP_USING_USPI0_PDMA)
#define USPI0_PDMA_INIT                 \
    .pdma_perp_tx = PDMA_USCI0_TX,      \
    .pdma_perp_rx = PDMA_USCI0_RX,
#else
#define USPI0_PDMA_INIT                 \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_USPI1_PDMA)
#define USPI1_PDMA_INIT                 \
    .pdma_perp_tx = PDMA_USCI1_TX,      \
    .pdma_perp_rx = PDMA_USCI1_RX,
#else
#define USPI1_PDMA_INIT                 \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif
#else
#define USPI0_PDMA_INIT
#define USPI1_PDMA_INIT
#endif

#define DEFINE_NU_USPI(_idx, _pdma_init)    \
    {                                       \
        .m_module = {                       \
            .name = "uspi" #_idx,          \
            .base = USPI##_idx,             \
        },                                  \
        _pdma_init                          \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    USPI_START = -1,
#if defined(BSP_USING_USPI0)
    USPI0_IDX,
#endif
#if defined(BSP_USING_USPI1)
    USPI1_IDX,
#endif
    USPI_CNT
};
struct nu_uspi
{
    struct  rt_spi_bus  dev;
    const struct nu_module m_module;
    struct  rt_spi_configuration    configuration;
    rt_uint32_t    *dummy;
#if defined(BSP_USING_USPI_PDMA)
    rt_int32_t pdma_perp_tx;
    rt_int32_t pdma_chanid_tx;
    rt_int32_t pdma_perp_rx;
    rt_int32_t pdma_chanid_rx;
    rt_sem_t    m_psSemBus;
#endif
};
typedef struct nu_uspi *uspi_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_uspi_bus_configure(struct rt_spi_device *device, struct rt_spi_configuration *configuration);
static rt_ssize_t nu_uspi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message);
static void nu_uspi_transmission_with_poll(struct nu_uspi *uspi_bus,
        rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word);
static int nu_uspi_register_bus(struct nu_uspi *uspi_bus, const char *name);
static void nu_uspi_drain_rxfifo(USPI_T *uspi_base);
#if defined(BSP_USING_USPI_PDMA)
    static void nu_pdma_uspi_rx_cb_event(void *pvUserData, rt_uint32_t u32EventFilter);
    static rt_err_t nu_pdma_uspi_rx_config(struct nu_uspi *uspi_bus, rt_uint8_t *pu8Buf, rt_int32_t i32RcvLen, rt_uint8_t bytes_per_word);
    static rt_err_t nu_pdma_uspi_tx_config(struct nu_uspi *uspi_bus, const rt_uint8_t *pu8Buf, rt_int32_t i32SndLen, rt_uint8_t bytes_per_word);
    static rt_size_t nu_uspi_pdma_transmit(struct nu_uspi *uspi_bus, const rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word);
    static rt_err_t nu_hw_uspi_pdma_allocate(struct nu_uspi *uspi_bus);
#endif

/* Static Variables ----------------------------------------------------------*/
static const struct rt_spi_ops nu_uspi_poll_ops =
{
    .configure = nu_uspi_bus_configure,
    .xfer      = nu_uspi_bus_xfer,
};

static struct nu_uspi nu_uspi_arr [] =
{
#if defined(BSP_USING_USPI0)
    DEFINE_NU_USPI(0, USPI0_PDMA_INIT),
#endif
#if defined(BSP_USING_USPI1)
    DEFINE_NU_USPI(1, USPI1_PDMA_INIT),
#endif
}; /* uspi nu_uspi */

/* Functions Implementation --------------------------------------------------*/
static rt_err_t nu_uspi_bus_configure(struct rt_spi_device *device,
                                      struct rt_spi_configuration *configuration)
{
    struct nu_uspi *uspi_bus;
    rt_uint32_t u32SPIMode;
    rt_uint32_t u32BusClock;
    rt_err_t ret = RT_EOK;
    void *pvUserData;

    RT_ASSERT(device);
    RT_ASSERT(configuration);

    uspi_bus = (struct nu_uspi *) device->bus;
    pvUserData = device->parent.user_data;

    /* Check mode */
    switch (configuration->mode & RT_SPI_MODE_3)
    {
    case RT_SPI_MODE_0:
        u32SPIMode = USPI_MODE_0;
        break;
    case RT_SPI_MODE_1:
        u32SPIMode = USPI_MODE_1;
        break;
    case RT_SPI_MODE_2:
        u32SPIMode = USPI_MODE_2;
        break;
    case RT_SPI_MODE_3:
        u32SPIMode = USPI_MODE_3;
        break;
    default:
        ret = -RT_EIO;
        goto exit_nu_uspi_bus_configure;
    }
    if (!(configuration->data_width == 8  ||
            configuration->data_width == 16))
    {
        ret = -RT_EINVAL;
        goto exit_nu_uspi_bus_configure;
    }
    u32BusClock = USPI_SetBusClock((USPI_T *)uspi_bus->m_module.base, configuration->max_hz);
    if (configuration->max_hz > u32BusClock)
    {
        LOG_D("%s clock max frequency is %dHz ( != %dHz)", uspi_bus->m_module.name, u32BusClock, configuration->max_hz);
        configuration->max_hz = u32BusClock;
    }
    if (rt_memcmp(configuration, &uspi_bus->configuration, sizeof(*configuration)) != 0)
    {
        rt_memcpy(&uspi_bus->configuration, configuration, sizeof(*configuration));

        USPI_Open((USPI_T *)uspi_bus->m_module.base, USPI_MASTER, u32SPIMode, configuration->data_width, u32BusClock);

        if (configuration->mode & RT_SPI_CS_HIGH)
        {
            /* Set CS pin to LOW */
            if (pvUserData != RT_NULL)
            {
                // set to LOW */
                rt_pin_write(*((rt_base_t *)pvUserData), PIN_LOW);
            }
            else
            {
                USPI_SET_SS_LOW((USPI_T *)uspi_bus->m_module.base);
            }
        }
        else
        {
            /* Set CS pin to HIGH */
            if (pvUserData != RT_NULL)
            {
                // set to HIGH */
                rt_pin_write(*((rt_base_t *)pvUserData), PIN_HIGH);
            }
            else
            {
                /* Set CS pin to HIGH */
                USPI_SET_SS_HIGH((USPI_T *)uspi_bus->m_module.base);
            }
        }

        if (configuration->mode & RT_SPI_MSB)
        {
            /* Set sequence to MSB first */
            USPI_SET_MSB_FIRST((USPI_T *)uspi_bus->m_module.base);
        }
        else
        {
            /* Set sequence to LSB first */
            USPI_SET_LSB_FIRST((USPI_T *)uspi_bus->m_module.base);
        }
    }
    nu_uspi_drain_rxfifo((USPI_T *)uspi_bus->m_module.base);

exit_nu_uspi_bus_configure:

    return ret;
}

#if defined(BSP_USING_USPI_PDMA)
static void nu_pdma_uspi_rx_cb_event(void *pvUserData, rt_uint32_t u32EventFilter)
{
    rt_err_t result;
    struct nu_uspi *uspi_bus = (struct nu_uspi *)pvUserData;

    RT_ASSERT(uspi_bus);

    result = rt_sem_release(uspi_bus->m_psSemBus);
    RT_ASSERT(result == RT_EOK);
}

static void nu_pdma_uspi_tx_cb_trigger(void *pvUserData, rt_uint32_t u32UserData)
{
    /* Get base address of spi register */
    USPI_T *uspi_base = (USPI_T *)pvUserData;

    /* Trigger TX/RX PDMA transfer. */
    USPI_TRIGGER_TX_RX_PDMA(uspi_base);
}

static void nu_pdma_uspi_rx_cb_disable(void *pvUserData, rt_uint32_t u32UserData)
{
    /* Get base address of spi register */
    USPI_T *uspi_base = (USPI_T *)pvUserData;

    /* Stop TX/RX DMA transfer. */
    USPI_DISABLE_TX_RX_PDMA(uspi_base);
}

static rt_err_t nu_pdma_uspi_rx_config(struct nu_uspi *uspi_bus, rt_uint8_t *pu8Buf, rt_int32_t i32RcvLen, rt_uint8_t bytes_per_word)
{
    struct nu_pdma_chn_cb sChnCB;

    rt_err_t result;
    rt_uint8_t *dst_addr = RT_NULL;
    nu_pdma_memctrl_t memctrl = eMemCtl_Undefined;

    /* Get base address of uspi register */
    USPI_T *uspi_base = (USPI_T *)uspi_bus->m_module.base;

    rt_int32_t uspi_pdma_rx_chid = uspi_bus->pdma_chanid_rx;

    nu_pdma_filtering_set(uspi_pdma_rx_chid, NU_PDMA_EVENT_TRANSFER_DONE);

    /* Register ISR callback function */
    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_uspi_rx_cb_event;
    sChnCB.m_pvUserData = (void *)uspi_bus;
    result = nu_pdma_callback_register(uspi_pdma_rx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_uspi_rx_config;
    }
    sChnCB.m_eCBType = eCBType_Disable;
    sChnCB.m_pfnCBHandler = nu_pdma_uspi_rx_cb_disable;
    sChnCB.m_pvUserData = (void *)uspi_base;
    result = nu_pdma_callback_register(uspi_pdma_rx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_uspi_rx_config;
    }

    if (pu8Buf == RT_NULL)
    {
        memctrl  = eMemCtl_SrcFix_DstFix;
        dst_addr = (rt_uint8_t *)uspi_bus->dummy;
    }
    else
    {
        memctrl  = eMemCtl_SrcFix_DstInc;
        dst_addr = pu8Buf;
    }

    result = nu_pdma_channel_memctrl_set(uspi_pdma_rx_chid, memctrl);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_uspi_rx_config;
    }

    result = nu_pdma_transfer(uspi_pdma_rx_chid,
                              bytes_per_word * 8,
                              (rt_uint32_t)&uspi_base->RXDAT,
                              (rt_uint32_t)dst_addr,
                              i32RcvLen / bytes_per_word,
                              0);
exit_nu_pdma_uspi_rx_config:

    return result;
}

static rt_err_t nu_pdma_uspi_tx_config(struct nu_uspi *uspi_bus, const rt_uint8_t *pu8Buf, rt_int32_t i32SndLen, rt_uint8_t bytes_per_word)
{
    struct nu_pdma_chn_cb sChnCB;

    rt_err_t result;
    rt_uint8_t *src_addr = RT_NULL;
    nu_pdma_memctrl_t memctrl = eMemCtl_Undefined;

    /* Get base address of uspi register */
    USPI_T *uspi_base = (USPI_T *)uspi_bus->m_module.base;

    rt_int32_t uspi_pdma_tx_chid = uspi_bus->pdma_chanid_tx;

    if (pu8Buf == RT_NULL)
    {
        *uspi_bus->dummy = 0;
#if defined(RT_USING_CACHE)
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)uspi_bus->dummy, RT_ALIGN_SIZE);
#endif
        memctrl = eMemCtl_SrcFix_DstFix;
        src_addr = (rt_uint8_t *)uspi_bus->dummy;
    }
    else
    {
        memctrl = eMemCtl_SrcInc_DstFix;
        src_addr = (rt_uint8_t *)pu8Buf;
    }
    sChnCB.m_eCBType = eCBType_Trigger;
    sChnCB.m_pfnCBHandler = nu_pdma_uspi_tx_cb_trigger;
    sChnCB.m_pvUserData = (void *)uspi_base;
    result = nu_pdma_callback_register(uspi_pdma_tx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_uspi_tx_config;
    }
    result = nu_pdma_channel_memctrl_set(uspi_pdma_tx_chid, memctrl);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_uspi_tx_config;
    }

    result = nu_pdma_transfer(uspi_pdma_tx_chid,
                              bytes_per_word * 8,
                              (rt_uint32_t)src_addr,
                              (rt_uint32_t)&uspi_base->TXDAT,
                              i32SndLen / bytes_per_word,
                              0);
exit_nu_pdma_uspi_tx_config:

    return result;
}

/**
 * USPI PDMA transfer
 **/
static rt_size_t nu_uspi_pdma_transmit(struct nu_uspi *uspi_bus, const rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word)
{
    rt_err_t result = RT_EOK;

    result = nu_pdma_uspi_rx_config(uspi_bus, recv_addr, length, bytes_per_word);
    RT_ASSERT(result == RT_EOK);

    result = nu_pdma_uspi_tx_config(uspi_bus, send_addr, length, bytes_per_word);
    RT_ASSERT(result == RT_EOK);

    /* Wait RX-PDMA transfer done */
    result = rt_sem_take(uspi_bus->m_psSemBus, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

#if defined(RT_USING_CACHE)
    if (recv_addr != RT_NULL)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, (void *)recv_addr, length);
    }
#endif

    return length;
}

static rt_err_t nu_hw_uspi_pdma_allocate(struct nu_uspi *uspi_bus)
{
    /* Allocate USPI_TX nu_dma channel */
    if ((uspi_bus->pdma_chanid_tx = nu_pdma_channel_allocate(uspi_bus->pdma_perp_tx)) < 0)
    {
        goto exit_nu_hw_uspi_pdma_allocate;
    }
    else if ((uspi_bus->pdma_chanid_rx = nu_pdma_channel_allocate(uspi_bus->pdma_perp_rx)) < 0)
    {
        nu_pdma_channel_free(uspi_bus->pdma_chanid_tx);
        uspi_bus->pdma_chanid_tx = -1;
        goto exit_nu_hw_uspi_pdma_allocate;
    }

    LOG_I("Allocate PDMA channel %d for USPI bus %d", uspi_bus->pdma_chanid_tx, uspi_bus->pdma_perp_tx);
    LOG_I("Allocate PDMA channel %d for USPI bus %d", uspi_bus->pdma_chanid_rx, uspi_bus->pdma_perp_rx);

    uspi_bus->m_psSemBus = rt_sem_create("uspibus_sem", 0, RT_IPC_FLAG_FIFO);
    if (uspi_bus->m_psSemBus == RT_NULL)
    {
        nu_pdma_channel_free(uspi_bus->pdma_chanid_rx);
        nu_pdma_channel_free(uspi_bus->pdma_chanid_tx);
        uspi_bus->pdma_chanid_rx = -1;
        uspi_bus->pdma_chanid_tx = -1;
        return -RT_ENOMEM;
    }

    return RT_EOK;

exit_nu_hw_uspi_pdma_allocate:

    return -RT_ERROR;
}
#endif

#define NU_USPI_POLL_TIMEOUT    (0x100000UL)

static void nu_uspi_drain_rxfifo(USPI_T *uspi_base)
{
    rt_uint32_t timeout = NU_USPI_POLL_TIMEOUT;

    while (USPI_IS_BUSY(uspi_base) && (timeout-- > 0U))
    {
    }

    // Drain USPI RX FIFO, make sure RX FIFO is empty
    timeout = NU_USPI_POLL_TIMEOUT;
    while (!USPI_GET_RX_EMPTY_FLAG(uspi_base) && (timeout-- > 0U))
    {
        USPI_ClearRxBuf(uspi_base);
    }
}

static int nu_uspi_read(USPI_T *uspi_base, rt_uint8_t *recv_addr, rt_uint8_t bytes_per_word)
{
    int size = 0;

    // Read RX data
    if (!USPI_GET_RX_EMPTY_FLAG(uspi_base))
    {
        rt_uint32_t val;
        // Read data from USPI RX FIFO
        switch (bytes_per_word)
        {
        case 2:
            val = USPI_READ_RX(uspi_base);
            nu_set16_le(recv_addr, val);
            break;
        case 1:
            *recv_addr = USPI_READ_RX(uspi_base);
            break;
        default:
            LOG_E("Data length is not supported.");
            break;
        }
        size = bytes_per_word;
    }
    return size;
}

static int nu_uspi_write(USPI_T *uspi_base, const rt_uint8_t *send_addr, rt_uint8_t bytes_per_word)
{
    rt_uint32_t timeout = NU_USPI_POLL_TIMEOUT;

    // Wait USPI TX send data
    while (USPI_GET_TX_FULL_FLAG(uspi_base))
    {
        if (timeout-- == 0U)
        {
            return 0;
        }
    }

    // Input data to USPI TX
    switch (bytes_per_word)
    {
    case 2:
        USPI_WRITE_TX(uspi_base, nu_get16_le(send_addr));
        break;
    case 1:
        USPI_WRITE_TX(uspi_base, *((rt_uint8_t *)send_addr));
        break;
    default:
        LOG_E("Data length is not supported.");
        break;
    }

    return bytes_per_word;
}

/**
 * @brief USPI bus polling
 * @param dev : The pointer of the specified USPI module.
 * @param send_addr : Source address
 * @param recv_addr : Destination address
 * @param length    : Data length
 */
static void nu_uspi_transmission_with_poll(struct nu_uspi *uspi_bus,
        rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word)
{
    USPI_T *uspi_base = (USPI_T *)uspi_bus->m_module.base;

    if ((send_addr == RT_NULL) && (recv_addr == RT_NULL))
    {
        return;
    }

    // Write-only
    if ((send_addr != RT_NULL) && (recv_addr == RT_NULL))
    {
        while (length > 0)
        {
            int written = nu_uspi_write(uspi_base, send_addr, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            send_addr += written;
            length -= written;
        }
    }
    else if ((send_addr == RT_NULL) && (recv_addr != RT_NULL))
    {
        *uspi_bus->dummy = 0;
        while (length > 0)
        {
            rt_uint32_t timeout = NU_USPI_POLL_TIMEOUT;
            int written = nu_uspi_write(uspi_base, (const rt_uint8_t *)uspi_bus->dummy, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            length -= written;

            /* Read data from USPI RX FIFO */
            while (USPI_GET_RX_EMPTY_FLAG(uspi_base) && (timeout-- > 0U))
            {
            }
            recv_addr += nu_uspi_read(uspi_base, recv_addr, bytes_per_word);
        }
    }
    else
    {
        while (length > 0)
        {
            rt_uint32_t timeout = NU_USPI_POLL_TIMEOUT;
            int written = nu_uspi_write(uspi_base, send_addr, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            send_addr += written;
            length -= written;

            /* Read data from USPI RX FIFO */
            while (USPI_GET_RX_EMPTY_FLAG(uspi_base) && (timeout-- > 0U))
            {
            }
            recv_addr += nu_uspi_read(uspi_base, recv_addr, bytes_per_word);
        }
    }
    if (recv_addr)
    {
        rt_uint32_t timeout = NU_USPI_POLL_TIMEOUT;

        // Wait USPI transmission done
        while (USPI_IS_BUSY(uspi_base) && (timeout-- > 0U))
        {
            while (!USPI_GET_RX_EMPTY_FLAG(uspi_base))
            {
                recv_addr += nu_uspi_read(uspi_base, recv_addr, bytes_per_word);
            }
        }

        timeout = NU_USPI_POLL_TIMEOUT;
        while (!USPI_GET_RX_EMPTY_FLAG(uspi_base) && (timeout-- > 0U))
        {
            recv_addr += nu_uspi_read(uspi_base, recv_addr, bytes_per_word);
        }
    }
    else
    {
        /* Clear USPI RX FIFO */
        nu_uspi_drain_rxfifo(uspi_base);
    }
}

static void nu_uspi_transfer(struct nu_uspi *uspi_bus, rt_uint8_t *tx, rt_uint8_t *rx, int length, rt_uint8_t bytes_per_word)
{
    RT_ASSERT(uspi_bus != RT_NULL);
#if defined(BSP_USING_USPI_PDMA)
    /* PDMA transfer constrains */
    if ((uspi_bus->pdma_chanid_rx >= 0) &&
            !((rt_uint32_t)tx % bytes_per_word) &&
            !((rt_uint32_t)rx % bytes_per_word) &&
            (length >= NU_SPI_USE_PDMA_MIN_THRESHOLD))
        nu_uspi_pdma_transmit(uspi_bus, tx, rx, length, bytes_per_word);
    else
        nu_uspi_transmission_with_poll(uspi_bus, tx, rx, length, bytes_per_word);
#else
    nu_uspi_transmission_with_poll(uspi_bus, tx, rx, length, bytes_per_word);
#endif
}

static void nu_uspi_cs_set(struct nu_uspi *uspi_bus, struct rt_spi_configuration *configuration, void *pvUserData, rt_bool_t active)
{
    rt_bool_t high = (configuration->mode & RT_SPI_CS_HIGH) ? active : !active;

    if (pvUserData != RT_NULL)
    {
        rt_pin_write(*((rt_base_t *)pvUserData), high ? PIN_HIGH : PIN_LOW);
    }
    else if (high)
    {
        USPI_SET_SS_HIGH((USPI_T *)uspi_bus->m_module.base);
    }
    else
    {
        USPI_SET_SS_LOW((USPI_T *)uspi_bus->m_module.base);
    }
}

static rt_ssize_t nu_uspi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message)
{
    struct nu_uspi *uspi_bus;
    struct rt_spi_configuration *configuration;
    rt_uint8_t bytes_per_word;
    void *pvUserData;

    RT_ASSERT(device != RT_NULL);
    RT_ASSERT(device->bus != RT_NULL);
    RT_ASSERT(message != RT_NULL);

    uspi_bus = (struct nu_uspi *) device->bus;
    configuration = (struct rt_spi_configuration *)&uspi_bus->configuration;
    bytes_per_word = configuration->data_width / 8;
    pvUserData = device->parent.user_data;

    if ((bytes_per_word == 0) || ((message->length % bytes_per_word) != 0))
    {
        /* Say bye. */
        LOG_E("%s: error payload length(%d, bpw=%d).", uspi_bus->m_module.name, message->length, bytes_per_word);
        return 0;
    }

    if (message->cs_take && !(configuration->mode & RT_SPI_NO_CS))
    {
        nu_uspi_cs_set(uspi_bus, configuration, pvUserData, RT_TRUE);
    }

    if (message->length > 0)
    {
        nu_uspi_transfer(uspi_bus, (rt_uint8_t *)message->send_buf, (rt_uint8_t *)message->recv_buf, message->length, bytes_per_word);
    }

    if (message->cs_release && !(configuration->mode & RT_SPI_NO_CS))
    {
        nu_uspi_cs_set(uspi_bus, configuration, pvUserData, RT_FALSE);
    }

    return message->length;
}

static int nu_uspi_register_bus(struct nu_uspi *uspi_bus, const char *name)
{
    return rt_spi_bus_register(&uspi_bus->dev, name, &nu_uspi_poll_ops);
}

/**
 * Hardware USPI Initial
 */
static int rt_hw_uspi_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (USPI_START + 1); i < USPI_CNT; i++)
    {
        nu_uspi_arr[i].dummy = rt_malloc_align(RT_ALIGN_SIZE, RT_ALIGN_SIZE);
        if (nu_uspi_arr[i].dummy == RT_NULL)
        {
            LOG_E("Failed to allocate dummy buffer for %s.", nu_uspi_arr[i].m_module.name);
            return -RT_ENOMEM;
        }
        rt_memset(nu_uspi_arr[i].dummy, 0, RT_ALIGN_SIZE);
#if defined(BSP_USING_USPI_PDMA)
        nu_uspi_arr[i].pdma_chanid_tx = -1;
        nu_uspi_arr[i].pdma_chanid_rx = -1;
        if ((nu_uspi_arr[i].pdma_perp_tx != NU_PDMA_UNUSED) && (nu_uspi_arr[i].pdma_perp_rx != NU_PDMA_UNUSED))
        {
            if (nu_hw_uspi_pdma_allocate(&nu_uspi_arr[i]) != RT_EOK)
            {
                LOG_E("Failed to allocate DMA channels for %s. We will use poll-mode for this bus.", nu_uspi_arr[i].m_module.name);
            }
        }
#endif
        ret = nu_uspi_register_bus(&nu_uspi_arr[i], nu_uspi_arr[i].m_module.name);
        if (ret != RT_EOK)
        {
            LOG_E("Failed to register %s (%d).", nu_uspi_arr[i].m_module.name, ret);
            return ret;
        }
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_uspi_init);
