/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "drv_sys.h"
#include <rtdevice.h>

#if defined(BOARD_USING_ESP8266) && defined(RT_USING_PIN)
static int rt_hw_esp8266_port(void)
{
    rt_base_t esp_rst_pin = NU_GET_PININDEX(NU_PC, 13);
    rt_base_t esp_fwupdate_pin = NU_GET_PININDEX(NU_PD, 12);

    /* ESP8266 reset pin PC.13 */
    rt_pin_mode(esp_rst_pin, PIN_MODE_OUTPUT);
    rt_pin_write(esp_rst_pin, PIN_HIGH);

    /* ESP8266 firmware update (GPIO0) pin PD.12 */
    rt_pin_mode(esp_fwupdate_pin, PIN_MODE_OUTPUT);
    rt_pin_write(esp_fwupdate_pin, PIN_HIGH);

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_esp8266_port);
#endif /* BOARD_USING_ESP8266 && RT_USING_PIN */

#if defined(BOARD_USING_LCD_ILI9341) && defined(NU_PKG_USING_ILI9341_SPI)

#if defined(NU_PKG_USING_ADC_TOUCH_SW)

#include "adc_touch.h"
#include "touch_sw.h"

S_CALIBRATION_MATRIX g_sCalMat = { 52, 6247, -2804852, 4917, 47, -2309716, 65536 };

static void tp_switch_to_analog(rt_base_t pin)
{
    GPIO_T *port = (GPIO_T *)((rt_ubase_t)PA + (0x40UL * NU_GET_PORT(pin)));

    if (pin == NU_GET_PININDEX(NU_PB, 11))
    {
        nu_pin_func(pin, SYS_GPB_MFPH_PB11MFP_EADC0_CH11);
    }
    else if (pin == NU_GET_PININDEX(NU_PB, 8))
    {
        nu_pin_func(pin, SYS_GPB_MFPH_PB8MFP_EADC0_CH8);
    }

    GPIO_DISABLE_DIGITAL_PATH(port, NU_GET_PIN_MASK(NU_GET_PINS(pin)));
}

static void tp_switch_to_digital(rt_base_t pin)
{
    GPIO_T *port = (GPIO_T *)((rt_ubase_t)PA + (0x40UL * NU_GET_PORT(pin)));

    nu_pin_func(pin, 0);

    /* Enable digital path on these EADC pins */
    GPIO_ENABLE_DIGITAL_PATH(port, NU_GET_PIN_MASK(NU_GET_PINS(pin)));
}

static S_TOUCH_SW s_adc_tp =
{
    .adc_name    = "eadc0",
    .i32ADCChnYU = 11,
    .i32ADCChnXR = 8,
    .pin =
    {
        NU_GET_PININDEX(NU_PB, 10), /* XL */
        NU_GET_PININDEX(NU_PB, 11), /* YU */
        NU_GET_PININDEX(NU_PB, 8),  /* XR */
        NU_GET_PININDEX(NU_PB, 9),  /* YD */
    },
    .switch_to_analog  = tp_switch_to_analog,
    .switch_to_digital = tp_switch_to_digital,
};

#endif /* NU_PKG_USING_ADC_TOUCH_SW */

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

#if defined(NU_PKG_USING_ADC_TOUCH_SW)
    if (nu_adc_touch_sw_register(&s_adc_tp) != RT_EOK)
    {
        return -RT_ERROR;
    }
#endif

    return RT_EOK;
}
INIT_COMPONENT_EXPORT(rt_hw_ili9341_port);
#endif /* BOARD_USING_LCD_ILI9341 && NU_PKG_USING_ILI9341_SPI */
