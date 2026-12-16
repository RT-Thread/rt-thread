/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef __DRV_FMC_H__
#define __DRV_FMC_H__

#include "drv_sys.h"

#if defined(RT_USING_FAL)
    #include "fal.h"

    extern const struct fal_flash_dev g_falFMC_AP;
    extern const struct fal_flash_dev g_falFMC_LD;

#if defined(FMC_DATA_FLASH_BASE)
    extern const struct fal_flash_dev g_falFMC_DF;
#endif

#endif

int nu_fmc_read(long offset, rt_uint8_t *buf, size_t size);
int nu_fmc_write(long offset, const rt_uint8_t *buf, size_t size);
int nu_fmc_erase(long offset, size_t size);

#endif /* __DRV_FMC_H__ */
