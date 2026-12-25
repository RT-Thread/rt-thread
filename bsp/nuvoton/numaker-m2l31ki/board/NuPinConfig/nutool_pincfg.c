/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "rtconfig.h"
#include "NuMicro.h"

#if defined(BOARD_USING_NUTFT)
void expansion_nutft_pin_init(void)
{
#if defined(BOARD_USING_LCD_ILI9341)
    SYS->GPD_MFP0 = (SYS->GPD_MFP0 & ~(SYS_GPD_MFP0_PD0MFP_Msk | SYS_GPD_MFP0_PD1MFP_Msk |
                                       SYS_GPD_MFP0_PD2MFP_Msk | SYS_GPD_MFP0_PD3MFP_Msk)) |
                    (SYS_GPD_MFP0_PD0MFP_SPI0_MOSI | SYS_GPD_MFP0_PD1MFP_SPI0_MISO |
                     SYS_GPD_MFP0_PD2MFP_SPI0_CLK | SYS_GPD_MFP0_PD3MFP_SPI0_SS);

    SYS->GPA_MFP2 &= ~(SYS_GPA_MFP2_PA8MFP_Msk | SYS_GPA_MFP2_PA9MFP_Msk | SYS_GPA_MFP2_PA11MFP_Msk);
#endif

#if defined(BOARD_USING_NUTFT_ADC_TOUCH)
    GPIO_SetMode(PB, BIT4 | BIT5 | BIT6 | BIT7, GPIO_MODE_INPUT);

    SYS->GPB_MFP1 = (SYS->GPB_MFP1 & ~(SYS_GPB_MFP1_PB4MFP_Msk | SYS_GPB_MFP1_PB5MFP_Msk |
                                       SYS_GPB_MFP1_PB6MFP_Msk | SYS_GPB_MFP1_PB7MFP_Msk)) |
                    (SYS_GPB_MFP1_PB4MFP_EADC0_CH4 | SYS_GPB_MFP1_PB5MFP_EADC0_CH5 |
                     SYS_GPB_MFP1_PB6MFP_EADC0_CH6 | SYS_GPB_MFP1_PB7MFP_EADC0_CH7);

    /* Disable digital path on these ADC pins */
    GPIO_DISABLE_DIGITAL_PATH(PB, BIT4 | BIT5 | BIT6 | BIT7);
#endif

#if defined(BOARD_USING_QSPI_FLASH)
    SYS->GPA_MFP0 = (SYS->GPA_MFP0 & ~(SYS_GPA_MFP0_PA0MFP_Msk | SYS_GPA_MFP0_PA1MFP_Msk |
                                       SYS_GPA_MFP0_PA2MFP_Msk | SYS_GPA_MFP0_PA3MFP_Msk)) |
                    (SYS_GPA_MFP0_PA0MFP_QSPI0_MOSI0 | SYS_GPA_MFP0_PA1MFP_QSPI0_MISO0 |
                     SYS_GPA_MFP0_PA2MFP_QSPI0_CLK | SYS_GPA_MFP0_PA3MFP_QSPI0_SS);

    SYS->GPB_MFP0 = (SYS->GPB_MFP0 & ~(SYS_GPB_MFP0_PB0MFP_Msk | SYS_GPB_MFP0_PB1MFP_Msk)) |
                    (SYS_GPB_MFP0_PB0MFP_QSPI0_MOSI1 | SYS_GPB_MFP0_PB1MFP_QSPI0_MISO1);
#endif

#if defined(BOARD_USING_NUTFT_BUTTON)
    SYS->GPB_MFP0 &= ~(SYS_GPB_MFP0_PB2MFP_Msk | SYS_GPB_MFP0_PB3MFP_Msk);
    GPIO_ENABLE_DIGITAL_PATH(PB, BIT2 | BIT3);
#endif
}
#endif

void nutool_pincfg_init_uart0(void)
{
    SYS->GPB_MFP3 = (SYS->GPB_MFP3 & ~(SYS_GPB_MFP3_PB12MFP_Msk | SYS_GPB_MFP3_PB13MFP_Msk)) |
                    (SYS_GPB_MFP3_PB12MFP_UART0_RXD | SYS_GPB_MFP3_PB13MFP_UART0_TXD);
}

#if defined(BSP_USING_USB) || defined(BSP_USING_USBD) || defined(BSP_USING_USBH)
void nutool_pincfg_init_usb(void)
{
    SYS->GPB_MFP3 = (SYS->GPB_MFP3 & ~SYS_GPB_MFP3_PB15MFP_Msk) | SYS_GPB_MFP3_PB15MFP_USB_VBUS_EN;
    SYS->GPC_MFP3 = (SYS->GPC_MFP3 & ~SYS_GPC_MFP3_PC14MFP_Msk) | SYS_GPC_MFP3_PC14MFP_USB_VBUS_ST;

    SYS->GPA_MFP3 = (SYS->GPA_MFP3 & ~(SYS_GPA_MFP3_PA12MFP_Msk | SYS_GPA_MFP3_PA13MFP_Msk |
                                       SYS_GPA_MFP3_PA14MFP_Msk | SYS_GPA_MFP3_PA15MFP_Msk)) |
                    (SYS_GPA_MFP3_PA12MFP_USB_VBUS | SYS_GPA_MFP3_PA13MFP_USB_D_N |
                     SYS_GPA_MFP3_PA14MFP_USB_D_P | SYS_GPA_MFP3_PA15MFP_USB_OTG_ID);
}
#endif

void nutool_pincfg_init(void)
{
    SYS_SetVRef(SYS_VREFCTL_VREF_PIN);

#if defined(BSP_USING_UART0)
    nutool_pincfg_init_uart0();
#endif

#if defined(BSP_USING_USB) || defined(BSP_USING_USBD) || defined(BSP_USING_USBH)
    nutool_pincfg_init_usb();
#endif

#if defined(BOARD_USING_NUTFT)
    expansion_nutft_pin_init();
#endif
}

void nutool_pincfg_deinit(void)
{
}
