/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_sys.h"
#if defined(BSP_USING_SPI_PDMA)
    #include "drv_pdma.h"
#endif

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG                 "drv.lpspi"
#define DBG_TAG                 LOG_TAG
#include "drv_log.h"

#ifndef NU_SPI_USE_PDMA_MIN_THRESHOLD
    #define NU_SPI_USE_PDMA_MIN_THRESHOLD (128)
#endif

#if defined(SYS_LPSPI0RST)
    #define NU_LPSPI_RST(_idx)  SYS_LPSPI##_idx##RST
#else
    #define NU_LPSPI_RST(_idx)  LPSPI##_idx##_RST
#endif

/* Types / Structures ---------------------------------------------------------*/
enum
{
    LPSPI_START = -1,
#if defined(BSP_USING_LPSPI0)
    LPSPI0_IDX,
#endif
    LPSPI_CNT
};

struct nu_lpspi
{
    struct rt_spi_bus dev;
    char *name;
    LPSPI_T *spi_base;
    rt_uint32_t rstidx;
    struct rt_spi_configuration configuration;
    rt_uint32_t *dummy;
#if defined(BSP_USING_SPI_PDMA)
    rt_int32_t pdma_perp_tx;
    rt_int32_t pdma_chanid_tx;
    rt_int32_t pdma_perp_rx;
    rt_int32_t pdma_chanid_rx;
    rt_sem_t m_psSemBus;
#endif
};
typedef struct nu_lpspi *nu_lpspi_t;

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_lpspi_bus_configure(struct rt_spi_device *device, struct rt_spi_configuration *configuration);
static rt_ssize_t nu_lpspi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message);

/* Static Variables ----------------------------------------------------------*/
static const struct rt_spi_ops nu_lpspi_ops =
{
    .configure = nu_lpspi_bus_configure,
    .xfer      = nu_lpspi_bus_xfer,
};

static struct nu_lpspi nu_lpspi_arr[] =
{
#if defined(BSP_USING_LPSPI0)
    {
        .name = "lpspi0",
        .spi_base = LPSPI0,
        .rstidx = NU_LPSPI_RST(0),
#if defined(BSP_USING_SPI_PDMA)
#if defined(BSP_USING_LPSPI0_PDMA) && defined(LPPDMA_LPSPI0_TX) && defined(LPPDMA_LPSPI0_RX)
#if defined(LPPDMA_IDX)
        .pdma_perp_tx = NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPSPI0_TX),
        .pdma_perp_rx = NU_PDMA_SET_REQ_SRC_ID(LPPDMA_IDX, LPPDMA_LPSPI0_RX),
#else
        .pdma_perp_tx = LPPDMA_LPSPI0_TX,
        .pdma_perp_rx = LPPDMA_LPSPI0_RX,
#endif
#else
        .pdma_perp_tx = NU_PDMA_UNUSED,
        .pdma_perp_rx = NU_PDMA_UNUSED,
#endif
#endif
    },
#endif
};

#define NU_LPSPI_POLL_TIMEOUT    (0x100000UL)

/* Functions Implementation --------------------------------------------------*/
static void nu_lpspi_drain_rxfifo(LPSPI_T *spi_base)
{
    rt_uint32_t timeout = NU_LPSPI_POLL_TIMEOUT;

    while (LPSPI_IS_BUSY(spi_base) && (timeout-- > 0U))
    {
    }
    timeout = NU_LPSPI_POLL_TIMEOUT;
    while (!LPSPI_GET_RX_FIFO_EMPTY_FLAG(spi_base) && (timeout-- > 0U))
    {
        LPSPI_READ_RX(spi_base);
    }
}

static rt_err_t nu_lpspi_bus_configure(struct rt_spi_device *device,
                                       struct rt_spi_configuration *configuration)
{
    struct nu_lpspi *spi_bus;
    rt_uint32_t u32SPIMode;
    rt_uint32_t u32BusClock;
    rt_err_t ret = RT_EOK;
    void *pvUserData;

    RT_ASSERT(device);
    RT_ASSERT(configuration);

    spi_bus = (struct nu_lpspi *)device->bus;
    pvUserData = device->parent.user_data;

    switch (configuration->mode & RT_SPI_MODE_3)
    {
    case RT_SPI_MODE_0:
        u32SPIMode = LPSPI_MODE_0;
        break;
    case RT_SPI_MODE_1:
        u32SPIMode = LPSPI_MODE_1;
        break;
    case RT_SPI_MODE_2:
        u32SPIMode = LPSPI_MODE_2;
        break;
    case RT_SPI_MODE_3:
        u32SPIMode = LPSPI_MODE_3;
        break;
    default:
        ret = -RT_EIO;
        goto exit_nu_lpspi_bus_configure;
    }

