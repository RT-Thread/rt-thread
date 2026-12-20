/*
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x reset provider for the selected BSP peripherals.
 *
 * Bit 13 of each CMU peripheral register is the active-low reset release
 * bit (1 = deasserted, 0 = asserted).  The full vendor reset table is not
 * needed by this BSP; only the selected peripheral signals are implemented.
 */

#include <stdint.h>

#include "aic_mmio.h"
#include "aic_soc.h"
#include "aic_clk_id.h"
#include "aic_reset.h"

struct aic_reset_desc
{
    u32 offset;
};

static int aic_reset_lookup(u32 id, struct aic_reset_desc *desc)
{
    if (id >= RESET_UART0 && id <= RESET_UART7)
    {
        desc->offset = CLK_UART0_REG + (id - RESET_UART0) * 4;
        return 0;
    }

    switch (id)
    {
    case RESET_QSPI0:
        desc->offset = CLK_QSPI0_REG;
        return 0;
    case RESET_QSPI1:
        desc->offset = CLK_QSPI1_REG;
        return 0;
    case RESET_QSPI2:
        desc->offset = CLK_QSPI2_REG;
        return 0;
    case RESET_QSPI3:
        desc->offset = CLK_QSPI3_REG;
        return 0;
    case RESET_RGB:
        desc->offset = CLK_RGB_REG;
        return 0;
    case RESET_LVDS:
        desc->offset = CLK_LVDS_REG;
        return 0;
    case RESET_MIPIDSI:
        desc->offset = CLK_MIPID_REG;
        return 0;
    case RESET_DE:
        desc->offset = CLK_DE_REG;
        return 0;
    case RESET_VE:
        desc->offset = CLK_VE_REG;
        return 0;
    case RESET_GE:
        desc->offset = CLK_GE_REG;
        return 0;
    case RESET_USBH0:
        desc->offset = CLK_USBH0_REG;
        return 0;
    case RESET_USBH1:
        desc->offset = CLK_USBH1_REG;
        return 0;
    case RESET_USBD:
        desc->offset = CLK_USBD_REG;
        return 0;
    case RESET_USBPHY0:
        desc->offset = CLK_USB_PHY0_REG;
        return 0;
    case RESET_USBPHY1:
        desc->offset = CLK_USB_PHY1_REG;
        return 0;
    case RESET_GMAC0:
        desc->offset = CLK_GMAC0_REG;
        return 0;
    case RESET_GMAC1:
        desc->offset = CLK_GMAC1_REG;
        return 0;
    case RESET_GPIO:
        desc->offset = CLK_GPIO_REG;
        return 0;
    default:
        return -EINVAL;
    }
}

static int aic_reset_set(u32 id, int deassert)
{
    struct aic_reset_desc desc;
    u32 value;

    if (aic_reset_lookup(id, &desc) < 0)
    {
        return -EINVAL;
    }

    {
        rt_base_t level = rt_hw_interrupt_disable();

        value = readl(AIC_CMU_BASE + desc.offset);
        if (deassert)
        {
            value |= BIT(13);
        }
        else
        {
            value &= ~BIT(13);
        }
        writel(value, AIC_CMU_BASE + desc.offset);
        rt_hw_interrupt_enable(level);
    }

    return 0;
}

int aic_reset_assert(uint32_t rst_id)
{
    return aic_reset_set(rst_id, 0);
}

int aic_reset_deassert(uint32_t rst_id)
{
    int ret = aic_reset_set(rst_id, 1);
    if (ret == 0)
    {
        udelay(30);
    }
    return ret;
}

int aic_reset_status(uint32_t rst_id)
{
    struct aic_reset_desc desc;

    if (aic_reset_lookup(rst_id, &desc) < 0)
    {
        return -EINVAL;
    }

    return !!(readl(AIC_CMU_BASE + desc.offset) & BIT(13));
}
