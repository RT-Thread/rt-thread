/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-12-18     embedim      first version
 */

#include <rtthread.h>
#include <rtdevice.h>

#ifdef BSP_USING_SPI0

#include <sunxi_hal_spi.h>
#include <typedef.h>

#ifdef BSP_USING_SPI0_FLASH
#include "dev_spi_flash_sfud.h"
#endif

#define SPI_DEV_NAME   "spi00"
#define SPI_FLASH_NAME "flash0"

/* the HAL has a bounce buffer of this size for the DMA */
#define SPI_MAX_XFER 4096

#define SPI_PINS 4
#define PORT_C   3 /* the HAL counts the ports from A = 1 */

struct t113_spi
{
    struct rt_spi_bus parent;
    hal_spi_master_port_t port;
    const char *name;
};

struct t113_spi_pin
{
    const char *name;
    int port;
    int num;
    int mux;
    int pull;
};

/*
 * Pins of the buses, the row is the bus number: SPI0 is PC2 clk, PC3 cs, PC4 mosi,
 * PC5 miso (function 2). SPI1 is not used yet: add its pins here and the bus to
 * spi_buses, and let esCFG_GetGPIOSecKeyCount() (libos/src/os.c) count the
 * "spi1" section like the "spi0" one.
 */
static const struct t113_spi_pin spi_pins[][SPI_PINS] = {
    {
        { "spi0_sclk", PORT_C, 2, 2, 0 },
        { "spi0_cs", PORT_C, 3, 2, 1 }, /* cs: pull up */
        { "spi0_mosi", PORT_C, 4, 2, 0 },
        { "spi0_miso", PORT_C, 5, 2, 0 },
    },
};

static struct t113_spi spi_buses[] = {
#ifdef BSP_USING_SPI0
    { .port = HAL_SPI_MASTER_0, .name = "spi0" },
#endif
};

#ifdef BSP_USING_SPI0
static struct rt_spi_device spi0_device;
#endif

/* the HAL asks the board for the pins of a bus */
int32_t hal_spi_gpio_cfg_count(const char *secname)
{
    return SPI_PINS;
}

int hal_spi_gpio_cfg_load(user_gpio_set_t *gpio_cfg, int32_t num, int id)
{
    int i;

    if (id < 0 || id >= (int)(sizeof(spi_pins) / sizeof(spi_pins[0])))
    {
        return -1;
    }

    for (i = 0; i < num && i < SPI_PINS; i++)
    {
        rt_memset(&gpio_cfg[i], 0, sizeof(gpio_cfg[i]));
        rt_strncpy(gpio_cfg[i].gpio_name, spi_pins[id][i].name, sizeof(gpio_cfg[i].gpio_name) - 1);
        gpio_cfg[i].port = spi_pins[id][i].port;
        gpio_cfg[i].port_num = spi_pins[id][i].num;
        gpio_cfg[i].mul_sel = spi_pins[id][i].mux;
        gpio_cfg[i].pull = spi_pins[id][i].pull;
        gpio_cfg[i].drv_level = 3;
    }

    return 0;
}

static struct t113_spi *spi_of(struct rt_spi_device *device)
{
    return rt_container_of(device->bus, struct t113_spi, parent);
}

static rt_err_t spi_configure(struct rt_spi_device *device, struct rt_spi_configuration *cfg)
{
    hal_spi_master_config_t hal_cfg = { 0 };

    if (cfg->data_width != 8 || (cfg->mode & (RT_SPI_3WIRE | RT_SPI_SLAVE)))
    {
        return -RT_ENOSYS;
    }

    hal_cfg.clock_frequency = cfg->max_hz;
    hal_cfg.slave_port = HAL_SPI_MASTER_SLAVE_0;
    hal_cfg.bit_order = (cfg->mode & RT_SPI_MSB) ? HAL_SPI_MASTER_MSB_FIRST : HAL_SPI_MASTER_LSB_FIRST;
    hal_cfg.cpol = (cfg->mode & RT_SPI_CPOL) ? HAL_SPI_MASTER_CLOCK_POLARITY1 : HAL_SPI_MASTER_CLOCK_POLARITY0;
    hal_cfg.cpha = (cfg->mode & RT_SPI_CPHA) ? HAL_SPI_MASTER_CLOCK_PHASE1 : HAL_SPI_MASTER_CLOCK_PHASE0;
    hal_cfg.csmode = HAL_SPI_MASTER_CS_SOFT;

    return hal_spi_hw_config(spi_of(device)->port, &hal_cfg) == SPI_MASTER_OK ? RT_EOK : -RT_ERROR;
}

