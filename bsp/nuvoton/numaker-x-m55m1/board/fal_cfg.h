/*
 * @copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _FAL_CFG_H_
#define _FAL_CFG_H_

#include <rtconfig.h>
#if defined(BSP_USING_FMC)
    #include "drv_fmc.h"
#endif

/* ===================== Flash device Configuration ========================= */
#if defined(FAL_PART_HAS_TABLE_CFG)

    /* ---------------- FMC ---------------- */
    #if defined(BSP_USING_FMC)
        #define IFDEF_BOARD_USING_FMC   &g_falFMC_AP, &g_falFMC_LD,
        #define FAL_PART_FMC  \
            {FAL_PART_MAGIC_WORD, "ldrom",     "FMC_LD",  0x0,    (8*1024),   0},  \
            {FAL_PART_MAGIC_WORD, "aprom",     "FMC_AP",  0x0,    (2*1024*1024), 0},
    #else
        #define IFDEF_BOARD_USING_FMC
        #define FAL_PART_FMC
    #endif

    /* ---------------- Device Table ---------------- */
    #if defined(BSP_USING_FMC)
        #define FAL_FLASH_DEV_TABLE     \
        {                               \
            IFDEF_BOARD_USING_FMC       \
        }
    #else
        #define FAL_FLASH_DEV_TABLE  { }
    #endif

    /* ---------------- Partition Table ---------------- */
    #if defined(BSP_USING_FMC)
        #define FAL_PART_TABLE          \
        {                               \
            FAL_PART_FMC                \
        }
    #else
        #define FAL_PART_TABLE  { }
    #endif

#else   /* !FAL_PART_HAS_TABLE_CFG */

    #define FAL_FLASH_DEV_TABLE  { }
    #define FAL_PART_TABLE  { }

#endif /* FAL_PART_HAS_TABLE_CFG */

#endif /* _FAL_CFG_H_ */
