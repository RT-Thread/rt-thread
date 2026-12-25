/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "sys_driver.h"
#include "gpio_driver.h"
#include <driver/gpio.h>
#include <driver/gpio_types.h>
#include <driver/int.h>
#include "bk_misc.h"
#include "usbd_core.h"
#include "usbh_core.h"
#include "usb_musb_reg.h"

/* Beken PHY and user registers, relative to SOC_USB_REG_BASE. */
struct musb_bk_regs {
    uint8_t reserved000[0x42c];
    volatile uint8_t phy_fc0b; /* 0x42c */
    uint8_t reserved42d[0x0f];
    volatile uint8_t phy_fc0f; /* 0x43c */
    uint8_t reserved43d[0x2cb];
    volatile uint32_t usr708; /* 0x708 */
    uint32_t reserved70c;
    volatile uint32_t usr710; /* 0x710 */
};

#define MUSB_BK_REGS            ((struct musb_bk_regs *)(uintptr_t)SOC_USB_REG_BASE)
#define USB_DP_CAPABILITY_VALUE (0xF)
#define USB_DN_CAPABILITY_VALUE (0xF)

// clang-format off
static struct musb_fifo_cfg musb_device_table[] = {
{ .ep_num =  0, .style = FIFO_TXRX, .maxpacket = 64, },
{ .ep_num =  1, .style = FIFO_TX,   .maxpacket = 1024, },
{ .ep_num =  1, .style = FIFO_RX,   .maxpacket = 1024, },
{ .ep_num =  2, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  2, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  3, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  3, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  4, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  4, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  5, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  5, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  6, .style = FIFO_TXRX, .maxpacket = 512, },
{ .ep_num =  7, .style = FIFO_TXRX, .maxpacket = 512, }
};

static struct musb_fifo_cfg musb_host_table[] = {
{ .ep_num =  0, .style = FIFO_TXRX, .maxpacket = 64, },
{ .ep_num =  1, .style = FIFO_TX,   .maxpacket = 1024, },
{ .ep_num =  1, .style = FIFO_RX,   .maxpacket = 1024, },
{ .ep_num =  2, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  2, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  3, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  3, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  4, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  4, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  5, .style = FIFO_TX,   .maxpacket = 512, },
{ .ep_num =  5, .style = FIFO_RX,   .maxpacket = 512, },
{ .ep_num =  6, .style = FIFO_TXRX, .maxpacket = 512, },
{ .ep_num =  7, .style = FIFO_TXRX, .maxpacket = 512, }
};
// clang-format on

uint8_t usbd_get_musb_fifo_cfg(struct musb_fifo_cfg **cfg)
{
    *cfg = musb_device_table;
    return sizeof(musb_device_table) / sizeof(musb_device_table[0]);
}

uint8_t usbh_get_musb_fifo_cfg(struct musb_fifo_cfg **cfg)
{
    *cfg = musb_host_table;
    return sizeof(musb_host_table) / sizeof(musb_host_table[0]);
}

extern void USBD_IRQHandler(uint8_t busid);

void USBD_IRQ(void)
{
    USBD_IRQHandler(0);
}

static void bk_analog_layer_usb_sys_related_ops(uint32_t usb_mode, bool ops)
{
    extern void delay(INT32 num);

#if 0
	sys_drv_usb_analog_phy_en(ops, NULL);
	sys_drv_usb_analog_speed_en(ops, NULL);
	sys_drv_usb_analog_ckmcu_en(ops, NULL);
#endif
    if (ops) {
        sys_drv_usb_clock_ctrl(true, NULL);
        delay(100);
#if 0
		sys_drv_usb_analog_deepsleep_en(false);
#endif
        sys_drv_usb_analog_dp_capability(USB_DP_CAPABILITY_VALUE);
        sys_drv_usb_analog_dn_capability(USB_DN_CAPABILITY_VALUE);
        if (!sys_hal_psram_ldo_status()) {
            sys_drv_psram_ldo_enable(1);
        }
        sys_drv_usb_analog_phy_en(1, NULL);

        if (usb_mode == 0) {
            MUSB_BK_REGS->usr708 = 0x0;
            MUSB_BK_REGS->usr710 &= ~(1U << 7);
            delay(100);

            MUSB_BK_REGS->usr710 |= (1U << 15);
            MUSB_BK_REGS->usr710 |= (1U << 16);
            MUSB_BK_REGS->usr710 |= (1U << 17);
            MUSB_BK_REGS->usr710 |= (1U << 18);
            MUSB_BK_REGS->usr710 |= (1U << 19);
            MUSB_BK_REGS->usr710 &= ~(1U << 20);
            MUSB_BK_REGS->usr710 |= (1U << 21);
            MUSB_BK_REGS->usr710 |= (0x0 << 0);
            MUSB_BK_REGS->usr710 |= (1U << 5);
            MUSB_BK_REGS->usr710 |= (1U << 6);
            MUSB_BK_REGS->usr710 |= (1U << 9);
            MUSB_BK_REGS->usr710 |= (1U << 10);
            MUSB_BK_REGS->usr710 |= (1U << 1);

            MUSB_BK_REGS->usr710 |= (1U << 7);
            MUSB_BK_REGS->usr708 = 0x1;
        } else {
            MUSB_BK_REGS->usr710 |= (1U << 15);
            MUSB_BK_REGS->usr710 |= (1U << 14);
            MUSB_BK_REGS->usr710 |= (1U << 16);
            MUSB_BK_REGS->usr710 |= (1U << 17);
            MUSB_BK_REGS->usr710 |= (1U << 18);
            MUSB_BK_REGS->usr710 |= (1U << 19);
            MUSB_BK_REGS->usr710 &= ~(1U << 20);
            MUSB_BK_REGS->usr710 |= (1U << 21);
            MUSB_BK_REGS->usr710 |= (0x0 << 0);
            MUSB_BK_REGS->usr710 |= (1U << 5);
            MUSB_BK_REGS->usr710 |= (1U << 6);
            MUSB_BK_REGS->usr710 |= (1U << 9);
            MUSB_BK_REGS->usr710 |= (1U << 10);
            MUSB_BK_REGS->usr710 |= (1U << 7);

            MUSB_BK_REGS->usr708 = 0x1;
        }
    } else {
        sys_drv_usb_analog_phy_en(0, NULL);
        sys_drv_usb_clock_ctrl(false, NULL);
    }
}

