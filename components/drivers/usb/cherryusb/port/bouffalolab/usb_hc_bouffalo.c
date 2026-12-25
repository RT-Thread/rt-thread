/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "bflb_core.h"
#include "bflb_l1c.h"
#include "usbh_core.h"
#include "hardware/usb_v2_reg.h"

#ifndef CONFIG_USB_EHCI_HCOR_RESERVED_DISABLE
#error "usb host must enable CONFIG_USB_EHCI_HCOR_RESERVED_DISABLE"
#endif

#if defined(BL616)
/* BL616 */
#include "bl616_irq.h"
#include "bl616_memorymap.h"

#define BFLB_USB_BASE    USB_BASE
#define BFLB_PDS_BASE    PDS_BASE
#define BFLB_USB_IRQ_NUM BL616_IRQ_USB

/* 0x500 : usb_ctl */
#define PDS_USB_CTL_OFFSET     (0x500)
#define PDS_REG_USB_SW_RST_N   (1 << 0U)
#define PDS_REG_USB_EXT_SUSP_N (1 << 1U)
#define PDS_REG_USB_WAKEUP     (1 << 2U)
#define PDS_REG_USB_L1_WAKEUP  (1 << 3U)
#define PDS_REG_USB_DRVBUS_POL (1 << 4U)
#define PDS_REG_USB_IDDIG      (1 << 5U)

/* 0x504 : usb_phy_ctrl */
#define PDS_USB_PHY_CTRL_OFFSET      (0x504)
#define PDS_REG_USB_PHY_PONRST       (1 << 0U)
#define PDS_REG_USB_PHY_OSCOUTEN     (1 << 1U)
#define PDS_REG_USB_PHY_XTLSEL_SHIFT (2U)
#define PDS_REG_USB_PHY_XTLSEL_MASK  (0x3 << PDS_REG_USB_PHY_XTLSEL_SHIFT)
#define PDS_REG_USB_PHY_OUTCLKSEL    (1 << 4U)
#define PDS_REG_USB_PHY_PLLALIV      (1 << 5U)
#define PDS_REG_PU_USB20_PSW         (1 << 6U)

#elif (defined(BL616CL) || defined(BL602P))
/* BL616CL */
#if defined(BL602P)
#include "bl602p_irq.h"
#include "bl602p_memorymap.h"
#else
#include "bl616cl_irq.h"
#include "bl616cl_memorymap.h"
#endif

#define BFLB_USB_BASE USB_BASE
#define BFLB_PDS_BASE PDS_BASE
#if defined(BL602P)
#define BFLB_USB_IRQ_NUM BL602P_IRQ_USB
#else
#define BFLB_USB_IRQ_NUM BL616CL_IRQ_USB
#endif

/* 0x500 : usb_ctl */
#define PDS_USB_CTL_OFFSET                (0x500)
#define PDS_REG_USB_SW_RST_N              (1 << 0U)
#define PDS_REG_USB_L1_WAKEUP             (1 << 2U)
#define PDS_REG_USB_WAKEUP                (1 << 3U)
#define PDS_REG_USB_VBUS_VALID_FORCE      (1 << 4U)
#define PDS_REG_USB_VBUS_VALID_FROM_PHY   (1 << 5U)
#define PDS_REG_USB_VBUS_VALID_FROM_GPIO  (1 << 6U)
#define PDS_REG_USB_LP_MODE_UCLK_DISABLE  (1 << 7U)
#define PDS_REG_USB_EXIT_SUSPEND_N        (1 << 8U)
#define PDS_REG_USB_IDDIG                 (1 << 16U)
#define PDS_REG_PU_USB20_PSW              (1 << 31U)

/* 0x504 : usb_phy0_ctrl */
#define PDS_USB_PHY0_CTRL_OFFSET          (0x504)

/* 0x508 : usb_phy1_ctrl */
#define PDS_USB_PHY1_CTRL_OFFSET          (0x508)
#define PDS_REG_USB_PHY_SUSPENDM0_USE_REG (1 << 0U)
#define PDS_REG_USB_PHY_SIDDQ             (1 << 28U)

/* 0x50C : usb_phy2_ctrl */
#define PDS_USB_PHY2_CTRL_OFFSET          (0x50C)
#define PDS_REG_USB_PHY_VBUS_VLD_EXT_SEL0 (1 << 18U)

