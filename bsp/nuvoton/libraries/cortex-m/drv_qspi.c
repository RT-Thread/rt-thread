/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Includes ------------------------------------------------------------------*/
#include "drv_spi.h"
#include "drv_qspi.h"

/* Defines / Macros ----------------------------------------------------------*/
#undef LOG_TAG
#define LOG_TAG "drv.qspi"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(BSP_USING_SPI_PDMA)

#if defined(BSP_USING_QSPI0_PDMA)
#define QSPI0_PDMA_INIT                 \
    .pdma_perp_tx = PDMA_QSPI0_TX,      \
    .pdma_perp_rx = PDMA_QSPI0_RX,
#else
#define QSPI0_PDMA_INIT                 \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#if defined(BSP_USING_QSPI1_PDMA)
#define QSPI1_PDMA_INIT                 \
    .pdma_perp_tx = PDMA_QSPI1_TX,      \
    .pdma_perp_rx = PDMA_QSPI1_RX,
#else
#define QSPI1_PDMA_INIT                 \
    .pdma_perp_tx = NU_PDMA_UNUSED,     \
    .pdma_perp_rx = NU_PDMA_UNUSED,
#endif

#else
    #define QSPI0_PDMA_INIT
    #define QSPI1_PDMA_INIT
#endif

#define DEFINE_NU_QSPI(_idx, _pdma_init) \
    {                                     \
        .m_module = {                     \
            .name = "qspi" #_idx,        \
            .base = (SPI_T *)QSPI##_idx,  \
            .RstId = QSPI##_idx##_RST,    \
        },                                \
        _pdma_init                        \
    }


/* Types / Structures ---------------------------------------------------------*/
enum
{
    QSPI_START = -1,
#if defined(BSP_USING_QSPI0)
    QSPI0_IDX,
#endif
#if defined(BSP_USING_QSPI1)
    QSPI1_IDX,
#endif
    QSPI_CNT
};

/* Static Function Prototypes ------------------------------------------------*/
static rt_err_t nu_qspi_bus_configure(struct rt_spi_device *device, struct rt_spi_configuration *configuration);
static rt_ssize_t nu_qspi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message);
static int nu_qspi_register_bus(struct nu_spi *qspi_bus, const char *name);

/* Static Variables ----------------------------------------------------------*/
static const struct rt_spi_ops nu_qspi_poll_ops =
{
    .configure = nu_qspi_bus_configure,
    .xfer      = nu_qspi_bus_xfer,
};

static struct nu_spi nu_qspi_arr [] =
{
#if defined(BSP_USING_QSPI0)
    DEFINE_NU_QSPI(0, QSPI0_PDMA_INIT),
#endif
#if defined(BSP_USING_QSPI1)
    DEFINE_NU_QSPI(1, QSPI1_PDMA_INIT),
#endif
}; /* qspi nu_qspi */

/* Functions Implementation --------------------------------------------------*/
/**
  * @brief Get QSPI data width.
  * @param[in] qspi       Pointer to QSPI module.
  * @return The current data width of the QSPI module.
  */
static rt_uint32_t QSPI_GetDataWidth(QSPI_T *qspi)
{
    rt_uint32_t u32RegWidth = (qspi->CTL & QSPI_CTL_DWIDTH_Msk) >> QSPI_CTL_DWIDTH_Pos;

    if (u32RegWidth == 0UL)
    {
        return 32UL;
    }

    return u32RegWidth;
}

static void nu_qspi_cs_set(struct rt_spi_device *device, QSPI_T *qspi_base, rt_uint8_t mode, rt_bool_t active)
{
    rt_bool_t high = (mode & RT_SPI_CS_HIGH) ? active : !active;

    if (device->cs_pin != PIN_NONE)
    {
        rt_pin_write(device->cs_pin, high ? PIN_HIGH : PIN_LOW);
    }
    else if (device->parent.user_data != RT_NULL)
    {
        rt_pin_write(*((rt_base_t *)device->parent.user_data), high ? PIN_HIGH : PIN_LOW);
    }
    else if (high)
    {
        QSPI_SET_SS_HIGH(qspi_base);
    }
    else
    {
        QSPI_SET_SS_LOW(qspi_base);
    }
}

