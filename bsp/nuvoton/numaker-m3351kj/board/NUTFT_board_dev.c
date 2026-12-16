/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "drv_sys.h"

#if defined(BOARD_USING_NUTFT)

#if defined(BOARD_USING_QSPI_FLASH)
#include "qspinor.h"
#if defined(RT_USING_SFUD)
#include "dev_spi_flash_sfud.h"
#if !defined(FAL_USING_NOR_FLASH_DEV_NAME)
#define FAL_USING_NOR_FLASH_DEV_NAME "norflash0"
#endif
#endif

static int rt_hw_spiflash_init(void)
{
    /* Here, we use Quad I/O to drive the SPI flash by default. @36MHz */
    if (rt_hw_qspi_device_attach("qspi0", "qspi01", PIN_NONE, 4, SpiFlash_EnterQspiMode, SpiFlash_ExitQspiMode) != RT_EOK)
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

#if defined(BOARD_USING_NUTFT_ADC_TOUCH) && defined(NU_PKG_USING_ADC_TOUCH_SW)

#include "adc_touch.h"
#include "touch_sw.h"

S_CALIBRATION_MATRIX g_sCalMat = { 36, 6227, -2817292, 4936, -37, -1969986, 65536 };

static void tp_switch_to_analog(rt_base_t pin)
{
    GPIO_T *port = (GPIO_T *)((rt_ubase_t)PA + (0x40UL * NU_GET_PORT(pin)));

    nu_pin_func(pin, (1 << NU_MFP_POS(NU_GET_PINS(pin))));

    /* Disable the digital input path to avoid leakage current on ADC pins */
    GPIO_DISABLE_DIGITAL_PATH(port, NU_GET_PIN_MASK(NU_GET_PINS(pin)));
}

static void tp_switch_to_digital(rt_base_t pin)
{
    GPIO_T *port = (GPIO_T *)((rt_ubase_t)PA + (0x40UL * NU_GET_PORT(pin)));

    nu_pin_func(pin, 0);

    /* Enable digital path on these ADC pins */
    GPIO_ENABLE_DIGITAL_PATH(port, NU_GET_PIN_MASK(NU_GET_PINS(pin)));
}

static S_TOUCH_SW s_adc_tp =
{
    .adc_name    = "eadc0",
    .i32ADCChnYU = 7,
    .i32ADCChnXR = 4,
    .pin =
    {
        NU_GET_PININDEX(NU_PB, 6), /* XL */
        NU_GET_PININDEX(NU_PB, 7), /* YU */
        NU_GET_PININDEX(NU_PB, 4), /* XR */
        NU_GET_PININDEX(NU_PB, 5), /* YD */
    },
    .switch_to_analog  = tp_switch_to_analog,
    .switch_to_digital = tp_switch_to_digital,
};

static int rt_hw_adc_touch_port(void)
{
    return (nu_adc_touch_sw_register(&s_adc_tp) == RT_EOK) ? RT_EOK : -RT_ERROR;
}
INIT_COMPONENT_EXPORT(rt_hw_adc_touch_port);

#endif /* defined(BOARD_USING_NUTFT_ADC_TOUCH) && defined(NU_PKG_USING_ADC_TOUCH_SW) */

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

#endif /* defined(BOARD_USING_NUTFT) */