/* 0x510 : usb_phy3_ctrl */
#define PDS_USB_PHY3_CTRL_OFFSET          (0x510)
#define PDS_REG_USB_PHY_POR               (1 << 31U)

#elif defined(BL618DG)
/* BL618DG */
#include "bl618dg_irq.h"
#include "bl618dg_memorymap.h"

#define BFLB_USB_BASE                     USB_BASE
#define BFLB_PDS_BASE                     PDS_BASE
#define BFLB_USB_IRQ_NUM                  BL618DG_IRQ_USB

/* 0x500 : usb_ctl */
#define PDS_USB_CTL_OFFSET                (0x500)
#define PDS_REG_USB_SW_RST_N              (1 << 0U)
#define PDS_REG_USB_IDDIG                 (1 << 1U)
#define PDS_REG_USB_L1_WAKEUP             (1 << 2U)
#define PDS_REG_USB_WAKEUP                (1 << 3U)
#define PDS_REG_USB_VBUS_VALID_FORCE      (1 << 4U)
#define PDS_REG_USB_VBUS_VALID_FROM_PHY   (1 << 5U)
#define PDS_REG_USB_VBUS_VALID_FROM_GPIO  (1 << 6U)
#define PDS_REG_USB_LP_MODE_UCLK_DISABLE  (1 << 7U)
#define PDS_REG_USB_EXIT_SUSPEND_N        (1 << 8U)
#define PDS_REG_PU_USB20_PSW              (1 << 31U)

/* 0x504 : usb_phy0_ctrl */
#define PDS_USB_PHY0_CTRL_OFFSET          (0x504)

/* 0x508 : usb_phy1_ctrl */
#define PDS_USB_PHY1_CTRL_OFFSET          (0x508)
#define PDS_REG_USB_PHY_SUSPENDM0_USE_REG (1 << 0U)
#define PDS_REG_USB_PHY_SIDDQ             (1 << 28U)

/* 0x50C : usb_phy2_ctrl */
#define PDS_USB_PHY2_CTRL_OFFSET          (0x50C)
#define PDS_REG_USB_PHY_VBUS_VLD_EXT_SEL0 (1 << 18U)

/* 0x510 : usb_phy3_ctrl */
#define PDS_USB_PHY3_CTRL_OFFSET          (0x510)
#define PDS_REG_USB_PHY_POR               (1 << 31U)

#else
#error "No support USB_V2 for this chip"
#endif

#define USB_SOF_TIMER_MASK_AFTER_RESET_HS (0x44C)
#define USB_SOF_TIMER_MASK_AFTER_RESET_FS (0x2710)

static void bflb_usb_phy_init(void)
{
    uint32_t regval;

#if defined(BL616)
    /* USB_PHY_CTRL[3:2] reg_usb_phy_xtlsel=0                             */
    /* 2000e504 = 0x40; #100; USB_PHY_CTRL[6] reg_pu_usb20_psw=1 (VCC33A) */
    /* 2000e504 = 0x41; #500; USB_PHY_CTRL[0] reg_usb_phy_ponrst=1        */
    /* 2000e500 = 0x20; #100; USB_CTL[0] reg_usb_sw_rst_n=0               */
    /* 2000e500 = 0x22; #500; USB_CTL[1] reg_usb_ext_susp_n=1             */
    /* 2000e500 = 0x23; #100; USB_CTL[0] reg_usb_sw_rst_n=1               */
    /* #1.2ms; wait UCLK                                                  */
    /* wait(soc616_b0.usb_uclk);                                          */

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY_CTRL_OFFSET);
    regval &= ~PDS_REG_USB_PHY_XTLSEL_MASK;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY_CTRL_OFFSET);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY_CTRL_OFFSET);
    regval |= PDS_REG_PU_USB20_PSW;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY_CTRL_OFFSET);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY_CTRL_OFFSET);
    regval |= PDS_REG_USB_PHY_PONRST;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY_CTRL_OFFSET);

    /* greater than 5T */
    bflb_mtimer_delay_us(1);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval &= ~PDS_REG_USB_SW_RST_N;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    /* greater than 5T */
    bflb_mtimer_delay_us(1);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval |= PDS_REG_USB_EXT_SUSP_N;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    /* wait UCLK 1.2ms */
    bflb_mtimer_delay_ms(3);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval |= PDS_REG_USB_SW_RST_N;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    bflb_mtimer_delay_ms(2);

