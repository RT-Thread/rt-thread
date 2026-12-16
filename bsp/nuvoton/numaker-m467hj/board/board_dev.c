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

#if defined(BOARD_USING_NAU8822) && defined(NU_PKG_USING_NAU8822)
#include <acodec_nau8822.h>
static S_NU_NAU8822_CONFIG s_codec_config =
{
    .i2c_bus_name = "i2c2",
    .i2s_bus_name = "sound0",
    .pin_phonejack_en = NU_GET_PININDEX(NU_PD, 3),
    .pin_phonejack_det = NU_GET_PININDEX(NU_PD, 2),
};

static int rt_hw_nau8822_port(void)
{
    if (nu_hw_nau8822_init(&s_codec_config) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_nau8822_port);
#endif /* BOARD_USING_NAU8822 && NU_PKG_USING_NAU8822 */

#if defined(BOARD_USING_LCD_SSD1963) && defined(NU_PKG_USING_SSD1963_EBI)
#include "drv_ebi.h"
#include "lcd_ssd1963.h"

static int rt_hw_ssd1963_port(void)
{
    rt_err_t ret;

    /* Open ebi BOARD_USING_SSD1963_EBI_PORT */
    ret = nu_ebi_init(BOARD_USING_SSD1963_EBI_PORT, EBI_BUSWIDTH_16BIT, EBI_TIMING_FAST, EBI_OPMODE_ADSEPARATE, EBI_CS_ACTIVE_LOW);
    if (ret != RT_EOK)
    {
        return ret;
    }

    if (rt_hw_lcd_ssd1963_ebi_init(EBI_BANK0_BASE_ADDR + BOARD_USING_SSD1963_EBI_PORT * EBI_MAX_SIZE) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return rt_hw_lcd_ssd1963_init();
}
INIT_COMPONENT_EXPORT(rt_hw_ssd1963_port);
#endif /* BOARD_USING_LCD_SSD1963 && NU_PKG_USING_SSD1963_EBI */

#if defined(BOARD_USING_LCD_FSA506) && defined(NU_PKG_USING_FSA506_EBI)
#include "drv_ebi.h"
#include "lcd_fsa506.h"

#define EBI_8080_ACCESS_NS   43
#define EBI_8080_WR_IDLE_NS  35
#define EBI_8080_WR_AHD_NS   13
#define EBI_8080_RD_AHD_NS   13
#define EBI_8080_RD_IDLE_NS  0

static int rt_hw_fsa506_port(void)
{
    rt_err_t ret;

    /* Open ebi BOARD_USING_FSA506_EBI_PORT */
    ret = nu_ebi_init(BOARD_USING_FSA506_EBI_PORT, EBI_BUSWIDTH_16BIT, EBI_TIMING_FAST, EBI_OPMODE_ADSEPARATE, EBI_CS_ACTIVE_LOW);
    if (ret != RT_EOK)
    {
        return ret;
    }

    ret = nu_ebi_apply_timing(BOARD_USING_FSA506_EBI_PORT,
                              EBI_8080_ACCESS_NS,
                              EBI_8080_WR_IDLE_NS,
                              EBI_8080_WR_AHD_NS,
                              EBI_8080_RD_AHD_NS,
                              EBI_8080_RD_IDLE_NS);
    if (ret != RT_EOK)
    {
        return ret;
    }

    if (rt_hw_lcd_fsa506_ebi_init(EBI_BANK0_BASE_ADDR + BOARD_USING_FSA506_EBI_PORT * EBI_MAX_SIZE) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return rt_hw_lcd_fsa506_init();
}
INIT_COMPONENT_EXPORT(rt_hw_fsa506_port);
#endif /* BOARD_USING_LCD_FSA506 && NU_PKG_USING_FSA506_EBI */

#if defined(BOARD_USING_ST1663I) && defined(NU_PKG_USING_TPC_ST1663I)
#include "tpc_st1663i.h"

#define ST1663I_RST_PIN   NU_GET_PININDEX(NU_PD, 10)
#define ST1663I_IRQ_PIN   NU_GET_PININDEX(NU_PG, 6)

extern int tpc_sample(const char *name);

static rt_uint8_t s_st1663i_rst_pin = (rt_uint8_t)ST1663I_RST_PIN;

static int rt_hw_st1663i_port(void)
{
    struct rt_touch_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.dev_name = "i2c1";
    cfg.irq_pin.pin = ST1663I_IRQ_PIN;
    cfg.irq_pin.mode = PIN_MODE_INPUT_PULLUP;
    cfg.user_data = &s_st1663i_rst_pin;

    if (rt_hw_st1663i_init("st1663i", &cfg) != RT_EOK)
    {
        return -RT_ERROR;
    }

    return tpc_sample("st1663i");
}
INIT_ENV_EXPORT(rt_hw_st1663i_port);
#endif /* defined(BOARD_USING_ST1663I) && defined(NU_PKG_USING_TPC_ST1663I) */

#if defined(BOARD_USING_SENSOR0)
#include "ccap_sensor.h"

#define SENSOR0_RST_PIN    NU_GET_PININDEX(NU_PG, 11)
#define SENSOR0_PD_PIN     NU_GET_PININDEX(NU_PD, 12)

static ccap_sensor_io s_io_sensor0 =
{
    .RstPin          = SENSOR0_RST_PIN,
    .PwrDwnPin       = SENSOR0_PD_PIN,
    .I2cName         = "i2c0"
};

static int rt_hw_sensor0_port(void)
{
    return nu_ccap_sensor_create(&s_io_sensor0, (ccap_sensor_id)BOARD_USING_SENSOR0_ID, "sensor0");
}
INIT_COMPONENT_EXPORT(rt_hw_sensor0_port);

#endif /* BOARD_USING_SENSOR0 */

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
