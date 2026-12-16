/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_spi.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.spi"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(BSP_USING_SPI_PDMA)

#if defined(BSP_USING_SPI0_PDMA)
#define SPI0_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI0_TX,       \
    .pdma_perp_rx = PDMA_SPI0_RX,
#else
#define SPI0_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI1_PDMA)
#define SPI1_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI1_TX,       \
    .pdma_perp_rx = PDMA_SPI1_RX,
#else
#define SPI1_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI2_PDMA)
#define SPI2_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI2_TX,       \
    .pdma_perp_rx = PDMA_SPI2_RX,
#else
#define SPI2_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI3_PDMA)
#define SPI3_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI3_TX,       \
    .pdma_perp_rx = PDMA_SPI3_RX,
#else
#define SPI3_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI4_PDMA)
#define SPI4_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI4_TX,       \
    .pdma_perp_rx = PDMA_SPI4_RX,
#else
#define SPI4_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI5_PDMA)
#define SPI5_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI5_TX,       \
    .pdma_perp_rx = PDMA_SPI5_RX,
#else
#define SPI5_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI6_PDMA)
#define SPI6_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI6_TX,       \
    .pdma_perp_rx = PDMA_SPI6_RX,
#else
#define SPI6_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI7_PDMA)
#define SPI7_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI7_TX,       \
    .pdma_perp_rx = PDMA_SPI7_RX,
#else
#define SPI7_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI8_PDMA)
#define SPI8_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI8_TX,       \
    .pdma_perp_rx = PDMA_SPI8_RX,
#else
#define SPI8_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI9_PDMA)
#define SPI9_PDMA_INIT                  \
    .pdma_perp_tx = PDMA_SPI9_TX,       \
    .pdma_perp_rx = PDMA_SPI9_RX,
#else
#define SPI9_PDMA_INIT                  \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_SPI10_PDMA)
#define SPI10_PDMA_INIT                 \
    .pdma_perp_tx = PDMA_SPI10_TX,      \
    .pdma_perp_rx = PDMA_SPI10_RX,
#else
#define SPI10_PDMA_INIT                 \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#else

#define SPI0_PDMA_INIT
#define SPI1_PDMA_INIT
#define SPI2_PDMA_INIT
#define SPI3_PDMA_INIT
#define SPI4_PDMA_INIT
#define SPI5_PDMA_INIT
#define SPI6_PDMA_INIT
#define SPI7_PDMA_INIT
#define SPI8_PDMA_INIT
#define SPI9_PDMA_INIT
#define SPI10_PDMA_INIT

#endif

#define DEFINE_NU_SPI(_idx, _pdma_init) \
    {                                   \
        .m_module = {                   \
            .name = "spi" #_idx,       \
            .base = SPI##_idx,          \
            .RstId = SPI##_idx##_RST,   \
        },                              \
        _pdma_init                      \
    }

/* Types / Structures ---------------------------------------------------------*/
enum
{
    SPI_START = -1,
#if defined(BSP_USING_SPI0)
    SPI0_IDX,
#endif
#if defined(BSP_USING_SPI1)
    SPI1_IDX,
#endif
#if defined(BSP_USING_SPI2)
    SPI2_IDX,
#endif
#if defined(BSP_USING_SPI3)
    SPI3_IDX,
#endif
#if defined(BSP_USING_SPI4)
    SPI4_IDX,
#endif
#if defined(BSP_USING_SPI5)
    SPI5_IDX,
#endif
#if defined(BSP_USING_SPI6)
    SPI6_IDX,
#endif
#if defined(BSP_USING_SPI7)
    SPI7_IDX,
#endif
#if defined(BSP_USING_SPI8)
    SPI8_IDX,
#endif
#if defined(BSP_USING_SPI9)
    SPI9_IDX,
#endif
#if defined(BSP_USING_SPI10)
    SPI10_IDX,
#endif
    SPI_CNT
};
/* Static Function Prototypes ------------------------------------------------*/
static void nu_spi_transmission_with_poll(struct nu_spi *spi_bus,
        rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word);
