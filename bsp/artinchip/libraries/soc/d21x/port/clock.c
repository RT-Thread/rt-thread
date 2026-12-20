/*
 * Copyright (c) 2022-2026, ArtInChip Technology Co., Ltd
 * Copyright (c) 2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x peripheral clock setup. The bootloader owns DDR, PLL and bus clock
 * programming. This file only enables clocks required by the selected BSP.
 */

#include "aic_clk.h"
#include "aic_clk_id.h"

void aic_clock_init(void)
{
#ifdef BSP_USING_UART0
    (void)aic_clk_enable_deassertrst(CLK_UART0);
#endif
#ifdef BSP_USING_UART1
    (void)aic_clk_enable_deassertrst(CLK_UART1);
#endif
#ifdef BSP_USING_UART2
    (void)aic_clk_enable_deassertrst(CLK_UART2);
#endif
#ifdef BSP_USING_UART3
    (void)aic_clk_enable_deassertrst(CLK_UART3);
#endif
#ifdef BSP_USING_UART4
    (void)aic_clk_enable_deassertrst(CLK_UART4);
#endif
#ifdef BSP_USING_UART5
    (void)aic_clk_enable_deassertrst(CLK_UART5);
#endif
#ifdef BSP_USING_UART6
    (void)aic_clk_enable_deassertrst(CLK_UART6);
#endif
#ifdef BSP_USING_UART7
    (void)aic_clk_enable_deassertrst(CLK_UART7);
#endif
    (void)aic_clk_enable_deassertrst(CLK_GPIO);
}