static rt_err_t nu_qspi_bus_configure(struct rt_spi_device *device,
                                      struct rt_spi_configuration *configuration)
{
    struct nu_spi *spi_bus;
    struct rt_qspi_configuration *qspi_cfg;
    struct rt_spi_configuration *cfg;
    rt_uint32_t u32SPIMode;
    rt_uint32_t u32BusClock;
    rt_err_t ret = RT_EOK;

    RT_ASSERT(device != RT_NULL);
    RT_ASSERT(configuration != RT_NULL);

    spi_bus = (struct nu_spi *) device->bus;

    /* rt_spi_configure() passes non-zero data_width in configuration, while
       rt_qspi_configure() stores settings in rt_qspi_device.config.parent. */
    qspi_cfg = &((struct rt_qspi_device *)device)->config;
    cfg = (configuration->data_width != 0) ? configuration : &qspi_cfg->parent;

    /* Check mode */
    switch (cfg->mode & RT_SPI_MODE_3)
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
        goto exit_nu_qspi_bus_configure;
    }
    if (!(cfg->data_width == 8  ||
            cfg->data_width == 16 ||
            cfg->data_width == 24 ||
            cfg->data_width == 32))
    {
        ret = -RT_EINVAL;
        goto exit_nu_qspi_bus_configure;
    }
    u32BusClock = QSPI_SetBusClock((QSPI_T *)spi_bus->m_module.base, cfg->max_hz);
    if (cfg->max_hz > u32BusClock)
    {
        LOG_D("%s clock max frequency is %dHz ( != %dHz)", spi_bus->m_module.name, u32BusClock, cfg->max_hz);
        cfg->max_hz = u32BusClock;
    }

    QSPI_Open((QSPI_T *)spi_bus->m_module.base, SPI_MASTER, u32SPIMode, cfg->data_width, u32BusClock);

    nu_qspi_cs_set(device, (QSPI_T *)spi_bus->m_module.base, cfg->mode, RT_FALSE);

    if (cfg->mode & RT_SPI_MSB)
    {
        /* Set sequence to MSB first */
        SPI_SET_MSB_FIRST((SPI_T *)spi_bus->m_module.base);
    }
    else
    {
        /* Set sequence to LSB first */
        SPI_SET_LSB_FIRST((SPI_T *)spi_bus->m_module.base);
    }

    /* Keep qspi_cfg->parent synchronized */
    if (cfg != &qspi_cfg->parent)
    {
        qspi_cfg->parent = *cfg;
    }

    nu_spi_drain_rxfifo((SPI_T *)spi_bus->m_module.base);

exit_nu_qspi_bus_configure:

    return ret;
}

static int nu_qspi_mode_config(struct nu_spi *qspi_bus, rt_uint8_t *tx, rt_uint8_t *rx, int qspi_lines)
{
    QSPI_T *qspi_base = (QSPI_T *)qspi_bus->m_module.base;
    if (qspi_lines > 1)
    {
        if (tx)
        {
            switch (qspi_lines)
            {
            case 2:
                QSPI_ENABLE_DUAL_OUTPUT_MODE(qspi_base);
                break;
            case 4:
                QSPI_ENABLE_QUAD_OUTPUT_MODE(qspi_base);
                break;
            default:
                LOG_E("Data line is not supported.");
                break;
            }
        }
        else
        {
            switch (qspi_lines)
            {
            case 2:
                QSPI_ENABLE_DUAL_INPUT_MODE(qspi_base);
                break;
            case 4:
                QSPI_ENABLE_QUAD_INPUT_MODE(qspi_base);
                break;
            default:
                LOG_E("Data line is not supported.");
                break;
            }
        }
    }
    else
    {
        QSPI_DISABLE_DUAL_MODE(qspi_base);
        QSPI_DISABLE_QUAD_MODE(qspi_base);
    }
    return qspi_lines;
}