static int nu_spi_register_bus(struct nu_spi *spi_bus, const char *name);
static rt_ssize_t nu_spi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message);
static rt_err_t nu_spi_bus_configure(struct rt_spi_device *device, struct rt_spi_configuration *configuration);
#if defined(BSP_USING_SPI_PDMA)
    static void nu_pdma_spi_rx_cb_event(void *pvUserData, rt_uint32_t u32EventFilter);
    static rt_err_t nu_pdma_spi_rx_config(struct nu_spi *spi_bus, rt_uint8_t *pu8Buf, rt_int32_t i32RcvLen, rt_uint8_t bytes_per_word);
    static rt_err_t nu_pdma_spi_tx_config(struct nu_spi *spi_bus, const rt_uint8_t *pu8Buf, rt_int32_t i32SndLen, rt_uint8_t bytes_per_word);
    static rt_size_t nu_spi_pdma_transmit(struct nu_spi *spi_bus, const rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word);
#endif
/* Static Variables ----------------------------------------------------------*/
static const struct rt_spi_ops nu_spi_poll_ops =
{
    .configure = nu_spi_bus_configure,
    .xfer      = nu_spi_bus_xfer,
};

static struct nu_spi nu_spi_arr [] =
{
#if defined(BSP_USING_SPI0)
    DEFINE_NU_SPI(0, SPI0_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI1)
    DEFINE_NU_SPI(1, SPI1_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI2)
    DEFINE_NU_SPI(2, SPI2_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI3)
    DEFINE_NU_SPI(3, SPI3_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI4)
    DEFINE_NU_SPI(4, SPI4_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI5)
    DEFINE_NU_SPI(5, SPI5_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI6)
    DEFINE_NU_SPI(6, SPI6_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI7)
    DEFINE_NU_SPI(7, SPI7_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI8)
    DEFINE_NU_SPI(8, SPI8_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI9)
    DEFINE_NU_SPI(9, SPI9_PDMA_INIT),
#endif
#if defined(BSP_USING_SPI10)
    DEFINE_NU_SPI(10, SPI10_PDMA_INIT),
#endif
}; /* spi nu_spi */

/* Functions Implementation --------------------------------------------------*/

/**
  * @brief Get SPI data width.
  * @param[in] spi       Pointer to SPI module.
  * @return The current data width of the SPI module.
  */
static rt_uint32_t SPI_GetDataWidth(SPI_T *spi)
{
    rt_uint32_t u32RegWidth = (spi->CTL & SPI_CTL_DWIDTH_Msk) >> SPI_CTL_DWIDTH_Pos;

    if (u32RegWidth == 0UL)
    {
        return 32UL;
    }

    return u32RegWidth;
}

static rt_err_t nu_spi_bus_configure(struct rt_spi_device *device,
                                     struct rt_spi_configuration *configuration)
{
    struct nu_spi *spi_bus;
    rt_uint32_t u32SPIMode;
    rt_uint32_t u32BusClock;
    rt_err_t ret = RT_EOK;
    void *pvUserData;

    RT_ASSERT(device);
    RT_ASSERT(configuration);

    spi_bus = (struct nu_spi *) device->bus;
    pvUserData = device->parent.user_data;

    /* Check mode */
    switch (configuration->mode & RT_SPI_MODE_3)
    {
    case RT_SPI_MODE_0:
        u32SPIMode = SPI_MODE_0;
        break;
    case RT_SPI_MODE_1:
        u32SPIMode = SPI_MODE_1;
        break;
    case RT_SPI_MODE_2:
        u32SPIMode = SPI_MODE_2;
        break;
    case RT_SPI_MODE_3:
        u32SPIMode = SPI_MODE_3;
        break;
    default:
        ret = -RT_EIO;
        goto exit_nu_spi_bus_configure;
    }

    if (!(configuration->data_width == 8  ||
            configuration->data_width == 16 ||
            configuration->data_width == 24 ||
            configuration->data_width == 32))
    {
        ret = -RT_EINVAL;
        goto exit_nu_spi_bus_configure;
    }