static rt_ssize_t spi_xfer(struct rt_spi_device *device, struct rt_spi_message *message)
{
    hal_spi_master_transfer_t tr;
    rt_bool_t cs = !(device->config.mode & RT_SPI_NO_CS);
    rt_uint8_t cs_on = (device->config.mode & RT_SPI_CS_HIGH) ? 1 : 0;
    const rt_uint8_t *tx = message->send_buf;
    rt_uint8_t *rx = message->recv_buf;
    rt_uint32_t done = 0, len;
    rt_ssize_t ret = RT_EOK;
    hal_spi_master_port_t port = spi_of(device)->port;

    /* the HAL sends or receives in one transfer, a full duplex message is not supported */
    if (tx && rx)
    {
        return -RT_ENOSYS;
    }

    if (message->cs_take && cs)
    {
        hal_spi_cs(port, cs_on);
    }

    /* a short transfer goes through the bounce buffer of the HAL, it needs no alignment */
    while (done < message->length)
    {
        len = message->length - done;
        if (len > SPI_MAX_XFER)
        {
            len = SPI_MAX_XFER;
        }

        rt_memset(&tr, 0, sizeof(tr));
        tr.tx_buf = tx ? tx + done : RT_NULL;
        tr.tx_len = tx ? len : 0;
        tr.tx_single_len = tr.tx_len;
        tr.rx_buf = rx ? rx + done : RT_NULL;
        tr.rx_len = rx ? len : 0;
        tr.tx_nbits = SPI_NBITS_SINGLE;
        tr.rx_nbits = SPI_NBITS_SINGLE;
        tr.bits_per_word = 8;

        if (hal_spi_xfer(port, &tr) != SPI_MASTER_OK)
        {
            ret = -RT_EIO;
            break;
        }
        done += len;
    }

    if ((message->cs_release || ret < 0) && cs)
    {
        hal_spi_cs(port, !cs_on);
    }

    return ret < 0 ? ret : (rt_ssize_t)done;
}

static const struct rt_spi_ops spi_ops = {
    spi_configure,
    spi_xfer,
};

static int rt_hw_spi_init(void)
{
    hal_spi_master_config_t cfg = { 0 };
    int i;

    cfg.clock_frequency = 1000000;
    cfg.slave_port = HAL_SPI_MASTER_SLAVE_0;
    cfg.bit_order = HAL_SPI_MASTER_MSB_FIRST;
    cfg.cpol = HAL_SPI_MASTER_CLOCK_POLARITY0;
    cfg.cpha = HAL_SPI_MASTER_CLOCK_PHASE0;
    cfg.csmode = HAL_SPI_MASTER_CS_SOFT;

    for (i = 0; i < (int)(sizeof(spi_buses) / sizeof(spi_buses[0])); i++)
    {
        if (hal_spi_init(spi_buses[i].port, &cfg) != SPI_MASTER_OK ||
            rt_spi_bus_register(&spi_buses[i].parent, spi_buses[i].name, &spi_ops) != RT_EOK)
        {
            return -RT_ERROR;
        }
    }

#ifdef BSP_USING_SPI0
    if (rt_spi_bus_attach_device(&spi0_device, SPI_DEV_NAME, "spi0", RT_NULL) != RT_EOK)
    {
        return -RT_ERROR;
    }

#ifdef BSP_USING_SPI0_FLASH
    rt_sfud_flash_probe(SPI_FLASH_NAME, SPI_DEV_NAME);
#endif
#endif /* BSP_USING_SPI0 */

    return RT_EOK;
}
INIT_DEVICE_EXPORT(rt_hw_spi_init);

#endif /* BSP_USING_SPI0 */
