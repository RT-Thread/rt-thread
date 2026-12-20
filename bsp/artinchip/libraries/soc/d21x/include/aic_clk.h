/*
 * Copyright (c) 2026, RT-Thread Development Team
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x clock control interface.
 */

#ifndef __ARTINCHIP_AIC_CLK_H__
#define __ARTINCHIP_AIC_CLK_H__

#include <stdint.h>
#include "aic_mmio.h"
#include "aic_clk_id.h"

#ifdef __cplusplus
extern "C"
{
#endif

int aic_clk_enable(uint32_t clk_id);
int aic_clk_disable(uint32_t clk_id);
int aic_clk_is_enabled(uint32_t clk_id);
int aic_clk_set_rate(uint32_t clk_id, unsigned long rate,
                     unsigned long parent_rate);
unsigned long aic_clk_recalc_rate(uint32_t clk_id, unsigned long parent_rate);
long aic_clk_round_rate(uint32_t clk_id, unsigned long rate,
                        unsigned long parent_rate);
int aic_clk_set_parent(uint32_t clk_id, unsigned int parent_clk_id);
unsigned int aic_clk_get_parent(uint32_t clk_id);
unsigned long aic_clk_get_freq(uint32_t clk_id);
int aic_clk_set_freq(uint32_t clk_id, unsigned long freq);
int aic_clk_enable_iter(uint32_t clk_id);
int aic_clk_enable_deassertrst(uint32_t clk_id);
int aic_clk_disable_assertrst(uint32_t clk_id);
int aic_clk_enable_deassertrst_iter(uint32_t clk_id);
const char *aic_clk_get_name(uint32_t clk_id);

#ifdef __cplusplus
}
#endif

#endif /* __ARTINCHIP_AIC_CLK_H__ */