    u32BusClock = SPI_SetBusClock((SPI_T *)spi_bus->m_module.base, configuration->max_hz);
    if (configuration->max_hz > u32BusClock)
    {
        LOG_D("%s clock max frequency is %dHz ( != %dHz)", spi_bus->m_module.name, u32BusClock, configuration->max_hz);
        configuration->max_hz = u32BusClock;
    }

    SPI_Open((SPI_T *)spi_bus->m_module.base,
             (configuration->mode & RT_SPI_SLAVE) ? SPI_SLAVE : SPI_MASTER,
             u32SPIMode,
             configuration->data_width,
             configuration->max_hz);

    /* Disable Auto-selection function. */
    SPI_DisableAutoSS((SPI_T *)spi_bus->m_module.base);

    if (configuration->mode & RT_SPI_CS_HIGH)
    {
        /* Set CS pin to LOW */
        if (pvUserData != RT_NULL)
        {
            /* Set to LOW */
            rt_pin_write(*((rt_base_t *)pvUserData), PIN_LOW);
        }
        else
        {
            SPI_SET_SS_LOW((SPI_T *)spi_bus->m_module.base);
        }
    }
    else
    {
        /* Set CS pin to HIGH */
        if (pvUserData != RT_NULL)
        {
            /* Set to HIGH */
            rt_pin_write(*((rt_base_t *)pvUserData), PIN_HIGH);
        }
        else
        {
            SPI_SET_SS_HIGH((SPI_T *)spi_bus->m_module.base);
        }
    }

    if (configuration->mode & RT_SPI_MSB)
    {
        /* Set sequence to MSB first */
        SPI_SET_MSB_FIRST((SPI_T *)spi_bus->m_module.base);
    }
    else
    {
        /* Set sequence to LSB first */
        SPI_SET_LSB_FIRST((SPI_T *)spi_bus->m_module.base);
    }

    /* Clear SPI RX FIFO */
    nu_spi_drain_rxfifo((SPI_T *)spi_bus->m_module.base);

exit_nu_spi_bus_configure:

    return ret;
}

#if defined(BSP_USING_SPI_PDMA)
static void nu_pdma_spi_rx_cb_event(void *pvUserData, rt_uint32_t u32EventFilter)
{
    rt_err_t result;
    struct nu_spi *spi_bus = (struct nu_spi *)pvUserData;

    RT_ASSERT(spi_bus);

    result = rt_sem_release(spi_bus->m_psSemBus);
    RT_ASSERT(result == RT_EOK);
}

static void nu_pdma_spi_tx_cb_trigger(void *pvUserData, rt_uint32_t u32UserData)
{
    /* Get base address of spi register */
    SPI_T *spi_base = (SPI_T *)pvUserData;

    /* Trigger TX/RX PDMA transfer. */
    SPI_TRIGGER_TX_RX_PDMA(spi_base);
}

static void nu_pdma_spi_rx_cb_disable(void *pvUserData, rt_uint32_t u32UserData)
{
    /* Get base address of spi register */
    SPI_T *spi_base = (SPI_T *)pvUserData;

    /* Stop TX/RX DMA transfer. */
    SPI_DISABLE_TX_RX_PDMA(spi_base);
}

static rt_err_t nu_pdma_spi_rx_config(struct nu_spi *spi_bus, rt_uint8_t *pu8Buf, rt_int32_t i32RcvLen, rt_uint8_t bytes_per_word)
{
    struct nu_pdma_chn_cb sChnCB;

    rt_err_t result;
    rt_uint8_t *dst_addr = RT_NULL;
    nu_pdma_memctrl_t memctrl = eMemCtl_Undefined;

    /* Get base address of spi register */
    SPI_T *spi_base = (SPI_T *)spi_bus->m_module.base;

    rt_int32_t spi_pdma_rx_chid = spi_bus->pdma_chanid_rx;

    nu_pdma_filtering_set(spi_pdma_rx_chid, NU_PDMA_EVENT_TRANSFER_DONE);

    /* Register ISR callback function */
    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_spi_rx_cb_event;
    sChnCB.m_pvUserData = (void *)spi_bus;

    result = nu_pdma_callback_register(spi_pdma_rx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_spi_rx_config;
    }

    /* Register Disable engine dma trigger callback function */
    sChnCB.m_eCBType = eCBType_Disable;
    sChnCB.m_pfnCBHandler = nu_pdma_spi_rx_cb_disable;
    sChnCB.m_pvUserData = (void *)spi_base;
    result = nu_pdma_callback_register(spi_pdma_rx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_spi_rx_config;
    }

    if (pu8Buf == RT_NULL)
    {
        memctrl  = eMemCtl_SrcFix_DstFix;
        dst_addr = (rt_uint8_t *) &spi_bus->dummy[0];
    }
    else
    {
        memctrl  = eMemCtl_SrcFix_DstInc;
        dst_addr = pu8Buf;
    }

    result = nu_pdma_channel_memctrl_set(spi_pdma_rx_chid, memctrl);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_spi_rx_config;
    }

    result = nu_pdma_transfer(spi_pdma_rx_chid,
                              bytes_per_word * 8,
                              (rt_uint32_t)&spi_base->RX,
                              (rt_uint32_t)dst_addr,
                              i32RcvLen / bytes_per_word,
                              0);