    if (!(configuration->data_width == 8 ||
          configuration->data_width == 16 ||
          configuration->data_width == 24 ||
          configuration->data_width == 32))
    {
        ret = -RT_EINVAL;
        goto exit_nu_lpspi_bus_configure;
    }

    u32BusClock = LPSPI_SetBusClock(spi_bus->spi_base, configuration->max_hz);
    if (configuration->max_hz > u32BusClock)
    {
        LOG_W("%s clock max frequency is %dHz (!= %dHz)", spi_bus->name, u32BusClock, configuration->max_hz);
        configuration->max_hz = u32BusClock;
    }

    if (rt_memcmp(configuration, &spi_bus->configuration, sizeof(*configuration)) != 0)
    {
        rt_memcpy(&spi_bus->configuration, configuration, sizeof(*configuration));

        LPSPI_Open(spi_bus->spi_base, LPSPI_MASTER, u32SPIMode, configuration->data_width, u32BusClock);

        if (configuration->mode & RT_SPI_CS_HIGH)
        {
            if (pvUserData != RT_NULL)
            {
                rt_pin_write(*((rt_base_t *)pvUserData), PIN_LOW);
            }
            else
            {
                LPSPI_SET_SS_LOW(spi_bus->spi_base);
            }
        }
        else
        {
            if (pvUserData != RT_NULL)
            {
                rt_pin_write(*((rt_base_t *)pvUserData), PIN_HIGH);
            }
            else
            {
                LPSPI_SET_SS_HIGH(spi_bus->spi_base);
            }
        }

        if (configuration->mode & RT_SPI_MSB)
        {
            LPSPI_SET_MSB_FIRST(spi_bus->spi_base);
        }
        else
        {
            LPSPI_SET_LSB_FIRST(spi_bus->spi_base);
        }
    }

    nu_lpspi_drain_rxfifo(spi_bus->spi_base);

exit_nu_lpspi_bus_configure:
    return ret;
}

#if defined(BSP_USING_SPI_PDMA)
static void nu_pdma_lpspi_rx_cb_event(void *pvUserData, rt_uint32_t u32EventFilter)
{
    rt_err_t result;
    struct nu_lpspi *spi_bus = (struct nu_lpspi *)pvUserData;

    RT_ASSERT(spi_bus);
    result = rt_sem_release(spi_bus->m_psSemBus);
    RT_ASSERT(result == RT_EOK);
}

static void nu_pdma_lpspi_tx_cb_trigger(void *pvUserData, rt_uint32_t u32UserData)
{
    LPSPI_TRIGGER_TX_RX_PDMA((LPSPI_T *)pvUserData);
}

static void nu_pdma_lpspi_rx_cb_disable(void *pvUserData, rt_uint32_t u32UserData)
{
    LPSPI_DISABLE_TX_RX_PDMA((LPSPI_T *)pvUserData);
}

static rt_err_t nu_pdma_lpspi_rx_config(struct nu_lpspi *spi_bus, rt_uint8_t *pu8Buf, rt_int32_t i32RcvLen, rt_uint8_t bytes_per_word)
{
    struct nu_pdma_chn_cb sChnCB;
    rt_err_t result;
    rt_uint8_t *dst_addr = RT_NULL;
    nu_pdma_memctrl_t memctrl = eMemCtl_Undefined;
    LPSPI_T *spi_base = spi_bus->spi_base;
    rt_int32_t spi_pdma_rx_chid = spi_bus->pdma_chanid_rx;

    nu_pdma_filtering_set(spi_pdma_rx_chid, NU_PDMA_EVENT_TRANSFER_DONE);

    sChnCB.m_eCBType = eCBType_Event;
    sChnCB.m_pfnCBHandler = nu_pdma_lpspi_rx_cb_event;
    sChnCB.m_pvUserData = (void *)spi_bus;
    result = nu_pdma_callback_register(spi_pdma_rx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        return result;
    }

    sChnCB.m_eCBType = eCBType_Disable;
    sChnCB.m_pfnCBHandler = nu_pdma_lpspi_rx_cb_disable;
    sChnCB.m_pvUserData = (void *)spi_base;
    result = nu_pdma_callback_register(spi_pdma_rx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        return result;
    }

    if (pu8Buf == RT_NULL)
    {
        memctrl = eMemCtl_SrcFix_DstFix;
        dst_addr = (rt_uint8_t *)spi_bus->dummy;
    }
    else
    {
        memctrl = eMemCtl_SrcFix_DstInc;
        dst_addr = pu8Buf;
    }

    result = nu_pdma_channel_memctrl_set(spi_pdma_rx_chid, memctrl);
    if (result != RT_EOK)
    {
        return result;
    }

    return nu_pdma_transfer(spi_pdma_rx_chid,
                            bytes_per_word * 8,
                            (rt_uint32_t)&spi_base->RX,
                            (rt_uint32_t)dst_addr,
                            i32RcvLen / bytes_per_word,
                            0);
}

