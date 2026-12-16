/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "drv_sys.h"
#include <rtdevice.h>

#undef LOG_TAG
#define LOG_TAG "board.dev"
#define DBG_TAG LOG_TAG
#include "drv_log.h"

#if defined(BOARD_USING_QSPI_FLASH)
#include "qspinor.h"

#if !defined(FAL_USING_NOR_FLASH_DEV_NAME)
#define FAL_USING_NOR_FLASH_DEV_NAME    "norflash0"
#endif

static int rt_hw_spiflash_init(void)
{
    LOG_I("Initializing QSPI Flash ...");
    /* Here, we use Dual I/O to drive the SPI flash by default. */
    /* If you want to use Quad I/O, you can modify to 4 from 2 and crossover D2/D3 pin of SPI flash. */
    if (rt_hw_qspi_device_attach("qspi0", "qspi01", PIN_NONE, 2, SpiFlash_EnterQspiMode, SpiFlash_ExitQspiMode) != RT_EOK)
    {
        return -RT_ERROR;
    }
    LOG_I("QSPI Flash initialized successfully.");

#if defined(RT_USING_SFUD)
    LOG_I("Probing QSPI Flash ...");
    if (rt_sfud_flash_probe(FAL_USING_NOR_FLASH_DEV_NAME, "qspi01") == RT_NULL)
    {
        return -RT_ERROR;
    }
    LOG_I("QSPI Flash probed successfully.");
#endif

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_spiflash_init);
#endif /* BOARD_USING_QSPI_FLASH */

#if defined(BOARD_USING_MAX31875)
#include <sensor_max31875.h>

static int rt_hw_max31875_port(void)
{
    struct rt_sensor_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i2c1";
    cfg.intf.arg = (void *)MAX31875_I2C_SLAVE_ADR_R0;
    cfg.irq_pin.pin = PIN_IRQ_PIN_NONE;

    return rt_hw_max31875_init("max31875", &cfg);
}
INIT_APP_EXPORT(rt_hw_max31875_port);
#endif /* BOARD_USING_MAX31875 */

#if defined(BOARD_USING_BMX055)
#include <sensor_bmx055.h>

static int rt_hw_bmx055_port(void)
{
    struct rt_sensor_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i2c2";
    cfg.intf.arg = RT_NULL;
    cfg.irq_pin.pin = PIN_IRQ_PIN_NONE;

    return rt_hw_bmx055_init("bmx055", &cfg);
}
INIT_APP_EXPORT(rt_hw_bmx055_port);
#endif /* BOARD_USING_BMX055 */

#if defined(BOARD_USING_ESP8266) && defined(RT_USING_PIN)

static int rt_hw_esp8266_port(void)
{
    rt_base_t esp_rst_pin = NU_GET_PININDEX(NU_PH, 3);

    /* ESP8266 reset pin PH.3 */
    rt_pin_mode(esp_rst_pin, PIN_MODE_OUTPUT);
    rt_pin_write(esp_rst_pin, PIN_HIGH);

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_esp8266_port);
#endif /* BOARD_USING_ESP8266 && RT_USING_PIN */

#if defined(BOARD_USING_NAU88L25) && defined(NU_PKG_USING_NAU88L25)
#include "acodec_nau88l25.h"

static S_NU_NAU88L25_CONFIG s_codec_config =
{
    .i2c_bus_name = "i2c2",
    .i2s_bus_name = "sound0",
    .pin_phonejack_en = NU_GET_PININDEX(NU_PE, 13),
    .pin_phonejack_det = PIN_NONE,
};

static int rt_hw_nau88l25_port(void)
{
    if (nu_hw_nau88l25_init(&s_codec_config) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_nau88l25_port);
#endif /* BOARD_USING_NAU88L25 && NU_PKG_USING_NAU88L25 */