exit_nu_pdma_spi_rx_config:

    return result;
}

static rt_err_t nu_pdma_spi_tx_config(struct nu_spi *spi_bus, const rt_uint8_t *pu8Buf, rt_int32_t i32SndLen, rt_uint8_t bytes_per_word)
{
    struct nu_pdma_chn_cb sChnCB;

    rt_err_t result;
    rt_uint8_t *src_addr = RT_NULL;
    nu_pdma_memctrl_t memctrl = eMemCtl_Undefined;

    /* Get base address of spi register */
    SPI_T *spi_base = (SPI_T *)spi_bus->m_module.base;

    rt_int32_t spi_pdma_tx_chid = spi_bus->pdma_chanid_tx;

    if (pu8Buf == RT_NULL)
    {
        spi_bus->dummy[0] = 0;
#if defined(RT_USING_CACHE)
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)spi_bus->dummy, RT_ALIGN_SIZE);
#endif
        memctrl = eMemCtl_SrcFix_DstFix;
        src_addr = (rt_uint8_t *)&spi_bus->dummy[0];
    }
    else
    {
        memctrl = eMemCtl_SrcInc_DstFix;
        src_addr = (rt_uint8_t *)pu8Buf;
    }

    /* Register Disable engine dma trigger callback function */
    sChnCB.m_eCBType = eCBType_Trigger;
    sChnCB.m_pfnCBHandler = nu_pdma_spi_tx_cb_trigger;
    sChnCB.m_pvUserData = (void *)spi_base;
    result = nu_pdma_callback_register(spi_pdma_tx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_spi_tx_config;
    }

    result = nu_pdma_channel_memctrl_set(spi_pdma_tx_chid, memctrl);
    if (result != RT_EOK)
    {
        goto exit_nu_pdma_spi_tx_config;
    }

    result = nu_pdma_transfer(spi_pdma_tx_chid,
                              bytes_per_word * 8,
                              (rt_uint32_t)src_addr,
                              (rt_uint32_t)&spi_base->TX,
                              i32SndLen / bytes_per_word,
                              0);
exit_nu_pdma_spi_tx_config:

    return result;
}

/**
 * SPI PDMA transfer
 */
static rt_size_t nu_spi_pdma_transmit(struct nu_spi *spi_bus, const rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word)
{
    rt_err_t result = RT_EOK;

    result = nu_pdma_spi_rx_config(spi_bus, recv_addr, length, bytes_per_word);
    RT_ASSERT(result == RT_EOK);

    result = nu_pdma_spi_tx_config(spi_bus, send_addr, length, bytes_per_word);
    RT_ASSERT(result == RT_EOK);

    /* Wait RX-PDMA transfer done */
    result = rt_sem_take(spi_bus->m_psSemBus, RT_WAITING_FOREVER);
    RT_ASSERT(result == RT_EOK);

#if defined(RT_USING_CACHE)
    if (recv_addr != RT_NULL)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_INVALIDATE, (void *)recv_addr, length);
    }
#endif

    return length;
}