static rt_err_t nu_pdma_lpspi_tx_config(struct nu_lpspi *spi_bus, const rt_uint8_t *pu8Buf, rt_int32_t i32SndLen, rt_uint8_t bytes_per_word)
{
    struct nu_pdma_chn_cb sChnCB;
    rt_err_t result;
    rt_uint8_t *src_addr = RT_NULL;
    nu_pdma_memctrl_t memctrl = eMemCtl_Undefined;
    LPSPI_T *spi_base = spi_bus->spi_base;
    rt_int32_t spi_pdma_tx_chid = spi_bus->pdma_chanid_tx;

    if (pu8Buf == RT_NULL)
    {
        *spi_bus->dummy = 0;
#if defined(RT_USING_CACHE)
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)spi_bus->dummy, RT_ALIGN_SIZE);
#endif
        memctrl = eMemCtl_SrcFix_DstFix;
        src_addr = (rt_uint8_t *)spi_bus->dummy;
    }
    else
    {
        memctrl = eMemCtl_SrcInc_DstFix;
        src_addr = (rt_uint8_t *)pu8Buf;
    }

    sChnCB.m_eCBType = eCBType_Trigger;
    sChnCB.m_pfnCBHandler = nu_pdma_lpspi_tx_cb_trigger;
    sChnCB.m_pvUserData = (void *)spi_base;
    result = nu_pdma_callback_register(spi_pdma_tx_chid, &sChnCB);
    if (result != RT_EOK)
    {
        return result;
    }

    result = nu_pdma_channel_memctrl_set(spi_pdma_tx_chid, memctrl);
    if (result != RT_EOK)
    {
        return result;
    }

    return nu_pdma_transfer(spi_pdma_tx_chid,
                            bytes_per_word * 8,
                            (rt_uint32_t)src_addr,
                            (rt_uint32_t)&spi_base->TX,
                            i32SndLen / bytes_per_word,
                            0);
}

static rt_size_t nu_lpspi_pdma_transmit(struct nu_lpspi *spi_bus, const rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word)
{
    rt_err_t result = RT_EOK;

#if defined(RT_USING_CACHE)
    if (send_addr != RT_NULL)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH, (void *)send_addr, length);
    }
    if (recv_addr != RT_NULL)
    {
        rt_hw_cpu_dcache_ops(RT_HW_CACHE_FLUSH | RT_HW_CACHE_INVALIDATE, (void *)recv_addr, length);
    }
#endif

    result = nu_pdma_lpspi_rx_config(spi_bus, recv_addr, length, bytes_per_word);
    RT_ASSERT(result == RT_EOK);

    result = nu_pdma_lpspi_tx_config(spi_bus, send_addr, length, bytes_per_word);
    RT_ASSERT(result == RT_EOK);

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

static rt_err_t nu_hw_lpspi_pdma_allocate(struct nu_lpspi *spi_bus)
{
    if ((spi_bus->pdma_chanid_tx = nu_pdma_channel_allocate(spi_bus->pdma_perp_tx)) < 0)
    {
        return -RT_ERROR;
    }

    if ((spi_bus->pdma_chanid_rx = nu_pdma_channel_allocate(spi_bus->pdma_perp_rx)) < 0)
    {
        nu_pdma_channel_free(spi_bus->pdma_chanid_tx);
        spi_bus->pdma_chanid_tx = -1;
        return -RT_ERROR;
    }

    spi_bus->m_psSemBus = rt_sem_create("lpspi_sem", 0, RT_IPC_FLAG_FIFO);
    if (spi_bus->m_psSemBus == RT_NULL)
    {
        nu_pdma_channel_free(spi_bus->pdma_chanid_rx);
        nu_pdma_channel_free(spi_bus->pdma_chanid_tx);
        spi_bus->pdma_chanid_rx = -1;
        spi_bus->pdma_chanid_tx = -1;
        return -RT_ENOMEM;
    }

    return RT_EOK;
}
#endif /* BSP_USING_SPI_PDMA */

