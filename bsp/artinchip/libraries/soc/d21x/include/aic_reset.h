/*
 * Copyright (c) 2026, RT-Thread Development Team
 * SPDX-License-Identifier: Apache-2.0
 *
 * D21x reset control interface.
 */

#ifndef __AIC_RESET_H__
#define __AIC_RESET_H__

#include <stdint.h>
#include "aic_mmio.h"
#include "aic_reset_id.h"

#ifdef __cplusplus
extern "C"
{
#endif

int aic_reset_assert(uint32_t rst_id);
int aic_reset_deassert(uint32_t rst_id);
int aic_reset_status(uint32_t rst_id);

#ifdef __cplusplus
}
#endif

#endif /* __AIC_RESET_H__ */