rt_err_t nu_hw_spi_pdma_allocate(struct nu_spi *spi_bus)
{
    /* Allocate SPI_TX nu_dma channel */
    if ((spi_bus->pdma_chanid_tx = nu_pdma_channel_allocate(spi_bus->pdma_perp_tx)) < 0)
    {
        goto exit_nu_hw_spi_pdma_allocate;
    }
    else if ((spi_bus->pdma_chanid_rx = nu_pdma_channel_allocate(spi_bus->pdma_perp_rx)) < 0)
    {
        nu_pdma_channel_free(spi_bus->pdma_chanid_tx);
        spi_bus->pdma_chanid_tx = -1;
        goto exit_nu_hw_spi_pdma_allocate;
    }

    LOG_I("Allocate PDMA channel %d for SPI bus %d", spi_bus->pdma_chanid_tx, spi_bus->pdma_perp_tx);
    LOG_I("Allocate PDMA channel %d for SPI bus %d", spi_bus->pdma_chanid_rx, spi_bus->pdma_perp_rx);

    spi_bus->m_psSemBus = rt_sem_create("spibus_sem", 0, RT_IPC_FLAG_FIFO);
    if (spi_bus->m_psSemBus == RT_NULL)
    {
        nu_pdma_channel_free(spi_bus->pdma_chanid_rx);
        nu_pdma_channel_free(spi_bus->pdma_chanid_tx);
        spi_bus->pdma_chanid_rx = -1;
        spi_bus->pdma_chanid_tx = -1;
        return -RT_ENOMEM;
    }

    return RT_EOK;

exit_nu_hw_spi_pdma_allocate:

    return -RT_ERROR;
}
#endif /* #if defined(BSP_USING_SPI_PDMA) */

#define NU_SPI_POLL_TIMEOUT    (0x100000UL)

void nu_spi_drain_rxfifo(SPI_T *spi_base)
{
    rt_uint32_t timeout = NU_SPI_POLL_TIMEOUT;

    while (SPI_IS_BUSY(spi_base) && (timeout-- > 0U))
    {
    }

    // Drain SPI RX FIFO, make sure RX FIFO is empty
    timeout = NU_SPI_POLL_TIMEOUT;
    while (!SPI_GET_RX_FIFO_EMPTY_FLAG(spi_base) && (timeout-- > 0U))
    {
        SPI_ClearRxFIFO(spi_base);
    }
}

static int nu_spi_read(SPI_T *spi_base, rt_uint8_t *recv_addr, rt_uint8_t bytes_per_word)
{
    int size = 0;

    // Read RX data
    if (!SPI_GET_RX_FIFO_EMPTY_FLAG(spi_base))
    {
        rt_uint32_t val;
        // Read data from SPI RX FIFO
        switch (bytes_per_word)
        {
        case 4:
            val = SPI_READ_RX(spi_base);
            nu_set32_le(recv_addr, val);
            break;
        case 3:
            val = SPI_READ_RX(spi_base);
            nu_set24_le(recv_addr, val);
            break;
        case 2:
            val = SPI_READ_RX(spi_base);
            nu_set16_le(recv_addr, val);
            break;
        case 1:
            *recv_addr = SPI_READ_RX(spi_base);
            break;
        default:
            //LOG_E("Data length is not supported.");
            break;
        }
        size = bytes_per_word;
    }
    return size;
}

static int nu_spi_write(SPI_T *spi_base, const rt_uint8_t *send_addr, rt_uint8_t bytes_per_word)
{
    rt_uint32_t timeout = NU_SPI_POLL_TIMEOUT;

    // Wait SPI TX send data
    while (SPI_GET_TX_FIFO_FULL_FLAG(spi_base))
    {
        if (timeout-- == 0U)
        {
            return 0;
        }
    }

    // Input data to SPI TX
    switch (bytes_per_word)
    {
    case 4:
        SPI_WRITE_TX(spi_base, nu_get32_le(send_addr));
        break;
    case 3:
        SPI_WRITE_TX(spi_base, nu_get24_le(send_addr));
        break;
    case 2:
        SPI_WRITE_TX(spi_base, nu_get16_le(send_addr));
        break;
    case 1:
        SPI_WRITE_TX(spi_base, *((rt_uint8_t *)send_addr));
        break;
    default:
        //LOG_E("Data length is not supported.");
        break;
    }

    return bytes_per_word;
}

