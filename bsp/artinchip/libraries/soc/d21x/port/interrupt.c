/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * PLIC setup adapted from Luban-Lite bsp/artinchip/sys/d21x/system.c.
 */

#include <rtthread.h>
#include "aic_soc.h"

void aic_interrupt_init(void)
{
    /* The RT-Thread RISC-V port initializes the standard PLIC ranges.
     * D21x only needs this C906-specific priority extension enabled. */
    aic_write32(AIC_PLIC_BASE + 0x1ffffc, 1);
}

rt_ubase_t platform_get_plic_base(void)
{
    return AIC_PLIC_BASE;
}

rt_size_t platform_get_plic_size(void)
{
    return 0x210000;
}
