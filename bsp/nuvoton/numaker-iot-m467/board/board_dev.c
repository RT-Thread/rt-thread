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

#if defined(BOARD_USING_NCT7717U)

#include "sensor_nct7717u.h"

static int rt_hw_nct7717u_port(void)
{
    struct rt_sensor_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i2c2";
    cfg.irq_pin.pin = PIN_IRQ_PIN_NONE;

    return rt_hw_nct7717u_init("nct7717u", &cfg);
}
INIT_APP_EXPORT(rt_hw_nct7717u_port);
#endif /* BOARD_USING_NCT7717U */

#if defined(BOARD_USING_MPU6500) && defined(PKG_USING_MPU6XXX)

#include "sensor_inven_mpu6xxx.h"

static int rt_hw_mpu6xxx_port(void)
{
    struct rt_sensor_config cfg;
    rt_base_t mpu_int = NU_GET_PININDEX(NU_PD, 2);

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i2c2";
    cfg.intf.arg = (void *)MPU6XXX_ADDR_DEFAULT;
    cfg.irq_pin.pin = mpu_int;

    return rt_hw_mpu6xxx_init("mpu", &cfg);
}
INIT_APP_EXPORT(rt_hw_mpu6xxx_port);
#endif /* BOARD_USING_MPU6500 && PKG_USING_MPU6XXX */

#if defined(BOARD_USING_ESP8266) && defined(RT_USING_PIN)

static int rt_hw_esp8266_port(void)
{
    rt_base_t esp_rst_pin = NU_GET_PININDEX(NU_PC, 4);

    /* ESP8266 reset pin PC.4 */
    rt_pin_mode(esp_rst_pin, PIN_MODE_OUTPUT);
    rt_pin_write(esp_rst_pin, PIN_HIGH);

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_esp8266_port);

#endif /* BOARD_USING_ESP8266 && RT_USING_PIN */
