/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "drv_sys.h"

#if defined(BOARD_USING_NUFUN)

#if defined(BOARD_USING_QSPI_FLASH)
#include "qspinor.h"

#if !defined(FAL_USING_NOR_FLASH_DEV_NAME)
#define FAL_USING_NOR_FLASH_DEV_NAME    "norflash0"
#endif

static int rt_hw_spiflash_init(void)
{
    /* Here, we use Dual I/O to drive the SPI flash by default. */
    /* If you want to use Quad I/O, you can modify to 4 from 2 and crossover D2/D3 pin of SPI flash. */
    if (nu_qspi_bus_attach_device("qspi0", "qspi01", 2, SpiFlash_EnterQspiMode, SpiFlash_ExitQspiMode) != RT_EOK)
    {
        return -RT_ERROR;
    }

#if defined(RT_USING_SFUD)
    if (rt_sfud_flash_probe(FAL_USING_NOR_FLASH_DEV_NAME, "qspi01") == RT_NULL)
    {
        return -RT_ERROR;
    }
#endif
    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_spiflash_init);
#endif /* BOARD_USING_QSPI_FLASH */

#if defined(BOARD_USING_NUFUN_ADC_TOUCH) && defined(NU_PKG_USING_ADC_TOUCH_SW)
#include "adc_touch.h"
#include "touch_sw.h"

S_CALIBRATION_MATRIX g_sCalMat = { 36, 6227, -2817292, 4936, -37, -1969986, 65536 };

static void tp_switch_to_analog(rt_base_t pin)
{
    GPIO_T *port = (GPIO_T *)((rt_ubase_t)PA + (0x40U * NU_GET_PORT(pin)));

    nu_pin_func(pin, (1UL << NU_MFP_POS(NU_GET_PINS(pin))));

    /* Disable digital input path to avoid leakage current on ADC pins */
    GPIO_DISABLE_DIGITAL_PATH(port, NU_GET_PIN_MASK(NU_GET_PINS(pin)));
}

static void tp_switch_to_digital(rt_base_t pin)
{
    GPIO_T *port = (GPIO_T *)((rt_ubase_t)PA + (0x40U * NU_GET_PORT(pin)));

    nu_pin_func(pin, 0);

    /* Enable digital path on these ADC pins */
    GPIO_ENABLE_DIGITAL_PATH(port, NU_GET_PIN_MASK(NU_GET_PINS(pin)));
}

static S_TOUCH_SW s_adc_tp =
{
    .adc_name    = "eadc0",
    .i32ADCChnYU = 4,
    .i32ADCChnXR = 3,
    .pin =
    {
        NU_GET_PININDEX(NU_PB, 5), /* XL */
        NU_GET_PININDEX(NU_PB, 4), /* YU */
        NU_GET_PININDEX(NU_PB, 3), /* XR */
        NU_GET_PININDEX(NU_PB, 2), /* YD */
    },
    .switch_to_analog  = tp_switch_to_analog,
    .switch_to_digital = tp_switch_to_digital,
};

static int rt_hw_adc_touch_port(void)
{
    return (int)nu_adc_touch_sw_register(&s_adc_tp);
}
INIT_ENV_EXPORT(rt_hw_adc_touch_port);
#endif /* defined(BOARD_USING_NUFUN_ADC_TOUCH) && defined(NU_PKG_USING_ADC_TOUCH_SW) */

#if defined(BOARD_USING_LCD_ILI9341) && defined(NU_PKG_USING_ILI9341_SPI)
#include <lcd_ili9341.h>

static int rt_hw_ili9341_port(void)
{
    if (rt_hw_lcd_ili9341_spi_init("spi1", RT_NULL) != RT_EOK)
    {
        return -RT_ERROR;
    }

    if (rt_hw_lcd_ili9341_init() != RT_EOK)
    {
        return -RT_ERROR;
    }

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_ili9341_port);
#endif /* defined(BOARD_USING_LCD_ILI9341) && defined(NU_PKG_USING_ILI9341_SPI) */

#if defined(BOARD_USING_AUDIO_CODEC) && defined(NU_PKG_USING_NAU8822)
#include "acodec_nau8822.h"

static S_NU_NAU8822_CONFIG s_codec_config =
{
    .i2c_bus_name = "i2c1",
    .i2s_bus_name = "sound0",
    .pin_phonejack_en = NU_GET_PININDEX(NU_PD, 11),
    .pin_phonejack_det = NU_GET_PININDEX(NU_PD, 10),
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
#endif /* BOARD_USING_AUDIO_CODEC */

#if defined(BOARD_USING_NUFUN_I2C_TEMPERATURE_SENSOR) && defined(NU_PKG_USING_TMP112)
#include "sensor_tmp112.h"

static int rt_hw_tmp112_port(void)
{
    struct rt_sensor_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i2c2";
    cfg.irq_pin.pin = PIN_IRQ_PIN_NONE;

    return rt_hw_tmp112_init("tmp112", &cfg);
}
INIT_ENV_EXPORT(rt_hw_tmp112_port);
#endif /* BOARD_USING_NUFUN_I2C_TEMPERATURE_SENSOR */

#if defined(BOARD_USING_NUFUN_I2C_3AXIS_SENSOR) && defined(NU_PKG_USING_LIS3DH)
#include "st_lis3dh_sensor_v1.h"

static int rt_hw_lis3dh_port(void)
{
    struct rt_sensor_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i2c2";
    cfg.irq_pin.pin = PIN_IRQ_PIN_NONE;

    return rt_hw_lis3dh_init("lis3dh", &cfg);
}
INIT_ENV_EXPORT(rt_hw_lis3dh_port);
#endif /* BOARD_USING_NUFUN_I2C_3AXIS_SENSOR */

#if defined(BOARD_USING_NUFUN_I3C_BAROMETER_SENSOR) && defined(NU_PKG_USING_LPS22HH)
#include "st_lps22hh_sensor_v1.h"

static int rt_hw_lps22hh_port(void)
{
    struct rt_sensor_config cfg;

    rt_memset(&cfg, 0, sizeof(cfg));
    cfg.intf.dev_name = "i3c0";
    cfg.irq_pin.pin = PIN_IRQ_PIN_NONE;

    return rt_hw_lps22hh_init("lps22hh", &cfg);
}
INIT_ENV_EXPORT(rt_hw_lps22hh_port);
#endif /* BOARD_USING_NUFUN_I3C_BAROMETER_SENSOR */

#endif /* defined(BOARD_USING_NUFUN) */