void usb_dc_low_level_init(uint8_t busid)
{
#if CONFIG_SYS_CPU0
    bk_pm_module_vote_sleep_ctrl(PM_SLEEP_MODULE_NAME_USB_1, 0x0, 0x0);
#endif
    bk_analog_layer_usb_sys_related_ops(1, true);
    bk_gpio_set_output_high(CONFIG_USB_VBAT_CONTROL_GPIO_ID);

    bk_pm_module_vote_cpu_freq(PM_DEV_ID_USB_1, PM_CPU_FRQ_120M);

    sys_hal_usb_analog_phy_en(true);

    sys_drv_usb_clock_ctrl(true, NULL);
    sys_drv_int_enable(USB_INTERRUPT_CTRL_BIT);

    bk_int_isr_register(INT_SRC_USB, USBD_IRQ, NULL);
    bk_int_set_priority(INT_SRC_USB, 2);
}

void usb_dc_low_level_deinit(uint8_t busid)
{
    bk_pm_module_vote_cpu_freq(PM_DEV_ID_USB_1, PM_CPU_FRQ_DEFAULT);
    sys_hal_usb_analog_phy_en(false);
    sys_drv_usb_clock_ctrl(false, NULL);
    sys_drv_int_disable(USB_INTERRUPT_CTRL_BIT);
    bk_int_isr_unregister(INT_SRC_USB);
    bk_analog_layer_usb_sys_related_ops(1, false);
    sys_drv_dev_clk_pwr_up(CLK_PWR_ID_USB_1, CLK_PWR_CTRL_PWR_DOWN);
}

void usbd_musb_delay_ms(uint8_t ms)
{
    /* implement later */
}

extern void USBH_IRQHandler(uint8_t busid);

void USBH_IRQ(void)
{
    USBH_IRQHandler(0);
}

#define NANENG_PHY_CFG 1

void usb_hc_low_level_init(struct usbh_bus *bus)
{
#if CONFIG_SYS_CPU0
    bk_pm_module_vote_sleep_ctrl(PM_SLEEP_MODULE_NAME_USB_1, 0x0, 0x0);
#endif
    bk_analog_layer_usb_sys_related_ops(0, true);
    bk_gpio_set_output_high(CONFIG_USB_VBAT_CONTROL_GPIO_ID);

#if NANENG_PHY_CFG
    //NANENG_PHY_CFG_HSRX_TEST
    MUSB_BK_REGS->phy_fc0f |= (1U << 4);
    //disconnect value 640mv
    MUSB_BK_REGS->phy_fc0b = 0x7C;
#endif
    bk_int_isr_register(INT_SRC_USB, USBH_IRQ, NULL);
    sys_drv_int_enable(USB_INTERRUPT_CTRL_BIT);
}

void usb_hc_low_level_deinit(struct usbh_bus *bus)
{
    sys_drv_int_disable(USB_INTERRUPT_CTRL_BIT);
    bk_int_isr_unregister(INT_SRC_USB);
    sys_drv_dev_clk_pwr_up(CLK_PWR_ID_USB_1, CLK_PWR_CTRL_PWR_DOWN);
    bk_analog_layer_usb_sys_related_ops(0, false);
}