static int nu_lpspi_read(LPSPI_T *spi_base, rt_uint8_t *recv_addr, rt_uint8_t bytes_per_word)
{
    int size = 0;

    if (!LPSPI_GET_RX_FIFO_EMPTY_FLAG(spi_base))
    {
        rt_uint32_t val;
        switch (bytes_per_word)
        {
        case 4:
            val = LPSPI_READ_RX(spi_base);
            nu_set32_le(recv_addr, val);
            break;
        case 3:
            val = LPSPI_READ_RX(spi_base);
            nu_set24_le(recv_addr, val);
            break;
        case 2:
            val = LPSPI_READ_RX(spi_base);
            nu_set16_le(recv_addr, val);
            break;
        case 1:
            *recv_addr = (rt_uint8_t)LPSPI_READ_RX(spi_base);
            break;
        default:
            LOG_E("Data length is not supported.");
            break;
        }
        size = bytes_per_word;
    }

    return size;
}

static int nu_lpspi_write(LPSPI_T *spi_base, const rt_uint8_t *send_addr, rt_uint8_t bytes_per_word)
{
    rt_uint32_t timeout = NU_LPSPI_POLL_TIMEOUT;

    while (LPSPI_GET_TX_FIFO_FULL_FLAG(spi_base))
    {
        if (timeout-- == 0U)
        {
            return 0;
        }
    }

    switch (bytes_per_word)
    {
    case 4:
        LPSPI_WRITE_TX(spi_base, nu_get32_le(send_addr));
        break;
    case 3:
        LPSPI_WRITE_TX(spi_base, nu_get24_le(send_addr));
        break;
    case 2:
        LPSPI_WRITE_TX(spi_base, nu_get16_le(send_addr));
        break;
    case 1:
        LPSPI_WRITE_TX(spi_base, *((const rt_uint8_t *)send_addr));
        break;
    default:
        LOG_E("Data length is not supported.");
        break;
    }

    return bytes_per_word;
}