/**
 * @brief SPI bus polling
 * @param dev : The pointer of the specified SPI module.
 * @param send_addr : Source address
 * @param recv_addr : Destination address
 * @param length    : Data length
 */
static void nu_spi_transmission_with_poll(struct nu_spi *spi_bus,
        rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word)
{
    SPI_T *spi_base = (SPI_T *)spi_bus->m_module.base;

    if ((send_addr == RT_NULL) && (recv_addr == RT_NULL))
    {
        return;
    }

    // Write-only
    if ((send_addr != RT_NULL) && (recv_addr == RT_NULL))
    {
        while (length > 0)
        {
            int written = nu_spi_write(spi_base, send_addr, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            send_addr += written;
            length -= written;
        }
    } // if (send_addr != RT_NULL && recv_addr == RT_NULL)
    // Read-only
    else if ((send_addr == RT_NULL) && (recv_addr != RT_NULL))
    {
        spi_bus->dummy[0] = 0;
        while (length > 0)
        {
            /* Input data to SPI TX FIFO */
            int written = nu_spi_write(spi_base, (const rt_uint8_t *)&spi_bus->dummy[0], bytes_per_word);
            if (written == 0)
            {
                break;
            }
            length -= written;

            /* Read data from RX FIFO */
            recv_addr += nu_spi_read(spi_base, recv_addr, bytes_per_word);
        }
    } // else if (send_addr == RT_NULL && recv_addr != RT_NULL)
    // Read&Write
    else
    {
        while (length > 0)
        {
            /* Input data to SPI TX FIFO */
            int written = nu_spi_write(spi_base, send_addr, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            send_addr += written;
            length -= written;

            /* Read data from RX FIFO */
            recv_addr += nu_spi_read(spi_base, recv_addr, bytes_per_word);
        }
    } // else

    /* Wait RX or drain RX-FIFO */
    if (recv_addr)
    {
        rt_uint32_t timeout = NU_SPI_POLL_TIMEOUT;

        // Wait SPI transmission done
        while (SPI_IS_BUSY(spi_base) && (timeout-- > 0U))
        {
            while (!SPI_GET_RX_FIFO_EMPTY_FLAG(spi_base))
            {
                recv_addr += nu_spi_read(spi_base, recv_addr, bytes_per_word);
            }
        }

        timeout = NU_SPI_POLL_TIMEOUT;
        while (!SPI_GET_RX_FIFO_EMPTY_FLAG(spi_base) && (timeout-- > 0U))
        {
            recv_addr += nu_spi_read(spi_base, recv_addr, bytes_per_word);
        }
    }
    else
    {
        /* Clear SPI RX FIFO */
        nu_spi_drain_rxfifo(spi_base);
    }
}

void nu_spi_transfer(struct nu_spi *spi_bus, 
         rt_uint8_t *tx, rt_uint8_t *rx, int length, rt_uint8_t bytes_per_word)
{
    RT_ASSERT(spi_bus != RT_NULL);
#if defined(BSP_USING_SPI_PDMA)
    /* Slave role, always use PDMA to get higher performance. */
    if ((spi_bus->pdma_chanid_rx >= 0) &&
            !((rt_uint32_t)tx % bytes_per_word) &&
            !((rt_uint32_t)rx % bytes_per_word) &&
            (bytes_per_word != 3) &&
            ((((SPI_T *)spi_bus->m_module.base)->CTL & SPI_CTL_SLAVE_Msk) ||
               (length >= NU_SPI_USE_PDMA_MIN_THRESHOLD)))
    {
        nu_spi_pdma_transmit(spi_bus, tx, rx, length, bytes_per_word);
    }
    else
#endif
    {
        if (((SPI_T *)spi_bus->m_module.base)->CTL & SPI_CTL_SLAVE_Msk)
        {
            /* Slave role */
            /* please use PDMA to get higher performance. */
            RT_ASSERT(0);
        }

        nu_spi_transmission_with_poll(spi_bus, tx, rx, length, bytes_per_word);
    }
}

static void nu_spi_cs_set(struct nu_spi *spi_bus, struct rt_spi_configuration *configuration, void *pvUserData, rt_bool_t active)
{
    rt_bool_t high = (configuration->mode & RT_SPI_CS_HIGH) ? active : !active;

    if (pvUserData != RT_NULL)
    {
        rt_pin_write(*((rt_base_t *)pvUserData), high ? PIN_HIGH : PIN_LOW);
    }
    else if (high)
    {
        SPI_SET_SS_HIGH((SPI_T *)spi_bus->m_module.base);
    }
    else
    {
        SPI_SET_SS_LOW((SPI_T *)spi_bus->m_module.base);
    }
}

static rt_ssize_t nu_spi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message)
{
    struct nu_spi *spi_bus;
    struct rt_spi_configuration *configuration;
    rt_uint8_t bytes_per_word;
    void *pvUserData;

    RT_ASSERT(device != RT_NULL);
    RT_ASSERT(device->bus != RT_NULL);
    RT_ASSERT(message != RT_NULL);

    spi_bus = (struct nu_spi *) device->bus;
    configuration = (struct rt_spi_configuration *)&device->config;
    bytes_per_word = SPI_GetDataWidth(spi_bus->m_module.base) / 8;
    pvUserData = device->parent.user_data;

    if ((bytes_per_word == 0) || ((message->length % bytes_per_word) != 0))
    {
        /* Say bye. */
        LOG_E("%s: error payload length(%d, bpw=%d).", spi_bus->m_module.name, message->length, bytes_per_word);
        return 0;
    }

    if (message->cs_take && !(configuration->mode & RT_SPI_NO_CS))
    {
        nu_spi_cs_set(spi_bus, configuration, pvUserData, RT_TRUE);
    }

    if (message->length > 0)
    {
        nu_spi_transfer(spi_bus, (rt_uint8_t *)message->send_buf,
                        (rt_uint8_t *)message->recv_buf, message->length, bytes_per_word);
    }

    if (message->cs_release && !(configuration->mode & RT_SPI_NO_CS))
    {
        nu_spi_cs_set(spi_bus, configuration, pvUserData, RT_FALSE);
    }

    return message->length;
}

static int nu_spi_register_bus(struct nu_spi *spi_bus, const char *name)
{
    return rt_spi_bus_register(&spi_bus->dev, name, &nu_spi_poll_ops);
}

/**
 * Hardware SPI Initial
 */
static int rt_hw_spi_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (SPI_START + 1); i < SPI_CNT; i++)
    {
        SYS_ResetModule(nu_spi_arr[i].m_module.RstId);
        nu_spi_arr[i].dummy = rt_malloc_align(RT_ALIGN_SIZE, RT_ALIGN_SIZE);
        if (nu_spi_arr[i].dummy == RT_NULL)
        {
            LOG_E("Failed to allocate dummy buffer for %s.", nu_spi_arr[i].m_module.name);
            return -RT_ENOMEM;
        }
        rt_memset(nu_spi_arr[i].dummy, 0, RT_ALIGN_SIZE);
#if defined(BSP_USING_SPI_PDMA)
        nu_spi_arr[i].pdma_chanid_tx = -1;
        nu_spi_arr[i].pdma_chanid_rx = -1;

        if ((nu_spi_arr[i].pdma_perp_tx != NU_PDMA_UNUSED) && (nu_spi_arr[i].pdma_perp_rx != NU_PDMA_UNUSED))
        {
            if (nu_hw_spi_pdma_allocate(&nu_spi_arr[i]) != RT_EOK)
            {
                LOG_I("Failed to allocate DMA channels for %s. We will use poll-mode for this bus.", nu_spi_arr[i].m_module.name);
            }
        }
#endif
        ret = nu_spi_register_bus(&nu_spi_arr[i], nu_spi_arr[i].m_module.name);
        if (ret != RT_EOK)
        {
            LOG_E("Failed to register %s (%d).", nu_spi_arr[i].m_module.name, ret);
            return ret;
        }
    }

    return 0;
}

INIT_DEVICE_EXPORT(rt_hw_spi_init);