#elif defined(BL618DG) || (defined(BL616CL) || defined(BL602P))

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval |= PDS_REG_PU_USB20_PSW;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    bflb_mtimer_delay_us(50);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval &= ~PDS_REG_USB_SW_RST_N;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    /* wait XXX */
    bflb_mtimer_delay_us(50);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval |= PDS_REG_USB_SW_RST_N;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    bflb_mtimer_delay_us(50);

    /* power on usb phy analog blocks*/
    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY1_CTRL_OFFSET);
    regval &= ~PDS_REG_USB_PHY_SIDDQ;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY1_CTRL_OFFSET);

    bflb_mtimer_delay_us(50);

    /* reset usb macro */
    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY3_CTRL_OFFSET);
    regval |= PDS_REG_USB_PHY_POR;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY3_CTRL_OFFSET);

    bflb_mtimer_delay_us(50);

    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY3_CTRL_OFFSET);
    regval &= ~PDS_REG_USB_PHY_POR;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY3_CTRL_OFFSET);

    bflb_mtimer_delay_us(50);

    /* External VBUS Valid Select */
    regval = getreg32(BFLB_PDS_BASE + PDS_USB_PHY2_CTRL_OFFSET);
    regval |= PDS_REG_USB_PHY_VBUS_VLD_EXT_SEL0;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_PHY2_CTRL_OFFSET);

    /* SW force mode to assert VBUS valid signal */
    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval &= ~PDS_REG_USB_VBUS_VALID_FROM_PHY;
    regval &= ~PDS_REG_USB_VBUS_VALID_FROM_GPIO;
    regval |= PDS_REG_USB_VBUS_VALID_FORCE;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

#endif
}

void USBH_IRQ(int irq, void *arg)
{
    USBH_IRQHandler(0);
}

void usb_hc_low_level_init(struct usbh_bus *bus)
{
    uint32_t regval;

    bflb_usb_phy_init();

    bflb_irq_attach(BFLB_USB_IRQ_NUM, USBH_IRQ, NULL);
    bflb_irq_enable(BFLB_USB_IRQ_NUM);

    /* enable device-A for host */
    regval = getreg32(BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);
    regval &= ~PDS_REG_USB_IDDIG;
    putreg32(regval, BFLB_PDS_BASE + PDS_USB_CTL_OFFSET);

    regval = getreg32(BFLB_USB_BASE + USB_OTG_CSR_OFFSET);
    regval |= USB_A_BUS_DROP_HOV;
    regval &= ~USB_A_BUS_REQ_HOV;
    putreg32(regval, BFLB_USB_BASE + USB_OTG_CSR_OFFSET);

    bflb_mtimer_delay_ms(10);

    /* enable vbus and bus control */
    regval = getreg32(BFLB_USB_BASE + USB_OTG_CSR_OFFSET);
    regval &= ~USB_A_BUS_DROP_HOV;
    regval |= USB_A_BUS_REQ_HOV;
    putreg32(regval, BFLB_USB_BASE + USB_OTG_CSR_OFFSET);

    regval = getreg32(BFLB_USB_BASE + USB_GLB_INT_OFFSET);
    regval |= USB_MDEV_INT;
    regval |= USB_MOTG_INT;
    regval &= ~USB_MHC_INT;
    putreg32(regval, BFLB_USB_BASE + USB_GLB_INT_OFFSET);
}

void usb_hc_low_level_deinit(struct usbh_bus *bus)
{
    uint32_t regval;

    bflb_irq_disable(BFLB_USB_IRQ_NUM);

    regval = getreg32(BFLB_USB_BASE + USB_GLB_INT_OFFSET);
    regval |= USB_MDEV_INT;
    regval |= USB_MOTG_INT;
    regval |= USB_MHC_INT;
    putreg32(regval, BFLB_USB_BASE + USB_GLB_INT_OFFSET);
}

uint8_t usbh_get_port_speed(struct usbh_bus *bus, const uint8_t port)
{
    uint8_t speed = 3;

    speed = (getreg32(BFLB_USB_BASE + USB_OTG_CSR_OFFSET) & USB_SPD_TYP_HOV_POV_MASK) >> USB_SPD_TYP_HOV_POV_SHIFT;

    if (speed == 0) {
        return USB_SPEED_FULL;
    } else if (speed == 1) {
        return USB_SPEED_LOW;
    } else if (speed == 2) {
        return USB_SPEED_HIGH;
    }
    return USB_SPEED_HIGH;
}