static void nu_lpspi_transmission_with_poll(struct nu_lpspi *spi_bus,
                                            rt_uint8_t *send_addr, rt_uint8_t *recv_addr, int length, rt_uint8_t bytes_per_word)
{
    LPSPI_T *spi_base = spi_bus->spi_base;

    if ((send_addr == RT_NULL) && (recv_addr == RT_NULL))
    {
        return;
    }

    if ((send_addr != RT_NULL) && (recv_addr == RT_NULL))
    {
        while (length > 0)
        {
            int written = nu_lpspi_write(spi_base, send_addr, bytes_per_word);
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
        *spi_bus->dummy = 0;
        while (length > 0)
        {
            int written = nu_lpspi_write(spi_base, (const rt_uint8_t *)spi_bus->dummy, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            length -= written;
            recv_addr += nu_lpspi_read(spi_base, recv_addr, bytes_per_word);
        }
    }
    else
    {
        while (length > 0)
        {
            int written = nu_lpspi_write(spi_base, send_addr, bytes_per_word);
            if (written == 0)
            {
                break;
            }
            send_addr += written;
            length -= written;
            recv_addr += nu_lpspi_read(spi_base, recv_addr, bytes_per_word);
        }
    }

    if (recv_addr)
    {
        rt_uint32_t timeout = NU_LPSPI_POLL_TIMEOUT;

        while (LPSPI_IS_BUSY(spi_base) && (timeout-- > 0U))
        {
            while (!LPSPI_GET_RX_FIFO_EMPTY_FLAG(spi_base))
            {
                recv_addr += nu_lpspi_read(spi_base, recv_addr, bytes_per_word);
            }
        }

        timeout = NU_LPSPI_POLL_TIMEOUT;
        while (!LPSPI_GET_RX_FIFO_EMPTY_FLAG(spi_base) && (timeout-- > 0U))
        {
            recv_addr += nu_lpspi_read(spi_base, recv_addr, bytes_per_word);
        }
    }
    else
    {
        nu_lpspi_drain_rxfifo(spi_base);
    }
}

static void nu_lpspi_cs_set(struct nu_lpspi *spi_bus, struct rt_spi_configuration *configuration, void *pvUserData, rt_bool_t active)
{
    rt_bool_t high = (configuration->mode & RT_SPI_CS_HIGH) ? active : !active;

    if (pvUserData != RT_NULL)
    {
        rt_pin_write(*((rt_base_t *)pvUserData), high ? PIN_HIGH : PIN_LOW);
    }
    else if (high)
    {
        LPSPI_SET_SS_HIGH(spi_bus->spi_base);
    }
    else
    {
        LPSPI_SET_SS_LOW(spi_bus->spi_base);
    }
}

static rt_ssize_t nu_lpspi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message)
{
    struct nu_lpspi *spi_bus;
    struct rt_spi_configuration *configuration;
    rt_uint8_t bytes_per_word;
    void *pvUserData;

    RT_ASSERT(device != RT_NULL);
    RT_ASSERT(device->bus != RT_NULL);
    RT_ASSERT(message != RT_NULL);

    spi_bus = (struct nu_lpspi *)device->bus;
    configuration = &spi_bus->configuration;
    bytes_per_word = configuration->data_width / 8;
    pvUserData = device->parent.user_data;

    if ((bytes_per_word == 0) || ((message->length % bytes_per_word) != 0))
    {
        LOG_E("%s: error payload length(%d, bpw=%d).", spi_bus->name, message->length, bytes_per_word);
        return 0;
    }

    if (message->cs_take && !(configuration->mode & RT_SPI_NO_CS))
    {
        nu_lpspi_cs_set(spi_bus, configuration, pvUserData, RT_TRUE);
    }

    if (message->length > 0)
    {
#if defined(BSP_USING_SPI_PDMA)
        if ((spi_bus->pdma_chanid_tx >= 0) && (spi_bus->pdma_chanid_rx >= 0) &&
            !((rt_ubase_t)message->send_buf % bytes_per_word) &&
            !((rt_ubase_t)message->recv_buf % bytes_per_word) &&
            (message->length >= NU_SPI_USE_PDMA_MIN_THRESHOLD) &&
            (bytes_per_word != 3))
        {
            nu_lpspi_pdma_transmit(spi_bus, (const rt_uint8_t *)message->send_buf, (rt_uint8_t *)message->recv_buf, message->length, bytes_per_word);
        }
        else
#endif
        {
            nu_lpspi_transmission_with_poll(spi_bus, (rt_uint8_t *)message->send_buf, (rt_uint8_t *)message->recv_buf, message->length, bytes_per_word);
        }
    }

    if (message->cs_release && !(configuration->mode & RT_SPI_NO_CS))
    {
        nu_lpspi_cs_set(spi_bus, configuration, pvUserData, RT_FALSE);
    }

    return (rt_ssize_t)message->length;
}

static int rt_hw_lpspi_init(void)
{
    int i;
    rt_err_t ret = RT_EOK;

    for (i = (LPSPI_START + 1); i < LPSPI_CNT; i++)
    {
        SYS_ResetModule(nu_lpspi_arr[i].rstidx);
        nu_lpspi_arr[i].dummy = rt_malloc_align(RT_ALIGN_SIZE, RT_ALIGN_SIZE);
        if (nu_lpspi_arr[i].dummy == RT_NULL)
        {
            LOG_E("Failed to allocate dummy buffer for %s.", nu_lpspi_arr[i].name);
            return -RT_ENOMEM;
        }
        rt_memset(nu_lpspi_arr[i].dummy, 0, RT_ALIGN_SIZE);

#if defined(BSP_USING_SPI_PDMA)
        nu_lpspi_arr[i].pdma_chanid_tx = -1;
        nu_lpspi_arr[i].pdma_chanid_rx = -1;
        if ((nu_lpspi_arr[i].pdma_perp_tx != NU_PDMA_UNUSED) && (nu_lpspi_arr[i].pdma_perp_rx != NU_PDMA_UNUSED))
        {
            if (nu_hw_lpspi_pdma_allocate(&nu_lpspi_arr[i]) != RT_EOK)
            {
                LOG_W("Failed to allocate DMA channels for %s. Using poll-mode.", nu_lpspi_arr[i].name);
            }
        }
#endif

        ret = rt_spi_bus_register(&nu_lpspi_arr[i].dev, nu_lpspi_arr[i].name, &nu_lpspi_ops);
        if (ret != RT_EOK)
        {
            LOG_E("Failed to register %s (%d).", nu_lpspi_arr[i].name, ret);
            return ret;
        }
    }

    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_lpspi_init);