static rt_uint8_t nu_qspi_send_be_field(struct nu_spi *qspi_bus, rt_uint32_t content, rt_uint8_t size_bits, rt_uint8_t qspi_lines)
{
    rt_uint32_t reversed = 0;
    rt_uint32_t num_bytes = size_bits / 8U;

    switch (num_bytes)
    {
    case 1:
        reversed = (content & 0xffU);
        break;
    case 2:
        nu_set16_be((rt_uint8_t *)&reversed, content);
        break;
    case 3:
        nu_set24_be((rt_uint8_t *)&reversed, content);
        break;
    case 4:
        nu_set32_be((rt_uint8_t *)&reversed, content);
        break;
    default:
        return 1;
    }

    nu_qspi_mode_config(qspi_bus, (rt_uint8_t *)&reversed, RT_NULL, qspi_lines);
    nu_spi_transfer(qspi_bus, (rt_uint8_t *)&reversed, RT_NULL, num_bytes, 1);

    return qspi_lines;
}

static rt_ssize_t nu_qspi_bus_xfer(struct rt_spi_device *device, struct rt_spi_message *message)
{
    struct nu_spi *qspi_bus;
    struct rt_qspi_configuration *qspi_configuration;
    struct rt_qspi_message *qspi_message;
    rt_uint8_t u8last = 1;
    rt_uint8_t bytes_per_word;
    QSPI_T *qspi_base;
    rt_uint32_t u32len = 0;

    RT_ASSERT(device != RT_NULL);
    RT_ASSERT(message != RT_NULL);

    qspi_bus = (struct nu_spi *) device->bus;
    qspi_base = (QSPI_T *)qspi_bus->m_module.base;
    qspi_configuration = &((struct rt_qspi_device *)device)->config;

    bytes_per_word = QSPI_GetDataWidth(qspi_base) / 8;
    if ((bytes_per_word == 0) || ((message->length > 0) && ((message->length % bytes_per_word) != 0)))
    {
        LOG_E("%s: invalid payload length %d (bpw=%d).", qspi_bus->m_module.name, message->length, bytes_per_word);
        return 0;
    }

    if (message->cs_take && !(qspi_configuration->parent.mode & RT_SPI_NO_CS))
    {
        nu_qspi_cs_set(device, qspi_base, qspi_configuration->parent.mode, RT_TRUE);
    }

    qspi_message = (struct rt_qspi_message *)message;

    /* Command + Address + Alternate + Dummy + Data */
    if (qspi_message->instruction.qspi_lines != 0)
    {
        u8last = nu_qspi_mode_config(qspi_bus, (rt_uint8_t *)&qspi_message->instruction.content, RT_NULL, qspi_message->instruction.qspi_lines);
        nu_spi_transfer(qspi_bus, (rt_uint8_t *)&qspi_message->instruction.content, RT_NULL, 1, 1);
    }
    if ((qspi_message->address.size > 0) && (qspi_message->address.size <= 32) &&
        ((qspi_message->address.size % 8) == 0))
    {
        u8last = nu_qspi_send_be_field(qspi_bus, qspi_message->address.content, qspi_message->address.size, qspi_message->address.qspi_lines);
    }
    if ((qspi_message->alternate_bytes.size > 0) && (qspi_message->alternate_bytes.size <= 32) &&
        ((qspi_message->alternate_bytes.size % 8) == 0))
    {
        u8last = nu_qspi_send_be_field(qspi_bus, qspi_message->alternate_bytes.content, qspi_message->alternate_bytes.size, qspi_message->alternate_bytes.qspi_lines);
    }
    if (qspi_message->dummy_cycles > 0)
    {
        rt_uint8_t lines = ((u8last == 1) || (u8last == 2) || (u8last == 4)) ? u8last : 1;
        rt_uint32_t dummy_bytes = qspi_message->dummy_cycles / (8 / lines);
        rt_memset(qspi_bus->dummy, 0x00, RT_ALIGN_SIZE);

        u8last = nu_qspi_mode_config(qspi_bus, (rt_uint8_t *)&qspi_bus->dummy[0], RT_NULL, lines);
        while (dummy_bytes > 0)
        {
            rt_uint32_t chunk = (dummy_bytes > RT_ALIGN_SIZE) ? RT_ALIGN_SIZE : dummy_bytes;
            nu_spi_transfer(qspi_bus, (rt_uint8_t *)&qspi_bus->dummy[0], RT_NULL, chunk, 1);
            dummy_bytes -= chunk;
        }
    }

    if (message->length > 0)
    {
        /* Data stage */
        nu_qspi_mode_config(qspi_bus, (rt_uint8_t *)message->send_buf, (rt_uint8_t *)message->recv_buf, qspi_message->qspi_data_lines);
        nu_spi_transfer(qspi_bus, (rt_uint8_t *)message->send_buf, (rt_uint8_t *)message->recv_buf, message->length, bytes_per_word);
        u32len = message->length;
    }
    else
    {
        u32len = 1;
    }

    if (message->cs_release && !(qspi_configuration->parent.mode & RT_SPI_NO_CS))
    {
        nu_qspi_cs_set(device, qspi_base, qspi_configuration->parent.mode, RT_FALSE);
    }

    return u32len;
}

static int nu_qspi_register_bus(struct nu_spi *qspi_bus, const char *name)
{
    return rt_qspi_bus_register(&qspi_bus->dev, name, &nu_qspi_poll_ops);
}

/**
 * Hardware SPI Initial
 */
static int rt_hw_qspi_init(void)
{
    rt_uint8_t i;
    rt_err_t ret = RT_EOK;

    for (i = (QSPI_START + 1); i < QSPI_CNT; i++)
    {
        SYS_ResetModule(nu_qspi_arr[i].m_module.RstId);

        nu_qspi_arr[i].dummy = rt_malloc_align(RT_ALIGN_SIZE, RT_ALIGN_SIZE);
        if (nu_qspi_arr[i].dummy == RT_NULL)
        {
            LOG_E("Failed to allocate dummy buffer for %s.", nu_qspi_arr[i].m_module.name);
            return -RT_ENOMEM;
        }
        rt_memset(nu_qspi_arr[i].dummy, 0, RT_ALIGN_SIZE);
#if defined(BSP_USING_SPI_PDMA)
        nu_qspi_arr[i].pdma_chanid_tx = -1;
        nu_qspi_arr[i].pdma_chanid_rx = -1;
#endif
#if defined(BSP_USING_QSPI_PDMA)
        if ((nu_qspi_arr[i].pdma_perp_tx != NU_PDMA_UNUSED) && (nu_qspi_arr[i].pdma_perp_rx != NU_PDMA_UNUSED))
        {
            if (nu_hw_spi_pdma_allocate(&nu_qspi_arr[i]) != RT_EOK)
            {
                LOG_E("Failed to allocate DMA channels for %s. We will use poll-mode for this bus.", nu_qspi_arr[i].m_module.name);
            }
        }
#endif
        ret = nu_qspi_register_bus(&nu_qspi_arr[i], nu_qspi_arr[i].m_module.name);
        if (ret != RT_EOK)
        {
            LOG_E("Failed to register %s (%d).", nu_qspi_arr[i].m_module.name, ret);
            return ret;
        }
    }

    return 0;
}
INIT_DEVICE_EXPORT(rt_hw_qspi_init);

rt_err_t nu_qspi_bus_attach_device(const char *bus_name, const char *device_name, rt_uint8_t data_line_width, void (*enter_qspi_mode)(struct rt_qspi_device *device), void (*exit_qspi_mode)(struct rt_qspi_device *device))
{
    struct rt_qspi_device *qspi_device = RT_NULL;
    rt_err_t result = RT_EOK;

    RT_ASSERT(bus_name != RT_NULL);
    RT_ASSERT(device_name != RT_NULL);
    RT_ASSERT(data_line_width == 1 || data_line_width == 2 || data_line_width == 4);

    qspi_device = (struct rt_qspi_device *)rt_calloc(1, sizeof(struct rt_qspi_device));
    if (qspi_device == RT_NULL)
    {
        LOG_E("no memory, qspi bus attach device failed!");
        result = -RT_ENOMEM;
        goto __exit;
    }

    qspi_device->enter_qspi_mode = enter_qspi_mode;
    qspi_device->exit_qspi_mode = exit_qspi_mode;
    qspi_device->config.qspi_dl_width = data_line_width;

    result = rt_spi_bus_attach_device(&qspi_device->parent, device_name, bus_name, RT_NULL);

__exit:
    if (result != RT_EOK)
    {
        if (qspi_device)
        {
            rt_free(qspi_device);
        }
    }

    return result;
}
